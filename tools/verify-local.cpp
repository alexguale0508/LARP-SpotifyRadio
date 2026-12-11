#define main spotifyRadioMain
#include "../src/spatial-radio/SpatialAudio.cpp"
#undef main
#include <cassert>
#include <functional>
#include <set>

static bool until(const std::function<bool()>& check, unsigned timeout = 2500) {
    const auto end = GetTickCount64() + timeout;
    do {
        if (check()) return true;
        Sleep(10);
    } while (GetTickCount64() < end);
    return false;
}

static void verifyRenderQueue() {
    SpotifyRenderQueue queue;
    constexpr auto period = SpotifyRenderQueue::framesPer10ms;
    assert(queue.empty() && !queue.ready() && !queue.fits(0));
    for (unsigned i = 0; i < 3; ++i) queue.submitted(period);
    assert(queue.ready() && queue.queuedFrames() == 3 * period);
    queue.retire(1);
    assert(queue.queuedFrames() == period && queue.nextSlot() == 3);
    queue.submitted(2 * period);
    queue.retire(1);
    assert(queue.queuedFrames() == 2 * period);
    for (unsigned i = 0; i < 5; ++i) queue.underrun();
    assert(queue.prerollFrames() == 6 * period && !queue.ready());
    assert(queue.fits(6 * period) && !queue.fits(7 * period));
    queue.submitted(6 * period);
    assert(queue.ready() && !queue.fits(period));
    queue.retire(0);
    assert(queue.empty() && queue.fits(SpotifyRenderQueue::slotFrames) &&
           !queue.fits(SpotifyRenderQueue::slotFrames + 1));
    std::puts("Render queue PASS: frame limits, FIFO retirement and adaptive pre-roll.");
}

static void verifySpatialSampleAge() {
    SpatialBridge bridge{};
    const auto live = [&](ULONGLONG age) {
        return currentSpatial(bridge, static_cast<ULONGLONG>(bridge.tick) + age).left != 0;
    };
    assert(!live(0));
    publishSpatial(bridge, {1, 1}, true, false, false, false, true, false, true);
    assert(live(399) && live(900) && live(2200) && !live(2501));
    setSpatialPause(bridge, 2);
    assert(!live(900));
    setSpatialPause(bridge, 1);
    publishSpatial(bridge, {1, 1}, true, false, false, true, true, false, true);
    assert(!live(900));
    publishSpatial(bridge, {}, true, false, false, false, false);
    assert(!live(0));
    publishSpatial(bridge, {1, 1}, true, false, false, false, true); // ViceHook.
    assert(live(399) && !live(401));
    publishSpatial(bridge, {0.1f, 0.1f}, false, false, false, false, true); // Exterior.
    assert(live(399) && !live(401));
    std::puts("Spatial sample age PASS: VISE cabin gaps, expiry, mute, pause and unchanged exterior/ViceHook expiry.");
}

static void verifyWasapiEvents() {
    assert(SUCCEEDED(RoInitialize(RO_INIT_MULTITHREADED)));
    {
        std::array<short, 2 * 8820> silence{};
        FolderOutput output;
        assert(SUCCEEDED(output.open()));
        const WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, 44100, 176400, 4, 16, 0};
        ComPtr<IAudioClient> capture;
        HANDLE ready = nullptr;
        assert(SUCCEEDED(configureSpotifyCapture(GetCurrentProcessId(), format, capture, ready)) && ready);
        ComPtr<IAudioCaptureClient> reader;
        assert(SUCCEEDED(capture->GetService(IID_PPV_ARGS(&reader))));
        assert(SUCCEEDED(capture->Start()));
        XAUDIO2_BUFFER buffer{};
        buffer.AudioBytes = sizeof silence;
        buffer.pAudioData = reinterpret_cast<const BYTE*>(silence.data());
        assert(SUCCEEDED(output.source->SubmitSourceBuffer(&buffer)));
        assert(SUCCEEDED(output.source->Start()));
        assert(until([&] {
            UINT32 frames = 0;
            return WaitForSingleObject(ready, 30) == WAIT_OBJECT_0 &&
                   SUCCEEDED(reader->GetNextPacketSize(&frames)) && frames > 0;
        }));
        assert(SUCCEEDED(capture->Stop()));
        reader.Reset();
        capture.Reset();
        CloseHandle(ready);
    }
    RoUninitialize();
    std::puts("WASAPI PASS: process loopback signalled its event and supplied audio frames.");
}

static void verifyPlaylist(const std::wstring& root) {
    using namespace folder_radio;
    const auto name = [](Player& player) {
        std::string title, artist;
        player.current(title, artist);
        return title;
    };
    Player player;
    player.configure(root + L"\\mixed", false, false, false);
    player.start();
    player.command(kPlay);
    assert(until([&] { return name(player) == "02-first"; }));
    assert(player.trackCount() == 2); // one damaged file, one real track
    player.configure(root + L"\\mixed", false, true, false);
    assert(until([&] { return player.trackCount() == 3 && name(player) == "02-first"; }));
    player.command(kNext);
    assert(until([&] { return name(player) == "03-second"; }));
    player.command(kPrev);
    assert(until([&] { return name(player) == "02-first"; }));
    std::array<short, 1764> input{};
    player.command(kPause);
    assert(player.read(input.data(), 882) == 0);
    player.command(kPlay);
    assert(until([&] { return player.read(input.data(), 882) > 0; }));
    player.configure(root + L"\\empty", false, true, false);
    assert(until([&] { return player.trackCount() == 0 && name(player).empty(); }));
    player.configure(root + L"\\bad", false, true, false);
    assert(until([&] { return player.trackCount() == 1 && !player.playing() && name(player).empty(); }));
    assert(player.read(input.data(), 882) == 0);
    std::set<std::string> shuffled;
    for (unsigned run = 0; run < 20 && shuffled.size() < 2; ++run) {
        Player trial;
        trial.configure(root + L"\\mixed", true, true, false);
        trial.start();
        trial.command(kPlay);
        assert(until([&] { return !name(trial).empty(); }));
        shuffled.insert(name(trial));
    }
    assert(shuffled == std::set<std::string>({"02-first", "03-second"}));
    std::puts("Playlist PASS: ordered, recursive, shuffled, next, previous, pause, damaged and empty.");
}

static void verifyFolderOutput(const std::wstring& root) {
    using namespace folder_radio;
    const auto ini = root + L"\\SpotifyRadio.ini";
    assert(sourceFolder(ini) == root + L"\\silent");
    const auto pid = GetCurrentProcessId();
    const HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, radioStopName(pid).c_str());
    assert(stop);
    const RadioLifetime lifetime(pid);
    SpatialBridge spatial{};
    int result = -1;
    std::thread helper([&] { result = runFolderMode(pid, lifetime, &spatial, ini); });
    const auto folderName = L"Local\\LarpRadioFolder-" + std::to_wstring(pid);
    HANDLE mapping = nullptr;
    assert(until([&] {
        publishSpatial(spatial, {1, 1}, true, false, false, false, true);
        mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, folderName.c_str());
        return mapping != nullptr;
    }));
    auto* bridge = static_cast<Bridge*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Bridge)));
    assert(bridge);
    const auto pos = [&] { return InterlockedCompareExchange64(&bridge->posMs, 0, 0); };
    const auto cabin = [&] { publishSpatial(spatial, {1, 1}, true, false, false, false, true); };
    assert(until([&] { cabin(); return bridge->status == 3 && pos() >= 120; }));
    InterlockedExchange(&bridge->cmd, kPause);
    assert(until([&] { cabin(); return bridge->status == 2; }));
    const auto paused = pos();
    Sleep(160);
    assert(pos() == paused);
    cabin();
    InterlockedExchange(&bridge->cmd, kPlay);
    assert(until([&] { cabin(); return bridge->status == 3 && pos() > paused; }));
    setSpatialPause(spatial, 2);
    for (unsigned i = 0; i < 8; ++i) { cabin(); Sleep(10); }
    const auto gamePaused = pos();
    setSpatialPause(spatial, 0); // A transient unavailable sample must not unmute the voice.
    for (unsigned i = 0; i < 16; ++i) { cabin(); Sleep(10); }
    assert(spatialPaused(spatial) && pos() == gamePaused);
    setSpatialPause(spatial, 1);
    assert(until([&] { cabin(); return !spatialPaused(spatial) && pos() > gamePaused; }));
    for (unsigned i = 0; i < 32; ++i) {
        publishSpatial(spatial, {}, false, false, false, false, true);
        Sleep(10);
    }
    const auto outside = pos();
    for (unsigned i = 0; i < 16; ++i) {
        publishSpatial(spatial, {}, false, false, false, false, true);
        Sleep(10);
    }
    assert(pos() == outside);
    assert(until([&] {
        publishSpatial(spatial, {0.3f, 0.6f}, false, false, false, false, true);
        return pos() > outside;
    }));
    SetEvent(stop);
    helper.join();
    assert(result == 0);
    UnmapViewOfFile(bridge);
    CloseHandle(mapping);
    CloseHandle(stop);
    std::puts("Folder output PASS: real XAudio2, VISE pause/resume, shared transport and cabin/exterior/range transitions.");
}

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    verifyRenderQueue();
    verifySpatialSampleAge();
    verifyWasapiEvents();
    verifyPlaylist(argv[1]);
    assert(checkSpatialProcessor());
    verifyFolderOutput(argv[1]);
    return 0;
}
