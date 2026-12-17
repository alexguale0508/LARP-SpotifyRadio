import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

export function runAudioCheck(packageRoot, mods, option) {
    return spawnSync(path.join(packageRoot, 'audio-check.exe'), [option, path.join(mods, 'SpotifyRadio.ini')], {
        windowsHide: true, encoding: 'utf8', timeout: 20000, maxBuffer: 64 * 1024,
    });
}

function tail(file) {
    let descriptor;
    try {
        descriptor = fs.openSync(file, 'r');
        const size = fs.fstatSync(descriptor).size;
        const buffer = Buffer.alloc(Math.min(size, 96 * 1024));
        const read = fs.readSync(descriptor, buffer, 0, buffer.length, size - buffer.length);
        return buffer.subarray(0, read).toString('utf8');
    } catch {
        return '';
    } finally {
        if (descriptor !== undefined) fs.closeSync(descriptor);
    }
}

// The GUI supplies its compiled version and exact executable digest on export.
// CLI diagnostics without a GUI build identity report null rather than a stale version.
export function diagnosticReport({snapshot, spatial, metadata, viceHook, loader, installed, viceHookPresent}) {
    const version = process.env.SPOTIFY_RADIO_SETUP_VERSION ?? '';
    const buildHash = process.env.SPOTIFY_RADIO_SETUP_SHA256 ?? '';
    const matches = (text, pattern) => [...text.matchAll(pattern)].length;
    const route = /^Route (?:spotify|source)=([0-9]) devices=([0-9]{1,4}) alternatives=([0-9]{1,4}) (?:spotifyOnSink|sourceOnSink)=([01]) (?:otherSpotify|otherSource)=([01])$/m.exec(snapshot);
    const check = /^AudioCheck status=([0-9]{1,3}) hr=([0-9a-f]{8}) played=([0-9]{1,16})$/mi.exec(snapshot);
    const playback = [...spatial.matchAll(/^(?:Spotify|YTMDesktop|Apple Music|external player) WASAPI -> XAudio2: hr=([0-9a-f]{8}) capture=([0-9]{1,12}) output=([0-9]{1,12})(?= |\r?$)/gmi)].at(-1);
    const loaderErrors = [...loader.matchAll(/SpotifyRadioTrial[^\r\n]{0,100}(?:Windows error|code[=: ]+)\s*([0-9]{1,5})(?![0-9])/gi)]
        .slice(-12).map(result => Number(result[1]));
    return {
        format: 'spotify-radio-setup-diagnostics/1',
        setup: /^\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?$/.test(version) ? version : null,
        setupBuildSha256: /^[0-9a-f]{64}$/.test(buildHash) ? buildHash : null,
        managedInstallation: installed,
        viceHookPresent,
        audio: {
            scanStatus: check ? Number(check[1]) : null,
            scanHresult: check ? check[2] : null,
            selectedSourceDetected: route ? route[1] === '1' : null,
            outputDevices: route ? Number(route[2]) : null,
            alternativeDevices: route ? Number(route[3]) : null,
            selectedSourceOnConfirmedOutput: route ? route[4] === '1' : null,
            selectedSourceOnOtherOutput: route ? route[5] === '1' : null,
            runtimeActive: /Spatial (?:Spotify|YTMDesktop|Apple Music|external player) active: verified alternate source/.test(spatial),
            runtimeUnverifiedOutput: spatial.includes('no verified silent output'),
            runtimeWaitingForSpotify: spatial.includes('Waiting for an exclusive Spotify session'),
            routeAbortCount: matches(spatial, /\[diag\] route_abort /g),
            captureFailures: matches(spatial, /WASAPI GetBuffer failed/g),
            lastCaptureHresult: playback ? playback[1] : null,
            lastCapturedPackets: playback ? Number(playback[2]) : null,
            lastSubmittedPackets: playback ? Number(playback[3]) : null,
        },
        controls: {
            sonyMapMode: (() => {
                const mode=[...(viceHook+'\n'+loader).matchAll(/\[SpotifyControls\] Sony swipe path (enabled \(map\)|disabled; requires LARP_DS_TOUCHPAD=map|disabled by settings)/g)].at(-1);
                return mode ? mode[1]==='enabled (map)' : null;
            })(),
            nativeSonySwipes: matches(viceHook+'\n'+loader,/\[SpotifyControls\] Sony swipe (?:left: next|right: previous)\./g),
            nativeValveSwipes: matches(viceHook+'\n'+loader,/\[SpotifyControls\] Valve swipe (?:left: next|right: previous)\./g),
            stationChangedRejections: matches(viceHook+'\n'+loader,/\[SpotifyControls\] Swipe rejected: custom station no longer selected\./g),
            nextAccepted: matches(metadata,/Next track command accepted\./g),
            previousAccepted: matches(metadata,/Previous track command accepted\./g),
            transportNotConfirmed: matches(metadata,/(?:Next|Previous) track command not confirmed\./g),
            transportRejected: matches(metadata,/Track command rejected:/g),
        },
        bridge: {
            connected: metadata.includes('Connected to LARP native radio station.'),
            layoutRejected: metadata.includes('Bridge rejected:') && metadata.includes('installation layout'),
            publishedChanges: matches(metadata, /GSMTC published seq=[0-9]+/g),
            nativeTitleAccepted: viceHook.includes('Native title accepted GSMTC text'),
            nativeArtistAccepted: viceHook.includes('Native artist accepted GSMTC text'),
            spotifyLoaderErrors: loaderErrors,
        },
    };
}

export function collectDiagnostics(packageRoot, larp, mods, journal) {
    const snapshot = runAudioCheck(packageRoot, mods, '--inventory');
    return diagnosticReport({
        snapshot: snapshot.stdout ?? '',
        spatial: tail(path.join(mods, 'SpotifySpatialAudio.log')),
        metadata: tail(path.join(mods, 'SpotifyRadioDesktop.log')),
        viceHook: tail(path.join(mods, 'ViceHook.log')),
        loader: tail(path.join(larp, 'logs', 'play.log')),
        installed: fs.existsSync(journal),
        viceHookPresent: fs.existsSync(path.join(mods, 'ViceHook.dll')),
    });
}
