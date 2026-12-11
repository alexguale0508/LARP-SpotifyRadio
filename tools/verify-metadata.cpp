#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include "../src/radio-trial/MetadataRefresh.h"

namespace {
ULONGLONG clockMs = 1000;
uintptr_t dispatchSite = 0;
constexpr uintptr_t replacementStation = 1;

ULONGLONG testClock() { return clockMs; }
void* testReturnAddress() { return reinterpret_cast<void*>(dispatchSite); }
void logLine(const char*) {}

template<class T>
bool read(uintptr_t address, T& value) {
    SIZE_T bytes = 0;
    return address && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
        &value, sizeof(value), &bytes) && bytes == sizeof(value);
}

template<size_t N>
bool matches(uintptr_t address, const uint8_t (&wanted)[N]) {
    uint8_t actual[N]{};
    return read(address, actual) && !std::memcmp(actual, wanted, N);
}

#define GetTickCount64 testClock
#define _ReturnAddress testReturnAddress
#include "../src/radio-trial/MetadataPreview.h"
#undef _ReturnAddress
#undef GetTickCount64

using namespace metadata_preview;

template<class T, size_t N>
void field(std::array<uint8_t, N>& memory, size_t offset, T value) {
    assert(offset + sizeof(value) <= memory.size());
    std::memcpy(memory.data() + offset, &value, sizeof(value));
}

struct Widget {
    std::array<uint8_t, 0x1a0> object{};
    char visible[textCapacity]{};
    unsigned writes = 0;

    Widget(uint32_t name, uint32_t index, const char* value) {
        field(object, 0, gameBase + textClass);
        field(object, 0x80, screenId);
        field(object, 0x130, index);
        field(object, 0x134, name);
        field(object, 0x190, reinterpret_cast<uintptr_t>(visible));
        replace(value);
    }

    uintptr_t address() { return reinterpret_cast<uintptr_t>(object.data()); }
    void replace(const char* value) { strcpy_s(visible, value); }
    bool shows(const char* value) const { return !std::strcmp(visible, value); }
    void notify(uint32_t property) { update(address(), &property); }
};
static_assert(offsetof(Widget, object) == 0);

struct Layout {
    std::array<uint8_t, 0x12f0> context{};
    std::array<uintptr_t, 8> registry{};

    Layout() {
        field(context, 0x12e4, static_cast<uint32_t>(registry.size()));
        field(context, 0x12e8, reinterpret_cast<uintptr_t>(registry.data()));
    }

    void pass(DWORD elapsed = 16) {
        clockMs += elapsed;
        layoutPass(reinterpret_cast<uintptr_t>(context.data()));
    }
};

Widget* overwritten = nullptr;
uintptr_t* rebuiltSlot = nullptr;
uintptr_t rebuiltWidget = 0;

void originalLayout(uintptr_t) {
    if (overwritten) overwritten->replace("Title from game");
    overwritten = nullptr;
}

void nativeSetter(uintptr_t address, const char* text) {
    auto& widget = *reinterpret_cast<Widget*>(address);
    widget.replace(text);
    ++widget.writes;
    if (rebuiltSlot) {
        *rebuiltSlot = rebuiltWidget;
        rebuiltSlot = nullptr;
    }
}

void nativeProperty(uintptr_t, const uint32_t*) {}

void publish(DesktopBridge& bridge, const char* title, const char* artist) {
    InterlockedIncrement(&bridge.sequence);
    MemoryBarrier();
    strcpy_s(bridge.title, title);
    strcpy_s(bridge.artist, artist);
    bridge.titleSize = static_cast<uint32_t>(std::strlen(title));
    bridge.artistSize = static_cast<uint32_t>(std::strlen(artist));
    MemoryBarrier();
    InterlockedIncrement(&bridge.sequence);
}

void verifySnapshot() {
    DesktopBridge first{}, second{};
    MetadataRefresh reader;
    assert(!reader.latest(&first));
    publish(first, "Previous title", "Previous artist");
    const auto* track = reader.latest(&first);
    assert(track && track->sequence == 2 && !std::strcmp(track->artist, "Previous artist"));

    InterlockedIncrement(&first.sequence);
    strcpy_s(first.title, "Partially written");
    track = reader.latest(&first);
    assert(track && !std::strcmp(track->title, "Previous title") && !std::strcmp(track->artist, "Previous artist"));
    strcpy_s(first.title, "New title");
    strcpy_s(first.artist, "New artist");
    first.titleSize = 9;
    first.artistSize = 10;
    InterlockedIncrement(&first.sequence);
    assert(!std::strcmp(reader.latest(&first)->title, "New title"));

    publish(first, "", "");
    assert(reader.latest(&first)->sequence == 4);
    publish(first, "Oversized", "Discard");
    first.titleSize = textCapacity;
    assert(reader.latest(&first)->sequence == 4);
    assert(!reader.latest(&second));
    publish(second, "Local title", "");
    assert(!std::strcmp(reader.latest(&second)->title, "Local title") && !*reader.latest(&second)->artist);
    assert(!reader.latest(nullptr));
}

void verifyLayout() {
    gameBase = 0x10000000;
    dispatchSite = gameBase + dispatchReturn;
    original = nativeProperty;
    originalPass = originalLayout;
    setRaw = nativeSetter;

    DesktopBridge spotify{};
    desktop.store(&spotify);
    Layout layout;
    Widget label(mediaTitle, 0, "WKTT"), title(songTitle, 1, "Old title"), artist(artistName, 2, "Old artist");
    label.notify(rawProperty);
    title.notify(textProperty);
    artist.notify(textProperty);
    assert(label.shows(spotifyLabel));
    layout.registry[0] = label.address();
    publish(spotify, "Spotify first", "First artist");
    for (unsigned retry = 0; retry < 15; ++retry) layout.pass(110);
    assert(title.writes == 0 && artist.writes == 0);
    layout.registry[1] = title.address();
    layout.registry[2] = artist.address();
    layout.pass(110);
    assert(title.shows("Spotify first") && artist.shows("First artist"));
    for (unsigned frame = 0; frame < 20; ++frame) layout.pass();
    assert(title.writes == 1 && artist.writes == 1);

    publish(spotify, "Manual skip", "Second artist");
    overwritten = &title; // The game writes its own value during the original layout.
    layout.pass();
    assert(title.shows("Manual skip") && artist.shows("Second artist"));
    overwritten = &title; // The game tries again with no new bridge revision.
    layout.pass();
    assert(title.shows("Manual skip") && title.writes == 3 && artist.writes == 2);

    // Wheel closed. Multiple publications leave only the latest pair upon reconstruction.
    publish(spotify, "Automatic advance", "Third artist");
    publish(spotify, "Next automatic track", "Fourth artist");
    Layout rebuilt;
    Widget newLabel(mediaTitle, 3, spotifyLabel), newTitle(songTitle, 4, ""), newArtist(artistName, 5, "");
    rebuilt.registry[3] = newLabel.address();
    rebuilt.registry[4] = newTitle.address();
    rebuilt.registry[5] = newArtist.address();
    newLabel.notify(rawProperty);
    newTitle.notify(textProperty);
    newArtist.notify(textProperty);
    rebuilt.pass(2000);
    assert(newTitle.shows("Next automatic track") && newArtist.shows("Fourth artist"));
    assert(title.writes == 3 && artist.writes == 2);

    Widget replacementArtist(artistName, 5, "");
    rebuiltSlot = &rebuilt.registry[5];
    rebuiltWidget = replacementArtist.address();
    publish(spotify, "Setter rebuilt the wheel", "New widget artist");
    rebuilt.pass();
    assert(newArtist.writes == 1 && replacementArtist.writes == 0);
    rebuilt.pass();
    assert(replacementArtist.shows("New widget artist"));

    newLabel.replace("Other station");
    publish(spotify, "While tuned away", "Spotify artist");
    rebuilt.pass();
    assert(newTitle.shows("Setter rebuilt the wheel") && replacementArtist.shows("New widget artist"));
    newLabel.notify(rawProperty);
    assert(selectorLabelAt.load() == 0);
    newLabel.replace(spotifyLabel);
    newLabel.notify(rawProperty);
    field(newTitle.object, 0x12c, radioOffStyle);
    rebuilt.pass();
    assert(newTitle.shows("Setter rebuilt the wheel"));
    field(newTitle.object, 0x12c, 0u);
    spotify.pauseStatus = 2;
    rebuilt.pass(110);
    assert(newTitle.shows("Setter rebuilt the wheel"));
    spotify.pauseStatus = 1;
    rebuilt.pass();
    assert(newTitle.shows("While tuned away"));

    DesktopBridge local{};
    desktop.store(&local);
    rebuilt.pass();
    assert(newTitle.shows("While tuned away"));
    publish(local, "Local file", "");
    rebuilt.pass();
    assert(newTitle.shows("Local file") && replacementArtist.shows(""));
    publish(local, "Local automatic advance", "Local artist");
    rebuilt.pass();
    assert(newTitle.shows("Local automatic advance") && replacementArtist.shows("Local artist"));
    field(replacementArtist.object, 0x190, uintptr_t{1});
    publish(local, "Invalid native data", "Will be retried");
    rebuilt.pass();
    assert(newTitle.shows("Local automatic advance"));
    field(replacementArtist.object, 0x190, reinterpret_cast<uintptr_t>(replacementArtist.visible));
    rebuilt.pass();
    assert(newTitle.shows("Invalid native data") && replacementArtist.shows("Will be retried"));

    // Property notifications may be absent when the wheel is rebuilt with the station still selected.
    Widget lateTitle(songTitle, 6, ""), lateArtist(artistName, 7, "");
    rebuilt.registry[4] = rebuilt.registry[5] = 0;
    rebuilt.registry[6] = lateTitle.address();
    rebuilt.registry[7] = lateArtist.address();
    diagnosticSelected.store(true);
    selectorLabelAt.store(0);
    publish(local, "New native slots", "Artist at new slot");
    rebuilt.pass();
    assert(lateTitle.shows("New native slots") && lateArtist.shows("Artist at new slot"));

    // A game Text binding can overwrite our result even after the layout hook ran.
    newLabel.notify(rawProperty);
    lateTitle.replace("Original title");
    lateArtist.replace("Original artist");
    lateTitle.notify(textProperty);
    publish(local, "Concurrent publication", "Different artist");
    lateArtist.notify(textProperty);
    assert(lateTitle.shows("New native slots") && lateArtist.shows("Artist at new slot"));
    rebuilt.pass();
    assert(lateTitle.shows("Concurrent publication") && lateArtist.shows("Different artist"));
    newLabel.replace("Other station");
    newLabel.notify(rawProperty);
    lateTitle.replace("Other station title");
    lateTitle.notify(textProperty);
    rebuilt.pass();
    assert(lateTitle.shows("Other station title"));
    desktop.store(nullptr);
}
}

int main() {
    verifySnapshot();
    verifyLayout();
    std::puts("Native metadata PASS: coherent pairs, delayed and rebuilt layouts, overwrite recovery, station isolation, source changes and property fallback.");
}
