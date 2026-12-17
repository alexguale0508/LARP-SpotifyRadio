#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstring>
#include <cwchar>

// LARP More Better v0.6.3: apps/larp/src/hooks.rs (install_spin_sites)
// and crates/larp-loader/src/detour.rs (replace, reach). Never invoke a decoded address.
namespace larp_lock {
template <typename T> inline bool copyValue(uintptr_t address, T& value) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), &value,
                             sizeof(value), &got) &&
           got == sizeof(value);
}
template <size_t N> inline bool sameBytes(uintptr_t address, const uint8_t (&expected)[N]) {
    uint8_t actual[N]{};
    return copyValue(address, actual) && !memcmp(actual, expected, N);
}
inline bool stock(uintptr_t entry) {
    constexpr uint8_t enter[]{0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53,
                              0x48, 0x83, 0xec, 0x28, 0x8b, 0x69, 0x1c, 0x48};
    return sameBytes(entry, enter);
}

inline bool allowReplacement(const wchar_t* mode) { return _wcsicmp(mode, L"Auto") == 0; }
inline bool pinnedImage(const wchar_t* path) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    BYTE digest[32]{}, buf[16384];
    bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
              BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0;
    while (ok) {
        DWORD got = 0;
        if (!ReadFile(file, buf, sizeof(buf), &got, nullptr)) {
            ok = false;
            break;
        }
        if (!got) break;
        ok = BCryptHashData(hash, buf, got, 0) == 0;
    }
    ok = ok && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0;
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(file);
    // SHA-256 from v0.6.3 BUILD.txt, x86-64-v3 then znver5.
    constexpr BYTE accepted[][32] = {
        {0x51, 0x6a, 0xb4, 0x59, 0x8a, 0x7f, 0xfe, 0xc2, 0xcd, 0x3b, 0xe7, 0xa8, 0x86, 0x06, 0xa6, 0xdc,
         0x07, 0xd7, 0xfd, 0x79, 0x84, 0x5c, 0xc2, 0x30, 0xaf, 0xef, 0x5a, 0x98, 0x52, 0x20, 0x74, 0x05},
        {0x5d, 0x0e, 0x3b, 0x2d, 0xc0, 0xfe, 0x6e, 0x9b, 0x36, 0xa9, 0x88, 0x04, 0x1c, 0x08, 0xbc, 0x15,
         0xe5, 0xd7, 0x73, 0x93, 0xda, 0x14, 0x95, 0xe5, 0xbe, 0x8f, 0xdc, 0xb2, 0x9d, 0x0a, 0x47, 0x64}};
    return ok && (!memcmp(digest, accepted[0], 32) || !memcmp(digest, accepted[1], 32));
}
inline bool executableHost(uintptr_t address, HMODULE host) {
    MEMORY_BASIC_INFORMATION info{};
    return VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) == sizeof(info) &&
           info.AllocationBase == host && info.Type == MEM_IMAGE && info.State == MEM_COMMIT &&
           !(info.Protect & PAGE_GUARD) && (info.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_WRITECOPY));
}
template <size_t N, class Check> uintptr_t destination(uintptr_t address, Check valid) {
    uint8_t bytes[N]{};
    if (!copyValue(address, bytes) || bytes[0] != 0xe9) return 0;
    for (size_t i = 5; i < N; ++i)
        if (bytes[i] != 0xcc) return 0;
    int32_t rel = 0;
    memcpy(&rel, bytes + 1, 4);
    uintptr_t target = static_cast<uintptr_t>(static_cast<int64_t>(address) + 5 + rel);
    if (valid(target)) return target;
    constexpr uint8_t relay[]{0xff, 0x25, 0, 0, 0, 0};
    uintptr_t dest = 0;
    if (!sameBytes(target, relay) || !copyValue(target + sizeof(relay), dest) || !valid(dest)) return 0;
    return dest;
}
inline bool layout(uintptr_t entry, uintptr_t queueEntry, HMODULE host) {
    auto valid = [host](uintptr_t p) { return executableHost(p, host); };
    constexpr uint8_t tail[]{0x8b, 0x69, 0x1c, 0x48, 0x8b, 0x19};
    auto lock = destination<12>(entry, valid);
    auto queue = destination<8>(queueEntry, valid);
    return lock && queue && lock != queue && sameBytes(entry + 12, tail);
}
inline const char* rejection(uintptr_t entry, uintptr_t queueEntry, const wchar_t* ini) {
    wchar_t mode[32]{};
    GetPrivateProfileStringW(L"Compatibility", L"SpinlockCompatibility", L"Auto", mode, 32, ini);
    if (!allowReplacement(mode))
        return "[RadioTTAS] Non-stock lock. SpinlockCompatibility must be Auto for LARP TTAS.";
    wchar_t path[1024]{};
    DWORD n = GetModuleFileNameW(nullptr, path, 1024);

    HMODULE host = GetModuleHandleW(nullptr);
    if (!host || !n || n >= 1024 || !pinnedImage(path))
        return "[RadioTTAS] Unrecognized runner for non-stock lock.";
    if (!layout(entry, queueEntry, host)) return "[RadioTTAS] Lock or queue layout mismatch.";
    return nullptr;
}
} // namespace larp_lock
