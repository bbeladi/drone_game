#ifndef SCORE_MANAGER_H
#define SCORE_MANAGER_H

class ScoreManager {
public:
    int score;
    int waveNumber;          // current (or upcoming) round, starts at 1
    int crystalsCollected;   // total crystals earned this game
    int enemiesDestroyed;

    ScoreManager();
    void addScore(int points);
    void nextWave();
};

#endif
