# Runtime log identity

Build through `Build Installer.cmd` (or the root `build.cmd`). The build generates a fresh random 32-character build ID and UTC timestamp, using the semantic version from Brand.cs. All native and managed radio components compiled by that invocation share this ID.

The first line of `SpotifySpatialAudio.log` and `SpotifyRadioDesktop.log`, and a startup entry in the loader log (ViceHook.log or VISE host log), identify the component, version, buildId and builtUtc.

Example (illustrative, not an actual build):
```text
[radio-build] component=spatial version=2.1.0-alpha.4 buildId=0123456789abcdef0123456789abcdef builtUtc=2026-12-16T00:00:00Z
```

Compare buildId across the three active components to check that they were built together. A build ID is an invocation identifier, not a binary hash or source commit; the existing installer diagnostic SHA-256 remains the exact installer fingerprint. Save original full logs; their startup headers apply to all capture sessions in the file. Old logs cannot be retroactively identified. The offline benchmark tool still expects separate uninterrupted capture intervals for comparison. These startup-only writes do not change polling, audio processing or gameplay.

The original alpha.3 benchmark source is preserved. An identified alpha.3 benchmark variant is available on benchmark/2.1.0-alpha.3-identified.
