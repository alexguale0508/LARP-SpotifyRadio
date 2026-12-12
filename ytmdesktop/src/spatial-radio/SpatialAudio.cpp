#include <windows.h>
#include <audioclient.h>
#include <audiopolicy.h>
#if __has_include(<audioclientactivationparams.h>)
#include <audioclientactivationparams.h>
#else
// Windows SDK process-loopback ABI for MinGW-w64.
constexpr wchar_t VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK[] = L"VAD\\Process_Loopback";
constexpr DWORD AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK = 1;
constexpr DWORD PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE = 0;
struct AUDIOCLIENT_ACTIVATION_PARAMS {
    DWORD ActivationType;
    struct { DWORD TargetProcessId, ProcessLoopbackMode; } ProcessLoopbackParams;
};
static_assert(sizeof(AUDIOCLIENT_ACTIVATION_PARAMS) == 12);
#endif
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <xaudio2.h>
#include <wrl.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <array>
#include <algorithm>
#include <vector>
#include <string_view>
#include <atomic>
#include <thread>
#include <tlhelp32.h>
#include "SpatialMix.h"
#include "SpatialBridge.h"
#include "SpatialProcessor.h"

using Microsoft::WRL::ComPtr;

// Record the first failing call, not just the summary from the audio loop.
static HRESULT audioStep(const char* stage, HRESULT hr) {
    if (FAILED(hr)) std::printf("[audio] stage=%s hr=%08lx\n", stage, hr);
    return hr;
}

#ifdef __MINGW32__
// Windows process-loopback activation requires an agile callback. MinGW lacks
// WRL::FtmBase: expose both IAgileObject and the system free-threaded marshaler.
class Completion final : public IActivateAudioInterfaceCompletionHandler, public IAgileObject {
    std::atomic<ULONG> references{1};
    ComPtr<IUnknown> marshaler;
public:
    Completion() {
        CoCreateFreeThreadedMarshaler(static_cast<IActivateAudioInterfaceCompletionHandler*>(this),
                                     marshaler.GetAddressOf());
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = --references;
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(IActivateAudioInterfaceCompletionHandler)) {
            *out = static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
            AddRef();
            return S_OK;
        }
        if (iid == __uuidof(IAgileObject)) {
            *out = static_cast<IAgileObject*>(this);
            AddRef();
            return S_OK;
        }
        if (iid == IID_IMarshal && marshaler) return marshaler->QueryInterface(iid, out);
        return E_NOINTERFACE;
    }
#else
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::ClassicCom;

class Completion final : public RuntimeClass<RuntimeClassFlags<ClassicCom>,
    IActivateAudioInterfaceCompletionHandler, Microsoft::WRL::FtmBase> {
#endif
public:
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = E_PENDING;
    ComPtr<IAudioClient> client;
    ~Completion() { if (event) CloseHandle(event); }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* operation) override {
        ComPtr<IUnknown> device;
        HRESULT activation = E_FAIL;
        const HRESULT status = operation->GetActivateResult(&activation, &device);
        result = FAILED(status) ? audioStep("GetActivateResult", status)
                                : audioStep("ProcessLoopback.ActivationResult", activation);
        if (SUCCEEDED(result)) result = audioStep("QueryInterface.IAudioClient",
                                                 device ? device.As(&client) : E_POINTER);
        SetEvent(event);
        return S_OK;
    }
};

bool isPlayer(const wchar_t* image) {
    return image && _wcsicmp(image, L"youtube-music-desktop-app.exe") == 0;
}

DWORD ytMusicParent(DWORD first, DWORD second) {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    std::vector<std::pair<DWORD, DWORD>> parents;
    PROCESSENTRY32W process{};
    process.dwSize = sizeof(process);
    for (BOOL more = Process32FirstW(snapshot, &process); more; more = Process32NextW(snapshot, &process)) {
        if (isPlayer(process.szExeFile)) {
            parents.emplace_back(process.th32ProcessID, process.th32ParentProcessID);
        }
    }
    CloseHandle(snapshot);
    const auto root = [&](DWORD pid) {
        for (size_t depth = 0; depth < parents.size(); ++depth) {
            auto current = std::find_if(parents.begin(), parents.end(), [pid](const auto& entry) {
                return entry.first == pid;
            });
            if (current == parents.end()) return DWORD{0};
            auto parent = std::find_if(parents.begin(), parents.end(), [current](const auto& entry) {
                return entry.first == current->second;
            });
            if (parent == parents.end()) return pid;
            pid = parent->first;
        }
        return DWORD{0};
    };
    const DWORD rootPid = root(first);
    return rootPid == root(second) ? rootPid : 0;
}

DWORD ytMusicSession(IMMDevice* endpoint, HRESULT& failure) {
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> sessions;
    failure = endpoint->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                 reinterpret_cast<void**>(manager.GetAddressOf()));
    if (SUCCEEDED(failure)) failure = manager->GetSessionEnumerator(&sessions);
    if (FAILED(failure)) return 0xffffffff;
    int count = 0;
    failure = sessions->GetCount(&count);
    if (FAILED(failure)) return 0xffffffff;
    DWORD result = 0;
    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> session;
        ComPtr<IAudioSessionControl2> process;
        DWORD pid = 0, size = MAX_PATH;
        wchar_t path[MAX_PATH]{};
        AudioSessionState state{};
        if (FAILED(sessions->GetSession(i, &session)) || FAILED(session->GetState(&state)) ||
            state != AudioSessionStateActive || FAILED(session.As(&process)) ||
            FAILED(process->GetProcessId(&pid)) || !pid) continue;
        const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!handle) continue;
        const BOOL found = QueryFullProcessImageNameW(handle, 0, path, &size);
        CloseHandle(handle);
        if (!found) continue;
        const wchar_t* slash = wcsrchr(path, L'\\');
        if (slash && isPlayer(slash + 1)) {
            result = result && result != pid ? ytMusicParent(result, pid) : pid;
            if (!result) return 0xffffffff;
        }
    }
    return result;
}

#include "AudioRouting.h"
#include "AudioDiagnostics.h"

static HRESULT createCallback(ComPtr<Completion>& completion) {
#ifdef __MINGW32__
    completion.Attach(new (std::nothrow) Completion());
#else
    completion = Microsoft::WRL::Make<Completion>();
#endif
    if (!completion || !completion->event) return audioStep("CreateCallback", E_OUTOFMEMORY);
    ComPtr<IAgileObject> agile;
    ComPtr<IMarshal> marshal;
    HRESULT status = audioStep("Callback.IAgileObject", completion->QueryInterface(IID_PPV_ARGS(&agile)));
    if (FAILED(status)) return status;
    return audioStep("Callback.IMarshal", completion->QueryInterface(IID_PPV_ARGS(&marshal)));
}

static bool checkCallback() {
    ComPtr<Completion> completion;
    return SUCCEEDED(createCallback(completion));
}

HRESULT openProcessCapture(DWORD pid, ComPtr<IAudioClient>& capture) {
    AUDIOCLIENT_ACTIVATION_PARAMS params{};
    params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    params.ProcessLoopbackParams = {pid, PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE};
    PROPVARIANT args{};
    args.vt = VT_BLOB;
    args.blob = {sizeof(params), reinterpret_cast<BYTE*>(&params)};
    ComPtr<Completion> completion;
    HRESULT status = createCallback(completion);
    if (FAILED(status)) return status;
    ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
    status = audioStep("ActivateAudioInterfaceAsync", ActivateAudioInterfaceAsync(
        VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient), &args, completion.Get(), &operation));
    if (SUCCEEDED(status)) {
        const DWORD wait = WaitForSingleObject(completion->event, 5000);
        if (wait != WAIT_OBJECT_0) std::printf("[diag] WASAPI activation wait=%lu\n", wait);
        status = wait == WAIT_OBJECT_0 ? completion->result : audioStep("Activation.Wait", E_ABORT);
    }
    if (SUCCEEDED(status)) capture = completion->client;
    return status;
}

int checkYTMusicRoute(AudioRouting& routing, SpatialBridge* spatial, HANDLE game, int& previousStatus) {
    ComPtr<IMMDeviceEnumerator> devices;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&devices)))) return 1;
    const auto endpoints = routing.inspect(*devices.Get());
    if (!endpoints.sessionsComplete) {
        if (previousStatus != 4) std::printf("Spatial YTMusic disabled: endpoint sessions could not be verified (%08lx).\n",
                                            endpoints.scanError);
        previousStatus = 4;
        return 3;
    }
    if (endpoints.output.empty() || endpoints.sink.empty()) {
        if (previousStatus != 3)
            std::printf("Spatial YTMusic disabled: no verified silent output. If YTMusic is assigned to a separate "
                        "physically silent output, close LARP and run the audio setup step in README.md.\n");
        previousStatus = 3;
        return 3;
    }
    if (endpoints.otherProcess || !endpoints.targetProcess) {
        if (previousStatus != 2)
            std::printf("Waiting for an exclusive YTMusic session on the silent endpoint.\n");
        previousStatus = 2;
        return 3;
    }
    const DWORD ytMusic = endpoints.targetProcess;
    previousStatus = 0;
    logMixFormat(*devices.Get(), endpoints.output, "output");
    logMixFormat(*devices.Get(), endpoints.sink, "alternate");
    ComPtr<IXAudio2> audio;
    IXAudio2MasteringVoice* master = nullptr;
    HRESULT status = audioStep("XAudio2Create", XAudio2Create(&audio, 0, XAUDIO2_DEFAULT_PROCESSOR));
    if (SUCCEEDED(status)) status = audioStep("XAudio2.CreateMasteringVoice",
        audio->CreateMasteringVoice(&master, 2, 44100, 0, endpoints.output.c_str()));
    if (FAILED(status)) {
        std::printf("Could not open the main Windows output for XAudio2 (%08lx).\n", status);
        return 4;
    }
    WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, 44100, 176400, 4, 16, 0};
    IXAudio2SourceVoice* source = nullptr;
    status = audioStep("XAudio2.CreateSourceVoice", audio->CreateSourceVoice(&source, &format));
    unsigned captured = 0, submitted = 0;
    double energy = 0;
    if (SUCCEEDED(status)) {
        ComPtr<IAudioClient> capture;
        status = openProcessCapture(ytMusic, capture);
        ComPtr<IAudioCaptureClient> reader;
        if (SUCCEEDED(status)) status = audioStep("IAudioClient.Initialize", capture->Initialize(
            AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000, 0, &format, nullptr));
        if (SUCCEEDED(status)) status = audioStep("IAudioClient.GetService", capture->GetService(IID_PPV_ARGS(&reader)));
        if (SUCCEEDED(status)) {
            UINT32 bufferFrames = 0;
            REFERENCE_TIME devicePeriod = 0, minimumPeriod = 0;
            const auto bufferResult = capture->GetBufferSize(&bufferFrames);
            const auto periodResult = capture->GetDevicePeriod(&devicePeriod, &minimumPeriod);
            std::printf("[diag] capture_pcm hz=%lu channels=%u bits=%u master_input_hz=44100 "
                "captureBufferFrames=%u bufferHr=%08lx period100ns=%lld periodHr=%08lx "
                "renderQueueLimit=3 renderSlotFrames=8192\n", format.nSamplesPerSec, format.nChannels,
                format.wBitsPerSample, bufferFrames, bufferResult, devicePeriod, periodResult);
            status = audioStep("IAudioClient.Start", capture->Start());
        }
        if (SUCCEEDED(status)) status = audioStep("XAudio2.Start", source->Start());
        if (SUCCEEDED(status)) std::printf("Spatial YTMusic active: verified alternate source and main Windows output.\n");
        std::array<std::array<short, 16384>, 4> buffers{};
        ytmusic_radio::StereoGain previous{};
        const auto settings = ytmusic_radio::SpatialSettings::load();
        ytmusic_radio::SpatialProcessor processor(settings);
        const float previewLevel = 0.15f * settings.radioVolume;
        bool receiverMuted = false;
        AudioDiagnostics diagnostics;
        const HANDLE ytMusicProcess = OpenProcess(SYNCHRONIZE, FALSE, ytMusic);
        const HANDLE stopRouteCheck = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        std::atomic<bool> routeValid{true};
        std::atomic<UINT64> lastRouteUs{0};
        std::thread routeCheck;
        if (SUCCEEDED(status) && stopRouteCheck) {
            try {
                routeCheck = std::thread([&] {
                    if (FAILED(RoInitialize(RO_INIT_MULTITHREADED))) {
                        routeValid.store(false, std::memory_order_release);
                        return;
                    }
                    {
                        ComPtr<IMMDeviceEnumerator> routeDevices;
                        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                                   IID_PPV_ARGS(&routeDevices)))) {
                            routeValid.store(false, std::memory_order_release);
                        } else {
                            do {
                                const auto start = AudioDiagnostics::now();
                                const auto current = routing.inspect(*routeDevices.Get());
                                const auto elapsed = diagnostics.micros(AudioDiagnostics::now() - start);
                                lastRouteUs.store(elapsed, std::memory_order_relaxed);
                                if (!current.sessionsComplete || current.sink != endpoints.sink ||
                                    current.output != endpoints.output || current.targetProcess != ytMusic ||
                                    current.otherProcess) {
                                    routeValid.store(false, std::memory_order_release);
                                    std::printf("[diag] route_abort scanComplete=%d scanHr=%08lx sinkChanged=%d outputChanged=%d "
                                        "ytMusicMissing=%d ytMusicChanged=%d otherYTMusic=%d scanUs=%llu\n",
                                        current.sessionsComplete, current.scanError, current.sink != endpoints.sink,
                                        current.output != endpoints.output, !current.targetProcess,
                                        current.targetProcess && current.targetProcess != ytMusic, !!current.otherProcess, elapsed);
                                    break;
                                }
                            } while (WaitForSingleObject(stopRouteCheck, 150) == WAIT_TIMEOUT);
                        }
                    }
                    RoUninitialize();
                });
            } catch (...) {
                status = E_FAIL;
            }
        } else if (SUCCEEDED(status)) {
            status = HRESULT_FROM_WIN32(GetLastError());
        }
        for (unsigned step = 0; SUCCEEDED(status) &&
             (game ? WaitForSingleObject(game, 0) == WAIT_TIMEOUT : step < 650); ++step) {
            diagnostics.beginLoop(spatial);
            const auto scanUs = lastRouteUs.exchange(0, std::memory_order_relaxed);
            diagnostics.count.maxRouteUs = (std::max)(diagnostics.count.maxRouteUs, scanUs);
            diagnostics.report();
            const bool powerOff = spatial &&
                (InterlockedCompareExchange(&spatial->mode, 0, 0) & receiverOffMode) != 0;
            if (powerOff != receiverMuted) {
                source->SetVolume(powerOff ? 0.0f : 1.0f);
                receiverMuted = powerOff;
            }
            if (ytMusicProcess && WaitForSingleObject(ytMusicProcess, 0) != WAIT_TIMEOUT) {
                std::printf("[diag] YTMusic process exited; capture will be reopened.\n");
                break;
            }
            if (!routeValid.load(std::memory_order_acquire)) {
                status = E_ABORT;
                break;
            }
            UINT32 frames = 0;
            HRESULT nextPacket = S_OK;
            while (SUCCEEDED(nextPacket = reader->GetNextPacketSize(&frames)) && frames) {
                BYTE* data = nullptr;
                DWORD flags = 0;
                UINT64 position = 0;
                status = reader->GetBuffer(&data, &frames, &flags, &position, nullptr);
                if (FAILED(status)) {
                    ++diagnostics.count.captureErrors;
                    std::printf("[diag] WASAPI GetBuffer failed hr=%08lx\n", status);
                    break;
                }
                diagnostics.packet(position, frames, flags);
                ++captured;
                XAUDIO2_VOICE_STATE voice{};
                source->GetState(&voice, XAUDIO2_VOICE_NOSAMPLESPLAYED);
                auto& pcm = buffers[submitted % buffers.size()];
                if (voice.BuffersQueued < 3 && frames <= pcm.size()/2) {
                    const auto gain = spatial ? currentSpatial(*spatial) : ytmusic_radio::spatialGain(
                        {step < 325 ? -5.0f : 5.0f, 2, 0}, {}, {}, {1,0,0}, false, true);
                    const bool silent = !data || (flags & AUDCLNT_BUFFERFLAGS_SILENT);
                    const auto* input = reinterpret_cast<const short*>(data);
                    if (spatial) {
                        if (!processor.render(silent ? nullptr : input, pcm.data(), frames, gain,
                                              InterlockedCompareExchange(&spatial->mode, 0, 0))) {
                            ++diagnostics.count.quiet;
                            if (FAILED(reader->ReleaseBuffer(frames))) ++diagnostics.count.captureErrors;
                            continue;
                        }
                    } else for (UINT32 frame = 0; frame < frames; ++frame) {
                        const float mono = silent ? 0.0f : (float(input[2*frame]) + input[2*frame+1]) * 0.5f;
                        energy += mono * mono;
                        const float mix = float(frame + 1) / frames;
                        const float left = previous.left + (gain.left - previous.left) * mix;
                        const float right = previous.right + (gain.right - previous.right) * mix;
                        pcm[2*frame] = static_cast<short>(mono * left * previewLevel);
                        pcm[2*frame+1] = static_cast<short>(mono * right * previewLevel);
                    }
                    previous = gain;
                    XAUDIO2_BUFFER buffer{};
                    buffer.AudioBytes = frames * 4;
                    buffer.pAudioData = reinterpret_cast<const BYTE*>(pcm.data());
                    diagnostics.queued(voice.BuffersQueued, powerOff);
                    if (SUCCEEDED(source->SubmitSourceBuffer(&buffer))) {
                        ++submitted;
                        diagnostics.accepted();
                    } else {
                        ++diagnostics.count.submitErrors;
                        diagnostics.count.droppedFrames += frames;
                    }
                } else {
                    diagnostics.queued(voice.BuffersQueued, powerOff);
                    if (voice.BuffersQueued >= 3) ++diagnostics.count.queueFull;
                    else ++diagnostics.count.oversized;
                    diagnostics.count.droppedFrames += frames;
                }
                if (FAILED(reader->ReleaseBuffer(frames))) ++diagnostics.count.captureErrors;
            }
            if (FAILED(nextPacket)) {
                ++diagnostics.count.captureErrors;
                status = audioStep("IAudioCaptureClient.GetNextPacketSize", nextPacket);
            }
            Sleep(10);
        }
        if (stopRouteCheck) SetEvent(stopRouteCheck);
        if (ytMusicProcess) CloseHandle(ytMusicProcess);
        if (capture) capture->Stop();
        source->DestroyVoice();
        if (routeCheck.joinable()) routeCheck.join();
        if (stopRouteCheck) CloseHandle(stopRouteCheck);
        diagnostics.report(true);
    }
    master->DestroyVoice();
    std::printf("YTMusic WASAPI -> XAudio2: hr=%08lx capture=%u output=%u energy=%.0f\n",
                status, captured, submitted, energy);
    return SUCCEEDED(status) && submitted && (spatial || energy > 0) ? 0 : 5;
}

bool checkSpatialProcessor() {
    using namespace ytmusic_radio;
    const auto config = SpatialSettings::load();
    const auto left = spatialGain({-3, 0, 0}, {}, {}, {1, 0, 0}, false, true, config.range);
    const auto right = spatialGain({3, 0, 0}, {}, {}, {1, 0, 0}, false, true, config.range);
    const auto distant = spatialGain({config.range * 0.8f, 0, 0}, {}, {}, {1, 0, 0}, false, true, config.range);
    if (!(left.left > left.right && right.right > right.left && distant.right < right.right)) return false;
    if (spatialGain({config.range, 0, 0}, {}, {}, {1, 0, 0}, false, true, config.range).right != 0) return false;

    std::array<short, 882> input{}, output{};
    for (size_t i = 0; i < input.size(); i += 2) {
        input[i] = 32767;
        input[i + 1] = -32767;
    }
    auto stressSettings = config;
    stressSettings.interior = 2;
    stressSettings.radioVolume = 2;
    SpatialProcessor processor(stressSettings);
    if (processor.render(input.data(), output.data(), 441, {}, 1)) return false;
    if (!processor.render(input.data(), output.data(), 441, {1, 1}, 1) ||
        std::abs(output[0]) >= std::abs(output[880])) return false;
    for (int block = 0; block < 200; ++block) {
        if (!processor.render(input.data(), output.data(), 441, {1, 1}, 1)) return false;
        if (std::any_of(output.begin(), output.end(), [](short sample) { return std::abs(sample) > 30802; })) return false;
    }
    if (!(output[880] > 0 && output[881] < 0)) return false;
    for (int block = 0; block < 360; ++block) {
        if (!processor.render(input.data(), output.data(), 441, {}, 0)) return true;
    }
    return false;
}

int main(int argc, char** argv) {
    const auto directory = moduleDirectory();
    if (directory.empty()) return 1;
    const auto logPath = directory + L"YTMusicSpatialAudio.log";
    FILE* output = nullptr;
    if (_wfreopen_s(&output, logPath.c_str(), L"w", stdout)) return 1;
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("YouTube Music Radio 1.2.0-alpha.9\n");
    if (FAILED(audioStep("RoInitialize", RoInitialize(RO_INIT_MULTITHREADED)))) return 1;
    if (argc == 2 && std::string_view(argv[1]) == "--self-test-spatial") {
        const bool callback = checkCallback();
        std::printf("WASAPI callback (IAgileObject + IMarshal): %s\n", callback ? "PASS" : "FAIL");
        const bool verified = isPlayer(L"YouTube-Music-Desktop-App.EXE") &&
            !isPlayer(L"Spotify.exe") && !isPlayer(L"chrome.exe") && !isPlayer(L"msedge.exe") &&
            !isPlayer(L"youtube-music-desktop-app.exe.bak") && checkSpatialProcessor();
        std::printf("Player filter and spatial DSP: stereo direction, distance, peak limit and fade: %s\n", verified ? "PASS" : "FAIL");
        RoUninitialize();
        return callback && verified ? 0 : 1;
    }
    const auto ini = directory + L"YTMusicRadio.ini";
    const auto option = argc == 2 ? std::string_view(argv[1]) : std::string_view{};
    if (option == "--test-playback") {
        int state = 0;
        AudioRouting routing(ini.c_str());
        const int result = checkYTMusicRoute(routing, nullptr, nullptr, state);
        RoUninitialize();
        return result;
    }
    if (option == "--probe-route" || option == "--list-endpoints" || option == "--confirm-silent-route") {
        int result = 1;
        {
            AudioRouting routing(ini.c_str());
            ComPtr<IMMDeviceEnumerator> devices;
            if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                           IID_PPV_ARGS(&devices)))) {
                result = 0;
                if (option == "--list-endpoints") AudioRouting::listEndpoints(*devices.Get());
                else if (option == "--confirm-silent-route") {
                    result = routing.confirmAssignedRoute(*devices.Get(), ini.c_str()) ? 0 : 3;
                }
                else {
                    const auto endpoints = routing.inspect(*devices.Get());
                    std::printf("Output=%d verifiedSilentEndpoint=%d YTMusicOnSink=%d otherYTMusic=%d renderDevices=%u sessionsComplete=%d scanError=%08lx\n",
                        !endpoints.output.empty(), !endpoints.sink.empty(), endpoints.targetProcess != 0,
                        endpoints.otherProcess != 0, endpoints.renderDevices, endpoints.sessionsComplete,
                        endpoints.scanError);
                }
            }
        }
        RoUninitialize();
        return result;
    }
    if (argc != 2) return 2;
    const auto pid = static_cast<DWORD>(std::strtoul(argv[1], nullptr, 10));
    const HANDLE game = OpenProcess(SYNCHRONIZE, FALSE, pid);
    wchar_t name[70]{};
    swprintf_s(name, L"Local\\LarpYTMusicSpatial-%lu", pid);
    const HANDLE mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, name);
    auto* spatial = mapping ? static_cast<SpatialBridge*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0,
                                                                         sizeof(SpatialBridge))) : nullptr;
    if (game && spatial) {
        SetLastError(ERROR_SUCCESS);
        const HANDLE owner = CreateMutexW(nullptr, TRUE, L"Local\\LarpYTMusicAudioRouteOwner");
        if (owner && GetLastError() != ERROR_ALREADY_EXISTS) {
            AudioRouting routing(ini.c_str());
            int previousStatus = 0;
            while (WaitForSingleObject(game, 0) == WAIT_TIMEOUT) {
                checkYTMusicRoute(routing, spatial, game, previousStatus);
                if (WaitForSingleObject(game, 2000) != WAIT_TIMEOUT) break;
            }
        }
        if (owner) CloseHandle(owner);
    }
    if (spatial) UnmapViewOfFile(spatial);
    if (mapping) CloseHandle(mapping);
    if (game) CloseHandle(game);
    const int result = (game && spatial) ? 0 : 3;
    RoUninitialize();
    return result;
}
