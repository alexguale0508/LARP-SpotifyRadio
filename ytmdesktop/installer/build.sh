#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
inputs=()
for name in YTMusicSpatialAudio.exe YTMusicRadioMetadata.exe zYTMusicRadioTrial.dll YTMusicRadio.ini 'Configure Audio.cmd'; do
    inputs+=("-resource:../build/mods/$name,$name")
done
flags=(-platform:x64 -optimize+ -warnaserror+ -target:winexe -resource:art/station.png,station.png -resource:art/station.tile,station.tile -win32icon:art/station.ico)
if [[ "$*" == preview ]]; then
    mcs -r:System.Windows.Forms -r:System.Drawing "${flags[@]}" "${inputs[@]}" -define:PREVIEW -out:../build/Preview.exe Engine.cs Artwork.cs Setup.cs
    cd ../build
    xvfb-run -a mono Preview.exe
else
    compiler="${DEPS:-../..}/microsoft.net.compilers/tools/csc.exe"
    fx="${DEPS:-../..}/microsoft.netframework.referenceassemblies.net48/build/.NETFramework/v4.8"
    mono "$compiler" -nologo -noconfig -nostdlib -r:"$fx/mscorlib.dll" -r:"$fx/System.dll" -r:"$fx/System.Core.dll" -r:"$fx/System.Drawing.dll" -r:"$fx/System.Windows.Forms.dll" "${flags[@]}" "${inputs[@]}" -win32manifest:Setup.manifest -out:../build/YTMusicRadioSetup.exe Engine.cs Artwork.cs Setup.cs
fi
