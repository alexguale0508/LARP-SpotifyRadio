// The game supplies its live registry to the layout pass. Keep only slot
// numbers from property notifications and resolve them anew in that pass.
constexpr uintptr_t passRva = 0x530d5e0;
using LayoutPass = void (*)(uintptr_t);
LayoutPass originalPass = nullptr;
std::atomic<LONG> pendingSequence{0};
std::atomic<unsigned> refreshEpoch{0};
std::atomic<bool> menuRebound{false};
// A highlighted station and the gameplay station may temporarily differ.
// This is only a hint; always validate the label on the live layout as well.
std::atomic<uint32_t> previewSlot{UINT32_MAX};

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

    const LONG sequence = bridge.sequence;
    if (!sequence || (sequence & 1)) return;
    const auto now = GetTickCount64();
    const bool rebound = menuRebound.exchange(false);
    const bool queued = enabled && (entering || sequence != lastSequence || rebound || now >= nextCheck);
    if (queued) {
        nextCheck = now + 500;
        pendingSequence.store(sequence, std::memory_order_release);
        refreshEpoch.fetch_add(1, std::memory_order_release);
    }
    if (!entering && sequence == lastSequence) return;
    char message[120]{};
    std::snprintf(message, sizeof(message), "[YTMusicMetadataDiag] Bridge seq=%ld selectedAndOn=%d layoutQueued=%d",
        sequence, enabled, queued);
    logLine(message);
    lastSequence = sequence;
}

uintptr_t liveText(uintptr_t registry, uint32_t count, uint32_t index, uint32_t expectedName) {
    uintptr_t widget = 0, table = 0;
    uint32_t scope = 0, name = 0, actualIndex = 0;
    if (index >= count || !read(registry + index * sizeof(uintptr_t), widget) || !widget ||
        !read(widget, table) || table != gameBase + textClass ||
        !read(widget + 0x80, scope) || scope != screenId ||
        !read(widget + 0x134, name) || name != expectedName ||
        !read(widget + 0x130, actualIndex) || actualIndex != index) return 0;
    return widget;
}

// Only use the registry supplied by this layout, never a widget saved from a
// previous frame. Recover moved slots only after confirming the station label.
uintptr_t recoverField(uintptr_t registry, uint32_t count, uint32_t name, std::atomic<uint32_t>& slot) {
    if (count > 512) return 0;
    uint32_t found = UINT32_MAX;
    for (uint32_t i = 0; i < count; ++i) {
        if (!liveText(registry, count, i, name)) continue;
        if (found != UINT32_MAX) return 0;
        found = i;
    }
    if (found == UINT32_MAX) return 0;
    slot.store(found, std::memory_order_relaxed);
    return liveText(registry, count, found, name);
}

// Some radio layouts expose a single song widget. Keep the original byte
// budget and never truncate a UTF-8 code point in either field.
void singleLine(char (&song)[textCapacity], const char* performer) {
    if (!*song || !*performer || !std::strcmp(song,performer)) return;
    constexpr size_t available = textCapacity - 4;
    size_t t=std::strlen(song), a=std::strlen(performer);
    if (t+a>available) {
        size_t reserve=a<available/3?a:available/3;
        if (t>available-reserve) t=available-reserve;
        while(t && (static_cast<unsigned char>(song[t])&0xc0)==0x80) --t;
        if (a>available-t) a=available-t;
        while(a && (static_cast<unsigned char>(performer[a])&0xc0)==0x80) --a;
    }
    std::memcpy(song+t," - ",3);
    std::memcpy(song+t+3,performer,a);
    song[t+3+a]=0;
}
struct LayoutCheck { uint32_t title, artist; bool requested; };
// Only called for a changed, live radio field in its own layout pass.
// Follow the order of the working station-change binding: native Text,
// then the new RawText. Avoid sending RawText twice on synchronous setters.
int bindChangedField(uintptr_t widget, const char* value) {
    if (!widget || settingText || rawEquals(widget,value)) return 0;
    settingText=true;
    refreshingWidget=widget;
    original(widget,&textProperty);
    sawRawUpdate=false;
    setRaw(widget,value);
    const bool delivered=sawRawUpdate;
    if (!delivered && rawEquals(widget,value)) original(widget,&rawProperty);
    refreshingWidget=0;
    settingText=false;
    return delivered ? 1 : 2;
}
void refreshTrack(uintptr_t context, LONG sequence, LayoutCheck& check) {
    traceUi(UiEvent::LayoutSeen, sequence, "native layout pass");
    uint32_t count = 0;
    uintptr_t registry = 0;
    if (!read(context + 0x12e4, count) || !read(context + 0x12e8, registry) || !registry) {
        traceUi(UiEvent::LayoutRegistry, sequence, "layout registry unavailable");
        return;
    }
    auto label = liveText(registry, count, mediaIndex.load(std::memory_order_relaxed), mediaTitle);
    if (!label) label = liveText(registry, count, previewSlot.load(std::memory_order_relaxed), mediaTitle);
    if (!label || (!rawEquals(label, ytMusicLabel, true) && !isStockWkttLabel(label))) {
        traceUi(UiEvent::LayoutLabel, sequence, label ? "layout label differs" : "layout label unresolved");
        return;
    }
    auto title = liveText(registry, count, titleIndex.load(std::memory_order_relaxed), songTitle);
    auto artist = liveText(registry, count, artistIndex.load(std::memory_order_relaxed), artistName);
    if (!title) title = recoverField(registry, count, songTitle, titleIndex);
    if (!artist) artist = recoverField(registry, count, artistName, artistIndex);
    uint32_t style = 0;
    if (!title) {
        traceUi(UiEvent::LayoutWidgets, sequence, !artist ? "both fields missing" : "title field missing");
        return;
    }
    if (!read(title + 0x12c, style) || style == radioOffStyle) {
        traceUi(UiEvent::LayoutStyle, sequence, style == radioOffStyle ? "radio off style" : "title style unavailable");
        return;
    }

    char titleValue[textCapacity]{}, artistValue[textCapacity]{};
    if (!readMetadata(true, titleValue, sequence) || !readMetadata(false, artistValue, sequence)) {
        traceUi(UiEvent::LayoutMetadata, sequence, "layout bridge snapshot unavailable");
        return;
    }
    if (receiverOff.load(std::memory_order_relaxed) || bridgeSequence() != sequence) return;
    if (!titleValue[0]) {
        traceUi(UiEvent::LayoutMetadata, sequence, "empty title from player");
        return;
    }
    if (!artist) {
        singleLine(titleValue,artistValue);
        traceUi(UiEvent::LayoutWidgets,sequence,"single field: title plus artist");
    }
    static thread_local LONG lastReported = 0;
    static thread_local bool lastSingle = false;
    const int titleBind = bindChangedField(title,titleValue);
    const int artistBind = bindChangedField(artist,artistValue);
    if (lastReported == sequence && lastSingle == !artist) return;
    lastReported = sequence;
    lastSingle = !artist;
    check = {titleIndex.load(), artist ? artistIndex.load() : UINT32_MAX, true};
    char message[180]{};
    std::snprintf(message, sizeof(message), "[YTMusicMetadataPreview] Before layout seq=%ld queued=%ld rebind=%d/%d accepted=%d/%d",
        sequence, pendingSequence.load(), titleBind, artistBind,
        rawEquals(title, titleValue), artist ? int(rawEquals(artist, artistValue)) : -1);
    logLine(message);
}

void layoutPass(uintptr_t context) {
    LayoutCheck check{};
    // The gameplay script can tick slowly or pause with the selector held.
    // Read the current published sequence here instead of waiting for its queue.
    const LONG sequence = bridgeSequence();
    if (sequence && !(sequence & 1) && !settingText && !receiverOff.load(std::memory_order_relaxed) &&
        (pendingSequence.load(std::memory_order_acquire) || previewSlot.load(std::memory_order_relaxed)!=UINT32_MAX)) {
        // A frame contains many layout contexts. An unrelated HUD pass must
        // neither throttle the radio pass nor consume another menu's update.
        struct Attempt { uintptr_t key; unsigned epoch; LONG sequence; ULONGLONG retryAt; };
        static thread_local Attempt recent[64]{};
        const auto key = ((context >> 4) ^ (context >> 12)) & 63;
        auto* last = &recent[key];
        const auto epoch = refreshEpoch.load(std::memory_order_acquire);
        const auto now = GetTickCount64();
        for (unsigned i = 0; i < 8; ++i) {
            auto& slot = recent[(key + i) & 63];
            if (slot.key == context || !slot.key) { last = &slot; break; }
            if (slot.retryAt < last->retryAt) last = &slot;
        }
        if (last->key != context || last->epoch != epoch || last->sequence != sequence || now >= last->retryAt) {
            *last = {context, epoch, sequence, now + 250};
            refreshTrack(context, sequence, check);
        }
    }
    originalPass(context);
    // Read-only verification. Resolve indices again; no widget pointer crosses the pass.
    if (check.requested && sequence == bridgeSequence()) {
        uint32_t count=0;
        uintptr_t registry=0;
        char song[textCapacity]{}, performer[textCapacity]{};
        if (!read(context+0x12e4,count) || !read(context+0x12e8,registry) || !registry ||
            !readMetadata(true,song,sequence) || !readMetadata(false,performer,sequence)) return;
        const auto t=liveText(registry,count,check.title,songTitle);
        const auto a=liveText(registry,count,check.artist,artistName);
        if (check.artist==UINT32_MAX) singleLine(song,performer);
        char line[128]{};
        std::snprintf(line,sizeof(line),"[YTMusicMetadataDiag] After layout seq=%ld title=%d artist=%d",
            sequence,t ? int(rawEquals(t,song)) : -1,a ? int(rawEquals(a,performer)) : -1);
        logLine(line);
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
        logLine("[YTMusicMetadataPreview] Track-change refresh installed.");
    } else {
        VirtualFree(relay, 0, MEM_RELEASE);
    }
    return installed;
}
