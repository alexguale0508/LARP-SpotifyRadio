#pragma once
#include <endpointvolume.h>
#include <roapi.h>
#include <string>
#include <tlhelp32.h>

class AudioRouting {
public:
    struct Endpoints {
        std::wstring output;
        std::wstring sink;
        std::wstring observedAlternative;
        DWORD targetProcess = 0;
        DWORD otherProcess = 0;
        bool sessionsComplete = false;
        UINT renderDevices = 0;
        HRESULT scanError = E_FAIL;
    };

    explicit AudioRouting(const wchar_t* settings) {
        wchar_t value[512]{};
        GetPrivateProfileStringW(L"AudioRouting", L"SilentEndpointId", L"", value, ARRAYSIZE(value), settings);
        manualSink_ = value;
        GetPrivateProfileStringW(L"AudioRouting", L"OutputEndpointId", L"", value, ARRAYSIZE(value), settings);
        manualOutput_ = value;
        allowUnmuted_ = GetPrivateProfileIntW(L"AudioRouting", L"ConfirmSilentEndpoint", 0, settings) == 1;
    }

    bool confirmAssignedRoute(IMMDeviceEnumerator& devices, const wchar_t* settings) const {
        const auto state = inspect(devices);
        if (!state.sessionsComplete || state.observedAlternative.empty()) {
            std::printf("No single alternate YTMusic output could be verified (scan error %08lx). "
                "Play YTMusic locally, assign it to a separate silent output, and try again.\n", state.scanError);
            return false;
        }
        // Write approval last. Until it succeeds, spatial output remains disabled.
        constexpr wchar_t section[] = L"AudioRouting";
        if (!WritePrivateProfileStringW(section, L"ConfirmSilentEndpoint", L"0", settings) ||
            !WritePrivateProfileStringW(section, L"SilentEndpointId", state.observedAlternative.c_str(), settings) ||
            !WritePrivateProfileStringW(section, L"ConfirmSilentEndpoint", L"1", settings)) {
            std::printf("Could not save the confirmed YTMusic output in YTMusicRadio.ini.\n");
            return false;
        }
        std::printf("Confirmed the alternate output used by YTMusic. The main Windows output was unchanged.\n");
        return true;
    }

    static void listEndpoints(IMMDeviceEnumerator& devices) {
        ComPtr<IMMDeviceCollection> collection;
        UINT count = 0;
        if (FAILED(devices.EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) ||
            FAILED(collection->GetCount(&count))) return;
        for (UINT i = 0; i < count; ++i) {
            ComPtr<IMMDevice> device;
            ComPtr<IPropertyStore> properties;
            PROPVARIANT name{};
            if (FAILED(collection->Item(i, &device))) continue;
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)))
                properties->GetValue(PKEY_Device_FriendlyName, &name);
            std::printf("%ls | %ls | mute=%d\n", name.vt == VT_LPWSTR ? name.pwszVal : L"",
                        endpointId(*device.Get()).c_str(), muted(*device.Get()));
            PropVariantClear(&name);
        }
    }

    Endpoints inspect(IMMDeviceEnumerator& devices) const {
        Endpoints state;
        ComPtr<IMMDevice> primary;
        if (manualOutput_.empty()) {
            state.scanError = devices.GetDefaultAudioEndpoint(eRender, eMultimedia, &primary);
        } else state.scanError = devices.GetDevice(manualOutput_.c_str(), &primary);
        if (FAILED(state.scanError)) return state;
        state.scanError = E_FAIL;
        state.output = endpointId(*primary.Get());
        if (state.output.empty()) return state;
        DWORD mode = 0;
        if (FAILED(primary->GetState(&mode)) || mode != DEVICE_STATE_ACTIVE) return {};

        // Also exclude the live defaults for every role. They can change
        // independently of the endpoint chosen for the spatial voice.
        std::array<std::wstring, 3> defaults;
        for (int role = eConsole; role < ERole_enum_count; ++role) {
            ComPtr<IMMDevice> device;
            const HRESULT hr = devices.GetDefaultAudioEndpoint(eRender, static_cast<ERole>(role), &device);
            if (hr == E_NOTFOUND) continue;
            if (FAILED(hr)) { state.scanError = hr; return state; }
            defaults[role] = endpointId(*device.Get());
            if (defaults[role].empty()) return state;
        }

        ComPtr<IMMDeviceCollection> collection;
        UINT count = 0;
        if (FAILED(devices.EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) ||
            FAILED(collection->GetCount(&count))) return state;
        state.renderDevices = count;

        std::vector<std::pair<std::wstring, DWORD>> sessions;
        for (UINT i = 0; i < count; ++i) {
            ComPtr<IMMDevice> device;
            if (FAILED(collection->Item(i, &device))) return state;
            auto id = endpointId(*device.Get());
            if (id.empty()) return state;
            const auto session = ytMusicSession(device.Get(), state.scanError);
            if (session == 0xffffffff) {
                if (SUCCEEDED(state.scanError)) state.scanError = HRESULT_FROM_WIN32(ERROR_MORE_DATA);
                return state;
            }
            const bool alternative = id != state.output &&
                std::find(defaults.begin(), defaults.end(), id) == defaults.end();
            // Only use a confirmed non-default endpoint. Never change Windows routing.
            if (alternative && !manualSink_.empty() && id == manualSink_ && allowUnmuted_)
                state.sink = id;
            if (session) sessions.emplace_back(std::move(id), session);
        }
        if (sessions.size() == 1 && sessions.front().first != state.output &&
            std::find(defaults.begin(), defaults.end(), sessions.front().first) == defaults.end()) {
            state.observedAlternative = sessions.front().first;
        }
        for (const auto& [id, pid] : sessions) {
            if (id == state.sink) state.targetProcess = pid;
            else if (state.otherProcess && state.otherProcess != pid) state.otherProcess = 0xffffffff;
            else state.otherProcess = pid;
        }
        state.scanError = S_OK;
        state.sessionsComplete = true;
        return state;
    }

private:
    static std::wstring endpointId(IMMDevice& device) {
        LPWSTR id = nullptr;
        if (FAILED(device.GetId(&id))) return {};
        std::wstring result(id);
        CoTaskMemFree(id);
        return result;
    }

    static bool muted(IMMDevice& device) {
        ComPtr<IAudioEndpointVolume> volume;
        BOOL mute = FALSE;
        return SUCCEEDED(device.Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                reinterpret_cast<void**>(volume.GetAddressOf()))) &&
            SUCCEEDED(volume->GetMute(&mute)) && mute;
    }

    std::wstring manualSink_, manualOutput_;
    bool allowUnmuted_ = false;
};
