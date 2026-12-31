# DXHR FOV Mod

Separate world and viewmodel (arms and weapon) FOV for Deus Ex: Human Revolution - Director's Cut (Steam).

## Install

1. Download the zip from [Releases](../../releases).
2. Extract `version.dll` and `FOVMod.ini` next to `DXHRDC.exe`.

To uninstall, delete both files.

## Settings

Edit `FOVMod.ini`, or use the keys in game:

| Setting | Range | Keys |
|---|---|---|
| `WorldFOV` | 50-130 (0 = in-game slider) | Home / End |
| `ViewmodelFOV` | 40-120 | PageUp / PageDown |

Aiming and cutscenes keep the game's original FOV.

## Build

Needs Visual Studio C++ Build Tools. Edit the `vcvarsall.bat` path in `build.bat`, then run it.
