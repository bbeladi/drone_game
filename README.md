# Swarm Commander

Swarm Commander is a 2D top-down, round-based drone swarm game in C++ (player vs.
computer). The player builds and commands a drone army to defend a **Core**
against escalating waves of enemy drones that travel along paths toward it.
Between rounds the player spends crystals to place, upgrade, and sell drones.
Every frame, OpenMP updates the whole swarm in parallel (enemy drones,
projectiles, and explosions), using a spatial grid for neighbor sensing. OpenGL
draws the swarm with instanced rendering. A benchmark mode measures how the
swarm update scales with thread count and drone count.

*ECE 4122 course project. Tower-defense genre; all content is original.*

## Changes from the original proposal

**What stays the same:** the central idea. It is still a player-commanded drone
swarm against a computer-controlled enemy swarm, played in rounds, with crystals
as the currency and upgrades bought between rounds. The technical core is
unchanged too: an OpenMP swarm update, a spatial grid, and OpenGL instanced
rendering. All measurable results are unchanged.

**What changed:** the control scheme. In the proposal, the player moved an
**Operator** around the map and placed **Attack / Defend / Harvest beacons** that
directed drones. Now the player **places drone units directly** with the mouse,
and each unit has its own upgrade paths. Enemy waves follow paths to the Core.

**Why:**
- Enemies arrive in large path-following waves, which allows much larger drone
  counts on screen.
- The build phase gives clearer strategic decisions between rounds: what to
  place, where, and which upgrade path to take.

| Original proposal | Current design |
|---|---|
| Attack beacon | Gunner and Bomb Drones, and the Kamikaze Factory's strike beacon |
| Defend beacon | No dedicated unit. Gunner and Bomb Drones placed along the path near the Core do the defending |
| Harvest beacon (drones mine crystal fields) | Miner Drone (generates crystals) |
| Buying beacons and upgrades between rounds | Build-phase shop and per-drone upgrade paths |
| Friendly base / enemy bases | The Core / enemy spawn points with paths |
| Operator detected by enemies → eliminated | Removed. You lose when the Core is destroyed |
| GUI "beacons left" | Replaced by Core health. Other HUD fields kept |

## Gameplay

**Difficulty.** START GAME opens a difficulty select screen (click a card, press
`1`/`2`/`3`, or use Up/Down + Enter; Esc goes back). The mode shows in the top-left
corner of the map (`MODE: WARFARE`) and Restart keeps it.

| | Calm | Hard | Warfare |
|---|---|---|---|
| Enemies per wave | 0.6× | 1.0× | 2.5× |
| Enemy speed / HP | 0.75× / 0.7× | 1.0× | 1.5× / 1.8× |
| Core damage per enemy | 0.5× | 1.0× | 2.0× |
| Enemy armor | 0.5× | 1.0× | 1.5× |
| Spawn rate within a wave | 0.7× | 1.0× | 2.0× |
| Per-round growth | 0.6× | 1.0× | 1.5× |
| Scouts / Tanks / Swarms first appear | 1 round later | normal | 1 round earlier |
| Boss split children | 0.5× | 1.0× | 1.5× |
| Core HP | 150 | 100 | 80 |
| Starting crystals, kill drops, round bonus | 1.5× / 1.3× / 1.3× | 1.0× | 0.8× |
| Auto-start delay ("time between waves") | 4.5 s | 3 s | 1.2 s |

Hard is the base balance in `Config.h`, unchanged. All presets live in
**`src/Difficulty.h`**.

**Rounds.** Each game alternates between a **build phase** and a **round**:
1. During the build phase you place, upgrade, and sell drones. Press
   **Start Round** (or Space) when you're ready. Turn on **Auto start** (the
   `Auto` button or A) to start each round automatically 3 s (game time, scaled by difficulty) into
   the build phase; the countdown shows on the Start Round button and freezes
   while paused.
2. During the round, enemies spawn at the left edge and follow the paths to the
   Core. You can keep building mid-round.
3. Clearing the round pays a crystal bonus and score, then the next build phase
   starts.

Every round sends more and tougher enemies, and every 5th round brings a boss.

**Placeable drones.** Your drones never take damage. Each has 2–3 upgrade paths
with 3 tiers; at most 2 paths per drone can be upgraded. Selling refunds 70% of
everything spent on that drone.

| Drone | Cost | Role | Upgrade paths |
|---|---|---|---|
| Miner | 150 | Generates 1.5 crystals/s, up to 40 per phase. Deposited automatically | Deep Drill (rate), Cargo Bay (storage) |
| Gunner | 100 | Fast single-target fire (4 shots/s, 4 dmg), medium range | Rapid Fire, Long Barrel (range + dmg), Piercing |
| Bomb | 175 | Slow explosive shells (8 splash dmg, blast radius 55) | Wide Payload, Heavy Ordnance, Fast Loader |
| Kamikaze Factory | 300 | A building. After placing it you click again to plant its **beacon** (a light stick, anywhere on the map; move it any time with MOVE BEACON / B). It builds a kamikaze drone every 6 s into a 2-slot hangar and launches one at the first enemy inside the beacon's 130 radius. Drones fly over everything at 500 speed, re-target inside the circle if their target dies, circle the beacon while it's empty, and explode on impact: 150 to the target + 75 splash (radius 80) | Big Bang (blast), Warhead (damage), Assembly Line (build speed, beacon radius, +2 hangar) |

**Enemy types** (HP and speed scale up every round):

| Enemy | Traits |
|---|---|
| Drone | baseline |
| Scout | fast and fragile, from round 3 |
| Tank | armored, slow, from round 5 |
| Swarmling | tiny, arrives in big bursts, from round 4 |
| Boss | every 5th round. Splits into 6 Scouts and 16 Swarmlings when destroyed |

**Economy.** Crystals are the only currency. You start with **300**, enough for
2–3 drones. You earn more from Miner Drones, from drops when enemies are
destroyed (collected automatically: the crystals fly to the Core), and from the
round-completion bonus of 100 + 20 × round.

**The battlefield.** The map is a grassy battlefield with dirt roads, woods,
shell craters, sandbag walls, and burnt-out wrecks (decoration only: you can
build over them). Your Core is a walled **home base** on the right: a concrete
perimeter wall, a sliding gate, a guard booth, four hangar tents, watchtowers,
and supply crates. Every enemy road leads to the gate in its front wall, and
the whole compound is off-limits for building. The base starts smoking and
then burning as it takes damage.

**Win / lose.** Enemies that get through the gate damage the base (100 HP on Hard). At
0 HP the game is over. Score comes from destroyed enemies plus 100 × round for every
round cleared.

All balance numbers are in **`src/Config.h`**; the per-mode multipliers are in **`src/Difficulty.h`**.

## Measurable results

- Average swarm update time per frame (ms) at 1, 2, 4, and 8 threads, for 1,000, 2,500, and 5,000 total drones, using a test mode that spawns a fixed number of drones.
- Speedup at each thread count = single-thread update time / multi-thread update time.
- Largest drone count that holds 60 FPS at each thread count.
- Update time with and without the spatial grid, to show its effect separately from threading.
- Correctness: replaying a fixed-seed round gives the same result regardless of thread count.
- Gameplay check: enemy strength and difficulty increase each round, and the score updates correctly.
- Results shown live on screen and written to a CSV file for the report tables.

**How each result is produced**

| Result | Command | Output |
|---|---|---|
| Update time, speedup, grid vs. no grid, max drones at 60 FPS | `--benchmark` | Live table on screen and `benchmark_results.csv` |
| Same result at any thread count | `--selftest`, `--replay last_game.replay` | PASS/FAIL checksums on the console |
| Difficulty and score per round | `--selftest` | Console table and `round_log.csv` |

These are preliminary numbers from a short run (`--bench-frames 60`, AMD Ryzen 7
3700X 8C/16T, RTX 3080). Use the default 240 frames for the report.

| Drones | Grid, 1 thr | Grid, 8 thr (speedup) | Brute force, 1 thr | Brute force, 8 thr (speedup) |
|---|---|---|---|---|
| 1,000 | 0.33 ms | 0.12 ms (2.8×) | 1.07 ms | 0.27 ms (3.9×) |
| 2,500 | 1.37 ms | 0.39 ms (3.5×) | 6.28 ms | 1.50 ms (4.2×) |
| 5,000 | 4.62 ms | 0.91 ms (5.1×) | 24.7 ms | 5.76 ms (4.3×) |

Max drones holding 60 FPS (grid): 1 thread 9,750 · 2 threads 14,015 · 4 threads
18,394 · 8 threads 25,291.

## Technical design

**Fixed timestep.** The simulation advances at a fixed 60 Hz, separate from the
render rate. Player actions (place, sell, upgrade, activate, start round) are
**commands stamped with the tick** they apply on. A game is therefore fully
described by its seed plus its command log.

**OpenMP swarm update.** The 60 Hz update is the "swarm update" that gets
timed. Each tick runs these phases:
1. **Grid build:** a counting sort of all enemy positions, O(n).
2. **Enemy movement** (`parallel for`): each enemy follows its path and senses
   nearby enemies through the grid to push sideways out of overlaps. It writes
   only its own slot in a second "next state" buffer.
3. **Drone targeting** (`parallel for`): each placed drone finds the first enemy
   in range (the one furthest along its path) through the grid.
4. **Projectiles** (`parallel for`): each bullet moves and finds the first enemy
   it touches along its path this tick, and each bomb shell flies to its target
   point. Results go into per-projectile slots.
5. **Splash damage** (`parallel for` over enemies): each enemy adds up the
   explosions that cover it.
6. **Serial resolve** in fixed index order: damage, kills, crystal drops, boss
   splits, Core hits, kamikaze impacts, firing / factory launches, Miner output, then removing dead
   entities in a stable order and spawning new ones.

**Spatial grid.** Flat arrays (cell start offsets plus entity indices) rebuilt
every tick. A radius query only checks the nearby cells. The brute-force
alternative checks every enemy instead, O(n²) in total, and the `G` key toggles
between them.

**Determinism** (same result at any thread count):
- **Randomness** comes from a hash of (seed, entity id, tick), so it doesn't
  depend on which thread runs which drone.
- **No shared writes.** Parallel phases never write shared data. All
  cross-entity effects are applied afterward in one serial pass, in index order.
- **Order-independent picks.** Target selection breaks ties on the lower index.
  The separation push is summed in fixed-point integers, so the grid and brute
  force give *bit-identical* results.
- **Checksum.** `--selftest` and `--replay` compare state checksums at 1/2/4/8
  threads.

**Instanced rendering + pixel-art sprite atlas.** OpenGL 3.3 core.
- **Art:** every drone is an original top-down pixel-art quadcopter, drawn
  pixel by pixel **in code at startup** (`src/SpriteAtlas.cpp`) into **one
  256×256 sprite-sheet texture**, with `GL_NEAREST` filtering for crisp pixels.
  No image files are loaded.
- **Animation:** each drone sprite has 6 frames (3 rotor positions × LEDs
  on/off) plus 4 explosion frames.
- **Team colors:** "team" pixels in the sheet are stored as grey and tinted per
  instance in the shader (friendly blue, enemy red, boss deep red).
- **Draw calls:** each sprite instance carries position, rotation, size, team
  tint, sprite + frame (atlas cell), and a hit-flash amount. **All world drones
  (every enemy, every placed drone, and the explosions) are drawn in one
  `glDrawArraysInstanced` call**, and the shop/panel icons (the same sprites)
  in one more.
- **Everything else:** the map, home base, scenery, projectiles, range rings,
  and GUI go through an instanced shape renderer (rects, circles, rings,
  triangles, rounded rects). Text uses `stb_easy_font`. The static scenery is
  generated once per map from the seed (`src/Battlefield.cpp`) and the base is
  built from shapes in `src/HomeBase.cpp`; their colors and sizes are named
  constants at the top of each file.
- **Cost:** switching from flat arrowheads to sprites made no measurable
  difference. At 5,000 drones with 8 threads a frame takes 1.08 → 1.11 ms
  (≈ 900 FPS). The max drones at 60 FPS with 8 threads went from 25,292 to
  24,643, within run-to-run noise.

`--dump-atlas sheet.png` writes a 4× preview of the sprite sheet.

## Build and run (Windows)

You need **Visual Studio 2022 Build Tools** with the C++ workload, which includes
MSVC, CMake, and OpenMP. GLFW, GLAD, and stb are downloaded automatically by
CMake's `FetchContent`. Git is not required.

From the project folder in PowerShell:

```powershell
$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64    # configure (first time only)
& $cmake --build build --config Release                      # build
.\build\Release\swarm_commander.exe                          # play
```

| Flag | Meaning |
|---|---|
| `--seed N` | fixed map/game seed (default: random each game; test modes use 12345) |
| `--threads N` | OpenMP thread count (default: all logical cores) |
| `--no-grid` | start with brute-force sensing |
| `--selftest` | headless bot game at 1/2/4/8 threads, grid and brute force; checks determinism and writes `round_log.csv` and `selftest.replay` (Hard) or `round_log_<mode>.csv` and `selftest_<mode>.replay` |
| `--difficulty D` | `calm`, `hard` (default) or `warfare` for `--selftest` and `--preview`; `--selftest --difficulty all` runs all three |
| `--ticks N` | game ticks for `--selftest` (default 20000 ≈ 5.5 min) |
| `--replay FILE` | headless replay of a recorded game at 1/2/4/8 threads. Every game you play is saved to `last_game.replay` (the file records the difficulty; older files without it replay as Hard) |
| `--benchmark` | benchmark mode; writes `benchmark_results.csv` |
| `--bench-frames N` | measured frames per benchmark configuration (default 240) |
| `--bench-autoclose` | close the window when the benchmark finishes |
| `--dump-atlas FILE` | write the pixel-art sprite sheet to a PNG (4× preview) and exit |
| `--screenshot FILE` | with `--benchmark` or `--preview`: save a screenshot after 2 s and exit |
| `--preview WHAT` | `difficulty`: open on the difficulty select screen. `play`: on seed 12345 (or `--seed`), the self-test bot plays until `--preview-round N` (default 6) has been running `--preview-seconds S` (default 7), then the game is shown |

The command-line modes skip the main menu.

## Controls

| Input | Action |
|---|---|
| Left click | shop entry / place drone / select a placed drone / buttons |
| `1` `2` `3`, Up/Down + Enter | difficulty select screen: Calm / Hard / Warfare (Esc: back) |
| Right click | cancel placement / deselect |
| `1` `2` `3` `4` | pick Miner / Gunner / Bomb / Kamikaze Factory (factory: click the spot, then click where its beacon goes) |
| Shift + click | place several of the same drone |
| `Space` | start the round |
| `B` | move the selected factory's beacon (then click the map) |
| `Z` `X` `C` | upgrade path 1 / 2 / 3 of the selected drone |
| `Delete` | sell the selected drone |
| `F` | fast-forward (3×) |
| `A` | toggle auto start rounds |
| `H` | how to play |
| `Esc` | cancel placement → pause menu (Resume / How to Play / Main Menu / Exit) |
| `[` / `]` | halve / double OpenMP threads |
| `G` | spatial grid ↔ brute-force sensing |
| `V` | toggle vsync |

The left panel shows the round, Core health, crystals, score, the Start Round
button, the drone shop, and a performance box: drone count, threads, sensing
mode, FPS, and swarm update ms. Clicking a placed drone opens its upgrade/sell
panel on the right.

## Project status

| # | Step | Status |
|---|---|---|
| 1 | Window, fixed-timestep loop, OpenMP swarm update, instanced drone rendering | ✅ Done |
| 2 | Spatial grid, neighbor sensing, grid ↔ brute-force toggle | ✅ Done |
| 3 | Seeded map (Core, 1–3 spawn paths), shape renderer | ✅ Built (needs play-test) |
| 4 | Enemy types, path following, waves, boss split, Core damage, build phase / Start | ✅ Built (needs play-test) |
| 5 | Mouse placement, selling, Gunner Drone, projectiles | ✅ Built (needs play-test) |
| 6 | Bomb Drone, Kamikaze Factory + strike beacon, splash damage | ✅ Built (factory reworked; needs play-test) |
| 7 | Economy: Miner Drone, crystal drops, round bonus, score | ✅ Built (needs play-test) |
| 8 | Upgrade paths for all drones | ✅ Built (needs play-test) |
| 9 | GUI: main menu, help, pause, game over, shop panel, upgrade panel, HUD | ✅ Built (needs play-test) |
| 10 | Fixed-seed record/replay and determinism verification | ✅ Done (`--selftest` and `--replay` pass) |
| 11 | Benchmark mode with live results and CSV | ✅ Done (short run verified) |
| 12 | Balance, polish, report | In progress: pixel-art sprite atlas done; battlefield scenery + walled home base done; difficulty modes (Calm / Hard / Warfare) built, self-test passes on all three (needs play-test) |
