// Resolve the registry slots on every applicable layout. Widget addresses belong
// to the current layout only and can change when the wheel is rebuilt.
constexpr uintptr_t passRva = 0x530d5e0;
using LayoutPass = void (*)(uintptr_t);
LayoutPass originalPass = nullptr;

uintptr_t liveText(uintptr_t registry, uint32_t count, uint32_t index, uint32_t expectedName) {
    uintptr_t widget = 0;
    uint32_t name = 0, actualIndex = 0;
    if (index >= count || !read(registry + index * sizeof(uintptr_t), widget) ||
        !radioTextName(widget, name) || name != expectedName ||
        !read(widget + 0x130, actualIndex) || actualIndex != index) return 0;
    return widget;
}

struct SelectorText {
    uintptr_t title = 0, artist = 0;
};

SelectorText selectorText(uintptr_t context, bool discover = true) {
    uint32_t count = 0;
    uintptr_t registry = 0;
    if (!read(context + 0x12e4, count) || !read(context + 0x12e8, registry) || !registry) return {};

    const auto labelIndex = mediaIndex.load(std::memory_order_relaxed);
    const auto label = liveText(registry, count, labelIndex, mediaTitle);
    if (!label || !rawEquals(label, spotifyLabel, true)) return {};

    auto title = liveText(registry, count, titleIndex.load(std::memory_order_relaxed), songTitle);
    auto artist = liveText(registry, count, artistIndex.load(std::memory_order_relaxed), artistName);
    if (discover && (!title || !artist)) {
        // The wheel can create its song widgets before issuing their property notifications.
        // Look only beside the verified station label and reject an ambiguous match.
        const auto first = labelIndex > nearbyWheelSlots ? labelIndex - nearbyWheelSlots : 0;
        const auto end = labelIndex + (std::min)(count - labelIndex, nearbyWheelSlots + 1);
        uint32_t foundTitle = UINT32_MAX, foundArtist = UINT32_MAX;
        for (auto slot = first; slot < end; ++slot) {
            if (const auto titleWidget = liveText(registry, count, slot, songTitle)) {
                if (foundTitle != UINT32_MAX) return {};
                foundTitle = slot;
                title = titleWidget;
            } else if (const auto artistWidget = liveText(registry, count, slot, artistName)) {
                if (foundArtist != UINT32_MAX) return {};
                foundArtist = slot;
                artist = artistWidget;
            }
        }
        if (foundTitle == UINT32_MAX || foundArtist == UINT32_MAX) return {};
        titleIndex.store(foundTitle, std::memory_order_relaxed);
        artistIndex.store(foundArtist, std::memory_order_relaxed);
    }
    uint32_t style = 0;
    if (!title || !artist || !read(title + 0x12c, style) || style == radioOffStyle) return {};
    return {title, artist};
}

void reconcileTrack(uintptr_t context, SelectorText widgets, const TrackMetadata& track) {
    const auto title = compareText(widgets.title, track.title);
    auto artist = compareText(widgets.artist, track.artist);
    if (title == TextMatch::Unavailable || artist == TextMatch::Unavailable) return;

    if (title == TextMatch::Different) {
        writeText(widgets.title, track.title);
        // A native setter may rebuild widgets. Validate the pair again before using the artist.
        const auto live = selectorText(context, false);
        if (live.title != widgets.title || live.artist != widgets.artist ||
            !rawEquals(live.title, track.title)) return;
        artist = compareText(live.artist, track.artist);
        reportOnce(2, "[SpotifyMetadataPreview] Native title updated.");
    }
    if (artist == TextMatch::Different) {
        writeText(widgets.artist, track.artist);
        const auto live = selectorText(context, false);
        if (live.title != widgets.title || live.artist != widgets.artist ||
            !rawEquals(live.title, track.title) || !rawEquals(live.artist, track.artist)) return;
        reportOnce(4, "[SpotifyMetadataPreview] Native artist updated.");
    }
    if (artist != TextMatch::Unavailable) reportTrackApplied(track.sequence);
}

void layoutPass(uintptr_t context) {
    originalPass(context);
    if (settingText || receiverOff.load(std::memory_order_relaxed)) return;
    const auto* bridge = desktop.load(std::memory_order_acquire);
    const auto labelAt = selectorLabelAt.load(std::memory_order_acquire);
    if (!bridge || bridge->pauseStatus == 2 ||
        (!labelAt && !diagnosticSelected.load(std::memory_order_relaxed))) return;

    const auto now = GetTickCount64();
    // Throttle only unsuccessful probes of this layout context. A missing layout
    // never consumes metadata, and a replacement context can be checked immediately.
    static thread_local uintptr_t unavailableContext = 0;
    static thread_local ULONGLONG unavailableLabel = 0, retryAt = 0;
    if (context == unavailableContext && labelAt == unavailableLabel && now < retryAt) return;
    const auto widgets = selectorText(context);
    if (!widgets.title) {
        unavailableContext = context;
        unavailableLabel = labelAt;
        retryAt = now + 100;
        return;
    }
    if (context == unavailableContext) unavailableContext = 0;

    if (watchSelector.load(std::memory_order_relaxed)) {
        const auto seen = selectorLayoutAt.load(std::memory_order_relaxed);
        if ((!seen || now - seen >= 50) && (selectorRecent(seen, now) || selectorRecent(labelAt, now)))
            selectorLayoutAt.store(now, std::memory_order_relaxed);
    }
    if (const auto* track = metadata.latest(bridge)) reconcileTrack(context, widgets, *track);
}

bool installUiPass(uintptr_t base) {
    constexpr uint8_t prologue[]{0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x8b};
    constexpr uint8_t callSite[]{0x48,0x89,0xf1,0xe8,0xe6,0x01,0x00,0x00};
    constexpr uint8_t tableRead[]{0x48,0x8b,0x86,0xe8,0x12,0x00,0x00,0x48,0x8b,0x0c,0xf8};
    const uintptr_t site = base + passRva;
    if (site % alignof(LONG64) || !matches(site, prologue) ||
        !matches(base + 0x530d3f2, callSite) || !matches(base + 0x530d61d, tableRead)) return false;

    const auto allocateNear = reinterpret_cast<decltype(&VirtualAlloc2)>(
        GetProcAddress(GetModuleHandleW(L"KernelBase.dll"), "VirtualAlloc2"));
    if (!allocateNear) return false;
    MEM_ADDRESS_REQUIREMENTS range{};
    range.LowestStartingAddress = reinterpret_cast<void*>((site - 0x70000000ull + 0xffffull) & ~0xffffull);
    range.HighestEndingAddress = reinterpret_cast<void*>((site + 0x70000000ull) | 0xffffull);
    MEM_EXTENDED_PARAMETER parameter{};
    parameter.Type = MemExtendedParameterAddressRequirements;
    parameter.Pointer = &range;
    constexpr size_t pageSize = 4096;
    auto* relay = static_cast<uint8_t*>(allocateNear(GetCurrentProcess(), nullptr, pageSize,
        MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE, &parameter, 1));
    if (!relay) return false;

    // RIP-relative indirect jumps preserve all registers at both entry points.
    constexpr uint8_t jump[]{0xff,0x25,0x00,0x00,0x00,0x00};
    constexpr size_t entrySize = 7;
    constexpr size_t trampolineOffset = 32;
    auto* trampoline = relay + trampolineOffset;
    const auto callback = reinterpret_cast<uintptr_t>(&layoutPass);
    const uintptr_t resume = site + entrySize;
    std::memcpy(relay, jump, sizeof(jump));
    std::memcpy(relay + sizeof(jump), &callback, sizeof(callback));
    std::memcpy(trampoline, prologue, entrySize);
    std::memcpy(trampoline + entrySize, jump, sizeof(jump));
    std::memcpy(trampoline + entrySize + sizeof(jump), &resume, sizeof(resume));
    DWORD protection = 0;
    if (!VirtualProtect(relay, pageSize, PAGE_EXECUTE_READ, &protection) ||
        !FlushInstructionCache(GetCurrentProcess(), relay, pageSize) ||
        !VirtualProtect(reinterpret_cast<void*>(site), sizeof(prologue), PAGE_EXECUTE_READWRITE, &protection)) {
        VirtualFree(relay, 0, MEM_RELEASE);
        return false;
    }

    originalPass = reinterpret_cast<LayoutPass>(trampoline);
    uint8_t redirected[]{0xe9,0,0,0,0,0x90,0x90,prologue[entrySize]};
    const auto delta = static_cast<LONG>(reinterpret_cast<intptr_t>(relay) - static_cast<intptr_t>(site + 5));
    std::memcpy(redirected + 1, &delta, sizeof(delta));
    LONG64 before = 0, after = 0;
    std::memcpy(&before, prologue, sizeof(before));
    std::memcpy(&after, redirected, sizeof(after));
    const bool installed = InterlockedCompareExchange64(
        reinterpret_cast<volatile LONG64*>(site), after, before) == before;
    DWORD unused = 0;
    VirtualProtect(reinterpret_cast<void*>(site), sizeof(prologue), protection, &unused);
    if (installed) {
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(site), sizeof(prologue));
        logLine("[SpotifyMetadataPreview] Native song text reconciliation installed.");
    } else {
        VirtualFree(relay, 0, MEM_RELEASE);
    }
    return installed;
}
