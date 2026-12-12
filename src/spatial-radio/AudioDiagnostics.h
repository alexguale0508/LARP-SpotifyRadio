#pragma once

inline void logMixFormat(IMMDeviceEnumerator& devices, const std::wstring& id, const char* label) {
    ComPtr<IMMDevice> endpoint;
    ComPtr<IAudioClient> client;
    WAVEFORMATEX* format = nullptr;
    if (SUCCEEDED(devices.GetDevice(id.c_str(), &endpoint)) &&
        SUCCEEDED(endpoint->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
            reinterpret_cast<void**>(client.GetAddressOf()))) &&
        SUCCEEDED(client->GetMixFormat(&format)) && format) {
        std::printf("[diag] %s_mix hz=%lu channels=%u bits=%u tag=%04x\n",
            label, format->nSamplesPerSec, format->nChannels, format->wBitsPerSample, format->wFormatTag);
    }
    CoTaskMemFree(format);
}

struct AudioDiagnostics {
    struct Counts {
        unsigned packets = 0, submitted = 0, silent = 0, discontinuities = 0;
        unsigned timestampErrors = 0, jumps = 0, repeatedPositions = 0, queueMax = 0;
        unsigned underruns = 0, eventWakes = 0, timeoutWakes = 0, queueMaxFrames = 0;
        unsigned prerollFrames = 0;
        unsigned decoderWaits = 0, decoderBusy = 0;
        unsigned heldCabin = 0, expiredSpatial = 0, mutedSpatial = 0;
        unsigned quiet = 0, queueFull = 0, oversized = 0, submitErrors = 0, captureErrors = 0;
        UINT64 droppedFrames = 0, gapFrames = 0, maxLoopUs = 0, maxProcessUs = 0, maxRouteUs = 0, maxBridgeMs = 0;
    } count;

    AudioDiagnostics() {
        LARGE_INTEGER value{};
        QueryPerformanceFrequency(&value);
        frequency = static_cast<UINT64>(value.QuadPart);
        start = previousLoop = snapshotAt = lastReport = now();
        initialCpu = sampleCpu();
    }

    static UINT64 now() {
        LARGE_INTEGER value{};
        QueryPerformanceCounter(&value);
        return static_cast<UINT64>(value.QuadPart);
    }

    UINT64 micros(UINT64 elapsed) const { return frequency ? elapsed * 1000000 / frequency : 0; }

    void beginLoop(SpatialBridge* spatial) {
        const auto current = now();
        count.maxLoopUs = (std::max)(count.maxLoopUs, micros(current - previousLoop));
        previousLoop = current;
        if (spatial) {
            const auto tick = static_cast<ULONGLONG>(InterlockedCompareExchange64(&spatial->tick, 0, 0));
            if (tick) count.maxBridgeMs = (std::max)(count.maxBridgeMs, GetTickCount64() - tick);
        }
    }

    void packet(UINT64 position, UINT32 frames, DWORD flags) {
        ++count.packets;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) ++count.silent;
        if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) ++count.discontinuities;
        if (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) {
            ++count.timestampErrors;
            havePosition = false;
            return;
        }
        if (havePosition && position == lastPosition) {
            ++count.repeatedPositions;
        } else if (havePosition && position != expectedPosition) {
            ++count.jumps;
            if (position > expectedPosition) count.gapFrames += position - expectedPosition;
        }
        lastPosition = position;
        expectedPosition = position + frames;
        havePosition = true;
    }

    void spatialState(const SpatialPlayback& state) {
        if (state.holdingCabin) ++count.heldCabin;
        if (state.expiredAudible) ++count.expiredSpatial;
        if (state.mute) ++count.mutedSpatial;
    }

    void queued(UINT32 buffers, UINT32 frames) {
        count.queueMax = (std::max)(count.queueMax, buffers);
        count.queueMaxFrames = (std::max)(count.queueMaxFrames, frames);
    }

    // Single producer (the audio thread) and single consumer (the route
    // worker). Never wait for the route scan or logging to finish.
    void snapshot(bool final = false) {
        const auto current = now();
        if ((!final && micros(current - snapshotAt) < 5000000) ||
            pending.load(std::memory_order_acquire)) return;
        reportCount = count;
        count = {};
        snapshotAt = reportAt = current;
        pending.store(true, std::memory_order_release);
    }

    void report() {
        if (!pending.load(std::memory_order_acquire)) return;
        const auto current = reportAt;
        const auto logged = reportCount;
        pending.store(false, std::memory_order_release);
        SYSTEMTIME clock{};
        GetLocalTime(&clock);
        const auto cpu = sampleCpu();
        const UINT64 total = cpu.system - initialCpu.system;
        const auto elapsedUs = micros(current - lastReport);
        const double systemPercent = cpu.system >= initialCpu.system && cpu.idle >= initialCpu.idle &&
            total && cpu.idle - initialCpu.idle <= total ? 100.0 * (total - (cpu.idle - initialCpu.idle)) / total : -1.0;
        const double helperPercent = cpu.helper >= initialCpu.helper && elapsedUs
            ? 10.0 * (cpu.helper - initialCpu.helper) / elapsedUs : -1.0;
        std::printf("[diag %02u:%02u:%02u.%03u +%llu ms] "
            "packets=%u submitted=%u silent=%u discontinuity=%u timestampErrors=%u positionJumps=%u repeatedPositions=%u gapFrames=%llu "
            "underruns=%u maxQueued=%u maxQueuedFrames=%u prerollFrames=%u queueFull=%u oversized=%u droppedFrames=%llu intentionalQuiet=%u "
            "submitErrors=%u captureErrors=%u eventWakes=%u timeoutWakes=%u maxLoopUs=%llu maxProcessUs=%llu maxRouteUs=%llu maxBridgeAgeMs=%llu "
            "heldCabinLoops=%u expiredAudibleLoops=%u mutedSpatialLoops=%u systemCpuPct=%.1f helperCpuPctOfOneCore=%.1f\n",
            clock.wHour, clock.wMinute, clock.wSecond, clock.wMilliseconds, micros(current - start) / 1000,
            logged.packets, logged.submitted, logged.silent, logged.discontinuities, logged.timestampErrors,
            logged.jumps, logged.repeatedPositions, logged.gapFrames, logged.underruns, logged.queueMax,
            logged.queueMaxFrames, logged.prerollFrames, logged.queueFull, logged.oversized, logged.droppedFrames,
            logged.quiet, logged.submitErrors, logged.captureErrors, logged.eventWakes, logged.timeoutWakes,
            logged.maxLoopUs, logged.maxProcessUs, logged.maxRouteUs, logged.maxBridgeMs,
            logged.heldCabin, logged.expiredSpatial, logged.mutedSpatial, systemPercent, helperPercent);
        if (logged.decoderWaits || logged.decoderBusy)
            std::printf("[folder] decoderWaits=%u decoderBusy=%u\n", logged.decoderWaits, logged.decoderBusy);
        lastReport = current;
        initialCpu = cpu;
    }

private:
    struct CpuTimes { UINT64 system = 0, idle = 0, helper = 0; };

    static CpuTimes sampleCpu() {
        const auto ticks = [](FILETIME x) {
            return (static_cast<UINT64>(x.dwHighDateTime) << 32) | x.dwLowDateTime;
        };
        CpuTimes sample;
        FILETIME idle{}, kernel{}, user{}, created{}, exited{};
        if (GetSystemTimes(&idle, &kernel, &user)) {
            sample.system = ticks(kernel) + ticks(user);
            sample.idle = ticks(idle);
        }
        if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
            sample.helper = ticks(kernel) + ticks(user);
        }
        return sample;
    }

    CpuTimes initialCpu;
    Counts reportCount{};
    std::atomic<bool> pending{false};
    UINT64 frequency = 0, start = 0, snapshotAt = 0, reportAt = 0, lastReport = 0, previousLoop = 0;
    UINT64 expectedPosition = 0, lastPosition = 0;
    bool havePosition = false;
};
