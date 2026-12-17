#include "../src/radio-trial/LarpLock.h"
#include <cassert>
#include <cstdio>

static void prepare(uint8_t* site, size_t length, uintptr_t target) {
    memset(site, 0xcc, length);
    site[0] = 0xe9;
    int32_t displacement = 123;
    memcpy(site + 1, &displacement, 4);
    site[128] = 0xff;
    site[129] = 0x25;
    memcpy(site + 134, &target, 8);
}

int wmain(int argc, wchar_t** argv) {
    using namespace larp_lock;
    assert(allowReplacement(L"Auto"));
    assert(allowReplacement(L"auto"));
    assert(!allowReplacement(L"StockOnly"));
    assert(!allowReplacement(L"Unknown"));
    wchar_t path[MAX_PATH]{};
    assert(GetModuleFileNameW(nullptr, path, MAX_PATH) < MAX_PATH);
    assert(!pinnedImage(path));
    // Optional local verification against the two release binaries.
    for (int i = 1; i < argc; i++)
        assert(pinnedImage(argv[i]));
    uint8_t site[144]{}, queue[144]{};
    auto entry = reinterpret_cast<uintptr_t>(site);
    auto pop = reinterpret_cast<uintptr_t>(queue);
    HMODULE host = GetModuleHandleW(nullptr);
    auto lockTarget = reinterpret_cast<uintptr_t>(&wmain);
    auto queueTarget = reinterpret_cast<uintptr_t>(&prepare);
    constexpr uint8_t original[]{0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53,
                                 0x48, 0x83, 0xec, 0x28, 0x8b, 0x69, 0x1c, 0x48};
    memcpy(site, original, sizeof(original));
    assert(stock(entry));
    site[15] ^= 1;
    assert(!stock(entry));
    prepare(site, 12, lockTarget);
    assert(!stock(entry));
    prepare(queue, 8, queueTarget);
    uint8_t tail[] = {0x8b, 0x69, 0x1c, 0x48, 0x8b, 0x19};
    memcpy(site + 12, tail, sizeof(tail));
    assert(layout(entry, pop, host));
    assert(destination<12>(entry, [&](uintptr_t p) { return p == entry + 128; }) == entry + 128);
    site[12] ^= 1;
    assert(!layout(entry, pop, host));
    site[12] ^= 1;
    queue[5] = 0;
    assert(!layout(entry, pop, host));
    queue[5] = 0xcc;
    site[128] = 0;
    assert(!layout(entry, pop, host));
    site[128] = 0xff;
    prepare(site, 12, entry);
    assert(!layout(entry, pop, host));
    prepare(site, 12, queueTarget);
    assert(!layout(entry, pop, host));
    puts("LARP lock compatibility tests passed.");
}
