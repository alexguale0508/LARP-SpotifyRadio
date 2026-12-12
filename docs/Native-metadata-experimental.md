# Experimental native title and artist backend

This document describes an opt-in experimental backend named `NativeQuery`. It obtains the current coherent title/artist pair from the existing source bridge and answers the game's native song and artist label queries with generated text labels. It does not inject PCM, use XAPU, or replace the spatial audio path. The packaged candidate now defaults to `LayoutRefresh`, the SardineCat-inspired layout-pass mechanism described in `PR5-sardinecat-integration.md`.

Set `[Compatibility] MetadataBackend=NativeQuery` to opt into the separate query experiment. The packaged INI uses `LayoutRefresh`. If the Spotify wheel opens but a matching native query and custom text-label resolution are not both observed, the plugin disables native label substitution and switches to the layout-pass writer for that game session. The two title/artist writers are mutually exclusive. Both modes retain the station identity hook; in NativeQuery mode that hook does not write title or artist.

## Executable and ABI gate

The native query backend is currently verified only against the local VODKA game executable inspected for this build:

- File: `game_scarlett_master.exe`
- SHA-256: `E95020B2FA4A721DB3DF59FDECF75621730AC559D8835252F6C3B658D5A08993`
- PE: AMD64, preferred image base `0x140000000`, `SizeOfImage=0x0B06D000`
- Song query RVA `0x4C0BBD0`; artist query RVA `0x4C0BD00`; text dictionary lookup RVA `0x4FFE10`
- The two query entries and resolver are checked against their complete expected prologues. Their caller sites are checked for the 16-byte entity argument passed by address in RCX, the relative call target, and the 32-bit label return consumed by the game.

The resolver observer is installed only after those static checks pass. It calls the original resolver first, then validates a real returned text object at runtime: readable object, vtable inside the game image, executable vtable method, readable text storage, and a consistent UTF-8 or UTF-16 sample. Only after that validation are the song and artist hooks installed. A mismatch leaves the native metadata writer disabled. No hook is installed based solely on a game version number.

The entity is additionally matched against the vehicle receiver currently verified as Spotify Radio. A query from another entity returns the game's original label. If this runtime identity does not match the game’s query entity, the experiment should remain disabled; do not broaden it to every station.

## Test status

Static code-signature and ABI checks were inspected against the executable above. The dynamic text-object check and metadata changes have not been verified in a live game session by this build. VISE/VODKA is the first manual target. ViceHook is a separate follow-up validation; the same module code compiles for its adapter, but runtime compatibility is not claimed until tested.

## Technical references and credits

This backend is an independent implementation. No source files or binaries from the projects below are incorporated.

- **gcardoso93** — upstream title/artist support and fixes in the GTA6 Custom Radio Station project: [contributions to the project](https://github.com/kunaiss/GTA-6-Custom-Radio-Station/commits/v1.6.0/?author=gcardoso93) · [project](https://github.com/kunaiss/GTA-6-Custom-Radio-Station/tree/v1.6.0).
- **kunaiss** — GTA6 Custom Radio Station PC/VISE port and v1.6.0 implementation used for static technical comparison: [project at v1.6.0](https://github.com/kunaiss/GTA-6-Custom-Radio-Station/tree/v1.6.0).
- **mastersword64** — original GTA6-FM concept and radio-wheel/music-player work acknowledged by the upstream project: [GTA6-FM project](https://github.com/mastersword64/GTA6-FM) · [upstream acknowledgements](https://github.com/kunaiss/GTA-6-Custom-Radio-Station/tree/v1.6.0).

The upstream repository describes its project as educational/personal use and has no permissive license notice at the referenced tag. This integration therefore uses the code only as a behavioral reference; no upstream code or assets were copied.
