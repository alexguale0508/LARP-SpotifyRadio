# 2.1.0-alpha.2 — development candidate

Based on alpha.1 commit 210f6c151eaad7d3879fbae895b7381796b562ec. Both alpha.1 and beta.1 are preserved.

## Changes

- Steam Controller and Steam Deck: use normalized finger data from the host's already-open SDL3 gamepads and the shared Sony swipe recognizer. Swipe left for next, right for previous. The left pad is selected by default; right and both are optional. No SDL initialization, new dependency, device output writes, or global input remapping.
- Confirmed vehicle radio activation requests Play irrespective of the optional first-tune preference. A stable off or other-station reading rearms the activation; temporary tuner gaps do not. The existing event wakes the desktop helper immediately, with a bounded two-second session/control availability window. One play attempt per event, not a repeated playback override. Local playback follows the same activation flag.
- Existing headphone equip and power-off handling, pause-menu ownership rules and Volume Booster settings remain.
- Version and diagnostics identify alpha.2 via Brand.Version; the existing installer fingerprint remains.

## Settings

```ini
[Controls]
TouchpadSwipes=1
SteamControllerSdl=1
SteamTouchpadSwipes=1
SteamDeckTouchpadSwipes=1
SteamTouchpadMode=0
```

Mode 0 is left, 1 right, 2 both. Missing keys in old INIs use these defaults. Sony continues to require LARP_DS_TOUCHPAD=map; Valve gestures do not. The right pad is not remapped. The mod cannot prevent game actions that the runner or Steam Input assigns to the selected pad. Click rejection uses mapped click buttons where the SDL driver exposes them.

## Compatibility and verification

The Windows Steam Deck built-in controller and Steam Controller require a host driver exposing two correctly ordered touchpads and readable finger coordinates. SDL3 API availability alone does not guarantee the driver exposes them; older Steam Controller drivers may report zero touchpads. No raw HID fallback or SteamOS/Proton support is claimed. The existing XInput path cannot recover physical touch coordinates from a virtual Xbox device. See SDL issue https://github.com/libsdl-org/SDL/issues/15359 and SDL_GetGamepadTouchpadFinger documentation.

Build using the existing Build Installer.cmd. Test actual Valve hardware, pad assignment/clicks, game input conflicts, Sony regressions, native glyphs, all four sources, receiver power cycles, YTMDesktop session discovery, pause/retune and manual pause. Windows compilation and integrated gameplay testing are required before a release or pull request. No binary is provided by this commit.

## Sony headphone swipe corrective update

Newer launchers replace bin/launch.ps1 and clear inherited LARP variables. When the launcher contains a recognized persistent user.ps1 hook, setup uses that file instead, preserving existing settings and managing backups/restoration transactionally. Older simple launchers retain the previous path. Ambiguous cleanup, modified files or unsupported syntax require manual review. Fully restart the runner after installation; setting map in the already-running process is not supported. The game retains map pan/pinch while its gameplay swipe-to-D-pad mapping is disabled. Third-party remappers may still send native D-pad inputs.

Diagnostics include detected map-mode status, accepted Sony/Valve gestures, station-change rejections and media transport acceptance. No raw HID reports or song titles are added. Hardware reproduction and Windows installer tests remain pending.
