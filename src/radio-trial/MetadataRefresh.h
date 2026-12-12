#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>

constexpr size_t textCapacity = 192;
struct DesktopBridge {
    uint32_t magic;
    volatile LONG active;
    volatile LONG64 tick;
    volatile LONG sequence;
    uint32_t titleSize, artistSize;
    volatile LONG pauseStatus;
    char title[textCapacity], artist[textCapacity];
    volatile LONG commands;
    volatile LONG selected;
    volatile LONG mediaNotice;
    volatile LONG deviceTransport; // Uses the previous padding at offset 428.
};
static_assert(sizeof(DesktopBridge) == 432 && offsetof(DesktopBridge, title) == 32 &&
              offsetof(DesktopBridge, artist) == 224 && offsetof(DesktopBridge, pauseStatus) == 28 &&
              offsetof(DesktopBridge, commands) == 416 && offsetof(DesktopBridge, deviceTransport) == 428);

struct TrackMetadata {
    LONG sequence = 0;
    char title[textCapacity]{}, artist[textCapacity]{};
};

// One reader per UI thread. An incomplete publication must not replace either field.
class MetadataRefresh {
public:
    const TrackMetadata* latest(const DesktopBridge* bridge) {
        if (bridge != source) {
            source = bridge;
            observed = 0;
            cached = {};
        }
        if (!bridge) return nullptr;
        const LONG sequence = bridge->sequence;
        if (sequence && !(sequence & 1) && sequence != observed) {
            MemoryBarrier();
            const auto titleSize = bridge->titleSize, artistSize = bridge->artistSize;
            if (titleSize < textCapacity && artistSize < textCapacity) {
                TrackMetadata next{};
                next.sequence = sequence;
                std::memcpy(next.title, bridge->title, titleSize);
                std::memcpy(next.artist, bridge->artist, artistSize);
                MemoryBarrier();
                if (bridge->sequence == sequence) {
                    observed = sequence;
                    if (*next.title || *next.artist) cached = next;
                }
            }
        }
        return cached.sequence ? &cached : nullptr;
    }

private:
    const DesktopBridge* source = nullptr;
    LONG observed = 0;
    TrackMetadata cached{};
};
