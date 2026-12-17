# Spotify Radio v2.0.1-beta.1 — development candidate

Base: upstream v2.0.1 main commit 164c490f608a13cc44b1294089eb80f3d3ae4237. Port of the native action glyph, trigger and Sony touchpad work validated in SardineCat's standalone alpha.35 on ViceHook; SardineCat subsequently confirmed Sony and Xbox controller hardware validation for the standalone baseline. This integration is **not yet Windows-built or in-game validated**. The original upstream Spotify, YTMDesktop, local playback, VISE and ViceHook paths remain intact; each combination needs independent testing.

## Changes
- Native previous/next item action tokens rendered by the game in the existing LayoutRefresh song field. No external glyph overlay. Existing metadata remains intact if the line will not fit.
- L2/LT previous, R2/RT next in the open custom-station selector. Existing configurable J/L and X/B buttons remain available. Stable release, threshold hysteresis, and shared command debounce.
- Sony-only read-only HID swipes: left next, right previous. Requires the runner environment variable `LARP_DS_TOUCHPAD=map` to prevent the runner's own D-pad emulation. The installer automatically configures the selected runner's `bin/launch.ps1` on install/update when a safe edit is possible. It preserves existing map settings, backs up original bytes as `launch.ps1.spotify-radio-touchpad-original`, and restores only when the launcher and backup still match the recorded hashes. Missing, signed, ambiguous or changed launchers are left untouched with a diagnostic message.
- Portable receiver support in the existing selector/command loop; no replacement of source or loader ABI.
- Existing installer preferences and resource ownership are preserved. Numeric Windows assembly version remains 2.0.1.0, informational version becomes 2.0.1-beta.1.

## Build
Double-click `Build Installer.cmd` in the source root on Windows with Visual Studio x64 tools and the Windows SDK. The builder automatically obtains and validates the pinned Node.js runtime, caching it at `installer/third-party/runtime/node.exe`; a verified copy placed there works offline. A verified existing Downloads copy may also be reused. The installer embeds the runtime and license, so distribute only `installer/dist/SpotifyRadioSetup.exe`. No system-wide Node install or manual PowerShell command is required. Do not reuse preserved release binaries for this beta. The build runs the Windows launcher parser and transaction regression fixture before packaging, and embeds the launcher helper in the executable.

## Test before opening a PR
Test native visual rendering and actual navigation on all three receiver types, all three sources, both loaders and supported controller families. Check map, focus, pause, radio off, other stations, long titles, keyboard and simultaneous inputs, held triggers and device changes. Check update/uninstall from stock v2.0.1. The standalone alpha.35 test is evidence for the token format, not certification of this port.

The game resolves the action tokens to artwork; no new proprietary game files or binaries are included. Retain all original credits and licenses.

## Cleanup pass
- Reuse the XInput sample for legacy selector buttons.
- Native tuner query only on an actual command; short input polling only while a selector or eligible swipe session is active.
- No idle HID enumeration; clear gesture state on eligibility and receiver transitions.
- Bounded block reads for registry discovery, retaining per-candidate live validation; shared title composition before/after layout.
- No benchmark claims: Windows profiling and cross-loader validation remain required.

## Final runtime optimization pass
- Connected controller sampling and all input thresholds are unchanged. Failed XInput/WinMM device polls are backed off for one second; hot-plug discovery remains enabled.
- Reuse Sony capability results and button-only fallback; avoid allocating a new interface-detail buffer per discovered device. Gameplay uses fast swipe polling only when a Sony HID handle exists.
- Keep the existing 50 ms gameplay update, 12 ms active input sampling and 180 ms command debounce. Avoid redundant focus and selector queries when input is inactive.
- Avoid registry recovery for the artist when the title is unresolved. Already-matching metadata fields skip the write/revalidation path; changed fields retain the live identity checks. Post-layout verification remains.
- Cache smoothing coefficients for repeated PCM packet sizes; skip mixing only on true silent blocks with zero filter state, while advancing the original gain/cabin envelopes. Skip RMS accumulation when normalization is disabled; peak limiting remains. Sample rate, fade constants, buffer sizes and spatial settings are unchanged.
- Single matching media session bypasses sorting and ranking calls; ambiguous-session selection and metadata refresh intervals remain unchanged.
- Added regression coverage for retry timing and exact cached coefficients. Windows build, real-world CPU/frame-time/audio measurements and integrated game testing are still required.

## Pre-review cleanup
- Use a compile-time CRC-32 table for Bluetooth Sony reports, with an independent bitwise regression oracle and corruption rejection.
- Read adjacent registry count and pointer in one checked memory read, retaining per-widget identity validation.
- Headphone equip requests wait for confirmed gameplay and an unambiguous media session for up to two seconds; at most one explicit play attempt. Confirmed power-off retains the existing stable-stop guard.
- Diagnostic exports identify the compiled installer version and exact EXE SHA-256. One-click builder provisions the verified Node runtime automatically and embeds it in the EXE.
- Standalone alpha.35 hardware validation is not an integrated beta certification. Windows build/self-tests, actual equip/remove behavior, both loaders and all sources require confirmation before merge. No measured FPS or CPU gain is claimed.
