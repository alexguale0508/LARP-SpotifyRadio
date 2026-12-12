#!/usr/bin/env bash
# Linux build. See README.md for the compiler and reference packages.
set -eu
cd "$(dirname "$0")"
deps="${DEPS:-..}"
prefix="$deps/toolchain/bin/x86_64-w64-mingw32"
flags=(-D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -std=c++17 -O2 -static -s)
mkdir -p build/mods
cp config/YTMusicRadio.ini build/mods/
cp 'Configure Audio.cmd' build/mods/
if [[ ${1:-all} == all || $1 == plugin ]]; then
    "$prefix-dlltool" -d src/radio-trial/ViceHook.def -l build/ViceHook.lib
    "$prefix-clang++" "${flags[@]}" -shared src/radio-trial/RadioTrial.cpp build/ViceHook.lib -o build/mods/zYTMusicRadioTrial.dll
fi
if [[ ${1:-all} == all || $1 == audio ]]; then
    "$prefix-clang++" "${flags[@]}" -mwindows src/spatial-radio/SpatialAudio.cpp -o build/mods/YTMusicSpatialAudio.exe -lxaudio2_9 -lmmdevapi -lole32 -lruntimeobject -luuid
fi
if [[ ${1:-all} == all || $1 == metadata ]]; then
    fx="$deps/microsoft.netframework.referenceassemblies.net48/build/.NETFramework/v4.8"
    win="$deps/microsoft.windows.sdk.cpp/c/UnionMetadata/10.0.22621.0"
    mono "$deps/microsoft.net.compilers/tools/csc.exe" -nologo -noconfig -nostdlib -target:winexe -platform:x64 -optimize+ -warnaserror \
        -r:"$fx/mscorlib.dll" -r:"$fx/System.dll" -r:"$fx/System.Core.dll" -r:"$fx/Facades/System.Runtime.dll" \
        -r:"$fx/Facades/System.Runtime.InteropServices.WindowsRuntime.dll" -r:"$fx/Facades/System.Threading.Tasks.dll" \
        -r:"$deps/system.runtime.windowsruntime/ref/netstandard1.0/System.Runtime.WindowsRuntime.dll" \
        -r:"$win/Windows.winmd" \
        -out:build/mods/YTMusicRadioMetadata.exe src/radio-trial/RadioDesktop.cs
fi
