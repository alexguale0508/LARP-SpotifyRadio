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

function makeDll(file, machine = 0x8664) {
    const pe = Buffer.alloc(128);
    pe.writeUInt16LE(0x5a4d, 0);
    pe.writeUInt32LE(64, 60);
    pe.writeUInt32LE(0x4550, 64);
    pe.writeUInt16LE(machine, 68);
    pe.writeUInt16LE(0x2000, 86);
    pe.writeUInt16LE(0x20b, 88);
    fs.writeFileSync(file, pe);
}

async function create(root) {
    const fixture = paths(root);
    for (const folder of [path.join(fixture.game, 'data/ttdb/ui'), path.join(fixture.payload, 'mods'),
        path.join(fixture.vice, 'mods'), path.join(fixture.vise, 'bin/vise/plugins')])
        fs.mkdirSync(folder, {recursive: true});
    makeDll(path.join(fixture.vice, 'mods/ViceHook.dll'));
    makeDll(path.join(fixture.vise, 'bin/vise/vise_core.dll'));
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

function addVise(runner) {
    const load = path.join(runner, 'plugins');
    fs.mkdirSync(load, {recursive: true});
    makeDll(path.join(runner, 'vise_core.dll'));
    makeDll(path.join(runner, 'xinput1_4.dll'));
    return load;
}

async function selectionAndMigration(fixture) {
    const options = await settings(fixture);
    const root = fixture.vice;
    const oldMods = path.join(root, 'mods');
    const vicePath = path.join(oldMods, 'ViceHook.dll');
    const newMods = addVise(root);
    const core = path.join(root, 'vise_core.dll'), proxy = path.join(root, 'xinput1_4.dll');
    const reasons = () => installationLayout(root).options.loaders;

    fs.unlinkSync(proxy);
    assert.equal(reasons().vise.reason, 'missingProxy');
    makeDll(proxy);
    makeDll(vicePath, 0x14c);
    assert.equal(reasons().vicehook.reason, 'invalidImage');
    await assert.rejects(runSetup('install', installationLayout(root), fixture.game, {...options, requestedLoader: 'vicehook'}), /invalidImage/);
    fs.unlinkSync(vicePath);
    fs.unlinkSync(core);
    assert.deepEqual(installationLayout(root).available, []);
    await assert.rejects(runSetup('install', installationLayout(root), fixture.game, {...options, requestedLoader: 'auto'}), /No compatible/);
    makeDll(vicePath);
    assert.deepEqual(installationLayout(root).available, ['vicehook']);
    fs.unlinkSync(vicePath);
    makeDll(core);
    assert.deepEqual(installationLayout(root).available, ['vise']);
    makeDll(vicePath);
    assert.deepEqual(installationLayout(root).available, ['vicehook','vise']);
    await assert.rejects(runSetup('install', installationLayout(root), fixture.game, {...options, requestedLoader: 'auto'}), /explicitly/);
    assert(!fs.existsSync(path.join(root, 'SpotifyRadio-install.json')));
    await runSetup('install', installationLayout(root), fixture.game, {...options, requestedLoader: 'vise'});
    const tracked = () => installationLayout(root).manifest;
    assert.equal(tracked().loader, 'vise');
    assert(!fs.existsSync(path.join(oldMods, 'zSpotifyRadioTrial.dll')));
    await runSetup('install', installationLayout(fixture.vise), fixture.game, options);
    const locals = ['data.rpf','data.rpf.spotify-radio-original','data/ttdb/ui/ttdb_ui.ttpf',
        'data/ttdb/ui/ttdb_ui.ttpf.spotify-radio-original','SpotifyRadio-game.json'].map(file => path.join(fixture.game, file));
    const unmanaged = path.join(oldMods, 'OtherMod.asi');
    fs.writeFileSync(unmanaged, 'unmanaged fixture');
    const unchanged = [...locals, vicePath, core, proxy, unmanaged];
    const prior = await Promise.all(unchanged.map(digest));
    fs.appendFileSync(path.join(newMods, 'SpotifyRadio.ini'), '; custom settings');
    const custom = await digest(path.join(newMods, 'SpotifyRadio.ini'));
    fs.writeFileSync(path.join(oldMods, 'SpotifyRadio.ini'), '; different settings');
    await assert.rejects(runSetup('update', installationLayout(root), fixture.game, {...options, requestedLoader: 'vicehook'}), /different SpotifyRadio.ini/);
    assert.equal(fs.readFileSync(path.join(oldMods, 'SpotifyRadio.ini'), 'utf8'), '; different settings');
    assert.equal(tracked().loader, 'vise');
    fs.unlinkSync(path.join(oldMods, 'SpotifyRadio.ini'));
    await assert.rejects(runSetup('update', installationLayout(root), fixture.game, {...options, requestedLoader: 'auto'}), /explicitly/);
    const migrate = async (loader, target, previous, installed, retired) => {
        await runSetup('update', installationLayout(root), fixture.game, {...options, requestedLoader: loader});
        assert.equal(tracked().loader, loader);
        assert.equal(installationLayout(root).mods, target);
        assert(fs.existsSync(path.join(target, installed)));
        for (const name of [retired, 'SpotifySpatialAudio.exe', 'SpotifyRadioMetadata.exe', 'SpotifyRadio.ini'])
            assert(!fs.existsSync(path.join(previous, name)), name);
        assert.equal(await digest(path.join(target, 'SpotifyRadio.ini')), custom);
        assert.deepEqual(await Promise.all(unchanged.map(digest)), prior);
    };
    await migrate('vicehook', oldMods, newMods, 'zSpotifyRadioTrial.dll', 'SpotifyRadioVise.asi');
    await migrate('vise', newMods, oldMods, 'SpotifyRadioVise.asi', 'zSpotifyRadioTrial.dll');
    await runSetup('update', installationLayout(root), fixture.game, options);
    assert.equal(tracked().loader, 'vise');
    fs.unlinkSync(core);
    await runSetup('uninstall', installationLayout(root), fixture.game, options);
    assert(!fs.existsSync(path.join(newMods, 'SpotifyRadioVise.asi')));
    assert.equal(await digest(path.join(newMods, 'SpotifyRadio.ini')), custom);
    for (const [index, file] of locals.slice(0, 4).entries()) assert.equal(await digest(file), prior[index]);
    await runSetup('uninstall', installationLayout(fixture.vise), fixture.game, options);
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
        if (phase==='migration' && path.basename(from)==='zSpotifyRadioTrial.dll' ||
            (phase==='restore' ? from.endsWith('.spotify-radio-original') : to.endsWith('.spotify-radio-original'))) process.exit(80);
    };
    await withLock(fixture.vice, () => withLock(fixture.game,
        () => runSetup(phase==='migration'?'update':phase==='restore'?'uninstall':'install', installationLayout(fixture.vice), fixture.game,
            {...options, requestedLoader:phase==='migration'?'vise':undefined})));
}

if (process.argv[2] === '--interrupt') await recur(process.argv[3]);
else {
    const root = fs.mkdtempSync(path.join(fixtures, 'setup-test-'));
    try {
        await test(await create(path.join(root, 'lifecycle')));
        await selectionAndMigration(await create(path.join(root, 'loader-selection')));
        for (const phase of ['prepare', 'move', 'restore', 'migration']) {
            const fixture = await create(path.join(root, phase));
            const options = await settings(fixture);
            if (phase==='migration') addVise(fixture.vice);
            if (['restore','migration'].includes(phase)) await runSetup('install', installationLayout(fixture.vice), fixture.game, {...options, requestedLoader:'vicehook'});
            const child = spawnSync(process.execPath, [fileURLToPath(import.meta.url), '--interrupt', fixture.root, phase], {encoding: 'utf8'});
            assert.equal(child.status, 80, child.stderr);
            await withLock(fixture.vice, () => withLock(fixture.game,
                async () => assert.equal(await SetupTransaction.recover(fixture.vice, fixture.game), true)));
            assert.equal(Boolean(installationLayout(fixture.vice).manifest), phase === 'move' || phase === 'migration');
            if (phase==='migration') {
                assert.equal(installationLayout(fixture.vice).manifest.loader, 'vise');
                assert(!fs.existsSync(path.join(fixture.vice, 'mods/zSpotifyRadioTrial.dll')));
                assert(fs.existsSync(path.join(fixture.vice, 'plugins/SpotifyRadioVise.asi')));
            }
            assert(!fs.existsSync(path.join(fixture.game, 'SpotifyRadio-game-transaction.json')));
            if (phase==='restore') {
                for (const [name, sha] of options.resourceList) assert.equal(await digest(path.join(fixture.game, name)), sha);
            }
        }
        console.log('Installer fixtures passed: shared install, update, uninstall, original hashes, foreign edits, loader selection, two-way migration and interrupted recovery.');
    } finally { fs.rmSync(root, {recursive: true, force: true}); }
}
