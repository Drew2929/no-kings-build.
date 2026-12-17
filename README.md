# No Kings Build

A fan-made set of fixes and mods for running **Grand Theft Auto VI (Xbox Series build 1.0.2.1)** on a Windows PC through the open-source *larp* compatibility layer.

> **You must have your own copy of the game to play.**
> This repository contains **no game files**: no game program, no game data, no patched game image, no shader caches, no saves.
> It will not start until you point it at game files you already own. Nothing here helps you obtain the game.
> This project is not made, endorsed or supported by Rockstar Games or Take-Two Interactive. "Grand Theft Auto" is their trademark.

## What is in here

| Folder | What it is |
|---|---|
| `source/` | Source code of everything that is shipped as a program here, with this build's changes (see `NOTICE.md`) |
| `mods-story/` | Built mods folder for story mode: Leonida mod menu, ScriptHook VI, trainer |
| `mods-online/` | Built mods folder for online play: VI:MP client, ViceHook, Leonida mod menu, ScriptHook VI, trainer |
| `house-server/` | Scripts for your own VI:MP server: character picker, money and rank, example settings |
| `launcher/` | A launcher that asks where **your own** game file is |

## What this build adds

- Freeze fix: one upload arena made at a time (`LARP_UPLOAD_SINGLEFLIGHT=1`), which removed one-second freezes in testing.
- Layer build 51b: copy heaps made ahead without a budget refusal (`LARP_COPIES_FREE=1`, off by default, still under test).
- ViceHook fix: a plugin the layer already loaded is not loaded a second time (ended an 8-second rejoin loop online).
- Trainer on the controller: **R2 + Triangle (Y)** opens it; d-pad moves, A selects, B goes back.
- Trainer rows: "No barriers: anyone can be shot", "No barriers: keep my gun out anywhere", and a Create character page that works in story and online.
- House server scripts: `charpick` (pick and remember a body), `bank` (cash, paycheck, rank).

## How to use it

1. Have your own Xbox Series 1.0.2.1 game files on the PC.
2. Build the layer from `source/layer` (Rust; see its README) or use your own larp build.
3. Copy `mods-story` or `mods-online` to a folder named `mods` beside the layer's program.
4. Run `launcher\PLAY.bat`. The first time, it asks for the full path of your own `game_scarlett_master.exe` and remembers it in `launcher\game-path.txt`.

For online play, start your own server with the VI:MP server program built from `source/vimp`, using `house-server\server.cfg.example`.

## Honest status

This is a hobby build, tested on one PC (Ryzen 7 7800X3D, Radeon RX 9070 XT). Expect about 30 fps before frame generation, short hitches while the world loads, and the occasional crash. Experimental parts are marked as such.

## Licences

Everything here is under the licence of the project it comes from: GPL-3.0-or-later for the layer, VI:MP and ScriptHook VI / 4PlayersCoop; MIT for ViceHook and for the Leonida mod SDK and menu. See `NOTICE.md` and the `LICENSE` file inside each source folder.
