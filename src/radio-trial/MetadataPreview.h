namespace metadata_preview {
constexpr uintptr_t textClass = 0x61a2c90;
constexpr uintptr_t updateRva = 0x22b8850;
constexpr uintptr_t setterRva = 0xb84d20;
constexpr uintptr_t dispatchReturn = 0x2a2239a;
constexpr uint32_t screenId = 0x2c790e9c;
constexpr uint32_t mediaTitle = 0xf73ec61a;
constexpr uint32_t songTitle = 0x9809dd82;
constexpr uint32_t artistName = 0x9cd9cb41;
constexpr uint32_t textProperty = 0xb5a7cd47;
constexpr uint32_t rawProperty = 0x6844ca32;
constexpr uint32_t styleProperty = 0xb90f95b4;
// The prefab binds this style to the false branch of _isAudioEnabled.
constexpr uint32_t radioOffStyle = 0x44fe7615;
constexpr char spotifyLabel[] = "Spotify Radio";
using Update = void (*)(uintptr_t, const uint32_t*);
using SetRaw = void (*)(uintptr_t, const char*);

uintptr_t gameBase = 0;
Update original = nullptr;
SetRaw setRaw = nullptr;
volatile LONG reported = 0;
std::atomic<const DesktopBridge*> desktop{nullptr};
std::atomic<bool> receiverOff{false};
std::atomic<uint32_t> mediaIndex{UINT32_MAX}, titleIndex{UINT32_MAX}, artistIndex{UINT32_MAX};
std::atomic<bool> watchSelector{false};
std::atomic<ULONGLONG> selectorLabelAt{0}, selectorLayoutAt{0};
constexpr ULONGLONG selectorLifetimeMs = 250;
constexpr uint32_t nearbyWheelSlots = 12;

bool selectorRecent(ULONGLONG sample, ULONGLONG now) {
    return sample && sample <= now && now - sample <= selectorLifetimeMs;
}
thread_local bool settingText = false;
thread_local bool spotifyBatch = false;
thread_local ULONGLONG labelTime = 0;
thread_local uint32_t batchLabelIndex = UINT32_MAX;
thread_local bool offInBatch = false;
thread_local MetadataRefresh metadata;
thread_local TrackMetadata fallbackTrack{};
std::atomic<bool> diagnosticSelected{false};

void traceLabelMismatch() {
    const auto* bridge = desktop.load(std::memory_order_acquire);
    static thread_local LONG logged = -1;
    const LONG sequence = bridge ? bridge->sequence : 0;
    if (sequence == logged) return;
    logged = sequence;
    logLine("[SpotifyMetadataDiag] Native label unmatched while gameplay reports Spotify.");
}

enum class TextMatch { Equal, Different, Unavailable };

bool sameCharacter(char a, char b, bool ignoreCase) {
    const auto lower = [](char ch) { return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch; };
    return ignoreCase ? lower(a) == lower(b) : a == b;
}

TextMatch compareText(uintptr_t widget, const char* expected, bool ignoreCase = false) {
    uintptr_t raw = 0;
    if (!read(widget + 0x190, raw)) return TextMatch::Unavailable;
    if (!raw) return *expected ? TextMatch::Different : TextMatch::Equal;
    const size_t bytes = std::strlen(expected) + 1;
    if (bytes > textCapacity) return TextMatch::Unavailable;
    char actual[textCapacity];
    SIZE_T got = 0;
    if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(raw), actual, bytes, &got) &&
        got == bytes) {
        if (!ignoreCase) return std::memcmp(actual, expected, bytes) == 0 ? TextMatch::Equal : TextMatch::Different;
        for (size_t i = 0; i < bytes; ++i)
            if (!sameCharacter(actual[i], expected[i], true)) return TextMatch::Different;
        return TextMatch::Equal;
    }
    // A shorter string can end just before an unreadable page.
    for (size_t i = 0; i < bytes; ++i) {
        char ch = 0;
        if (!read(raw + i, ch)) return TextMatch::Unavailable;
        if (!sameCharacter(ch, expected[i], ignoreCase)) return TextMatch::Different;
    }
    return TextMatch::Equal;
}

bool rawEquals(uintptr_t widget, const char* expected, bool ignoreCase = false) {
    return compareText(widget, expected, ignoreCase) == TextMatch::Equal;
}

bool radioTextName(uintptr_t widget, uint32_t& name) {
    uint32_t scope = 0;
    uintptr_t vtable = 0;
    return widget && read(widget + 0x134, name) &&
           (name == mediaTitle || name == songTitle || name == artistName) &&
           read(widget, vtable) && vtable == gameBase + textClass &&
           read(widget + 0x80, scope) && scope == screenId;
}

bool isStockWkttLabel(uintptr_t widget) {
    // The two WKTT localization keys resolve to these distinct strings
    // across the supported executable's 13 language tables.
    constexpr const char* labels[]{
        "WKTT", "NSLV", "WKTT (Sabemos la verdad)", "~fo|FontName=$font7~WKTT~fo~",
        u8"\u6d1e\u82e5\u89c2\u706b", u8"\u771f\u76f8\u5927\u63ed\u79d8",
    };
    for (const auto* label : labels) {
        if (rawEquals(widget, label, true)) return true;
    }
    return false;
}

void reportOnce(LONG bit, const char* message) {
    if (!(InterlockedOr(&reported, bit) & bit)) logLine(message);
}

void reportTrackApplied(LONG sequence) {
    static thread_local LONG reportedSequence = 0;
    if (reportedSequence == sequence) return;
    reportedSequence = sequence;
    char line[100]{};
    std::snprintf(line, sizeof(line), "[SpotifyMetadataDiag] Native wheel confirmed title and artist for seq=%ld.", sequence);
    logLine(line);
}

void writeText(uintptr_t widget, const char* value) {
    const bool wasSetting = settingText;
    settingText = true;
    setRaw(widget, value);
    settingText = wasSetting;
}

void applyText(uintptr_t widget, const char* value) {
    if (compareText(widget, value) == TextMatch::Different) writeText(widget, value);
}

#include "MetadataUiPass.h"

void update(uintptr_t widget, const uint32_t* property) {
    if (settingText || reinterpret_cast<uintptr_t>(_ReturnAddress()) != gameBase + dispatchReturn) {
        original(widget, property);
        return;
    }
    const uint32_t key = *property;
    uint32_t name = 0;
    if ((key != rawProperty && key != textProperty && key != styleProperty) || !radioTextName(widget, name)) {
        original(widget, property);
        return;
    }

    original(widget, property);
    uint32_t currentName = 0, index = 0;
    if (!radioTextName(widget, currentName) || currentName != name || !read(widget + 0x130, index)) return;
    auto& slot = name == mediaTitle ? mediaIndex : name == songTitle ? titleIndex : artistIndex;
    slot.store(index, std::memory_order_relaxed);

    if (name == mediaTitle && key == rawProperty) {
        if (isStockWkttLabel(widget)) applyText(widget, spotifyLabel);
        spotifyBatch = rawEquals(widget, spotifyLabel, true);
        labelTime = GetTickCount64();
        batchLabelIndex = index;
        selectorLabelAt.store(spotifyBatch ? labelTime : 0, std::memory_order_release);
        offInBatch = false;
        fallbackTrack = {};
        if (spotifyBatch) {
            reportOnce(1, "[SpotifyMetadataPreview] Native Spotify Radio label observed.");
        } else if (diagnosticSelected.load(std::memory_order_relaxed)) {
            traceLabelMismatch();
        }
        return;
    }
    if (name == mediaTitle || !spotifyBatch || GetTickCount64() - labelTime > 100) return;

    // The original binding can also run after a layout pass and replace the text.
    // Pin one pair for the title and artist notifications in this binding batch.
    const auto distance = index > batchLabelIndex ? index - batchLabelIndex : batchLabelIndex - index;
    if (distance > nearbyWheelSlots) return;
    const bool isTitle = name == songTitle;
    if (isTitle) {
        uint32_t style = 0;
        if (!read(widget + 0x12c, style)) return;
        offInBatch = style == radioOffStyle;
    }
    const auto* bridge = desktop.load(std::memory_order_acquire);
    if (key != textProperty || offInBatch || !bridge || bridge->pauseStatus == 2 ||
        receiverOff.load(std::memory_order_relaxed)) return;
    if (!fallbackTrack.sequence) {
        const auto* pair = metadata.latest(bridge);
        if (!pair) return;
        fallbackTrack = *pair;
    }
    const char* value = isTitle ? fallbackTrack.title : fallbackTrack.artist;
    applyText(widget, value);
}

bool install(uintptr_t base) {
    constexpr uint8_t dispatch[]{0xff,0x90,0x68,0x01,0x00,0x00};
    constexpr uint8_t updater[]{0x56,0x48,0x83,0xec,0x30,0x8b,0x02,0x3d,0x31,0xca,0x44,0x68};
    constexpr uint8_t setter[]{0x56,0x48,0x83,0xec,0x20,0x48,0x89,0xce,0xe8,0x23,0x03,0,0};
    constexpr uint8_t styleLookup[]{0x48,0x89,0xce,0x8b,0x89,0x2c,0x01,0,0};
    if (!replacementStation || !matches(base + dispatchReturn - sizeof(dispatch), dispatch) ||
        !matches(base + updateRva, updater) || !matches(base + setterRva, setter) ||
        !matches(base + 0x669f9b, styleLookup)) return false;

    const uintptr_t slotAddress = base + textClass + 0x168;
    uintptr_t current = 0;
    if (!read(slotAddress, current) || current != base + updateRva) return false;
    auto* slot = reinterpret_cast<void* volatile*>(slotAddress);
    DWORD protection = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(slotAddress), sizeof(*slot), PAGE_READWRITE, &protection)) return false;

    gameBase = base;
    original = reinterpret_cast<Update>(current);
    setRaw = reinterpret_cast<SetRaw>(base + setterRva);
    void* expected = reinterpret_cast<void*>(current);
    const bool installed = InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(&update), expected) == expected;
    DWORD temporary = 0;
    VirtualProtect(reinterpret_cast<void*>(slotAddress), sizeof(*slot), protection, &temporary);
    if (installed) logLine("[SpotifyMetadataPreview] Native UIText update installed.");
    return installed;
}
}
