// Adapted from the layout-pass refresh design in SardineCat's PR #5.
// Track data is copied from the asynchronous desktop bridge; this hook never
// performs WinRT calls or waits for the player.
constexpr uintptr_t passRva = 0x530d5e0;
using LayoutPass = void (*)(uintptr_t);
LayoutPass originalPass = nullptr;
std::atomic<LONG> pendingSequence{0};
std::atomic<unsigned> refreshEpoch{0};
std::atomic<bool> menuRebound{false};
std::atomic<uint32_t> previewSlot{UINT32_MAX};
std::atomic<ULONGLONG> layoutEntryAt{0};

void observeLabel(StationLabel label, uint32_t index) {
    const bool identified = label != StationLabel::Other && index != UINT32_MAX;
    previewSlot.store(identified ? index : UINT32_MAX, std::memory_order_release);
    selectorLabelAt.store(identified ? GetTickCount64() : 0, std::memory_order_release);
    if (identified) menuRebound.store(true, std::memory_order_release);
}

void queueTrackChange(const DesktopBridge& bridge, bool enabled) {
    static LONG lastSequence = 0;
    static bool wasEnabled = false;
    static ULONGLONG nextCheck = 0;
    const bool entering = enabled && !wasEnabled;
    wasEnabled = enabled;
    if (!enabled) {
        pendingSequence.store(0, std::memory_order_release);
        nextCheck = 0;
    }
    const LONG sequence = InterlockedCompareExchange(const_cast<volatile LONG*>(&bridge.sequence), 0, 0);
    if (!sequence || (sequence & 1)) return;
    const auto now = GetTickCount64();
    const bool rebound = menuRebound.exchange(false, std::memory_order_acq_rel);
    const bool queued = enabled && (entering || sequence != lastSequence || rebound || now >= nextCheck);
    if (queued) {
        nextCheck = now + 500;
        pendingSequence.store(sequence, std::memory_order_release);
        refreshEpoch.fetch_add(1, std::memory_order_release);
    }
    if (sequence != lastSequence || entering) {
        if (traceAllowed(TracePoint::Queue, sequence)) {
            char message[160]{};
            std::snprintf(message, sizeof(message),
                "[SpotifyMetadataDiag] Bridge seq=%ld titleBytes=%u artistBytes=%u enabled=%d queued=%d.",
                sequence, bridge.titleSize, bridge.artistSize, enabled, queued);
            logLine(message);
        }
    }
    const auto labelAt = selectorLabelAt.load(std::memory_order_acquire);
    if (enabled && labelAt && labelAt <= now && now - labelAt >= 750 &&
        layoutEntryAt.load(std::memory_order_relaxed) < labelAt &&
        traceAllowed(TracePoint::NoLayoutAfterLabel, sequence)) {
        char message[120]{};
        std::snprintf(message, sizeof(message),
            "[SpotifyMetadataDiag] No layout callback within 750 ms of selector label, seq=%ld.", sequence);
        logLine(message);
    }
    lastSequence = sequence;
}

struct LiveRegistry {
    uintptr_t slots = 0;
    uint32_t count = 0;
};

bool readRegistry(uintptr_t context, LiveRegistry& result) {
    // The count and unaligned slot pointer are adjacent in this verified ABI.
    // Copy their bytes rather than assuming C++ struct padding or alignment.
    uint8_t header[sizeof(uint32_t)+sizeof(uintptr_t)]{};
    if(!context || !read(context+0x12e4,header)) return false;
    std::memcpy(&result.count,header,sizeof(result.count));
    std::memcpy(&result.slots,header+sizeof(result.count),sizeof(result.slots));
    return result.slots && result.count;
}

uintptr_t liveText(LiveRegistry registry, uint32_t index, uint32_t expectedName) {
    uintptr_t widget = 0;
    uint32_t actualIndex = 0, name = 0;
    const size_t offset = static_cast<size_t>(index) * sizeof(uintptr_t);
    if (!registry.slots || index >= registry.count || offset > UINTPTR_MAX - registry.slots ||
        !read(registry.slots + offset, widget) ||
        !radioTextName(widget, name) || name != expectedName ||
        !read(widget + 0x130, actualIndex) || actualIndex != index) return 0;
    return widget;
}

struct LiveField {
    uintptr_t widget = 0;
    uint32_t index = UINT32_MAX;
    const char* status = "missing";
};

LiveField recoverField(LiveRegistry registry, uint32_t name) {
    // Match PR #5: the bound limits discovery scans, not verified index lookups.
    if (registry.count > 4096) return {0, UINT32_MAX, "scan-limit"};
    LiveField found{};
    // Read bounded blocks of slots instead of making one kernel read per slot.
    // Each candidate is still revalidated against the live registry before use.
    constexpr uint32_t blockSize = 64;
    for (uint32_t start = 0; start < registry.count; start += blockSize) {
        uintptr_t slots[blockSize]{};
        const auto count = (std::min)(blockSize, registry.count - start);
        SIZE_T got = 0;
        const auto offset = static_cast<size_t>(start) * sizeof(uintptr_t);
        const bool bulk = offset <= UINTPTR_MAX-registry.slots &&
            ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(registry.slots+offset),
                slots, count*sizeof(uintptr_t), &got) && got == count*sizeof(uintptr_t);
        for (uint32_t j=0; j<count; ++j) {
            if (bulk) {
                uint32_t candidate = 0;
                if (!slots[j] || !read(slots[j]+0x134,candidate) || candidate!=name) continue;
            }
            const uint32_t i = start+j;
            const auto widget = liveText(registry, i, name);
            if (!widget) continue;
            if (found.widget) return {0, UINT32_MAX, "ambiguous"};
            found = {widget, i, "recovered"};
        }
    }
    return found;
}

LiveField resolveField(LiveRegistry registry, uint32_t index, uint32_t name) {
    if (const auto widget = liveText(registry, index, name)) return {widget, index, "indexed"};
    return recoverField(registry, name);
}

LiveField resolveLabel(LiveRegistry registry) {
    // A valid indexed label displaying another station is definitive. Do not
    // substitute an older Spotify label from another slot in the same registry.
    const auto current = mediaIndex.load(std::memory_order_relaxed);
    if (const auto label = liveText(registry, current, mediaTitle)) return {label, current, "indexed"};
    const auto preview = previewSlot.load(std::memory_order_relaxed);
    if (const auto label = liveText(registry, preview, mediaTitle)) return {label, preview, "preview"};
    // Avoid scanning unrelated HUD registries on every pass. Recover a moved
    // label only with another validated radio widget or a fresh label hint.
    const auto observedAt = selectorLabelAt.load(std::memory_order_relaxed);
    if (!selectorRecent(observedAt, GetTickCount64()) &&
        !liveText(registry, titleIndex.load(std::memory_order_relaxed), songTitle) &&
        !liveText(registry, artistIndex.load(std::memory_order_relaxed), artistName)) return {};
    return recoverField(registry, mediaTitle);
}

void traceLayout(TracePoint point, LONG sequence, const char* reason, LiveRegistry registry = {},
                 LiveField label = {}, LiveField title = {}, LiveField artist = {}) {
    if (!traceAllowed(point, sequence)) return;
    char text[81]{}, message[470]{};
    describeLabel(label.widget, text);
    std::snprintf(message, sizeof(message),
        "[SpotifyMetadataDiag] Layout seq=%ld %s slots=%u label[%08x]=%u/%s expected=<%s | WKTT aliases> received=<%s> title[%08x]=%u/%s artist[%08x]=%u/%s.",
        sequence, reason, registry.count, mediaTitle, label.index, label.status, stationName(), text,
        songTitle, title.index, title.status, artistName, artist.index, artist.status);
    logLine(message);
}

void singleLine(char (&song)[textCapacity], const char* performer) {
    if (!song[0] || !performer[0] || !std::strcmp(song, performer)) return;
    constexpr size_t available = textCapacity - 4;
    size_t titleBytes = std::strlen(song), artistBytes = std::strlen(performer);
    if (titleBytes + artistBytes > available) {
        const size_t reserve = artistBytes < available / 3 ? artistBytes : available / 3;
        if (titleBytes > available - reserve) titleBytes = available - reserve;
        while (titleBytes && (static_cast<unsigned char>(song[titleBytes]) & 0xc0) == 0x80) --titleBytes;
        if (artistBytes > available - titleBytes) artistBytes = available - titleBytes;
        while (artistBytes && (static_cast<unsigned char>(performer[artistBytes]) & 0xc0) == 0x80) --artistBytes;
    }
    std::memcpy(song + titleBytes, " - ", 3);
    std::memcpy(song + titleBytes + 3, performer, artistBytes);
    song[titleBytes + 3 + artistBytes] = 0;
}

void composeTrackTitle(char (&value)[textCapacity], const TrackMetadata& track, bool single, bool hints) {
    std::memcpy(value, track.title, textCapacity);
    if (single) {
        if (!native_track_prompt::hasArtistSuffix(value, track.artist)) singleLine(value, track.artist);
    } else native_track_prompt::separateArtist(value, track.artist);
    native_track_prompt::prepend(value, hints);
}

struct LayoutCheck {
    LONG sequence = 0;
    uint32_t label = UINT32_MAX, title = UINT32_MAX, artist = UINT32_MAX;
    bool single = false;
    bool hints = false;
};

bool stillCurrent(uintptr_t context, LiveField label, LiveField field, uint32_t name) {
    LiveRegistry current{};
    return readRegistry(context, current) &&
        stationLabel(liveText(current, label.index, mediaTitle)) != StationLabel::Other &&
        liveText(current, field.index, name) == field.widget;
}

int bindChangedField(uintptr_t context, LiveField label, LiveField field, uint32_t name, const char* value) {
    const auto widget = field.widget;
    if (!widget) return 0;
    if (!stillCurrent(context, label, field, name)) return -1;
    if (settingText || compareText(widget, value) != TextMatch::Different) return 0;
    settingText = true;
    refreshingWidget = widget;
    original(widget, &textProperty);
    sawRawUpdate = false;
    int result = -1;
    if (stillCurrent(context, label, field, name)) {
        setRaw(widget, value);
        if (sawRawUpdate) result = 1;
        else if (stillCurrent(context, label, field, name) && rawEquals(widget, value)) {
            original(widget, &rawProperty);
            result = 2;
        } else result = -2;
    }
    refreshingWidget = 0;
    settingText = false;
    return result;
}

void refreshTrack(uintptr_t context, const DesktopBridge* bridge, LONG sequence, LayoutCheck& check) {
    if (!bridge || bridge->sequence != sequence) {
        traceLayout(TracePoint::Metadata, sequence, "bridge changed before layout");
        return;
    }
    LiveRegistry registry{};
    if (!readRegistry(context, registry)) {
        traceLayout(TracePoint::Registry, sequence, "registry unavailable", registry);
        return;
    }
    const auto label = resolveLabel(registry);
    if (stationLabel(label.widget) == StationLabel::Other) {
        traceLayout(label.widget ? TracePoint::OtherLabel : TracePoint::MissingLabel, sequence,
            label.widget ? "label rejected" : "label unresolved", registry, label);
        return;
    }
    if (watchSelector.load(std::memory_order_relaxed))
        selectorLayoutAt.store(GetTickCount64(), std::memory_order_release);
    portable_ui::observeLayout(GetTickCount64());
    const auto title = resolveField(registry, titleIndex.load(std::memory_order_relaxed), songTitle);
    if (!title.widget) {
        traceLayout(TracePoint::MissingTitle, sequence, "title unresolved", registry, label, title);
        return;
    }
    auto artist = resolveField(registry, artistIndex.load(std::memory_order_relaxed), artistName);
    const bool single = !artist.widget && !std::strcmp(artist.status, "missing");
    if (!artist.widget && !single) {
        traceLayout(TracePoint::MissingArtist, sequence, "artist lookup inconclusive", registry, label, title, artist);
        return;
    }
    uint32_t style = 0;
    const bool styleRead = read(title.widget + 0x12c, style);
    if (styleRead) portable_ui::observeStyle(style == radioOffStyle);
    if (!styleRead || style == radioOffStyle) {
        traceLayout(TracePoint::Style, sequence, style == radioOffStyle ? "radio off style" : "title style unreadable",
            registry, label, title, artist);
        return;
    }
    const auto* track = metadata.latest(bridge);
    if (!track || track->sequence != sequence || bridge->sequence != sequence) {
        traceLayout(TracePoint::Metadata, sequence, "coherent snapshot unavailable", registry, label, title, artist);
        return;
    }
    if (!track->title[0] || receiverOff.load(std::memory_order_relaxed)) {
        traceLayout(TracePoint::Metadata, sequence, !track->title[0] ? "empty title" : "receiver off during refresh",
            registry, label, title, artist);
        return;
    }
    char titleValue[textCapacity]{};
    const bool hints = nativeTrackHints.load(std::memory_order_relaxed) &&
        nativeTrackController.load(std::memory_order_relaxed) && watchSelector.load(std::memory_order_relaxed);
    composeTrackTitle(titleValue, *track, single, hints);
    const auto titleMatch = compareText(title.widget, titleValue);
    auto artistMatch = artist.widget ? compareText(artist.widget, track->artist) : TextMatch::Equal;
    if (titleMatch == TextMatch::Unavailable || artistMatch == TextMatch::Unavailable) {
        traceLayout(TracePoint::TextStorage, sequence, "text buffer unreadable", registry, label, title, artist);
        return;
    }
    // Already-correct fields require no additional live registry lookup or setter.
    // Changed fields still go through all of bindChangedField's identity checks.
    const int titleResult = titleMatch == TextMatch::Different
        ? bindChangedField(context, label, title, songTitle, titleValue) : 0;
    if (titleResult) {
        // The native setter can rebuild the wheel. Re-resolve the second field
        // and let the next layout retry if the identity or field shape changed.
        if (!stillCurrent(context, label, title, songTitle) || !readRegistry(context, registry)) {
            traceLayout(TracePoint::WidgetChanged, sequence, "title or label moved during Text/RawText", registry,
                {}, {0, title.index, "replaced"}, {0, artist.index, artist.status});
            return;
        }
        artist = resolveField(registry, artist.index, artistName);
        if ((!artist.widget && std::strcmp(artist.status, "missing")) || (artist.widget != 0) == single) {
            traceLayout(TracePoint::WidgetChanged, sequence, "artist changed during title binding", registry,
                label, title, artist);
            return;
        }
        // The first setter may have replaced the artist object or its text.
        artistMatch = artist.widget ? compareText(artist.widget, track->artist) : TextMatch::Equal;
        if (artistMatch == TextMatch::Unavailable) return;
    }
    if (bridge->sequence != sequence || receiverOff.load(std::memory_order_relaxed)) {
        traceLayout(TracePoint::Metadata, sequence, "bridge or receiver changed before artist binding");
        return;
    }
    const int artistResult = artist.widget && artistMatch == TextMatch::Different
        ? bindChangedField(context, label, artist, artistName, track->artist) : 0;
    check = {sequence, label.index, title.index, artist.index, single, hints};
    char detail[100]{};
    std::snprintf(detail, sizeof(detail), "Text/RawText title=%d artist=%d single=%d", titleResult, artistResult, single);
    traceLayout(TracePoint::Rebind, sequence, detail, registry, label, title, artist);
}

void layoutPass(uintptr_t context) {
    static thread_local bool firstCallback = true;
    if (firstCallback) {
        firstCallback = false;
        reportOnce(32, "[SpotifyMetadataDiag] Native layout callback entered.");
    }
    LayoutCheck check{};
    const auto* bridge = desktop.load(std::memory_order_acquire);
    const LONG sequence = bridge ? InterlockedCompareExchange(const_cast<volatile LONG*>(&bridge->sequence), 0, 0) : 0;
    const auto now = GetTickCount64();
    const auto labelAt = selectorLabelAt.load(std::memory_order_acquire);
    if (labelAt && layoutEntryAt.load(std::memory_order_relaxed) < labelAt) {
        layoutEntryAt.store(now, std::memory_order_relaxed);
        if (selectorRecent(labelAt, now) && traceAllowed(TracePoint::LayoutNearLabel, sequence)) {
            char line[140]{};
            std::snprintf(line, sizeof(line), "[SpotifyMetadataDiag] Layout callback after selector label seq=%ld elapsedMs=%llu.",
                sequence, now - labelAt);
            logLine(line);
        }
    }
    const bool requested = pendingSequence.load(std::memory_order_acquire) != 0 ||
        previewSlot.load(std::memory_order_relaxed) != UINT32_MAX;
    const char* blocked = !bridge ? "no desktop bridge" : !sequence ? "no track published" :
        (sequence & 1) ? "track publication in progress" : settingText ? "inside Text/RawText" :
        receiverOff.load(std::memory_order_relaxed) ? "receiver off" : bridge->pauseStatus == 2 ? "game paused" :
        !requested ? "no queued track or selector label" : nullptr;
    const bool eligible = !blocked;
    if (!eligible && !settingText && (requested || diagnosticSelected.load(std::memory_order_relaxed)))
        traceLayout(TracePoint::Ineligible, sequence, blocked);
    if (eligible) {
        struct Attempt { uintptr_t context; unsigned epoch; LONG sequence; ULONGLONG retryAt; };
        static thread_local Attempt attempts[64]{};
        const unsigned epoch = refreshEpoch.load(std::memory_order_acquire);
        const size_t first = ((context >> 4) ^ (context >> 12)) & 63;
        Attempt* slot = &attempts[first];
        for (size_t i = 0; i < 8; ++i) {
            auto& candidate = attempts[(first + i) & 63];
            if (candidate.context == context || !candidate.context) { slot = &candidate; break; }
            if (candidate.retryAt < slot->retryAt) slot = &candidate;
        }
        if (slot->context != context || slot->epoch != epoch || slot->sequence != sequence || now >= slot->retryAt) {
            *slot = {context, epoch, sequence, now + 250};
            refreshTrack(context, bridge, sequence, check);
        }
    }
    originalPass(context);
    if (!check.sequence) return;
    if (bridge->sequence != check.sequence) {
        traceLayout(TracePoint::AfterLayout, check.sequence, "sequence changed in original layout");
        return;
    }
    // Read the current live registry after the game's layout pass. Never retain
    // a widget pointer across calls to the original layout routine.
    LiveRegistry registry{};
    const auto* track = metadata.latest(bridge);
    if (!track || track->sequence != check.sequence || !readRegistry(context, registry)) {
        traceLayout(TracePoint::AfterLayout, check.sequence, "registry or snapshot lost after original layout");
        return;
    }
    const auto label = liveText(registry, check.label, mediaTitle);
    if (stationLabel(label) == StationLabel::Other) {
        traceLayout(TracePoint::AfterLayout, check.sequence, "station changed in original layout",
            registry, {label, check.label, "post-layout"});
        return;
    }
    const auto title = liveText(registry, check.title, songTitle);
    const auto artist = check.single ? uintptr_t{} : liveText(registry, check.artist, artistName);
    char expectedTitle[textCapacity]{};
    composeTrackTitle(expectedTitle, *track, check.single, check.hints);
    const int titleVisible = title ? int(rawEquals(title, expectedTitle)) : -1;
    const int artistVisible = check.single ? -1 : artist ? int(rawEquals(artist, track->artist)) : -1;
    static thread_local LONG lastVisibleSequence = 0;
    static thread_local unsigned lastVisibleState = UINT32_MAX;
    const unsigned state = (static_cast<unsigned>(titleVisible + 1) << 4) | static_cast<unsigned>(artistVisible + 1);
    if (check.sequence != lastVisibleSequence || state != lastVisibleState) {
        char line[128]{};
        std::snprintf(line, sizeof(line), "[SpotifyMetadataDiag] After layout seq=%ld title=%d artist=%d.", check.sequence,
            titleVisible, artistVisible);
        logLine(line);
        lastVisibleSequence = check.sequence;
        lastVisibleState = state;
    }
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
    constexpr uint8_t jump[]{0xff,0x25,0x00,0x00,0x00,0x00};
    constexpr size_t entrySize = 7, trampolineOffset = 32;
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
    const bool installed = InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site), after, before) == before;
    DWORD unused = 0;
    VirtualProtect(reinterpret_cast<void*>(site), sizeof(prologue), protection, &unused);
    if (installed) {
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(site), sizeof(prologue));
        logLine("[SpotifyMetadataPreview] SardineCat layout-pass refresh installed.");
    } else VirtualFree(relay, 0, MEM_RELEASE);
    return installed;
}
