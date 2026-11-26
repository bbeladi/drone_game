#ifndef HOME_BASE_H
#define HOME_BASE_H

#include "Config.h"
#include "utils.h"

class ShapeBatch;

// The player's home base (the Core), seen from above: a walled compound with
// a sliding gate, guard booth, four arched hangar tents, watchtowers and
// supply crates, built from simple shapes in the instanced ShapeRenderer.
//
// This class is visual only. The gameplay side stays where it was:
//   - health / game over: CommandBase + Simulation (cfg::kCoreMaxHealth)
//   - solid footprint + gate entrance: Map::isBuildable / Map::generate,
//     using the kBase* constants in Config.h
// Layout, colors and sizes are named constants at the top of HomeBase.cpp.
class HomeBase {
public:
    explicit HomeBase(Vector2 centerPos = Vector2(), float half = cfg::kBaseHalfSize)
        : center(centerPos), halfSize(half) {}

    Vector2 center;   // world position (= Map::core)
    float halfSize;   // half the side of the walled square, world units

    // ground: drawn under the drone sprites (pad, tents, walls, towers...)
    // overlay: drawn over the sprites (damage smoke, health bar)
    void draw(ShapeBatch& ground, ShapeBatch& overlay, float health, float maxHealth, float time) const;
};

#endif
