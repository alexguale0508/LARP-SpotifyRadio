#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
deps="$(realpath "${DEPS:-..}")"
export WINEPREFIX="${WINEPREFIX:-$deps/winetest}" WINEDEBUG=-all
mkdir -p build
"$deps/toolchain/bin/x86_64-w64-mingw32-clang++" -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B \
    -std=c++17 -O1 -static tests/ActivationContract.cpp -o build/activation-test.exe \
    -lxaudio2_9 -lmmdevapi -lole32 -lruntimeobject -luuid
wine64 build/activation-test.exe
