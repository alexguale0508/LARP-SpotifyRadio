import fs from 'node:fs';
import path from 'node:path';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { installationLayout, runSetup } from '../Install.mjs';
import { digest, SetupTransaction, withLock } from './setup-transaction.mjs';

const project = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const fixtures = path.join(project, 'build');
fs.mkdirSync(fixtures, {recursive: true});
const resourceNames = ['data.rpf', 'data/ttdb/ui/ttdb_ui.ttpf'];
const files = ['zSpotifyRadioTrial.dll', 'SpotifyRadioVise.asi', 'SpotifySpatialAudio.exe', 'SpotifyRadioMetadata.exe', 'SpotifyRadio.ini'];

function paths(root) {
    return {root, game: path.join(root, 'game'), payload: path.join(root, 'payload'),
        vice: path.join(root, 'vice'), vise: path.join(root, 'vise')};
}

async function create(root) {
    const fixture = paths(root);
    for (const folder of [path.join(fixture.game, 'data/ttdb/ui'), path.join(fixture.payload, 'mods'),
        path.join(fixture.vice, 'mods'), path.join(fixture.vise, 'bin/vise/plugins')])
        fs.mkdirSync(folder, {recursive: true});
    fs.writeFileSync(path.join(fixture.vice, 'mods/ViceHook.dll'), 'vicehook fixture');
    fs.writeFileSync(path.join(fixture.vise, 'bin/vise/vise_core.dll'), 'vise fixture');
    for (const name of files) fs.writeFileSync(path.join(fixture.payload, 'mods', name), name + ' fixture');
    for (const name of resourceNames) fs.writeFileSync(path.join(fixture.game, name), name + ' original fixture');
    return fixture;
}

async function settings(fixture) {
    return {
        payload: fixture.payload,
        resourceList: await Promise.all(resourceNames.map(async name => [name,
            await digest(path.join(fixture.game, name + (fs.existsSync(path.join(fixture.game, name + '.spotify-radio-original')) ?
                '.spotify-radio-original' : '')))])),
        beforeCommit() {},
        patchResource(item, stage) { fs.writeFileSync(stage, 'patched: ' + item.name, {flag: 'wx'}); },
    };
}

async function test(fixture) {
    const options = await settings(fixture);
    const first = installationLayout(fixture.vice);
    const second = installationLayout(fixture.vise);
    assert.equal(first.loader, 'vicehook');
    assert.equal(second.loader, 'vise');
    await runSetup('install', first, fixture.game, options);
    const patched = fs.readFileSync(path.join(fixture.game, 'data.rpf'), 'utf8');
    const settingsPath = path.join(first.mods, 'SpotifyRadio.ini');
    fs.appendFileSync(settingsPath, '; fixture customization');
    const personalHash = await digest(settingsPath);
    await runSetup('install', second, fixture.game, {...options, patchResource() { throw Error('Shared patch applied twice'); }});
    assert.deepEqual(JSON.parse(fs.readFileSync(path.join(fixture.game, 'SpotifyRadio-game.json'))).owners, [fixture.vice, fixture.vise]);
    const updateFile = path.join(fixture.payload, 'mods', 'zSpotifyRadioTrial.dll');
    fs.appendFileSync(updateFile, 'latest');
    await runSetup('update', installationLayout(fixture.vice), fixture.game, options);
    assert.equal(await digest(path.join(first.mods, 'zSpotifyRadioTrial.dll')), await digest(updateFile));
    assert.equal(await digest(settingsPath), personalHash);
    fs.writeFileSync(path.join(fixture.game, 'data.rpf'), 'another mod changed it');
    await assert.rejects(runSetup('uninstall', installationLayout(fixture.vice), fixture.game, options), /changed after installation/);
    fs.writeFileSync(path.join(fixture.game, 'data.rpf'), patched);
    await runSetup('uninstall', installationLayout(fixture.vice), fixture.game, options);
    assert.equal(await digest(settingsPath), personalHash);
    assert.equal(fs.readFileSync(path.join(fixture.game, 'data.rpf'), 'utf8'), patched);
    await runSetup('uninstall', installationLayout(fixture.vise), fixture.game, options);
    for (const [name, sha] of options.resourceList)
        assert.equal(await digest(path.join(fixture.game, name)), sha);
}

async function recur(root) {
    const fixture = paths(root);
    const options = await settings(fixture);
    const rename = fs.renameSync;
    const phase = process.argv[4];
    if (phase === 'prepare') options.patchResource = (_item, stage) => {
        fs.writeFileSync(stage, 'partially staged');
        process.exit(80);
    };
    else fs.renameSync = (from, to) => {
        rename(from, to);
        if (phase==='restore' ? from.endsWith('.spotify-radio-original') : to.endsWith('.spotify-radio-original')) process.exit(80);
    };
    await withLock(fixture.vice, () => withLock(fixture.game,
        () => runSetup(phase==='restore'?'uninstall':'install', installationLayout(fixture.vice), fixture.game, options)));
}

if (process.argv[2] === '--interrupt') await recur(process.argv[3]);
else {
    const root = fs.mkdtempSync(path.join(fixtures, 'setup-test-'));
    try {
        await test(await create(path.join(root, 'lifecycle')));
        for (const phase of ['prepare', 'move', 'restore']) {
            const fixture = await create(path.join(root, phase));
            const options = await settings(fixture);
            if (phase==='restore') await runSetup('install', installationLayout(fixture.vice), fixture.game, options);
            const child = spawnSync(process.execPath, [fileURLToPath(import.meta.url), '--interrupt', fixture.root, phase], {encoding: 'utf8'});
            assert.equal(child.status, 80, child.stderr);
            await withLock(fixture.vice, () => withLock(fixture.game,
                async () => assert.equal(await SetupTransaction.recover(fixture.vice, fixture.game), true)));
            assert.equal(Boolean(installationLayout(fixture.vice).manifest), phase === 'move');
            assert(!fs.existsSync(path.join(fixture.game, 'SpotifyRadio-game-transaction.json')));
            if (phase==='restore') {
                for (const [name, sha] of options.resourceList) assert.equal(await digest(path.join(fixture.game, name)), sha);
            }
        }
        console.log('Installer fixtures passed: shared install, update, uninstall, original hashes, foreign edits, interruption and recovery.');
    } finally { fs.rmSync(root, {recursive: true, force: true}); }
}
