# 2.1.0-alpha.3 — Steam Input radial compatibility

Based on alpha.2 commit 63ba323e4c894a47444b0df5d25fd8dc60654ba8. No changes to earlier branches.

## Preserve native Sony features

LarpCity currently selects its native HID/XInput backend or SDL at startup. SDL does not preserve the native Sony adaptive trigger and lightbar outputs. See https://git.larpcity.xyz/larpcity/larp/src/branch/main/docs/controls-and-input.md and the runner's README. Keep SDL3.dll out of the runner's lookup paths, use the normal Sony HID backend, and enable Steam Input for the Valve controller only. The documented LARP_DUALSENSE=1 option permits native Sony HID while an XInput pad is present; the radio installer now automatically manages this and LARP_DS_TOUCHPAD=map in user.ps1 when the runner exposes its supported hook. It uses transaction-owned backups and restores original settings on uninstall. Older simple launchers use the verified launcher path; ambiguous scripts are preserved with a warning. No manual PowerShell editing is required for supported launchers. Avoid Steam Input remapping Sony controllers. Simultaneous operation and native glyph selection require testing.

## Radial menu

Add LARP to Steam as a non-Steam game (launch using the normal configured runner path); Steam must recognize the running game and apply its controller layout. Edit Layout > Virtual Menus > create a Radial Menu, assign it to the left trackpad. Right trackpad retains the user's existing gameplay behavior. Use click or button release activation, no turbo, toggle or repeating commands. Keep each key pressed for approximately 100–150 ms (Fire End Delay if necessary). Center is unassigned. Num Lock on.

| Action | Steam Input keyboard command |
|---|---|
| Previous track | Numpad 1 |
| Next track | Numpad 3 |
| Play/pause | Numpad 2 |
| Volume Booster +5% | Numpad Multiply |
| Volume Booster -5% | Numpad Divide |

These keys were chosen to avoid the documented classic game mappings, including camera, vehicle controls and common flight keypad keys. Check custom and alternate bindings; change the radio INI and Steam layout together if needed. Real Windows multimedia keys can be bound directly for desktop apps, but Windows chooses the active session and they cannot reliably target the local player or the mod's volume booster. Do not bind both to the same menu action. No system-wide media key hook.

The INI defaults apply to upgrades without the new keys. Set SteamRadialKeys=0 to disable the radial path. Optional native SteamTouchpadSwipes / SteamDeckTouchpadSwipes should be disabled when using Steam Input radial menus on the same device. Native Sony swipes remain separate.

The mod routes only foreground, active radio playback commands; held keys do not repeat, a neutral sample rearms, and conflicting directions cancel. Next/previous shares the selector/swipe command gate and debounce. Auxiliary commands use the existing local/desktop playback and gain paths. No new SDL dependency, game executable edits, global remapping, or automated Steam configuration.

## Validation

Build Installer.cmd on Windows. Test Steam Input layout delivery (including overlay focus and key hold times), all four sources, headphones/vehicle/portable, native Sony effects, pause/focus/receiver loss, held or simultaneous keys, volume limits, native triggers and swipe regressions. Steam Deck SteamOS/Proton remains unverified. No published binary or release.
