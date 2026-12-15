# Iceborn Buff Tracker

[![Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/imkyril)

Follow the local hunter?s equipped tools, consumables, Hunting Horn songs, Coral Orchestra and other timed effects. In Core dev.21 and later, open Effects to adjust scale, Normal or Minimal layout, and placement.

![Rocksteady Mantle recharging while Temporal Mantle and Might Seed are active. HUD preview with sample data.](assets/readme/hud-detail.png)

**0.1.0-dev.2 — DX11/DX12 beta.** Each Iceborn Buff Tracker ZIP includes [Iceborn Suite Core](https://github.com/EnzoAlzueta/IcebornSuiteCore) dev.24 and can be installed on its own. [GitHub releases](https://github.com/EnzoAlzueta/IcebornBuffTracker/releases).

[Install](#install) · [Controls](#default-controls) · [Language](#language) · [Validation](#validation) · [Build](#build-and-contribute)

## Features

- Read whole-second countdowns in minutes and seconds.
- Distinguish an active mantle from one that is recharging.
- Track equipped tools, consumables, songs, Palico effects and timed skills in active quests and the Guiding Lands.

## Install

Close the game. From Steam, choose **Manage → Browse local files**. Extract one ZIP into the folder containing `MonsterHunterWorld.exe` and keep the directory structure.

| Your setup | ZIP to use |
|---|---|
| Clean game folder with no root loader | Copy nativePC and the root xinput9_1_0.dll from the ZIP. |
| Stracker already loads plugins, or the suite bootstrap works | Copy only nativePC from the ZIP. |
| Adding a second tracker to this release | Copy only nativePC. The shared Core files match across this release. |

Keep any existing root loader, settings and hunt files. The standalone Damage Meter bootstrap loads only the meter. Running both mods requires a loader that also loads the suite adapter from `nativePC/plugins`. Keep newer shared files when adding an older package.

## Default controls

Open the shared Settings menu (F6 by default) and select Effects. Set Scale from 40% to 175%, position the panel with Horizontal/Vertical or Move HUD (M), and click Layout or press Enter to switch between Normal and Minimal. The selected settings are saved automatically.


## Reading the timers

The sample shows 3:00 left on Might Seed and 2:00 on Temporal Mantle. Rocksteady Mantle shows Cooldown 1:58, the time until it can be equipped again.

## Language

The HUD follows the game language selected in Steam. Supported languages are English, Spanish, Portuguese, French, German, Italian, Japanese, Korean, Simplified Chinese, Traditional Chinese, Russian, Polish and Arabic. Latin American Spanish uses Spanish menus and its own game text. Might Seed, Rocksteady Mantle and Temporal Mantle use the game's item names. To override detection, set Language under `[ui]` in `nativePC/IcebornSuite/user/core.ini` (for example, `Language=es-419`). Restart after editing the file.

## Requirements and limits

Monster Hunter: World / Iceborne on Windows x64, supported Steam executable build 421810, DirectX 11 or DirectX 12 (DirectX 12 requires Core dev.22 or later).

This version displays its own timer panel. The expanded local-hunter roster has offline fixture coverage. Native icon attachment remains pending.

## Validation

The player confirmed the Might Seed countdown in a build 421810 solo hunt with Core dev.18. DX11 checks covered both timer-only and combined HP/timer panels.

Isolated DX11 rendering tests covered all 13 interface languages and the Latin American Spanish variant.

## Troubleshooting and removal

Check `nativePC/IcebornSuite/user/core-dev5.log` for the supported build and loaded modules. Preserve `core.ini` and the Damage Meter settings, history and hunt archive.

To remove this version, close the game and remove `nativePC/IcebornSuite/modules/buff-tracker/0.1.0-dev.2/module.dll`. If older versions are installed, remove those module DLLs too to stop fallback. Keep Core for the other trackers.

To disable loading temporarily, set `buff-tracker=0` under `[modules]` in `core.ini` and restart. Set it back to 1 to re-enable.

## Build and contribute

Requires [IcebornSuiteCore](https://github.com/EnzoAlzueta/IcebornSuiteCore) in game. Run `build-module.cmd` with Visual Studio C++ x64 and Python to build the module and run the native and Python tests.

Include your Core and module versions, loader, game language and reproduction steps in [bug reports](https://github.com/EnzoAlzueta/IcebornBuffTracker/issues).

## License and notices

Iceborn Suite by Enzo. The shared runtime includes code from Iceborn Damage Meter (MIT) and MinHook (BSD 2-Clause). The package includes the third-party notices. CAPCOM owns the localized game text and the arena artwork in the gallery.

## AI disclosure

OpenAI Codex helped prepare the documentation and mod-page text. The preview uses the suite’s HUD renderer and sample data.
