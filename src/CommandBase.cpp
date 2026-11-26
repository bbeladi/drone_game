#include "CommandBase.h"

CommandBase::CommandBase(Vector2 pos, float maxHp, float maxShieldValue, float regen)
    : position(pos), health(maxHp), maxHealth(maxHp), shield(maxShieldValue),
      maxShield(maxShieldValue), shieldRegen(regen), level(1) {}

void CommandBase::update(float dt) {
    // Regenerate shield slowly over time
    if (shield < maxShield) {
        shield = std::min(maxShield, shield + shieldRegen * dt);
    }
}

void CommandBase::takeDamage(float amount) {
    if (shield > 0.0f) {
        if (shield >= amount) {
            shield -= amount;
            amount = 0.0f;
        } else {
            amount -= shield;
            shield = 0.0f;
        }
    }
    if (amount > 0.0f) {
        health -= amount;
        if (health < 0.0f) health = 0.0f;
    }
}

bool CommandBase::isDestroyed() const {
    return health <= 0.0f;
}

void CommandBase::repair(float amount) {
    health = std::min(maxHealth, health + amount);
}
