import fs from 'node:fs';
import path from 'node:path';
import { createHash, randomUUID } from 'node:crypto';
import { DatabaseSync } from 'node:sqlite';

export const exists = filename => fs.existsSync(filename);
export function check(condition, message) {
    if (!condition) throw new Error(message);
}
export const readJson = filename => JSON.parse(fs.readFileSync(filename, 'utf8').replace(/^\uFEFF/, ''));

export async function digest(filename) {
    const hash = createHash('sha256');
    for await (const chunk of fs.createReadStream(filename)) hash.update(chunk);
    return hash.digest('hex');
}

export function syncFile(filename) {
    const file = fs.openSync(filename, 'r+');
    try { fs.fsyncSync(file); }
    finally { fs.closeSync(file); }
}

export function writeJson(filename, value) {
    const temporary = filename + '.writing';
    if (exists(temporary)) fs.unlinkSync(temporary);
    fs.writeFileSync(temporary, JSON.stringify(value, null, 2) + '\n', {flag: 'wx', flush: true});
    fs.renameSync(temporary, filename);
}

export async function withLock(root, fn) {
    const filename = path.join(root, 'SpotifyRadio-setup-lock.sqlite');
    if (exists(filename)) check(fs.lstatSync(filename).isFile(), 'Unsafe setup lock path.');
    const db = new DatabaseSync(filename);
    try {
        db.exec('PRAGMA busy_timeout = 0; CREATE TABLE IF NOT EXISTS setup_lock (active INTEGER); BEGIN IMMEDIATE');
        return await fn();
    } catch (error) {
        if (error.errcode === 5) throw new Error('Another Spotify Radio setup operation is using ' + root);
        throw error;
    } finally { db.close(); }
}

function canonicalFile(scope, filename) {
    const relative = path.relative(scope, filename);
    check(relative && !relative.startsWith('..') && !path.isAbsolute(relative), 'Invalid transaction path: ' + filename);
    const parent = path.dirname(filename);
    check(fs.realpathSync(parent).toLowerCase() === parent.toLowerCase(), 'Redirected transaction directory: ' + parent);
    if (exists(filename)) {
        const entry = fs.lstatSync(filename);
        check(entry.isFile() && !entry.isSymbolicLink(), 'Unsafe transaction file: ' + filename);
    }
    return filename;
}

export class SetupTransaction {
    constructor(root, game) {
        this.root = root;
        this.game = game;
        this.journal = path.join(game ?? root, game ? 'SpotifyRadio-game-transaction.json' : 'SpotifyRadio-transaction.json');
        this.marker = game && path.join(root, 'SpotifyRadio-pending-game.json');
        this.plan = {version: 1, id: randomUUID(), runner: root, game, cursor: 0, ready: false,
            stages: [], moves: [], trash: []};
    }

    file(filename) {
        const location = path.resolve(filename);
        for (const base of [this.game, this.root]) {
            if (base && location.toLowerCase().startsWith((base + path.sep).toLowerCase())) return canonicalFile(base, location);
        }
        throw new Error('Unsafe transaction path: ' + location);
    }

    stage(destination) {
        const filename = destination + '.spotify-radio-new-' + this.plan.id;
        this.plan.stages.push(this.file(filename));
        return filename;
    }

    hold(filename) {
        const destination = filename + '.spotify-radio-old-' + this.plan.id;
        this.plan.trash.push(this.file(destination));
        return destination;
    }

    move(from, to, hash) {
        check(/^[a-f0-9]{64}$/.test(hash), 'Missing or invalid SHA-256 for ' + from);
        this.plan.moves.push({from: this.file(from), to: this.file(to), hash});
    }

    save() { writeJson(this.file(this.journal), this.plan); }

    async execute(prepare, beforeCommit) {
        if (this.marker) writeJson(this.file(this.marker), {game: this.game});
        this.save();
        try {
            await prepare();
            for (const file of this.plan.stages) syncFile(file);
            beforeCommit();
            this.plan.ready = true;
            this.save();
        } catch (error) {
            if (!this.plan.ready) this.discard();
            throw error;
        }
        await this.finish(false);
    }

    discard() {
        for (const stage of this.plan.stages) {
            check(stage.endsWith('.spotify-radio-new-' + this.plan.id), 'Invalid transaction staging entry.');
            const filename = this.file(stage);
            if (exists(filename)) fs.unlinkSync(filename);
        }
        fs.unlinkSync(this.file(this.journal));
        if (this.marker && exists(this.marker)) fs.unlinkSync(this.file(this.marker));
    }

    async finish(recovering) {
        const {moves} = this.plan;
        for (; this.plan.cursor < moves.length;) {
            const step = moves[this.plan.cursor];
            const from = this.file(step.from), to = this.file(step.to);
            check(exists(from) !== exists(to), 'Transaction conflict. Inspect these paths: ' + from + ' and ' + to);
            if (recovering) {
                check(await digest(exists(from) ? from : to) === step.hash, 'Transaction file changed: ' + (exists(from) ? from : to));
            } else {
                check(exists(from), 'Transaction source disappeared: ' + from);
            }
            if (exists(from)) fs.renameSync(from, to);
            ++this.plan.cursor;
            this.save();
        }
        if (recovering) {
            const confirmed = new Map();
            for (const move of moves) {
                confirmed.delete(move.from);
                confirmed.set(move.to, move.hash);
            }
            for (const [filename, hash] of confirmed) {
                if (!this.plan.trash.includes(filename))
                    check(await digest(this.file(filename)) === hash, 'Recovered file was changed: ' + filename);
            }
        }
        for (const trash of this.plan.trash) {
            check(trash.endsWith('.spotify-radio-old-' + this.plan.id), 'Invalid transaction cleanup entry.');
            const filename = this.file(trash);
            if (!exists(filename)) continue;
            if (recovering) {
                const move = moves.find(step => step.to === trash);
                check(move && await digest(filename) === move.hash, 'Transaction backup changed: ' + filename);
            }
            fs.unlinkSync(filename);
        }
        this.discard();
    }

    static async recover(root, game, onCommitted = () => {}) {
        const filename = path.join(game ?? root, game ? 'SpotifyRadio-game-transaction.json' : 'SpotifyRadio-transaction.json');
        if (!exists(filename)) return false;
        const plan = readJson(filename);
        check(plan.version === 1 && /^[a-z0-9-]{36}$/.test(plan.id) && plan.game === game && Array.isArray(plan.moves) &&
            Number.isInteger(plan.cursor) && plan.cursor >= 0 && plan.cursor <= plan.moves.length, 'Invalid setup transaction.');
        const runner = fs.realpathSync(plan.runner);
        const recover = async () => {
            const operation = new SetupTransaction(runner, game);
            operation.plan = plan;
            if (plan.ready) {
                await operation.finish(true);
                onCommitted(plan);
            } else operation.discard();
        };
        if (root === runner) await recover();
        else await withLock(runner, recover);
        return true;
    }
}
