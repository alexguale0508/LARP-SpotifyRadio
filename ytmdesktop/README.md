# YouTube Music Radio for LARP

Experimental Windows x64 alternative to Spotify Radio, based on the 1.2.0-alpha.12 YTMDesktop build. It uses the same WKTT slot. **Do not install both mods together.** Use the installed variant's own uninstaller before switching. The existing Spotify installer is not aware of this variant.

The plugin connects to [YTMDesktop](https://github.com/ytmdesktop/ytmdesktop) via Windows media sessions and local process audio capture. No browser integration, account credentials or companion server are required. Audio routing is manual. The metadata helper can fall back to the window title, but Play on tune-in needs an existing Windows media session with Play enabled.

## Build on Windows

Use an x64 Visual Studio Developer Command Prompt with Desktop C++ tools, a recent Windows SDK including Windows.winmd, .NET Framework 4.8 and Roslyn. From the repository root:

```bat
cd ytmdesktop
build.cmd
installer\build.cmd
```

The first script builds the plugin and helpers and runs their self-tests. The second embeds them and the station art in `build\YTMusicRadioSetup.exe`. No game files or executables are distributed in this directory. The pre-generated artwork is included so Windows builds do not need Node.js.

## Use

1. Start with a working LARP and ViceHook installation on Windows 11 x64. The mod targets the same Xbox Series 1.0.2.1 game build as the parent project. Close LARP before installation or changes.
2. Run the built installer, select the LARP folder, and choose the game root containing `data` if using the custom icon. The installer remembers the LARP folder under `%LOCALAPPDATA%\YTMusicRadio\last-larp.txt`.
3. Select **Install radio**. The optional station artwork checks and backs up the stock UI archive. Keep the backup and artwork receipt. To avoid archive changes, disable the icon before installation.
4. Play a song in YTMDesktop. Under **Audio check**, open the Windows volume mixer. Send only YTMDesktop to an active, inaudible, non-default output. Keep it unmuted. Leave normal headphones or speakers as the Windows default.
5. Choose **Confirm and test** only if the direct audio is inaudible. Listen for a seven-second left-to-right preview. The volume slider changes the master gain from 0% to 200% (100% default). Save before launching LARP.
6. Tune into WKTT. With automatic playback enabled, a paused YTMDesktop session should resume once when tuned in. The held-open selector uses combined title and artist where a separate artist field is unavailable. Pop-ups are optional.

Use **Maintenance** to export diagnostics, restore the icon or uninstall. Uninstall keeps local preferences and logs. Restore the Windows output assignment manually if needed. Close the game and restore managed artwork before another UI mod or game update. Do not force an unrecognized archive.

## Developer checks

Run commands from this directory. The portable display fixture uses g++ and Bash. It models cached labels, not a running game.

```sh
bash tests/refresh.sh
```

For the optional Linux cross-build, set DEPS to an absolute directory containing [LLVM-MinGW UCRT](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261202) as `toolchain`, and unpack the following NuGet packages in lowercase package-ID subdirectories without versions: [Microsoft.Net.Compilers 3.11.0](https://www.nuget.org/packages/Microsoft.Net.Compilers/3.11.0), [Microsoft.NETFramework.ReferenceAssemblies.net48 1.0.3](https://www.nuget.org/packages/Microsoft.NETFramework.ReferenceAssemblies.net48/1.0.3), [Microsoft.Windows.SDK.CPP 10.0.22621.2428](https://www.nuget.org/packages/Microsoft.Windows.SDK.CPP/10.0.22621.2428), [System.Runtime.WindowsRuntime 4.7.0](https://www.nuget.org/packages/System.Runtime.WindowsRuntime/4.7.0). Include the toolchain's runtime license in any binary distribution.

The following checks use Mono with mcs, Wine, Xvfb, Node.js and sharp 0.35.4. The artwork script regenerates the PNG, ICO and tile from the original SVG using the shared WKTT encoder.

```sh
bash cross-build.sh
bash installer/build.sh
mono build/mods/YTMusicRadioMetadata.exe --self-test
bash tests/activation.sh
npm install --no-save --no-package-lock sharp@0.35.4
node installer/art/build.mjs
node installer/tests/run.mjs
(cd installer && mcs -r:System.Windows.Forms -r:System.Drawing tests/Release.cs -out:../build/ReleaseTest.exe && xvfb-run -a mono ../build/ReleaseTest.exe ../build/YTMusicRadioSetup.exe)
```

The installer tests use synthetic archives. Confirm real playback, title changes while holding the selector open, pause/resume, and artwork restoration in a supported game installation before release.

## License

Modified from [Alex Guale Muñoz's Spotify Radio](https://github.com/alexguale0508/LARP-SpotifyRadio/tree/daf83cda070e458b1bbc59a2a01f267da7ab3aec) on 2026-12-11. Changes include player integration, audio controls, metadata refresh, station art, setup, build scripts and tests. [GPL-3.0-or-later](../LICENSE). Unofficial and not affiliated with YouTube or YTMDesktop.
