// FolderPlayer.h  --  Spotify Radio local music source: plays the audio files in a folder.
//
// The helper (SpotifySpatialAudio.exe) uses this instead of recording another app when SpotifyRadio.ini has
// [Source] Mode=folder. Windows Media Foundation decodes MP3, FLAC, WAV, M4A, AAC and WMA to 44.1 kHz stereo; the
// helper feeds that into the same spatial mixer the recording path uses. The track, its tags, its cover and its
// position go to the plugin through the shared memory below, and the plugin's skip / play / pause go back the same way.
#pragma once
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <shobjidl.h>
#include <propkey.h>
#include <propsys.h>
#include <propvarutil.h>
#include <wincodec.h>
#include <wrl.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <deque>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "FolderBridge.h"

namespace folder_radio {

using Microsoft::WRL::ComPtr;

inline std::wstring absoluteFolder(const std::wstring& path) {
    if (path.empty()) return {};
    const DWORD needed = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (!needed || needed > 32768) return {};
    std::wstring full(needed, L'\0');
    const DWORD length = GetFullPathNameW(path.c_str(), needed, full.data(), nullptr);
    if (!length || length >= needed) return {};
    full.resize(length);
    return full;
}

inline std::wstring lowered(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

inline bool audioFile(const std::wstring& name) {
    const auto dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    const auto ext = lowered(name.substr(dot + 1));
    for (const wchar_t* ok : {L"mp3", L"flac", L"wav", L"m4a", L"aac", L"wma"})
        if (ext == ok) return true;
    return false;
}

inline void scan(const std::wstring& dir, bool subfolders, std::vector<std::wstring>& out, int depth = 0) {
    if (dir.empty() || depth > 8) return;
    WIN32_FIND_DATAW fd;
    const HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (subfolders && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) scan(dir + L"\\" + name, true, out, depth + 1);
        } else if (audioFile(name)) {
            out.push_back(dir + L"\\" + name);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

inline std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

inline void copyText(char* dst, size_t cap, const std::string& s) {
    size_t n = (std::min)(s.size(), cap - 1);
    while (n > 0 && n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;  // not mid-character
    std::memcpy(dst, s.data(), n);
    dst[n] = 0;
}

struct Tags { std::wstring title, artist; };

// Title and artist from the file's own tags (the shell's property store reads ID3, Vorbis comments and MP4 atoms).
inline Tags readTags(const std::wstring& path) {
    Tags t;
    ComPtr<IPropertyStore> store;
    if (SUCCEEDED(SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_DEFAULT, IID_PPV_ARGS(&store)))) {
        PROPVARIANT v;
        PropVariantInit(&v);
        if (SUCCEEDED(store->GetValue(PKEY_Title, &v)) && v.vt == VT_LPWSTR && v.pwszVal) t.title = v.pwszVal;
        PropVariantClear(&v);
        if (SUCCEEDED(store->GetValue(PKEY_Music_Artist, &v))) {
            if (v.vt == VT_LPWSTR && v.pwszVal) t.artist = v.pwszVal;
            else if (v.vt == (VT_VECTOR | VT_LPWSTR) && v.calpwstr.cElems > 0) t.artist = v.calpwstr.pElems[0];
        }
        PropVariantClear(&v);
    }
    if (t.title.empty()) {
        const auto slash = path.find_last_of(L"\\/");
        t.title = path.substr(slash == std::wstring::npos ? 0 : slash + 1);
        const auto dot = t.title.find_last_of(L'.');
        if (dot != std::wstring::npos) t.title.resize(dot);
    }
    return t;
}

// Store a single current thumbnail per helper process.
inline std::wstring extractCover(const std::wstring& path) {
    ComPtr<IShellItemImageFactory> item;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item)))) return {};
    HBITMAP hbmp = nullptr;
    if (FAILED(item->GetImage(SIZE{256, 256}, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &hbmp)) || !hbmp) return {};
    std::wstring result;
    ComPtr<IWICImagingFactory> wic;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
        ComPtr<IWICBitmap> bmp;
        UINT w = 0, h = 0;
        if (SUCCEEDED(wic->CreateBitmapFromHBITMAP(hbmp, nullptr, WICBitmapUseAlpha, &bmp)) &&
            SUCCEEDED(bmp->GetSize(&w, &h)) && w && h && w <= 1024 && h <= 1024) {
            std::vector<uint8_t> px(size_t(w) * h * 4);
            if (SUCCEEDED(bmp->CopyPixels(nullptr, w * 4, (UINT)px.size(), px.data()))) {
                wchar_t tmp[MAX_PATH]{};
                const DWORD length = GetTempPathW(MAX_PATH, tmp);
                if (length && length < MAX_PATH) {
                    const std::wstring dir = std::wstring(tmp) + L"SpotifyRadio\\";
                    CreateDirectoryW(dir.c_str(), nullptr);
                    const std::wstring file = dir + L"cover-" + std::to_wstring(GetCurrentProcessId()) + L".png";
                    DeleteFileW(file.c_str());
                    {
                        ComPtr<IWICStream> stream;
                        ComPtr<IWICBitmapEncoder> enc;
                        ComPtr<IWICBitmapFrameEncode> frame;
                        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
                        if (SUCCEEDED(wic->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) &&
                            SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
                            SUCCEEDED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
                            SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
                            SUCCEEDED(frame->SetSize(w, h)) && SUCCEEDED(frame->SetPixelFormat(&fmt)) &&
                            SUCCEEDED(frame->WritePixels(h, w * 4, (UINT)px.size(), px.data())) &&
                            SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit()))
                            result = file;
                    }
                }
            }
        }
    }
    DeleteObject(hbmp);
    return result;
}

class Player {
public:
    ~Player() { stopAndJoin(); }

    // Folder and options; safe to call again when the INI changes (the playlist is rebuilt).
    void configure(const std::wstring& folder, bool shuffle, bool subfolders, bool cover = true) {
        std::lock_guard<std::mutex> g(m_);
        const auto full = absoluteFolder(folder);
        if (full == folder_ && shuffle == shuffle_ && subfolders == subfolders_ && cover == readCover_ && started_) return;
        folder_ = full; shuffle_ = shuffle; subfolders_ = subfolders;
        readCover_ = cover;
        ring_.clear();
        dirty_ = true;
        jump_ = 0; hasJump_ = true;  // new folder: start over with its first track
        ready_.notify_one();
    }

    void start() {
        if (started_) return;
        started_ = true;
        thread_ = std::thread([this] { run(); });
    }

    void command(LONG cmd) {
        std::lock_guard<std::mutex> g(m_);
        if (cmd & kPlay) { playing_ = true; ready_.notify_one(); }
        if (cmd & kPause) playing_ = false;
        if (cmd & (kNext | kPrev)) {
            if (!list_.empty() || dirty_) {
                ring_.clear();
                jump_ = (cmd & kNext) ? 1 : -1;
                hasJump_ = true;
                ++seekRevision_;
                ready_.notify_one();
            }
        }
    }

    // Up to `frames` stereo frames of music at 44.1 kHz. 0 while paused or when the decoder is behind.
    size_t read(short* out, size_t frames) {
        bool busy = false;
        return read(out, frames, busy, false);
    }

    size_t read(short* out, size_t frames, bool& busy, bool nonblocking = true) {
        busy = false;
        if (!playing_) return 0;
        std::unique_lock<std::mutex> g(m_, std::defer_lock);
        if (nonblocking) {
            if (!g.try_lock()) { busy = true; return 0; }
        } else g.lock();
        if (!playing_) return 0;
        const size_t n = (std::min)(frames, ring_.size() / 2);
        for (size_t i = 0; i < 2 * n; ++i) { out[i] = ring_.front(); ring_.pop_front(); }
        played_ += n;
        if (n) ready_.notify_one();
        return n;
    }

    void publish(Bridge& b) {
        std::string title, artist;
        std::wstring cover;
        long long dur;
        size_t count;
        uint64_t trackId;
        {
            std::lock_guard<std::mutex> g(m_);
            title = title_; artist = artist_; cover = cover_; dur = durMs_; count = list_.size(); trackId = trackId_;
        }
        InterlockedExchange(&b.tracks, static_cast<LONG>(count));
        InterlockedExchange(&b.status, count == 0 ? 0 : (playing_ ? 3 : 2));
        InterlockedExchange64(&b.posMs, static_cast<LONG64>(played_.load() * 1000 / 44100));
        InterlockedExchange64(&b.durMs, dur);
        InterlockedExchange64(&b.stamp, static_cast<LONG64>(GetTickCount64()));
        if (trackId != shownTrack_) {
            InterlockedIncrement(&b.serial);  // odd: being written
            MemoryBarrier();
            copyText(b.title, sizeof b.title, title);
            copyText(b.artist, sizeof b.artist, artist);
            wcsncpy_s(b.cover, cover.c_str(), _TRUNCATE);
            MemoryBarrier();
            InterlockedIncrement(&b.serial);
            shownTrack_ = trackId;
        }
    }

    // For the radio wheel's song lines.
    void current(std::string& title, std::string& artist) {
        std::lock_guard<std::mutex> g(m_);
        title = title_; artist = artist_;
    }

    bool playing() const { return playing_; }
    uint64_t seekRevision() const { return seekRevision_.load(std::memory_order_relaxed); }
    size_t trackCount() {
        std::lock_guard<std::mutex> g(m_);
        return list_.size();
    }

private:
    void stopAndJoin() {
        { std::lock_guard<std::mutex> g(m_); stop_ = true; }
        ready_.notify_one();
        if (thread_.joinable()) thread_.join();
    }

    void rebuild() {
        std::wstring folder;
        bool shuffle, sub;
        {
            std::lock_guard<std::mutex> g(m_);
            folder = folder_; shuffle = shuffle_; sub = subfolders_;
            dirty_ = false;
        }
        std::vector<std::wstring> files;
        scan(folder, sub, files);
        std::sort(files.begin(), files.end());
        if (shuffle) {
            std::random_device rd;
            std::shuffle(files.begin(), files.end(), std::mt19937(rd()));
        }
        std::lock_guard<std::mutex> g(m_);
        list_ = std::move(files);
        index_ = 0;
        if (list_.empty()) {
            ring_.clear();
            if (!cover_.empty()) DeleteFileW(cover_.c_str());
            cover_.clear();
            title_.clear();
            artist_.clear();
            durMs_ = 0;
            played_ = 0;
            ++trackId_;
        }
    }

    // Moves index_ for a skip. Previous restarts the track when more than 3 s in.
    void applyJump() {
        int jump;
        long long played;
        {
            std::lock_guard<std::mutex> g(m_);
            jump = jump_; hasJump_ = false; jump_ = 0;
            played = played_;
            if (jump == 0 || list_.empty()) return;
            ring_.clear();
            const long long n = static_cast<long long>(list_.size());
            if (jump < 0 && played <= 3 * 44100) index_ = static_cast<size_t>((static_cast<long long>(index_) + n - 1) % n);
            else if (jump > 0) index_ = static_cast<size_t>((static_cast<long long>(index_) + 1) % n);
        }
    }

    void run() {
        if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return;
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
            CoUninitialize();
            return;
        }
        size_t failures = 0;
        ComPtr<IMFSourceReader> prepared;
        while (!stop_) {
            if (dirty_) { prepared.Reset(); rebuild(); failures = 0; }
            std::wstring path;
            {
                std::lock_guard<std::mutex> g(m_);
                if (list_.empty()) path.clear(); else path = list_[index_ % list_.size()];
            }
            if (path.empty()) {
                std::unique_lock<std::mutex> lock(m_);
                ready_.wait(lock, [&] { return stop_.load() || dirty_.load(); });
                continue;
            }
            if (hasJump_) {
                // A skip that arrived while the decoder was between tracks.
                prepared.Reset();
                applyJump();
                std::lock_guard<std::mutex> g(m_);
                if (list_.empty()) continue;
                path = list_[index_ % list_.size()];
            }
            auto reader = prepared ? std::move(prepared) : openTrack(path);
            const bool ended = reader && playOne(path, *reader.Get());
            reader.Reset();
            if (stop_) break;
            if (dirty_) continue;
            if (hasJump_) { applyJump(); failures = 0; continue; }
            if (ended) {
                std::wstring next;
                {
                    std::lock_guard<std::mutex> g(m_);
                    next = list_[(index_ + 1) % list_.size()];
                }
                // Open only the upcoming reader while the outgoing PCM drains.
                prepared = openTrack(next);
                std::unique_lock<std::mutex> g(m_);
                ready_.wait(g, [&] { return ring_.empty() || stop_ || dirty_ || hasJump_; });
                if (stop_ || dirty_ || hasJump_) continue;
                index_ = (index_ + 1) % list_.size();
                failures = 0;
                continue;
            }
            std::printf("[folder] Windows could not decode: %ls\n", path.c_str());
            std::unique_lock<std::mutex> g(m_);
            if (dirty_ || hasJump_) continue;
            ring_.clear();
            if (!list_.empty()) index_ = (index_ + 1) % list_.size();
            if (++failures >= list_.size()) {
                const auto oldCover = std::move(cover_);
                cover_.clear(); title_.clear(); artist_.clear();
                durMs_ = 0; played_ = 0; playing_ = false;
                ++trackId_;
                g.unlock();
                if (!oldCover.empty()) DeleteFileW(oldCover.c_str());
                std::printf("[folder] No playable files. Check the folder or restart after replacing the files.\n");
                g.lock();
                ready_.wait(g, [&] { return stop_ || dirty_ || hasJump_ || playing_; });
                failures = 0;
            }
        }
        prepared.Reset();
        if (!cover_.empty()) DeleteFileW(cover_.c_str());
        MFShutdown();
        CoUninitialize();
    }

    static ComPtr<IMFSourceReader> openTrack(const std::wstring& path) {
        ComPtr<IMFAttributes> attrs;
        MFCreateAttributes(&attrs, 1);
        if (attrs) attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, FALSE);
        ComPtr<IMFSourceReader> reader;
        if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), attrs.Get(), &reader))) return {};
        reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE);
        ComPtr<IMFMediaType> want;
        if (FAILED(MFCreateMediaType(&want))) return {};
        want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        want->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        want->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 44100);
        want->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        want->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
        want->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 176400);
        if (FAILED(reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, want.Get()))) return {};
        return reader;
    }

    void publishTrack(const std::wstring& path, IMFSourceReader& reader) {
        long long dur = 0;
        PROPVARIANT pv;
        PropVariantInit(&pv);
        if (SUCCEEDED(reader.GetPresentationAttribute(static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION, &pv)) && pv.vt == VT_UI8)
            dur = static_cast<long long>(pv.uhVal.QuadPart / 10000);
        PropVariantClear(&pv);

        const Tags tags = readTags(path);
        if (stop_ || dirty_ || hasJump_) return;
        std::wstring cover = readCover_ ? extractCover(path) : std::wstring{};
        bool publish;
        {
            std::lock_guard<std::mutex> g(m_);
            publish = !stop_ && !dirty_ && !hasJump_;
            if (publish) {
                if (!cover_.empty() && cover_ != cover) DeleteFileW(cover_.c_str());
                title_ = utf8(tags.title); artist_ = utf8(tags.artist); cover_ = cover; durMs_ = dur;
                ++trackId_;
            }
        }
        if (!publish && !cover.empty()) DeleteFileW(cover.c_str());
    }

    // Prime audio ahead of shell properties. Existing PCM can play while the decoder reads tags and the optional cover.
    bool playOne(const std::wstring& path, IMFSourceReader& reader) {
        constexpr size_t ringCap = 2 * 33000;
        constexpr size_t metadataLead = 2 * 13230; // 300 ms decoded before optional cover work.
        size_t decoded = 0;
        bool published = false;
        played_ = 0;
        while (!stop_ && !dirty_ && !hasJump_) {
            DWORD flags = 0;
            ComPtr<IMFSample> sample;
            if (FAILED(reader.ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, nullptr, &sample))) return false;
            if (flags & MF_SOURCE_READERF_ERROR) return false;
            const bool end = (flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0;
            if (!sample) { if (end) break; continue; }
            ComPtr<IMFMediaBuffer> buf;
            if (FAILED(sample->ConvertToContiguousBuffer(&buf))) continue;
            BYTE* data = nullptr;
            DWORD len = 0;
            if (FAILED(buf->Lock(&data, nullptr, &len))) continue;
            const short* pcm = reinterpret_cast<const short*>(data);
            const size_t count = (len / sizeof(short)) & ~size_t(1);
            size_t done = 0;
            while (done < count) {
                std::unique_lock<std::mutex> lock(m_);
                ready_.wait(lock, [&] { return ring_.size() < ringCap || stop_ || dirty_ || hasJump_; });
                if (stop_ || dirty_ || hasJump_) break;
                const size_t take = (std::min)(ringCap - ring_.size(), count - done);
                ring_.insert(ring_.end(), pcm + done, pcm + done + take);
                done += take;
                if (!published) {
                    decoded += take;
                    // A single sample can fill the ring before its last frame is copied.
                    if (decoded >= metadataLead) {
                        lock.unlock();
                        publishTrack(path, reader);
                        published = true;
                    }
                }
            }
            buf->Unlock();
            if (end) break;
        }
        if (!published && decoded && !stop_ && !dirty_ && !hasJump_) publishTrack(path, reader);
        return decoded != 0;
    }

    std::mutex m_;
    std::condition_variable ready_;
    std::deque<short> ring_;
    std::vector<std::wstring> list_;
    size_t index_ = 0;
    std::wstring folder_;
    bool shuffle_ = true, subfolders_ = true;
    std::string title_, artist_;
    std::wstring cover_;
    long long durMs_ = 0;
    int jump_ = 0;
    std::atomic<bool> hasJump_{false}, dirty_{true}, stop_{false}, playing_{false};
    std::atomic<long long> played_{0};  // stereo frames the mixer has taken from the current track
    std::atomic<uint64_t> seekRevision_{0};
    bool started_ = false;
    std::thread thread_;
    std::atomic<bool> readCover_{true};
    uint64_t trackId_ = 0, shownTrack_ = 0;
};

}  // namespace folder_radio
