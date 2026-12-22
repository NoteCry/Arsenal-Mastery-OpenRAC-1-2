# Arsenal Mastery for OpenRAC

Ratchet & Clank 3 style weapon levels for **Ratchet & Clank** and **Ratchet & Clank: Going Commando** in OpenRAC.
A port of the RAC-RS mods of the same names (MIT, by rac-rs); the XP tables, damage curves and enemy rebalance are
theirs, generated from their data files (`tools/gen_data.py`, `tools/gen_rac1_data.py`).

**Status: 0.2.0. Going Commando: built, simulated and tested in the game (0.1.0). Ratchet & Clank: built and simulated, never run in the game.**

## Going Commando
Weapons grow from V1 to V5 (V8 in Challenge Mode, or from the start with the Level cap setting) from the XP the game
already keeps and saves for each weapon; V3 is the game's own upgrade; a level raises the weapon's damage. See the
settings (Level cap, XP rate, Mega weapons, Level-up scene, Level-up panel, Enemy rebalance, Weapon power from levels,
Start every weapon at, Weapon damage). Unchanged from 0.1.0 except that the mod's id is now `arsenal-mastery`.

## Ratchet & Clank (new in 0.2.0)
Ratchet & Clank has no weapon XP of its own, so the mod keeps it:
- **XP** comes from the damage a weapon (or the OmniWrench) deals to enemies: 10 XP a point of damage, times the XP rate.
  It is kept with each save (OpenRAC's per-save mod data): a new game starts at zero, a loaded save brings the levels
  back, and New Game+ keeps them.
- **Levels** (XP at which the level begins; weapons you get late in the game need 3/4 or 1/2 of this):
  V2 750, V3 2,250, V4 5,000, V5 10,000. V6 25,000, V7 45,000, V8 65,000.
- **Power**: x1.0, x1.2, x1.5, x1.9, x2.6 (V1 to V5); V6 x2 more, V7 and V8 x1.25 more each; Endless x1.03 a level.
- **Level cap** (setting): *Standard* V5, and V8 in New Game+; *All 8* V8 from the first playthrough; *Endless* up to V99
  (each level needs 15 percent more XP than the step before).
- **Enemy rebalance** (Off / Standard / Hard): enemies take less damage the further you are (up to 2.5x less on the last
  planets; New Game+ 2.5x less again), so levelled weapons still have a fight.
- **Level-up panel** and a small **level badge** with the held weapon's level and XP bar (the Level badge setting).
- Settings shared with Going Commando: XP rate, Level cap, Level-up panel, Enemy rebalance, Weapon power from levels,
  Start every weapon at, Weapon damage. The Mega and Level-up scene settings are Going Commando's only.

### Not in the Ratchet & Clank part
- **The gold form at V3.** Ratchet & Clank's gold weapons are a flag in the game's saved state, and the address of that flag
  is not in OpenRAC's SDK or docs. I will not write to a memory address I cannot name. If you can name it (or the RAC-RS
  binding that names it), it is a small addition.
- Perks, nanotech levels and the health display, gold-bolt Mega at the weapon cases, ammo capacity and Survival ammo,
  and the pause menu's XP bars (OpenRAC has no hook for text on that page; the badge shows the held weapon instead).

### What is untested (Ratchet & Clank)
`tests/rac1_logic_test.cpp` holds the rules against the RAC-RS numbers; `tests/sim_rac1_test.cpp` plays the built mod
through a fake game. Unverified in the real game:
- the addresses of the hero, the item in hand and the hit ring on the PAL and NTSC-U discs (from the OpenRAC difficulty
  mod's discs.h), and the layout of a hit (attacker +0x20, damage +0x2C);
- the class tables (which attacker is which weapon, which moby is an enemy): the RAC-RS mod's, plus the difficulty mod's
  enemy classes. A hit by a class it does not know pays nothing and is logged ("unknown attacker class");
- the Visibomb's mini bombs are credited to the Bomb Glove (RAC-RS credited the Visibomb);
- XP counts a hit's whole damage (the RAC-RS mod counted only the health actually taken, plus a last-hit bonus), so XP
  runs a little faster on kills with overkill, and the weapons level a touch earlier;
- that New Game+ keeps the mod's data (the mod keeps its XP in memory through the port's "new game" after
  Save_NewGamePlus, and marks the save as New Game+).
The log names each weapon's first hits, level-ups and unknown classes: send it with a bug report.
A New Game+ you started before installing the mod is not known to it: use Level cap "All 8".

## Build
    python3 tools/fetch_sdk.py
    cmake -S . -B build -G Ninja
    cmake --build build
    cmake --build build --target logic_test rac1_logic_test sim_test sim_rac1_test && ctest --test-dir build
    python3 .sdk/openrac-mod-sdk-*/tools/package_mod.py build/package/arsenal_mastery -o dist
`.github/workflows/build.yml` (the SDK's template) builds the Windows package on a pushed tag.

## Licence
MIT, see LICENSE. The memory addresses and layouts in `src/discs.hpp` and `src/rac1.cpp` are facts about the games
(rac2-decomp, and the GPL-3.0 NG++ and difficulty mods' discs.h which name them); no code of those mods is copied.
