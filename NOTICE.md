# Notice: where each part comes from

| Part | Upstream | Licence | Changed here |
|---|---|---|---|
| Compatibility layer (`source/layer`) | larp / LarpCity, VIctory-LarpHybrid2 line | GPL-3.0-or-later | heap-kind label in the slow-creation log; `LARP_COPIES_FREE` (ownedslab.rs, perf_flags.rs) |
| VI:MP client and server (`source/vimp`) | VI-MP/VI-MP, 0.3.2 | GPL-3.0-or-later | none |
| ViceHook (`source/vicehook`) | ViceHook by Ethan Aldrich | MIT | `loadPlugins` (src/core.cpp): a plugin that is already loaded is not loaded a second time |
| ScriptHook VI, trainer, 4PlayersCoop (`source/scripthook-coop`) | 4PlayersCoop source tree | GPL-3.0 | trainer: controller input, Create character page, no-barriers rows, keep-gun-out, flag probe |
| Leonida mod SDK and Cheat Menu (`source/leonida`) | KillianG | MIT | controller access, host overlay changes |
| Model-change method, look-inventory dress path | ACDevkit/Kerosene | MIT | used through VI:MP and ported into the trainer |
| House server scripts (`house-server/resources`) | written for this build | GPL-3.0-or-later | new |

The built files in `mods-story` and `mods-online` are compiled from the sources above. No file in this repository comes from the game.
