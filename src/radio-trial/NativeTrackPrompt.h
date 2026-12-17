// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from SardineCat's in-game validated alpha.35 action glyphs.
#pragma once
#include <cstring>
#include <cstddef>
namespace native_track_prompt {
constexpr char line[] = "~INPUT_HUD_QUICK_SELECT_PREV_ITEM~ PREV                 ~INPUT_HUD_QUICK_SELECT_NEXT_ITEM~ NEXT\n";
template<std::size_t N> inline bool prepend(char (&text)[N], bool enabled) {
    if (!enabled || !text[0]) return false;
    constexpr auto prefix = sizeof(line)-1;
    const auto bytes = std::strlen(text);
    if (prefix >= N || bytes >= N-prefix) return false;
    std::memmove(text+prefix,text,bytes+1);
    std::memcpy(text,line,prefix);
    return true;
}
inline bool hasArtistSuffix(const char* title,const char* artist) {
    const auto t=std::strlen(title), a=std::strlen(artist);
    return a && t>a+3 && !std::memcmp(title+t-a-3," - ",3) && !std::strcmp(title+t-a,artist);
}
inline void separateArtist(char* title,const char* artist) {
    if(hasArtistSuffix(title,artist)) title[std::strlen(title)-std::strlen(artist)-3]=0;
}
}
