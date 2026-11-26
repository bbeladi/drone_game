# Swarm Commander — ECE 4122 project

2D top-down, round-based **drone tower-defense** game in C++17. The player places
drones on the map to defend the Core against escalating waves of enemy drones
that travel along paths. It uses OpenMP for the parallel swarm update and OpenGL
instanced rendering.

The genre and mechanics are inspired by path-based tower-defense games. All
names, units, maps, art, and balance are **original**: don't copy any existing
game's content.

`README.md` is the user-facing description. **Update it at the end of every
step** so it matches the code (especially "Project status", "Controls",
and flags). `PROPOSAL.md` (old ASCII design) is superseded.

## Gameplay spec
- **Map**: the Core, 1–3 spawn points on the left edge, and Manhattan-style
  polyline paths to the Core, all generated from the seed. The Core is drawn
  as a walled **home base** (square, `kBaseHalfSize`); every path ends on a
  shared approach road below it and enters through the gate in the bottom
  wall (`kBaseGate*`). Drones can't be placed on paths, on the base footprint,
  or overlapping other drones.
- **Scenery** (grass, dirt roads, trees, craters, sandbags, wrecks) is
  decoration only and never affects gameplay; drones may be built on it.
- **Placeable drones** (never take damage; 2–3 upgrade paths × 3 tiers; at most
  2 paths upgraded per drone; selling refunds 70% of total spent):
  - **Miner**: crystals/s up to `storage` per phase (each build phase and each
    round), deposited automatically.
  - **Gunner**: fast single-target bullets with pierce.
  - **Bomb**: shells with splash damage.
  - **Kamikaze Factory** (`DRONE_KAMIKAZE`; sprite `SPR_FACTORY`): a building
    with a **beacon** (light stick) placed anywhere on the map (2-click
    placement; `CMD_PLACE` carries `bx, by`; `CMD_SET_BEACON` moves it, free,
    any time). Builds one drone per `fireInterval` into a hangar
    (`stats.capacity`, base `kFactoryHangar`) and launches one (gap
    `kFactoryLaunchGap`) at the first enemy within `range` of the beacon.
    The drone (`PROJ_KAMIKAZE`, sprite `SPR_KAMIKAZE`) homes on its target,
    re-targets inside the beacon zone, circles the beacon when empty, and on
    impact deals `damage` + splash `damage * kFactorySplashFrac` in `blastRadius`.
- **Enemies**: Drone (basic), Scout (fast), Tank (armored), Swarmling (huge
  bursts), and a Boss every 5 rounds that splits into Scouts and Swarmlings.
  They only damage the Core.
- **Rounds**: build phase → Start Round → wave → bonus → build phase. Building
  is also allowed mid-round (`kAllowBuildDuringRound`). Core HP 0 means game over.
- **Economy**: crystals from Miners, enemy drops (credited immediately on kill;
  the flying crystal is visual only), and the round bonus.
- **UI**:
  - Main menu (Start / How to Play / Exit). Start → difficulty select
    (Calm / Hard / Warfare + Back; mouse, 1/2/3, Up/Down + Enter, Esc).
  - `MODE: <name>` badge in the top-left corner of the map.
  - Help screen.
  - Esc pause menu (Resume / How to Play / Main Menu / Exit).
  - Game-over screen (Restart / Main Menu).
  - Left panel: round, Core HP, crystals, score, Start Round, shop, perf box.
  - Right panel: selected drone's upgrades, sell, and activate.
- **All balance values live in `src/Config.h`.** Difficulty presets
  (`Difficulty` enum + `DifficultySettings`) live in `src/Difficulty.h` as
  multipliers on Config.h. **Hard = all 1.0 = the base balance**, so its
  self-test checksum must stay the same as the base game's.
- **Difficulty** is chosen per game (`Simulation::newGame(seed, difficulty)`),
  fixed for the whole game, and written to replay files (`difficulty <id>`;
  a missing line means Hard). It scales: enemy count, speed, HP, Core damage,
  armor, spawn rate, per-round growth, the first round for Scouts/Tanks/Swarms,
  boss split size, Core HP, starting crystals, kill drops, round bonus, and the
  auto-start delay (UI only).

## Measurable results (graded; keep these exactly. Same text as README.md)
- Average swarm update time per frame (ms) at 1, 2, 4, and 8 threads, for 1,000, 2,500, and 5,000 total drones, using a test mode that spawns a fixed number of drones.
- Speedup at each thread count = single-thread update time / multi-thread update time.
- Largest drone count that holds 60 FPS at each thread count.
- Update time with and without the spatial grid, to show its effect separately from threading.
- Correctness: replaying a fixed-seed round gives the same result regardless of thread count.
- Gameplay check: enemy strength and difficulty increase each round, and the score updates correctly.
- Results shown live on screen and written to a CSV file for the report tables.

## Simulation architecture (`Simulation::step`, one fixed tick)
1. Apply queued commands (tick-stamped, appended to `commandLog`).
2. `grid_.build(enemy positions)`: serial counting sort.
3. **Parallel phases**, all reading the tick-N snapshot:
   - `moveEnemies`: path follow + lateral separation via the grid, writes
     `Swarm::next*`.
   - `targetDrones`: first enemy in range, writes `droneTarget_[k]`.
   - `updateProjectiles`: bullet segment hit test via the grid / shell flight,
     writes `projNext_[k]` and `projHit_[k]`.
   - `gatherSplash`: per enemy, over last tick's `pendingExplosions`, writes
     `Swarm::splash[i]`.
4. `swapNext()`, then **serial `resolve()`** in index order:
   1. splash damage
   2. bullet hits
   3. shell explosions + kamikaze impacts
   4. deaths (drops, score, boss splits) and Core hits
   5. firing, Miner output, factory build + launch
   6. stable compaction
   7. spawns (splits, then the wave schedule)
   8. round/game end
   (Kamikaze drones move in `updateProjectiles` using `idToIndex_`, an enemy
   id → index table rebuilt serially each tick while any are flying; their
   impacts resolve with the bullet hits, in projectile order.)
- Benchmark arena (`setupBenchmark`): N total drones = up to 40 Gunner/Bomb
  drones plus enemies with huge HP that loop their path. The count stays
  constant, so the timing is steady.

## Determinism rules (follow these in every step)
1. Fixed timestep `kSimDt = 1/60 s`. Rendering is decoupled from it.
2. Parallel loops read only *current* state and write only their own slot.
   They never write shared state.
3. No shared RNG in parallel code. Use `hashRandom(seed, id, tick, salt)` (`utils.h`).
4. Cross-entity effects are resolved **serially in index order**.
5. Selection results are order-independent (ties break on the lower index).
   Float sums over grid neighbors are done in **fixed point** (see
   `moveEnemies`), so grid and brute force are bit-identical. Keep it that way.
6. Removal uses a stable serial compaction. IDs and spawn order are deterministic.
7. Don't use `/fp:fast`, `-ffast-math`, or OpenMP `reduction` on gameplay floats.
8. Player actions go through `Command`s only. The UI never mutates `Simulation`
   state directly.
9. After changing the simulation, run `--selftest --difficulty all` (must
   PASS) and `--replay` on `selftest.replay`, `selftest_calm.replay`, and
   `selftest_warfare.replay`.

## Toolchain / build
- Installed: VS 2022 Build Tools 17.14, MSVC 19.44, CMake 3.31.6 (bundled,
  **not on PATH**), Windows SDK 10.0.26100, OpenMP 2.0. Dev machine: Ryzen 7
  3700X (8C/16T), RTX 3080.
- `FetchContent` via URL archives (no git needed):
  - GLFW 3.4.
  - GLAD: the glad2 `deps/glad/gl.h` from GLFW's source.
  - stb `master` (for `stb_easy_font.h`).
  - OpenMP via `find_package`.
- MSVC `/openmp` is OpenMP **2.0**, so parallel loop indices must be signed
  `int`, and you can't use `collapse` or `task`.
- Build:
  ```
  & "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S . -B build -G "Visual Studio 17 2022" -A x64
  & "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build build --config Release
  ```
- Measure performance in **Release** only.

## Code layout
- `Config.h`: **all balance values**, drone/enemy/upgrade tables.
- `Difficulty.h`: Calm / Hard / Warfare presets (multipliers on Config.h).
- `Simulation.*`: deterministic game state + tick (no OpenGL).
- `Swarm.*`: enemy SoA.
- `Map.*`: seeded paths and buildable check.
- `WaveManager.*`: round schedules + scaling.
- `Upgrade.*`: stats from tiers, costs, path lock.
- `SpatialGrid.*`: flat counting-sort grid.
- `CommandBase` (Core), `ScoreManager`, `EnergyCrystal` (drop visuals): reused.
- `Modes.*`: `AutoBot`, `--selftest`, `--replay`, replay save, `round_log.csv`.
- `Game.*`: window, screens, input, UI panels, world drawing, benchmark mode + CSV.
- `ShapeRenderer.*`: instanced shapes (rect, circle, ring, triangle, rounded
  rect) + stb_easy_font text.
- `HomeBase.*`: home base visuals only (pad, painted lines, tents, crates,
  booth, towers, walls, gate, damage smoke, health bar). Layout/colors are
  constants at the top of the .cpp, authored for a 240×240 base and scaled to
  `kBaseHalfSize`. Footprint/gate gameplay values stay in `Config.h`.
- `Battlefield.*`: static scenery, seeded from the map seed with its own
  render-only hash stream; built once per map and cached in `Game.cpp`.
- `SpriteAtlas.*`: **pixel art drawn in code** into one 256×256 atlas (8×8
  cells of 32 px).
  - 6 frames per drone (3 rotor × LED on/off), cell = sprite*6 + frame.
  - Alpha 128 marks TEAM pixels, which are tinted per instance. Palette and
    per-type draw functions are at the top and bottom of the file.
  - `--dump-atlas` previews it.
- `SpriteRenderer.*`: instanced sprite draw (GL_NEAREST). All world drones +
  explosions = 1 draw call; UI icons = 1 draw call. Team tints and sprite
  scales are in `Config.h`.
- `GLUtil.*`, `glad_impl.cpp`: GL helpers.
- `main.cpp`: argument parsing (`--difficulty`, `--preview difficulty|play`
  + `--screenshot` for screenshots of each mode).

## Build plan
1. Window + instanced drones. *(done, confirmed by user)*
2. Spatial grid + sensing + grid/brute toggle. *(done, confirmed by user)*
3. Map, paths, shape renderer. *(built; awaiting play-test)*
4. Enemies, waves, boss split, Core, build phase. *(built; awaiting play-test)*
5. Placement, selling, Gunner, projectiles. *(built; awaiting play-test)*
6. Bomb, Kamikaze Factory + beacon, splash. *(factory rework built; awaiting play-test)*
7. Economy: Miner, drops, round bonus, score. *(built; awaiting play-test)*
8. Upgrade paths. *(built; awaiting play-test)*
9. GUI: menu, help, pause, game over, panels, HUD. *(built; awaiting play-test)*
10. Determinism + replay: `--selftest`, `--replay`, `last_game.replay`,
    `round_log.csv`. *(done; passes)*
11. Benchmark mode: live table + `benchmark_results.csv`. *(done; short run verified)*
12. **Balance + polish + report**: in progress. Pixel-art sprite atlas done
    (verified: self-test checksum unchanged, benchmark within noise).
    Battlefield scenery + walled home base with gate entrance written
    (paths now end inside the gate, so the self-test checksum changes once;
    must re-run `--selftest` and regenerate `selftest.replay`). Difficulty
    modes added (Hard checksum unchanged; Calm/Warfare replays added). Use
    play-test feedback.

## Decisions made without the user (revisit if they object)
- Difficulty extras beyond the user's table: armor, earlier/later enemy types,
  boss split size, starting crystals, kill drops, round bonus. "Time between
  waves" = the auto-start delay (the build phase itself is untimed).
- Building is allowed during rounds (`kAllowBuildDuringRound`).
- Cross-path rule: at most 2 upgraded paths per drone.
- Each new game gets a random seed unless `--seed` is given. Restart keeps the seed.
- Enemy drops are credited at the kill; the flying crystal is cosmetic.
- Kamikaze Factory: no instant kill (repeatable, so damage is high instead);
  factories keep building during the build phase; a drone keeps chasing its
  target even if it leaves the beacon circle; selling a factory leaves its
  drones in flight. The self-test bot plants beacons halfway along a path.
- Auto start (A / panel toggle, off by default) is UI-only: it queues a normal
  `CMD_START_ROUND` after `kAutoStartDelay` s of sim time in the build phase,
  so replays are unaffected. The setting carries over to Restart and new games.
- Targeting is always "first" (furthest along the path); there are no
  targeting modes yet.
- Benchmark "total drones" = enemies + up to 40 placed drones. The max-60-FPS
  search uses the grid and measures full frame time (update + render).
