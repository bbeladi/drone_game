#ifndef COMMAND_BASE_H
#define COMMAND_BASE_H

#include "utils.h"

// The player's Core. Enemies that reach it call takeDamage().
class CommandBase {
public:
    Vector2 position;
    float health;
    float maxHealth;
    float shield;
    float maxShield;
    float shieldRegen;   // shield points per second
    int level;

    explicit CommandBase(Vector2 pos = Vector2(), float maxHp = 500.0f,
                         float maxShieldValue = 0.0f, float regen = 0.0f);

    void update(float dt);
    void takeDamage(float amount);
    bool isDestroyed() const;
    void repair(float amount);
};

#endif
