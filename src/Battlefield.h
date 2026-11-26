#ifndef BATTLEFIELD_H
#define BATTLEFIELD_H

struct Map;
class ShapeBatch;

// Static battlefield scenery under the map: grass, dirt roads along the enemy
// paths, scorch marks, shell craters, sandbag walls, burnt-out wrecks, trees
// and bushes. Pure decoration: nothing here affects gameplay or the
// simulation (you can still build on top of trees).
//
// Placement is seeded from the map seed, so each map looks different but the
// same map always looks the same. Build it once per map and reuse the batch.
// Colors, counts and sizes are named constants at the top of Battlefield.cpp.
void buildBattlefield(const Map& map, ShapeBatch& out);

#endif
