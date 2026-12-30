> # THIS MOD WAS MADE WITH AI
>
> **The code, research and documentation were written by Claude, an AI made by Anthropic,** with a person directing the work and playtesting the mod.
>
> It has been tested in the game, but not in every area or on every setup. It changes the game's code in memory while it runs. The full source is here if you want to check it before installing.

# ViS Ultrawide Mod

Removes the black bars at the sides of *Village in the Shade* on ultrawide screens. It shows more of the world instead of stretching the picture. It also adds two zoomed-out levels to the zoom key (one at 32:9) and brings your zoom level back after cutscenes. Tested at 21:9 and 32:9 on the Steam version, Ver. 1.33.

Settings, known limits and troubleshooting are in [ViSUltrawide_README.txt](dist/ViSUltrawide_README.txt), which is also in the release zip.

## Installation

1. Download `ViSUltrawide-<version>.zip` from the [latest release](https://github.com/bonsaimahogany-buhh/ViS-Ultrawide-Mod/releases/latest). The `-source` zip is only for people who want the code.
2. Close the game.
3. In Steam, right-click **Village in the Shade** and choose **Manage > Browse local files**.
4. Extract everything in the zip into that folder, next to `village.exe`. If a `winmm.dll` is already there, stop: it belongs to another mod.
5. Start the game and pick your screen's resolution in its settings.

The title and save screens keep their side bars on purpose, so load a save to see the difference.

**Other mods:** it works alongside the Canopy mod loader (tested with Bubble Canopy for 1.33). Individual Canopy mods haven't been tested.

**Updating:** close the game and extract the new zip over the old files. This resets `ViSUltrawide.ini`, so keep a copy if you've changed any settings.

Versions up to 0.3.4 were called ViS Widescreen Mod. When updating from one, delete every file starting with `ViSWidescreen` first, or the new version won't turn on.

**Uninstalling:** close the game and delete `winmm.dll` and every file starting with `ViSUltrawide` from the game folder. Keep `winmm.dll` if another `.asi` mod needs it. No game files are changed.

## Building

You need Visual Studio with the C++ tools, and these two downloads unpacked under `downloads\`. The source zip already includes SafetyHook, and the loader is only needed for installing and packaging.

| Download | Unpack to |
|---|---|
| `safetyhook-amalgamated-zydis.zip` from [SafetyHook v0.8.0](https://github.com/cursey/safetyhook/releases) | `downloads\safetyhook\safetyhook-amalgamated-zydis` |
| `Ultimate-ASI-Loader-NoPDB_x64.zip` from [Ultimate ASI Loader v10.1.4](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases) | `downloads\asiloader\Ultimate-ASI-Loader-NoPDB_x64` |

| Script | What it does |
|---|---|
| `build.bat` | Builds `build\ViSUltrawide.asi` |
| `install.ps1` | Copies the mod into the game folder; `-Uninstall` removes it. It finds the game through Steam; pass `-Game "<folder>"` if that fails |
| `package.ps1` | Builds the mod and makes the release and source zips in `release\` |
| `tools\` | Test launcher, stretch check and RenderDoc scripts used to study the game, and `effect_sweep\`, which switches on the game's screen effects to check that they reach both edges |

How the mod works, and what to do after a game update, is explained at the top of [src/dllmain.cpp](src/dllmain.cpp).

## Licence

Copyright (c) 2026 ViS Ultrawide Mod contributors. Licensed under the [GNU General Public License](LICENSE), version 3 or later, with an additional permission to combine the mod with *Village in the Shade* (see the top of [src/dllmain.cpp](src/dllmain.cpp)).

Anyone who shares the built mod must also make its source available, so publish both zips from `release\` together.

## Credits

Uses [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), [SafetyHook](https://github.com/cursey/safetyhook) and [Zydis](https://github.com/zyantific/zydis). Their licences are in [ViSUltrawide_THIRDPARTY.txt](dist/ViSUltrawide_THIRDPARTY.txt). This is an unofficial mod, not connected to Nippon Ichi Software or NIS America.
