# Deus Ex: Human Revolution Fixes

Fixes for Deus Ex: Human Revolution - Director's Cut (Steam):

- **Stutter fix:** the game waits with `Sleep(1)` but never asks Windows for a precise timer, so a 1 ms wait can take up to 15.6 ms. This sets a 0.5 ms timer for the game.
- **Separate FOV** for the world and for your arms and weapon.

## Install

1. Download the zip from [Releases](../../releases).
2. Extract `version.dll` and `FOVMod.ini` next to `DXHRDC.exe`.
3. Optional: if it still stutters, run the game once, close it, then open `AllowJobStealing-off.reg`. This turns off a threading option that some players report causes stutter. `AllowJobStealing-on.reg` restores the default.

To uninstall, delete `version.dll` and `FOVMod.ini`.

## Settings

Edit `FOVMod.ini`, or use the keys in game:

| Setting | Range | Keys |
|---|---|---|
| `WorldFOV` | 50-130 (0 = in-game slider) | Home / End |
| `ViewmodelFOV` | 40-120 | PageUp / PageDown |
| `TimerFix` | 1 = on, 0 = off (needs a restart) | |

Aiming and cutscenes keep the game's original FOV.

## Build

Needs Visual Studio C++ Build Tools. Edit the `vcvarsall.bat` path in `build.bat`, then run it.
