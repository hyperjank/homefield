# HOMEFIELD — a thousand cuts

A rural **CRPG/JRPG in the PS1 manner**: October 1997, Beulah Creek county. The Column came up
Route 9 at sundown and called the harvest a police action. Earl Wexley, Deputy Mabel Ortiz and
Rev. Josiah disagree.

Written in C++17 against [ShapoGFX](https://github.com/shapoco/shapo-gfx) (software 2D+3D
rasteriser, 480x320). Playable in a browser (click the Pages link on the right) or as a native
preview / X11 window.

[![trailer](media/homefield_title.png)](media/homefield_jrpg_trailer.mp4)

**Trailer (33 s, with sound):** [media/homefield_jrpg_trailer.mp4](media/homefield_jrpg_trailer.mp4)

| | |
|---|---|
| ![title](media/homefield_title.png) | ![battle](media/homefield_battle.png) |
| ![shop](media/homefield_shop.png) | ![ending](media/homefield_ending.png) |

## What it is

A scripted three-chapter campaign across the county — not a roguelike run.

- **Dialogue & chapters** with a typewriter text box, speaker plate and chapter cards
  (22 stages in `app/data.cpp`).
- **A compact HUD**: the 3D field takes most of the 480x320 screen; the party list is three
  one-line rows along a 48-px bottom bar, commands are a 3x2 grid in its right corner, and submenus
  (skill list, item list, target picker) float in a small window above the bar.
- **Party battles**: party-then-enemies rounds on a 3D diorama field. Right-hand command window:
  **ATTACK / SKILL / ITEM / GUARD / THOUSAND CUTS**. Targeting cycles enemy groups or allies.
- **Weapons** are generated farm tools (stance x attachment x brand x rarity), Borderlands-style:
  *CLEAVE* hits a group, *THRUST* pierces, *SPIN* sweeps random foes, *LUNGE* is one heavy blow;
  attachments proc VOLLEY/CHAIN/SCATTER/THUNDER effects.
- **Skills** cost SP: Earl — *Thousand Cuts*, *Fork Hurl*; Mabel — *Cover Fire*, *Flashbang*;
  Josiah — *Laying On of Hands*, *Hymn of Ruin*.
- **THOUSAND CUTS overdrive**: a shared gauge filled by dealing and taking damage; when full,
  a letterboxed cinematic sweep hits every enemy.
- **Keepsake relics** stack passively (lifesteal, thorns, first-strike, crit, gold, SP regen...).
- **The peddler's wagon** between chapters: REST / SHOP / EQUIP / TRAVEL, also the save
  checkpoint. GAME OVER returns to the last checkpoint. An ending screen counts the party.
- **Animated moves.** Every action has its own motion and effects, not one generic hop:
  melee stances wind up and swing a fork/scythe (cleave sweeps across, thrust levels and
  lunges with a streak of light, spin turns the whole body, lunge leaps into an overhead chop);
  gun stances snap and kick with muzzle flashes; skills throw (the fork flies on an arc),
  lob (flashbang canister), fan-fire (four recoil kicks with flashes), slash twice across the
  group, raise arms for healing light or hymn rays; guard crouches behind a pale arc; items
  lift and sparkle; the overdrive dashes in, flurries with speed streaks and springs back.
  Each enemy has its own tell too — trooper bayonet step, marksman double kick, shield
  heave-and-slam, sapper lob, captain's rally and saber charge, the Assessor's beacon,
  ledger and verdict — and everyone flinches when hit.
- **Party grows**: Earl alone; Mabel joins at the crossroads; Josiah at the feed mill.
  Levels, EXP, gold, rations and tonics.
- **Bosses**: Sergeant Hodge (fairground), the mill foreman, and the Assessor at the county fair.

Party: Earl Wexley (farmer, pitchfork), Deputy Mabel Ortiz (revolver), Rev. Josiah Crane (shotgun)
against the Column: sappers, marksmen, troopers, shield-bearers, captains.

## Look

PS1 dusk: dithered procedural sky and far fields, painted windmill-and-barn backdrop, textured
dioramas (barn, silo, grain elevator, railcar, tractor, fuel pump, hay bales, ferris wheel, tents),
tapered jointed low-poly figures built from frustums and cones (no blocks, no cel shading), JRPG
blue windows, contact shadows. Everything is procedural: no image assets.

## Controls

| | |
|---|---|
| Arrows / WASD | move cursor, cycle targets |
| Space / Z | confirm |
| X / S / Backspace | cancel, back |

Title: Space to begin. On the web page the same keys (plus the on-page hints) work.

## Build

`.gitignore`d: `build_host/`, `build_host.log`, `build_*`.

```sh
# Prerequisites, sibling layout expected by host/CMakeLists.txt:
#   <parent>/shapo-gfx      git clone https://github.com/shapoco/shapo-gfx
#   <parent>/sgfx-examples  git clone https://github.com/shapoco/sgfx-examples
#   <parent>/games/homefield  this repo
export SHAPOGFX_PATH=<parent>/shapo-gfx
# (or set SGFX_EXAMPLES_DIR=<parent>/sgfx-examples if the clones live elsewhere)

cmake -S host -B build_host && cmake --build build_host -j
./preview.sh -t 1 title.png                   # title frame
./preview.sh -x auto -t 4 battle.png          # the bot plays a battle
./preview.sh -x auto -x trace -t 200 log.png  # phase/stage log on stderr
./build_host/homefield-play                   # 960x640 X11 window (needs libx11-dev)
```

**Web:** `make -C web` (needs Emscripten `emcc`) writes `web/site/homefield.wasm` and the page;
`make -C web serve` serves it at `:8000`; `make -C web check` runs a few frames under Node.
The built page is checked in under `web/site/` for GitHub Pages.

Dev commands via `-x`: `auto` (bot), `mash` (mindless button-masher bot),
`act thrust|cleave|spin|lunge|hurl|cuts|cover|flash|hands|hymn|guard|item|overdrive|`
`thrust_gun|cleave_gun|lunge_gun|spin_gun` (plays one move at time 0, for frame strips),
`pose skill|item|group|ally` (opens a battle with that submenu showing), `trace`, `god`,
`seed N`, `chapter 2`, `chapter 3`.
Note: the preview's `-t T` shows the frame at game time ~`T-1.0` (the host warms up from 1 s).

## Source map

| file | what |
|---|---|
| `app/game.hpp` | structs: party, enemies, weapons, relics, stages, game state |
| `app/data.cpp` | names, campaign script (22 stages), weapon/relic generators, diorama layouts, shop |
| `app/logic.cpp` | turn flow, damage, skills, relics, enemy AI, camp/shop/equip, victory, bot |
| `app/render.cpp` | procedural textures, backdrop, meshes/frustums/bones, models, scene, JRPG UI |
| `app/app.cpp` | ShapoGFX glue + `-x` command hook |
| `host/` | CMake, preview host (`preview`), X11 player (`play.cpp`) |
| `web/` | Emscripten makefile (`web.mk`), page, WASM viewer + key bits, node check |

Mashing Space (always ATTACK the first group, never a skill, guard or ration) clears the first
scouting party and then dies at The Road Gang in chapter one; the `auto` bot, which uses stances,
skills, rations, group targeting and timing, finishes the campaign in about two minutes forty with
several close rounds (the Assessor fight usually runs seven).
