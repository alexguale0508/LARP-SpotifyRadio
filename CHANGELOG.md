# 2.1.0-alpha.4 (development)

- Stamp native loader, spatial audio and metadata startup logs with the compiled semantic version, shared build ID and UTC build time. No playback changes.

- Performance and stability only: radial-only input uses the 50 ms game loop; native selector and touchpad timing remains unchanged. Share focus and pause checks, reduce duplicate SDL device discovery and avoid repeated media-session allocations.
- Retry failed desktop command bridge mapping instead of retaining an unusable handle. Recheck foreground before dispatching track/desktop commands.
- Add offline comparison of existing audio diagnostic intervals and synthetic regression tests; no runtime diagnostics format or end-user features added.
- Keep DSP, buffer sizes, route verification cadence and receiver ownership rules unchanged. Hardware benchmark and Windows build pending.

# 2.1.0-alpha.3 (development)

- Installer automatically configures native Sony/XInput compatibility and map touchpad mode; upgrades older launcher receipts and removes its owned settings during uninstall while preserving unrelated edits.

- Steam Input radial-menu media commands through configurable radio-only keys, without requiring SDL3 or changing the native DualSense backend. Reuse shared next/previous arbitration, local/desktop media transport, and Volume Booster.
- Native Valve SDL touchpads remain optional; avoid simultaneous Steam Input and native pad mappings. Windows hardware and build validation pending.

# 2.1.0-alpha.2 (development)

- Correct Sony swipe launcher configuration for newer runners supporting persistent user.ps1; retain legacy handling and conservative backup restoration. Add map-mode warnings and privacy-filtered track command diagnostics.

- Add Steam Deck detection and shared Sony/Valve swipe recognition for host-exposed SDL3 touchpads. Left pad by default; optional right or both. Independent Steam Controller and Deck gesture switches.
- Confirmed vehicle radio activation now requests explicit Play across desktop and local sources, even when the optional first-tune preference is disabled. Preserve manual pause while the same receiver remains active; rearm after verified power-off or station change.
- Add source-level vehicle activation and touchpad regression fixtures; retain existing peak limits, debounce and native glyph rendering.

# 2.1.0-alpha.1 (development)

- Experimental native Steam Controller trigger support through the host's existing SDL3 gamepads; reuse game-rendered LT/RT action glyphs with no new overlay or SDL dependency. Existing Steam Input XInput emulation remains supported.

- Experimental dedicated Apple Music source and separate verified output settings.
- Volume Booster (0–200%), first-tune autoplay and track popups generalized across sources; preserve legacy preferences and per-source gains.
- Native station and track labels, diagnostics and installer source controls updated. Windows verification is pending.

# 2.0.1-beta.1 (development)

- Pre-review cleanup: table-based Bluetooth CRC, consolidated live registry header read, bounded headphone session discovery with confirmed gameplay gating, and CRC corruption regression tests.

- Diagnostic reports now identify the compiled installer version and SHA-256 of the exporting EXE; no hardcoded legacy diagnostic version. Build-time regression checks prevent stale version strings.

- Request playback on confirmed headphone tune/equip, retain confirmed power-off pause and receiver handoff rules, and wake desktop transport on receiver changes.

- Final hot-path cleanup: back off disconnected controller polling, avoid redundant selector and native metadata work, cache repeated audio smoothing coefficients, preserve silent-block envelopes, and avoid ranking a single media session. Existing quality, buffering and control timing defaults remain unchanged.

- Add a root one-click installer builder with automatic provisioning and caching of the pinned, signed Windows x64 Node.js runtime. The resulting installer embeds Node.js and its license notices; end users need no separate runtime.

- Automatically configure Sony touchpad map mode during installation and update, with transactional backup, recovery and safe uninstall. The Windows installer build includes launcher regression checks.

- Port native controller action glyphs, trigger navigation and Sony swipe input from SardineCat alpha.35 into upstream v2.0.1. Windows/in-game integration validation pending. See [beta notes](docs/Release-v2.0.1-beta.1.md).

# Changelog

## 2.0.1

- Apply the source’s artwork with the runner closed and show Spotify Radio, YT Music Radio, or Local Music Radio in the native selector. Preserve shared artwork and verified original-resource backups.
- Keep YTMDesktop title and artist current with GSMTC events, bounded retry polling while tuned in, and a window-caption fallback. Spotify and local music retain their existing native metadata paths.
- Preserve playback when switching active receivers. Pause on confirmed power-off and resume only playback paused by the mod. Tuning away on headphones silences the mod without pausing the source.
- Require an open native selector, the custom station selected and highlighted, and game focus for direct X/B and J/L track changes.
- Apply portable radio Low, Medium, and Loud levels to spatial gain without restarting playback. Preserve the 35-meter exterior vehicle range.
- Remember validated runner and game folders, preserve preferences during loader migration, and remove the previous adapter’s own logs. Strengthen transaction recovery and update the bundled Node.js runtime.
- Validated Spotify, YTMDesktop, and Local Music in VODKA with both ViceHook and VISE.

## 2.0.0

### Added

- Spotify desktop, YTMDesktop and local-folder sources in one installer and radio station. Local playback uses Media Foundation, with shuffle, optional subfolders, tags and cover art where available.
- ViceHook and VISE adapters for the shared core, plus explicit loader selection and migration while preserving preferences.
- Native real-time title and artist refresh with the wheel open. The layout path accepts Spotify, local and YTMDesktop metadata.
- In-game headphones and AirPods, portable radios and compatible speakers with stereo or positional playback as appropriate. Portable radios support power control and three volume levels.
- Optional media card, independently configurable notifications and experimental playback shortcuts. Direct track navigation uses J/L or Square/X and Circle/B in the Spotify Radio wheel.
- New station artwork, installer palette, application icons and media-card artwork.

### Changed

- Unified gain, normalization, spatial attenuation and audio state handling across both loaders. The exterior default remains 35 m.
- Used event-driven WASAPI capture, MMCSS, adaptive buffering and a separate Windows media-session worker to reduce avoidable waits and dropouts.
- Improved runner detection, including the official renamed VODKA 0.5.2 executable, and transactional install, update and uninstall with shared resource ownership, verified backups and recovery.
- Kept the English/Spanish installer self-contained and added integrated audio routing, source controls and diagnostics.

### Known limitations

- In-game playback controls remain experimental. Inputs can be delayed or missed, and desktop control depends on the selected app reporting a compatible media session.
- Audio can briefly drop out or fail to start on some setups. YTMDesktop requires the desktop app and a separate inaudible output. Local format support depends on the installed Windows codecs.
- Native layouts are build-sensitive. Linux and Proton are outside the scope of this release.

## 1.1.3 pre-release

- Added the standalone English/Spanish graphical installer for install, update, audio setup, diagnostics and uninstall.
- Bundled a private Node.js runtime so the graphical installer could run without a separate Node.js installation.
- Preserved the original WKTT-based Spotify station, vehicle audio and spatial playback. [Tagged documentation](https://github.com/alexguale0508/LARP-SpotifyRadio/tree/v1.1.3-pre-release).

## 1.1.2 pre-release

- Recognized ViceHook in `mods` and `bin/mods`, including discovery by the metadata helper.
- Allowed audio setup and removal with ViceHook absent, and reported which runner or helper needed to close before making changes. [Tagged documentation](https://github.com/alexguale0508/LARP-SpotifyRadio/tree/v1.1.2-pre-release).

## 1.1.1 pre-release

- Verified station labels in Spanish, English, Italian and French.
- Improved Spotify dropout handling, ViceHook load order and Windows error 126 diagnostics.
- Refined GSMTC session selection and added a periodic metadata fallback. [Tagged documentation](https://github.com/alexguale0508/LARP-SpotifyRadio/tree/v1.1.1-pre-release).

## 1.1.0 pre-release

- Introduced the Spotify Radio station in the WKTT slot, with Spotify desktop capture, in-cabin stereo, exterior positioning, and a configurable installation. [Tagged documentation](https://github.com/alexguale0508/LARP-SpotifyRadio/tree/v1.1.0-pre-release).
