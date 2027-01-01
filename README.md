# SuperTux 3DS

*3DS port by [Gmo657](https://github.com/Gmo657).*

An unofficial port of [SuperTux](https://www.supertux.org) 0.7.0.1 to the **New Nintendo 3DS**. The CIA also runs on the original 2DS.

SuperTux is a jump'n'run game inspired by the Super Mario Bros. games. This is an early version: expect bugs and long loading times.

**[Download the latest release](https://github.com/Gmo657/supertux-3DS/releases/latest)**

## Screenshots

<img src="port/3ds/screenshots/play.png" alt="Playing the first level" width="400"> <img src="port/3ds/screenshots/level.png" alt="First level, pause menu and bottom screen" width="400">

*Captured in the Azahar emulator.*

## Requirements

- A New Nintendo 3DS, New 3DS XL, New 2DS XL or original 2DS with custom firmware
- [FBI](https://github.com/lifehackerhansol/FBI) (or another CIA installer)
- `sdmc:/3ds/dspfirm.cdc` for sound: run the DSP1 homebrew once on your console. Without this file the game is silent.

The game is made for the New 3DS family. The CIA has also been reported to work on the original 2DS, at about 40–50 FPS. The original 3DS and 3DS XL have not been tested.

## Installation

1. Download `SuperTux-3DS.cia` from the release page.
2. Copy it to your SD card.
3. Install it with FBI, then start SuperTux from the HOME menu.

The CIA uses the New 3DS extended memory mode (178 MB: 96 MB for the game, 75 MB for graphics and sound), 804 MHz and the L2 cache.

A `SuperTux-3DS.3dsx` file is also provided for the Homebrew Launcher. It only gets the memory the launcher gives it, so the CIA is recommended.

## Controls

| Button | Action |
|---|---|
| Circle Pad / D-Pad | Move, duck |
| A | Jump, select in menus |
| B | Back in menus |
| X | Action (grab, use power-up) |
| SELECT | Use the stored item |
| L / R | Look left / right |
| START | Pause |

## Differences from the PC version

- English only
- Images at half resolution, no lighting effects
- Mono sound at 22 kHz
- The bottom screen shows the level name, coins and frame rate
- No level editor, add-ons or level downloads

## Reporting a problem

Open an [issue](https://github.com/Gmo657/supertux-3DS/issues) and attach `log.txt` and `etapes.txt` from `sdmc:/3ds/supertux2/`.

## Building

GitHub Actions builds the game with `port/3ds/build.sh` in the `devkitpro/devkitarm` container. See [port/3ds](port/3ds/README.md) (in French).

## Credits and license

SuperTux is made by the [SuperTux team](https://github.com/SuperTux/supertux); see `data/credits.stxt`. The code is under the GNU GPL (`LICENSE.txt`), and most of the data is also under CC-BY-SA. This port is not affiliated with the SuperTux team or Nintendo.
