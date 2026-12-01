# CSPSP for Nintendo 3DS and Wii U

A port of **[CSPSP](https://github.com/kevinbchen/cspsp)**, the classic top-down, round-based multiplayer shooter for the PSP, to **Nintendo 3DS** and **Wii U**.

It is a fork of **[CS3DS](https://github.com/machinamentum/CS3DS)**, the original 3DS port. It keeps the original gameplay and its online play, and adapts the game to both consoles' second screen: the game runs on one screen, and the HUD, radar and touch menus are on the other.

> ⚠️ **This project was developed with heavy use of AI.** See [AI use](#ai-use) before using or contributing to the code.

---

## Features

### Nintendo 3DS
- **Dual screen:** the game runs on the top screen. The bottom screen shows the HUD (health, ammo, money, timer and a centered radar) at the panel's native resolution, without stretching.
- **Touch menus:** the buy menu and the team selector are on the bottom screen and work with touch or the D-pad.
- **Stereoscopic 3D:** the floor sinks into the screen and characters stand out from it, with legs, body and head at different heights. It follows the 3D slider and costs nothing when the slider is down.
- **Native software keyboard** for chat, names and map search.
- **ZL / ZR** (New 3DS, or Circle Pad Pro on Old 3DS): ZR fires, ZL switches weapons. The C-Stick aims.
- New GPU renderer (citro3d) for good performance on Old 3DS. Hardware audio (NDSP).
- Online play, compatible with CSPSP servers.
- Builds as `.3dsx` or as an installable `.cia`.

### Wii U
- **TV + GamePad:** the game is on the TV and the HUD and touch menus are on the GamePad, using the same layout as the 3DS.
- **Second screen mode:** a button on the GamePad switches to the PSP layout, with the classic HUD shown on both the TV and the GamePad.
- **Local split-screen multiplayer (up to 5 players):** player 1 plays on the GamePad, and players 2–5 join with **+** using Pro Controllers, Classic Controllers or Wii Remotes. The TV splits into halves or quadrants. Local play is offline only.
- Separate audio mixes for the TV and the GamePad.
- Right-stick aiming.
- Builds as `.rpx` (Tiramisu / HBL) and `.wuhb` (Aroma).

---

## Installation

The game data (maps, sounds, graphics) is **not included** in this repository's builds. It comes from the original CSPSP:

1. Download CSPSP from the [original project's Releases](https://github.com/kevinbchen/cspsp/releases).
2. Copy the contents of its game folder (`data/`, `gfx/`, `maps/`, `sfx/`, …) to:
   - **3DS:** `sdmc:/3ds/cspsp/`
   - **Wii U:** `sd:/wiiu/apps/cspsp/`
3. Install the game:
   - **3DS:** install `cspsp.cia` with FBI, or put `cspsp.3dsx` in `sdmc:/3ds/` and launch it from the Homebrew Launcher. Sound requires `sdmc:/3ds/dspfirm.cdc` (dumped with DSP1); without it the game runs silently.
   - **Wii U:** put `cspsp_wiiu.wuhb` in `sd:/wiiu/apps/` (Aroma), or use `cspsp_wiiu.rpx` with Tiramisu / HBL.

---

## Controls

| Action | 3DS | Wii U (GamePad / Pro) |
|---|---|---|
| Move | Circle Pad | Left stick |
| Aim / rotate | L / R, C-Stick | L / R, right stick |
| Fire | A or ZR | A or ZR |
| Switch weapon | B or ZL | B or ZL |
| Reload | Y | Y |
| Drop weapon | X | X |
| Buy menu (in buy zone) | D-pad ↓ or **BUY** on the touch screen | D-pad ↓ or **BUY** on the GamePad |
| Chat / team chat | D-pad ↑ / → | D-pad ↑ / → |
| Scoreboard | SELECT (hold) | − (hold) |
| Pause | START | + |

---

## Building

You need [devkitPro](https://devkitpro.org/).

**3DS** (`3ds-dev`: devkitARM, libctru, citro3d; zlib is built automatically if `3ds-zlib` is not installed):
```sh
./build_3ds.sh      # -> jge/Projects/cspsp/cspsp.3dsx
./build_cia.sh      # -> cspsp.cia  (needs makerom and bannertool in ./tools or in PATH)
```

**Wii U** (`wiiu-dev`: devkitPPC, wut, plus `wiiu-sdl2`, `ppc-zlib` and `ppc-mpg123`):
```sh
./build_wiiu.sh     # -> jge/Projects/cspsp/cspsp_wiiu.rpx / .wuhb
```

---

## Credits

This project exists thanks to:

- **[kevinbchen/cspsp](https://github.com/kevinbchen/cspsp)**: **CSPSP**, the original game by kevinbchen (2006–2011), including its code, graphics, maps and the online infrastructure.
- **[machinamentum/CS3DS](https://github.com/machinamentum/CS3DS)**: the first Nintendo 3DS port of CSPSP, by machinamentum (Josh Huelsman), which this repository is forked from.
- **JGE++**: the engine CSPSP is built on, by James Hui (Dr.Watson), under a BSD license (see [`jge/JGE/LICENSE`](jge/JGE/LICENSE)).
- **[stb_image](https://github.com/nothings/stb)**, by Sean Barrett (public domain / MIT).
- **Danzeff** keyboard (BSD), HGE particles, TinyXML and zlib/minizip, included in the original source.
- **devkitPro**, **libctru**, **citro3d**, **wut** and **SDL2 for Wii U**, which make homebrew for these consoles possible.

Thanks also to everyone who keeps CSPSP alive with servers and ports.

---

## AI use

A large part of the new code in this fork (the citro3d renderer, the bottom-screen and GamePad interfaces, stereoscopic 3D, the Wii U port, input, audio and the build scripts) was **written with the help of an AI assistant (Claude, by Anthropic)**, under the maintainer's direction and testing.

What this means for you:
- Not everything has been tested on real hardware. Expect bugs, especially in features that are hard to test without a console (online play, stereoscopic 3D, Circle Pad Pro, local multiplayer with many controllers).
- The code has been reviewed and compiles, but it has not had the scrutiny of a project written and audited line by line by experienced people.
- If you find a problem, please open an issue describing your console, the build you used and the steps to reproduce it.

---

## License and legal notice

- The original CSPSP and CS3DS repositories **do not declare an explicit license** for the game code or assets. This fork is published with full credit to their authors, following the original author's open invitation to make ports. If you are one of those authors and want something changed or removed, please open an issue.
- JGE++ is distributed under the BSD license in [`jge/JGE/LICENSE`](jge/JGE/LICENSE), whose notice must be kept in source and binary redistributions.
- This is a **non-commercial fan project**. It is not affiliated with, nor endorsed by, Valve (Counter-Strike), Sony or Nintendo. All trademarks belong to their respective owners.
