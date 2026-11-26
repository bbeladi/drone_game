#include "ScoreManager.h"

ScoreManager::ScoreManager()
    : score(0), waveNumber(1), crystalsCollected(0), enemiesDestroyed(0) {}

void ScoreManager::addScore(int points) {
    score += points;
}

void ScoreManager::nextWave() {
    waveNumber++;
}
