#ifndef ENERGY_CRYSTAL_H
#define ENERGY_CRYSTAL_H

#include "utils.h"

class EnergyCrystal {
public:
    int id;
    Vector2 position;
    float value;
    bool isBeingHarvested;

    EnergyCrystal(int id, Vector2 pos, float val);
};

#endif
