# Swarm Commander: The Autonomous Defense Protocol

## Concept
A tactical, top-down strategy / management action game built in clean, high-performance C++ using an immersive ASCII/Terminal interface. 

You play as the **Operator**, commanding a neural-linked swarm of autonomous drones to defend a central **Command Base** and harvest **Energy Crystals** against increasingly aggressive waves of rogue corrupted machines and anomalies.

---

## Architecture & Systems

### 1. Game Loop & Engine (`Game.h`, `Game.cpp`, `main.cpp`)
- Fixed-timestep real-time loop (~60 FPS target logic, responsive terminal input handling).
- Manages game states: `MENU`, `PLAYING`, `SHOP`, `GAME_OVER`, `VICTORY`.
- Coordinates sub-systems: Input, Simulation, Spatial Grid, Wave Management, Rendering.

### 2. The Operator (`Operator.h`, `Operator.cpp`)
- Player entity moving within the command radius.
- Manages player energy, manual designation tools (deploying beacons, calling emergency overrides), and interaction with shop/upgrades.

### 3. Swarm & Drones (`Swarm.h`, `Swarm.cpp`, `Drone.cpp`)
- **Drone Types**:
  - `Scout`: High speed, reveals fog/threats, low health/damage.
  - `Assault`: Balanced combat drone, engages enemies autonomously or follows target beacons.
  - `Harvester`: Extracts Energy Crystals and deposits them at the Command Base.
  - `Shield`: Projects protective fields around the Command Base or clumped swarm units.
- **Flocking & AI**: Boids-style separation, alignment, cohesion coupled with target prioritization.

### 4. Command Base & Beacons (`CommandBase.h`, `Beacon.h`, `CommandBase.cpp`, `Beacon.cpp`)
- **Command Base**: The core heart. If destroyed, game over. Can be upgraded with automated turrets or heavier armor.
- **Beacons**: Tactical markers placed by the Operator to direct swarm behavior (`GOTO`, `DEFEND`, `HARVEST`, `FOCUS_FIRE`).

### 5. Economy & Upgrades (`EnergyCrystal.h`, `Upgrade.h`, `EnergyCrystal.cpp`, `Upgrade.cpp`)
- **Crystals**: Spawn in the field; harvesters collect them to add to team energy reserves.
- **Upgrades**: Shop interface between waves to upgrade drone count, speed, fire rate, armor, and base defenses.

### 6. Waves & Enemies (`WaveManager.h`, `WaveManager.cpp`)
- Escalating difficulty tiers: Scout swarms, Siege behemoths, Stealth glitch units, Swarm-disrupting EMP bosses.

### 7. Spatial Optimization & Utilities (`SpatialGrid.h`, `utils.h`, `SpatialGrid.cpp`, `utils.cpp`)
- Fast 2D spatial hashing grid for efficient collision detection and boid neighbor searches among hundreds of entities.

### 8. Renderer (`Renderer.h`, `Renderer.cpp`)
- High-performance double-buffered ASCII terminal renderer with color highlighting and tactical HUD.
