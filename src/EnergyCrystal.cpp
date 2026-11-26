#include "EnergyCrystal.h"

EnergyCrystal::EnergyCrystal(int id, Vector2 pos, float val)
    : id(id), position(pos), value(val), isBeingHarvested(false) {}
