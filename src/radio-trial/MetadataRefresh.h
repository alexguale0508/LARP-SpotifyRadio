#pragma once

class MetadataRefresh {
public:
    long publish(long sequence, bool enabled) {
        if (!enabled) {
            previous = 0;
            return 0;
        }
        if (!sequence || (sequence & 1) || sequence == previous) return 0;
        previous = sequence;
        return sequence;
    }

private:
    long previous = 0;
};
