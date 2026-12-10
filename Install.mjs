import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { inflateSync } from 'node:zlib';
import { prepareWkttLogo } from './tools/prepare-wktt-logo.mjs';
import { reencodeChunk } from './tools/reencode-chunk.mjs';

const packageRoot = path.dirname(fileURLToPath(import.meta.url));
import { SetupTransaction, withLock, readJson, digest as hash, exists, check as assert } from './tools/setup-transaction.mjs';

const legacyPlugin = 'SpotifyRadioTrial.dll';
const plugin = 'zSpotifyRadioTrial.dll';
const helpers = ['SpotifySpatialAudio.exe', 'SpotifyRadioMetadata.exe'];
const visePlugin = 'SpotifyRadioVise.asi';
const config = 'SpotifyRadio.ini';
const logs = ['SpotifyRadioDesktop.log', 'SpotifySpatialAudio.log'];
const resources = [
    ['data.rpf', 'e5af629ef458bb7be55cae3dc890c69613c8028060ac765d54a4ccd73991640c'],
    ['data/ttdb/ui/ttdb_ui.ttpf', 'dc983ed7f6b78d1693fa5757f17c03bafb790e851594fdf4d412579b61d867f6'],
];
function requireStopped() {
    if (process.platform !== 'win32') throw new Error('This package requires Windows.');
    // Official 0.5.2 has no OriginalFilename. Keep the same release identity as RunnerIdentity.cs.
    const identify = [
        'Get-Process -ErrorAction Stop | ForEach-Object {',
        '  $_.ProcessName',
        '  $image = $_.Path',
        '  if ($image) {',
        '    try {',
        '      ([Diagnostics.FileVersionInfo]::GetVersionInfo($image)).OriginalFilename -replace "[.]exe$", ""',
        '      if ((Get-Item -LiteralPath $image -ErrorAction SilentlyContinue).Length -eq 26645504 -and',
        '          (Get-FileHash -LiteralPath $image -Algorithm SHA256 -ErrorAction SilentlyContinue).Hash -eq',
        '          "07EE3CDCC213AD32D77B9B8420ECD9F68546C7C1F04203A9DCAE4535E5A96912") { "vodka" }',
        '    } catch [System.IO.IOException] {} catch [System.UnauthorizedAccessException] {}',
        '  }',
        '}',
    ].join('\n');
    const list = spawnSync(path.join(process.env.SystemRoot, 'System32', 'WindowsPowerShell', 'v1.0', 'powershell.exe'), ['-NoProfile', '-NonInteractive', '-Command',
        identify], {encoding: 'utf8', windowsHide: true});
    assert(list.status === 0, 'Unable to check running programs.');
    const active = list.stdout.split(/\r?\n/).map(name => name.trim()).filter(name =>
        /^(?:larp(?!gpufixer$)\S*|vodka\S*|game_scarlett\S*|SpotifySpatialAudio|SpotifyRadioMetadata)$/i.test(name));
    assert(!active.length, 'Setup stopped before making changes. Close the game runner and wait for the Spotify Radio helpers to exit. ' +
        'Keep Spotify desktop open for the audio command. Running: ' + [...new Set(active)].join(', ') + '.');
}

function prepareName(original, stage) {
    const offset = 0x7a24010;
    const packed = Buffer.alloc(1408914);
    const fd = fs.openSync(original, 'r');
    try {
        assert(fs.readSync(fd, packed, 0, packed.length, offset) === packed.length, 'Truncated localization chunk.');
    } finally { fs.closeSync(fd); }
    const text = inflateSync(packed);
    const oldName = Buffer.from('WKTT (Sabemos la verdad)\0', 'utf8');
    for (const position of [1521970, 1595087]) {
        assert(text.subarray(position, position + oldName.length).equals(oldName), 'Unexpected Spanish localization.');
        text.fill(0, position, position + oldName.length);
        text.write('Spotify Radio', position, 'utf8');
    }
    const edited = reencodeChunk(packed, text, 24);
    assert(edited.length === packed.length && inflateSync(edited).equals(text), 'Invalid localization output.');
    fs.copyFileSync(original, stage, fs.constants.COPYFILE_EXCL);
    const out = fs.openSync(stage, 'r+');
    try {
        assert(fs.writeSync(out, edited, 0, edited.length, offset) === edited.length, 'Incomplete localization write.');
    } finally { fs.closeSync(out); }
}

const ownerFile = game => path.join(game, 'SpotifyRadio-game.json');
const pendingFile = root => path.join(root, 'SpotifyRadio-pending-game.json');
const key = filename => filename.toLowerCase();
const readGamePath = root => {
    const file = path.join(root, 'game-dir.txt');
    return exists(file) ? fs.readFileSync(file, 'utf8').replace(/^\uFEFF/, '').trim() : '';
};
const nameFor = loader => loader === 'vise' ? visePlugin : plugin;

function installations(root) {
    const bin = path.join(root, 'bin');
    const vice = [path.join(root, 'mods'), path.join(bin, 'mods')];
    const vise = [path.join(bin, 'vise'), path.join(root, 'vise'), bin, root];
    const choice = vice.find(folder => exists(path.join(folder, 'ViceHook.dll')));
    const viseDirectory = vise.find(folder => exists(path.join(folder, 'vise_core.dll')));
    return {vice, choice, viseDirectory,
        allowed: [...vice, ...vise.map(folder => path.join(folder, 'plugins'))]};
}

export function installationLayout(argument) {
    const selected = fs.realpathSync(argument);
    const base = path.basename(selected).toLowerCase();
    const root = base === 'bin' ? path.dirname(selected) : selected;
    const options = installations(root);
    const journals = ['', 'bin'].map(folder => path.join(root, folder, 'SpotifyRadio-install.json'));
    const found = [...new Set(journals)].filter(exists);
    assert(found.length <= 1, 'Multiple Spotify Radio installation manifests found.');
    const journal = found[0] ?? journals[0];
    const manifest = found.length ? readJson(journal) : null;
    const loader = manifest?.loader ?? (options.choice || !options.viseDirectory ? 'vicehook' : 'vise');
    assert(['vicehook','vise'].includes(loader), 'Unknown mod loader in the installation manifest.');
    const mods = manifest?.modsFolder !== undefined ? path.resolve(root, manifest.modsFolder) :
        manifest ? path.join(path.dirname(journal), 'mods') :
        (loader === 'vise' ? path.join(options.viseDirectory, 'plugins') : options.choice ?? options.vice[0]);
    assert(options.allowed.includes(mods), 'Unsupported mods folder in the installation manifest.');
    const viceHook = exists(path.join(mods, 'ViceHook.dll'));
    const vise = loader === 'vise' && exists(path.join(path.dirname(mods), 'vise_core.dll'));
    const pending = exists(pendingFile(root)) ? readJson(pendingFile(root)).game : '';
    return {root, options, mods, journal, manifest, loader, viceHook, vise, pending};
}

function verifyLayout(layout) {
    const {root, mods, options} = layout;
    for (const folder of options.allowed) {
        if (key(folder) === key(mods) || !exists(folder)) continue;
        for (const file of [legacyPlugin, plugin, visePlugin])
            assert(!exists(path.join(folder, file)), 'Another loader contains Spotify Radio: ' + folder);
    }
    assert(!exists(path.join(mods, 'SpotifyAudioRouteRecovery.ini')), 'Restore the pending media output route before continuing.');
    if (exists(mods)) assert(key(fs.realpathSync(mods)) === key(mods), 'Redirected mods folder in ' + root);
}

function gameFiles(game, resourceList) {
    return resourceList.map(([name, original]) => ({
        name, original, file: path.join(game, ...name.split('/')),
        backup: path.join(game, ...name.split('/')) + '.spotify-radio-original',
    }));
}

async function verifyPatched(targets, patched) {
    for (const item of targets) {
        assert(exists(item.backup) && await hash(item.backup) === item.original, 'Original backup is missing or has changed: ' + item.backup);
        assert(exists(item.file) && await hash(item.file) === patched?.[item.name], 'Game resource was changed after installation: ' + item.file);
    }
}

function validateOwners(shared) {
    assert(shared?.version === 1 && Array.isArray(shared.owners) && shared.owners.length &&
        shared.owners.every(owner => typeof owner === 'string' && path.isAbsolute(owner)) &&
        new Set(shared.owners.map(key)).size === shared.owners.length, 'Invalid shared game manifest.');
    return shared;
}

async function storeJson(transaction, filename, value, preparations) {
    const stage = transaction.stage(filename);
    if (exists(filename)) transaction.move(filename, transaction.hold(filename), await hash(filename));
    const content = JSON.stringify(value, null, 2) + '\n';
    preparations.push(() => fs.writeFileSync(stage, content, {flag: 'wx'}));
    return {stage, content};
}

async function verifiedFiles(mods, manifest, names, allowMissing) {
    const checked = {};
    for (const name of names) {
        const file = path.join(mods, name);
        assert(manifest.mods?.[name], 'Installation manifest does not identify ' + name);
        if (!exists(file) && allowMissing) continue;
        const actual = await hash(file);
        assert(actual === manifest.mods[name], 'Installed file was changed: ' + name);
        checked[name] = actual;
    }
    return checked;
}

export async function runSetup(action, layout, game, {
    payload = packageRoot, resourceList = resources, beforeCommit = requireStopped,
    patchResource = (item, stage) => item.name === 'data.rpf'
        ? prepareName(item.file, stage)
        : prepareWkttLogo(item.file, path.join(payload, 'assets', 'SpotifyRadio.rgb'), stage),
} = {}) {
    const {root, mods, journal, manifest, loader, viceHook, vise} = layout;
    const transaction = new SetupTransaction(root, game);
    const preparations = [];
    let finalize = () => {};
    const pluginName = nameFor(loader);
    const installedPlugin = manifest?.mods?.[legacyPlugin] ? legacyPlugin : pluginName;
    verifyLayout(layout);
    if (action !== 'uninstall') assert(viceHook || vise, 'ViceHook or VISE was not found for this runner.');
    if (action === 'install') assert(!manifest, 'Spotify Radio is already installed here.');
    else assert(manifest, 'No managed Spotify Radio installation found.');
    const targets = game ? gameFiles(game, resourceList) : [];
    const sharedFile = game && ownerFile(game);
    const shared = sharedFile && exists(sharedFile) ? validateOwners(readJson(sharedFile)) : null;
    const patched = {};
    const addJson = async (file, value) => {
        const data = await storeJson(transaction, file, value, preparations);
        transaction.move(data.stage, file, hashText(data.content));
    };
    if (action === 'install') {
        assert(game, 'Select the game resources folder.');
        if (shared) {
            assert(!shared.owners.map(key).includes(key(root)), 'This runner already owns the game resource patch.');
            await verifyPatched(targets, shared.patched);
            Object.assign(patched, shared.patched);
        } else {
            for (const item of targets) {
                assert(!exists(item.backup), 'An unregistered Spotify Radio backup already exists: ' + item.backup);
                assert(await hash(item.file) === item.original, 'Unsupported or modified game resource: ' + item.file);
            }
        }
        for (const name of [legacyPlugin, plugin, visePlugin, ...helpers, ...logs])
            assert(!exists(path.join(mods, name)), 'Previous Spotify Radio file in mods: ' + name);
        if (!exists(mods)) fs.mkdirSync(mods);
        const hashes = {};
        if (!shared) {
            const stages = targets.map(item => [item, transaction.stage(item.file)]);
            console.log('@stage:resources');
            finalize = async () => {
                for (const [item, stage] of stages) {
                    await patchResource(item, stage);
                    patched[item.name] = await hash(stage);
                    transaction.move(item.file, item.backup, item.original);
                    transaction.move(stage, item.file, patched[item.name]);
                }
            };
        }
        const queue = await stageBinaries(transaction, mods, [pluginName, ...helpers, config], payload, hashes, preparations);
        const state = {version: 2, loader, game, modsFolder: path.relative(root, mods).split(path.sep).join('/'),
            mods: hashes, patched, shared: true};
        // Register staging paths before patching either large resource.
        const ownerStage = transaction.stage(sharedFile), runnerStage = transaction.stage(journal);
        await transaction.execute(async () => {
            await finalize();
            queue();
            if (shared) transaction.move(sharedFile, transaction.hold(sharedFile), await hash(sharedFile));
            await stageJson(transaction, ownerStage, sharedFile,
                {version: 1, owners: [...(shared?.owners ?? []), root], patched});
            await stageJson(transaction, runnerStage, journal, state);
            for (const prepare of preparations) await prepare();
        }, beforeCommit);
        return 'Installed Spotify Radio.';
    }
    if (manifest.shared) {
        assert(shared?.owners.map(key).includes(key(root)), 'Shared game manifest does not identify this runner.');
        if (action === 'uninstall') await verifyPatched(targets, shared.patched);
    } else if (action === 'uninstall') {
        assert(!shared, 'The legacy runner is not registered with this shared game patch.');
        await verifyPatched(targets, manifest.patched);
    }
    const old = await verifiedFiles(mods, manifest, [installedPlugin, ...helpers], action === 'uninstall');
    if (action === 'update') {
        assert(installedPlugin === pluginName || !exists(path.join(mods, pluginName)), 'Another Spotify Radio binary already exists.');
        const replaced = {...manifest, loader, mods: {...manifest.mods}};
        delete replaced.mods[legacyPlugin];
        for (const [name, sha] of Object.entries(old)) {
            const file = path.join(mods, name);
            transaction.move(file, transaction.hold(file), sha);
        }
        const queue = await stageBinaries(transaction, mods, [pluginName, ...helpers], payload, replaced.mods, preparations);
        queue();
        if (!manifest.shared && !shared && targets.length && targets.every(item => exists(item.backup) && exists(item.file))) {
            await verifyPatched(targets, manifest.patched);
            await addJson(sharedFile, {version: 1, owners: [root], patched: manifest.patched});
            replaced.shared = true;
            replaced.version = 2;
        }
        await addJson(journal, replaced);
        await transaction.execute(async () => {
            for (const prepare of preparations) await prepare();
        }, beforeCommit);
        return 'Updated Spotify Radio and preserved your settings.';
    }
    const keep = shared ? shared.owners.filter(owner => key(owner) !== key(root)) : [];
    if (keep.length) {
        await addJson(sharedFile, {...shared, owners: keep});
    } else {
        for (const item of targets) {
            transaction.move(item.file, transaction.hold(item.file), (shared?.patched ?? manifest.patched)[item.name]);
            transaction.move(item.backup, item.file, item.original);
        }
        if (shared) transaction.move(sharedFile, transaction.hold(sharedFile), await hash(sharedFile));
    }
    for (const [name, sha] of Object.entries(old)) {
        const file = path.join(mods, name);
        transaction.move(file, transaction.hold(file), sha);
    }
    for (const name of [config, ...logs]) {
        const file = path.join(mods, name);
        if (!exists(file)) continue;
        const sha = await hash(file);
        if (name !== config || sha === manifest.mods?.[config]) transaction.move(file, transaction.hold(file), sha);
    }
    transaction.move(journal, transaction.hold(journal), await hash(journal));
    await transaction.execute(async () => {
        for (const prepare of preparations) await prepare();
    }, beforeCommit);
    return keep.length ? 'Uninstalled. The game patch is still used by another runner.' : 'Uninstalled. Restored both original game resources.';
}

async function stageBinaries(transaction, mods, names, payload, hashes, preparations) {
    const staged = [];
    for (const name of names) {
        const file = path.join(mods, name);
        if (name === config && exists(file)) continue;
        const source = path.join(payload, 'mods', name);
        const stage = transaction.stage(file);
        hashes[name] = await hash(source);
        staged.push({stage, file, hash: hashes[name]});
        preparations.push(() => fs.copyFileSync(source, stage, fs.constants.COPYFILE_EXCL));
    }
    return () => staged.forEach(item => transaction.move(item.stage, item.file, item.hash));
}

function hashText(content) { return createHash('sha256').update(content).digest('hex'); }

async function stageJson(transaction, stage, file, value) {
    const content = JSON.stringify(value, null, 2) + '\n';
    fs.writeFileSync(stage, content, {flag: 'wx'});
    transaction.move(stage, file, hashText(content));
}

async function audioTool() {
    const source = exists(path.join(packageRoot, 'audio-setup.mjs')) ? './audio-setup.mjs' : './installer/src/audio-setup.mjs';
    return import(source);
}

async function main() {
    const [action, argument = '.', gameArg] = process.argv.slice(2);
    assert(['install', 'update', 'uninstall', 'status', 'recover', 'audio', 'verify-audio', 'scan-audio', 'diagnose'].includes(action),
        'Usage: node Install.mjs install|update|uninstall|recover|status|audio <runner folder> [game folder]');
    const layout = installationLayout(argument);
    const {root, mods, journal, manifest, loader, viceHook, vise, pending} = layout;
    if (action === 'status') {
        console.log(JSON.stringify({root, mods, loader, viceHook, vise, installed: Boolean(manifest),
            game: pending || manifest?.game || readGamePath(root),
            pending: Boolean(pending || exists(path.join(root, 'SpotifyRadio-transaction.json')))}));
        return;
    }
    if (action === 'diagnose') {
        const {collectDiagnostics} = await audioTool();
        console.log(JSON.stringify(collectDiagnostics(packageRoot, root, mods, journal), null, 2));
        return;
    }
    if (action === 'scan-audio') {
        const {runAudioCheck} = await audioTool();
        const probe = runAudioCheck(packageRoot, mods, '--inventory');
        if (probe.stdout) console.log(probe.stdout.trim());
        assert(probe.status === 0, probe.error?.message ?? 'Could not inspect Windows audio.');
        return;
    }
    requireStopped();
    console.log('@stage:checks');
    await withLock(root, async () => {
        if (await SetupTransaction.recover(root, null)) console.log('Recovered the previous runner transaction.');
        const current = installationLayout(root);
        const target = current.pending || current.manifest?.game || gameArg || readGamePath(root);
        if (action === 'audio' || action === 'verify-audio') {
            assert(!current.pending, 'Recover the previous setup operation first.');
            assert(current.manifest, 'Install Spotify Radio first.');
            const helper = path.join(current.mods, 'SpotifySpatialAudio.exe');
            assert(await hash(helper) === current.manifest.mods['SpotifySpatialAudio.exe'], 'Installed audio helper was changed.');
            if (exists(path.join(packageRoot, 'audio-check.exe'))) {
                const {runAudioCheck} = await audioTool();
                console.log('@stage:audio');
                const result = runAudioCheck(packageRoot, current.mods, action === 'verify-audio' ? '--preview' : '--confirm');
                if (result.stdout) console.log(result.stdout.trim());
                assert(result.status === 0, result.error?.message ?? 'The Spotify audio check did not pass.');
            } else {
                assert(action === 'audio', 'The standalone audio preview is available in the graphical setup.');
                const result = spawnSync(helper, ['--confirm-silent-route'], {windowsHide: true});
                assert(result.status === 0, result.error?.message ?? 'Could not confirm the Spotify output.');
            }
            return;
        }
        const game = target && exists(target) ? fs.realpathSync(target) : null;
        assert(game || action === 'update' || action === 'recover', 'Select a valid game resources folder.');
        assert(!current.pending || game, 'The game folder for the interrupted transaction is unavailable.');
        const operation = async () => {
            if (game && await SetupTransaction.recover(root, game)) {
                console.log('Recovered the previous game transaction. Refresh the installation status.');
                return;
            }
            if (current.pending && exists(pendingFile(root))) fs.unlinkSync(pendingFile(root));
            if (action === 'recover') return;
            console.log('@stage:' + (action === 'uninstall' ? 'restore' : 'files'));
            console.log(await runSetup(action, installationLayout(root), game));
        };
        if (game && key(root) !== key(game)) await withLock(game, operation);
        else await operation();
    });
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url))
    main().catch(error => { console.error(error.message); process.exitCode = 1; });
