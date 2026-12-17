# 2.1.0-alpha.1 — development candidate

Based on beta commit 0f95af2b933a853eb26891811e661fdd2da1d237. No modifications to the beta branch or either main branch.

## Implemented source changes
- Experimental Windows Store Apple Music adapter, restricted to the expected executable/package identity and media-session family; no protected-audio bypass. Separate confirmed output settings and native station label.
- Common 0–200% Volume Booster, per-source master volume, optional first tune-in play and track popups; legacy YTMDesktop keys and Spatial.RadioVolume remain readable.
- Local playback defaults to start on first confirmed tune-in; headphone equip requests explicit play, confirmed removal follows the existing stable pause path.
- Reuse native controller/metadata/spatial paths and transaction-managed source artwork; matching Apple Music artwork generated from the existing YT Music tile during the Windows installer build.
- Version 2.1.0-alpha.1 in UI/diagnostics and numeric assembly 2.1.0.0.

## Build and validation
Double-click Build Installer.cmd. Apple Music artwork is generated automatically; the EXE embeds the private verified Node runtime. Windows build, artwork rendering, session matching, WASAPI capture, each source and receiver combination, control and route isolation, and source settings migrations still require testing. Apple Music may not expose protected content through loopback. Do not publish until validated. No FPS or compatibility guarantee.

## Steam Controller (experimental)
- Accept Valve Steam Controller trigger input from already-open host SDL3 gamepads (including the 2026 model where supported by the runtime). Recognize the Valve vendor and Steam Controller name; do not initialize SDL, open devices, modify mappings, pump events or distribute another SDL library.
- Reuse the existing native action tokens, trigger hysteresis, neutral arming, active-device selection and shared command debounce for all sources and receivers. Native glyphs follow LARP's prompt style; LT/RT Xbox-style glyphs match Steam Controller trigger positions. No separate Valve-branded icon movie or overlay is included.
- LARP's documented native 2026 controller setup requires compatible SDL3 (3.4.22 tested by LARP) and Steam/remappers closed. Steam Input XInput emulation uses the existing XInput path. Do not change global prompt settings automatically; choose Xbox in the runner if auto uses keyboard glyphs.
- Optional `[Controls] SteamControllerSdl=0` disables only the SDL observer. Logs identify the selected native Steam path without recording device identifiers. No additional background polling outside the existing selector gate.
- Verify native wireless/USB/Bluetooth as supported by the host, mixed-controller handoffs, hotplug, trigger hold/release, manual pause and all four radio sources. Actual Steam Controller hardware and Windows build tests remain pending.

Runtime setup reference: https://github.com/larpcity/larp/blob/main/docs/controls-and-input.md
