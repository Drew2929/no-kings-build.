# GTA 6 Cheat Menu

An in-game cheat menu for GTA 6 running in [VIctory](https://github.com/trustno1-coder/VIctory-NVIDIA).
It is a mod for [gta6-mod-sdk](https://github.com/KillianG/gta6-mod-sdk), which loads native DLL
mods into the game and draws their overlay.

> Supported title build: `6AF783D4` (Xbox Series `v1.0.2.1`). The menu checks the build and
> disables what it doesn't recognize.

## Features

| Feature | Status |
|---|---|
| God mode (player) | ✅ Blocks the ped damage event for the local player: bullets, falls, explosions, vehicles. The row shows `blocked/seen` hit counters |
| Teleport to waypoint | ✅ Works across the whole map; the title streams the destination in |
| Add money | ✅ Cash goes up at once; the HUD shows it on the next purchase |
| Set time of day | ✅ |
| Give weapon | ✅ Every weapon the game defines with a real model (115 on this build: pistols, rifles, shotguns, SMGs, melee, throwables), listed by its in-game name in the game's language and given at once with 500 rounds. See below for the carry limit |
| Spawn vehicle | ⛔ Hidden for now: the vehicle is created but never inserted into the world, and the game crashes a little later. The code is still there, behind `vehicle_spawn_enabled` in `src/mod.cpp` |
| God mode (vehicle) | 🚧 Research in progress |

In game, press **F5** to open the menu. Arrow keys move and change values (**Shift** for x100,
x10 on the weapon list), **Enter** runs the selected row.

**Weapons and the carry limit.** You carry two weapons plus the one in hand. When those are
taken, a given weapon goes to your inventory without being equipped, and the menu says so. Drop
one and give the weapon again. The list is read from the game itself once you are in game (its
item database and presets), so it shows every weapon the game defines, named in the game's
language.

## Install (prebuilt)

You need VIctory **`v2026.11.29.01` or later**, the first version with a mods folder. Nothing
else: the DLLs link the C++ runtime statically.

1. Download the zip from the [latest release](https://github.com/KillianG/gta6-cheat-menu/releases/latest).
   It contains the SDK host and the menu.
2. Copy its contents into `%LOCALAPPDATA%\victory\mods`:

   ```
   %LOCALAPPDATA%\victory\mods\
     gta6-mod-sdk.dll          the SDK host; VIctory loads it at every start
     gta6-mod-sdk\
       CheatMenuMod.dll        the menu; the host loads it
   ```

3. Turn frame generation off in VIctory, otherwise the menu may not show (see
   [limitations](#known-limitations)).

The log is `%LOCALAPPDATA%\victory\mods\gta6-mod-sdk\gta6-mod-sdk.log`. Attach it when you
report a problem.

To uninstall, delete `gta6-mod-sdk.dll` and the `gta6-mod-sdk` folder from
`%LOCALAPPDATA%\victory\mods`.

## Build from source

Requirements: Windows x64, Visual Studio 2022 (C++ workload), CMake 3.24+, Git.

1. Install the SDK host, either from the release zip (`gta6-mod-sdk.dll` only) or by building
   [gta6-mod-sdk](https://github.com/KillianG/gta6-mod-sdk#quick-start).
2. Clone this repo and build it. The build installs `CheatMenuMod.dll` into the mods folder:

   ```powershell
   git clone https://github.com/KillianG/gta6-cheat-menu.git
   powershell -ExecutionPolicy Bypass -File .\gta6-cheat-menu\build.ps1
   ```

   CMake fetches the SDK header at a pinned commit. To build against a local SDK checkout, add
   `-DFETCHCONTENT_SOURCE_DIR_GTA6_MOD_SDK=<path>` when you configure. To build without
   installing, add `-DGTA6_MOD_SDK_DEPLOY=OFF`.

To hot reload the menu, rebuild it while it is loaded and press **F9** in game.

## How it works

Every address the menu uses is signature-checked and fails closed. The bindings (local player,
waypoint, wallet, world clock, ped damage pipeline) are written up in the SDK's
[`docs/build-6AF783D4.md`](https://github.com/KillianG/gta6-mod-sdk/blob/main/docs/build-6AF783D4.md).

**Weapons** go through the game's own NPC loadout code, with no write to the inventory:
- The game gives NPCs weapons through loadouts (`0x1404DD290`). A loadout entry names an item
  preset, and that entry is turned into an inventory transaction.
- The menu hands the player a one-entry loadout of its own. A hook on the loadout lookup returns
  it for the menu's id only.
- The player's inventory is normally refused by the loadout gate (`0x1404DD0A0`). The gate is
  forced open for the duration of the menu's own call only.
- The give runs on the game's update thread. The rounds come from the entry's ammunition count.

## Known limitations

- **Frame generation:** its proxy swap chain hides the back buffer the overlay draws into, so
  turn it off. The menu still runs with frame generation on, but you may not see it. DLSS upscaling works either
  way.
- Only one title build is recognized (see above).

## License

[MIT](LICENSE).
