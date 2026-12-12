# Changelog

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
