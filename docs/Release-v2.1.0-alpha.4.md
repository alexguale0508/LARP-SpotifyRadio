# 2.1.0-alpha.4 — Performance & Stability Update

Based on alpha.3 commit 1412b340a213b7cbeaa50d9b700208545e9a9e76. No new user-facing features or settings. See [alpha.3](Release-v2.1.0-alpha.3.md) for controller setup.

## Changes

- Radial-only track input uses the existing 50 ms outer game loop; selectors and eligible physical touchpads retain 12 ms sampling. Keep the documented Steam Input 100–150 ms key hold (very short pulses may be missed).
- Share a foreground snapshot and pause/bridge eligibility checks within each input sample. Recheck focus before native track or desktop auxiliary command dispatch. Keep existing trigger thresholds, gesture timing, receiver checks and debounce.
- Avoid repeated SDL name-to-button enum lookups and redundant recognition of already validated gamepads during discovery. Preserve hot-plug detection and capability refresh.
- Replace temporary unique-session LINQ arrays with early-exit enumeration; reuse the metadata candidate list and format inventory text only when it changes. Keep ambiguity refusal, window-caption fallback, current-session ranking, event subscriptions and refresh delays.
- Release an unsuccessful desktop bridge mapping handle so future input can retry mapping.
- Keep routing safety verification at 150 ms, including full endpoint/session checks. No changes to PCM math, sample rate, normalization, buffer sizes, audio thread priority, or compiler floating-point settings. No new user-visible diagnostics fields.

## Repeatable Windows A/B benchmark

Build the exact alpha.3 baseline and alpha.4 on the same Windows PC with the same compiler/SDK and verified Node runtime. Do not use older published executables. Close the runner between installs. Keep LARP version, source, track/playlist, volume, routing, controller, graphics settings and background workload fixed. Run each scenario three times in alternating version order. Use at least 60 seconds after 10 seconds of warm-up; two minutes is preferable.

Record separate scenarios: idle/tuned-away, vehicle music, headphones with radial-only input, native controller swipes, and local music if relevant. Exercise retune, app restart, pause/resume and endpoint changes separately as functional tests. For a clean numeric comparison, avoid route changes and helper restarts within a recording. Save the full `SpotifySpatialAudio.log` from the active mods directory before switching builds. Record version and SHA-256 from installer diagnostics; do not assume the log identifies its own build.

Run from the source root with the verified Node runtime (or an installed compatible Node):

```cmd
node tools/compare-audio-diagnostics.mjs alpha3.log alpha4.log
```

The script uses complete reported intervals after a 10 s warm-up, bounded by the shorter recording. It reports duration-weighted helper CPU percentage of one logical core, worst processing/route/loop times, dropped frames, underruns, errors, and normalized counts per minute. Zero baseline means percentage change is undefined; zero route time means no recorded scan. It rejects malformed, truncated or reset-clock captures, and requires at least 30 seconds of complete intervals. Results are only comparable across matched workloads. CPU readings are approximate due to the original diagnostic report timing/rounding. Route-abort counts cover the full supplied logs. For game/metadata CPU, measure those processes separately using Windows Performance Recorder or Task Manager.

The existing diagnostics log does not measure input-to-command latency. Validate actual radial/trigger/swipe behavior and the original audio quality by listening, including short pulses, focus loss, menus, controller changes, metadata fallback, and receiver power cycling. Reject regressions in audio errors, dropped frames, underruns, routing safety or playback controls. Do not claim a performance gain until measured.

`node tools/compare-audio-diagnostics.mjs --self-test` exercises synthetic diagnostic fixtures. The installer builder runs this test as part of the existing checks.

Windows compilation and hardware measurements are pending; no published binary.
