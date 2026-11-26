#include "Game.h"

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#ifdef _OPENMP
#include <omp.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "Battlefield.h"
#include "HomeBase.h"
#include "Modes.h"
#include "ShapeRenderer.h"
#include "Simulation.h"
#include "SpriteAtlas.h"
#include "SpriteRenderer.h"

using namespace cfg;

namespace {

constexpr float kPanelW = 280.0f;
constexpr float kRightPanelW = 300.0f;
constexpr float kPi = 3.14159265f;
const char* kReplayFile = "last_game.replay";
const char* kBenchCsv = "benchmark_results.csv";

struct Rect {
    float x, y, w, h;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

const Color kText(0.90f, 0.93f, 0.97f);
const Color kDim(0.58f, 0.63f, 0.70f);
const Color kAccent(0.35f, 0.80f, 1.00f);
const Color kCrystal(0.45f, 1.00f, 0.90f);
const Color kGood(0.40f, 0.90f, 0.45f);
const Color kWarn(1.00f, 0.70f, 0.25f);
const Color kBad(1.00f, 0.35f, 0.30f);
const Color kPanelBg(0.06f, 0.07f, 0.10f, 0.97f);
const Color kPanelEdge(0.22f, 0.30f, 0.42f);

enum class Screen { MENU, DIFFICULTY, HELP, PLAYING, PAUSED, GAME_OVER, BENCHMARK };

Color droneColor(int t) { return Color(kDrones[t].r, kDrones[t].g, kDrones[t].b); }
Color difficultyColor(const DifficultySettings& d) { return Color(d.r, d.g, d.b); }

// Rotor animation frame and LED blink state for a drone at time t.
int rotorFrame(float t, int seed) { return static_cast<int>(t * 24.0f + seed) % sprites::kRotorFrames; }
bool ledBlink(float t, int seed, float period) {
    return std::fmod(t + seed * 0.37f, period) < period * 0.5f;
}

// Placed (friendly) drone sprite. `angle` = facing direction. The Kamikaze Factory is a
// building: drawn upright, with a smoke animation and a light while `ready` > 0.
void drawDroneSprite(SpriteBatch& sb, int type, Vector2 c, float half, float angle, float t, int ready,
                     float alpha = 1.0f, int seed = 0) {
    if (type == DRONE_KAMIKAZE) {
        const int smoke = static_cast<int>(t * 5.0f + seed) % sprites::kRotorFrames;
        const bool lit = ready > 0 && ledBlink(t, seed, 0.6f);
        sb.add(c.x, c.y, 0.0f, half, sprites::SPR_FACTORY, sprites::frameIndex(smoke, lit), kFriendlyTint[0],
               kFriendlyTint[1], kFriendlyTint[2], alpha);
        return;
    }
    const int frame = sprites::frameIndex(rotorFrame(t, seed), ledBlink(t, seed, 0.9f));
    sb.add(c.x, c.y, angle, half, type, frame, kFriendlyTint[0], kFriendlyTint[1], kFriendlyTint[2], alpha);
}

// A launched kamikaze drone (fast red-blinking warhead light).
void drawKamikazeDrone(SpriteBatch& sb, Vector2 c, float half, float angle, float t, int seed, float alpha = 1.0f) {
    const int frame = sprites::frameIndex(rotorFrame(t, seed), ledBlink(t, seed, 0.16f));
    sb.add(c.x, c.y, angle, half, sprites::SPR_KAMIKAZE, frame, kFriendlyTint[0], kFriendlyTint[1], kFriendlyTint[2],
           alpha);
}

void dashedLine(ShapeBatch& b, Vector2 a, Vector2 c, float thickness, const Color& col) {
    const Vector2 d = c - a;
    const float len = d.length();
    if (len < 1.0f) return;
    const Vector2 u = d / len;
    for (float s = 0.0f; s < len; s += 16.0f) b.line(a + u * s, a + u * std::min(len, s + 9.0f), thickness, col);
}

// Facing angle for a placed drone: shooters face their aim; Miner slowly turns.
float droneFacing(const PlacedDrone& d, float t) {
    if (d.type == DRONE_MINER) return -kPi / 2 + 0.35f * std::sin(t * 0.7f + d.id);
    return d.aim;
}

std::string modText(const Mod& m, int type) {
    char buf[64];
    buf[0] = '\0';
    const bool factory = type == DRONE_KAMIKAZE;
    switch (m.stat) {
        case STAT_DAMAGE_MUL:    std::snprintf(buf, sizeof(buf), "x%.2f damage", m.value); break;
        case STAT_INTERVAL_MUL:  std::snprintf(buf, sizeof(buf), factory ? "+%.0f%% build speed" : "+%.0f%% fire rate",
                                               (1.0f / m.value - 1.0f) * 100.0f); break;
        case STAT_RANGE_ADD:     std::snprintf(buf, sizeof(buf), factory ? "+%.0f beacon radius" : "+%.0f range", m.value); break;
        case STAT_CAPACITY_ADD:  std::snprintf(buf, sizeof(buf), "+%.0f hangar slots", m.value); break;
        case STAT_PIERCE_ADD:    std::snprintf(buf, sizeof(buf), "+%.0f pierce", m.value); break;
        case STAT_BLAST_ADD:     std::snprintf(buf, sizeof(buf), "+%.0f blast radius", m.value); break;
        case STAT_MINE_RATE_ADD: std::snprintf(buf, sizeof(buf), "+%.2f crystals/s", m.value); break;
        case STAT_STORAGE_ADD:   std::snprintf(buf, sizeof(buf), "+%.0f storage", m.value); break;
        default: break;
    }
    return buf;
}

std::string tierText(const TierDef& t, int type) {
    std::string s = modText(t.a, type);
    const std::string b = modText(t.b, type);
    if (!b.empty()) s += ", " + b;
    return s;
}

// ------------------------------------------------------------------ benchmark data

struct BenchRow {
    std::string test;   // "update" or "max60"
    int drones;
    bool grid;
    int threads;
    double updateMs, speedup, frameMs, fps;
};

struct BenchState {
    enum Stage { FIXED, MAXSEARCH, DONE } stage = FIXED;
    struct Job { int drones; bool grid; int threads; };
    std::vector<Job> jobs;
    size_t job = 0;
    int frame = 0;
    int warmup = 30, measure = 240;
    double updSum = 0.0, frameSum = 0.0;
    std::vector<BenchRow> rows;
    // max-drone search
    int threadIdx = 0;
    int probe = 0, lo = 0, hi = 0;
    std::string status;
};

// ------------------------------------------------------------------ app

class App {
public:
    int run(const GameOptions& opt);

private:
    // lifecycle
    bool initWindow();
    void shutdown();
    void startGame(bool sameSeed);
    void leaveGame();
    void saveLastReplay();
    void setThreads(int n);

    // per-frame
    void handleKey(int key);
    void updateSimulation(double frameTime);
    void computeWorldView(float areaX, float areaY, float areaW, float areaH);
    Vector2 screenToWorld(float sx, float sy) const { return Vector2((sx - ox_) / ppu_, (sy - oy_) / ppu_); }

    // drawing
    void drawWorld(bool interactiveMap);
    void drawLeftPanel();
    void drawRightPanel();
    void drawPerfBox(float x, float y, float w);
    void drawMenu(float time);
    void drawMenuBackground(float time);
    void drawDifficultySelect(float time);   // shown after START GAME, before the match
    void drawModeBadge();                    // "MODE: WARFARE" in the top-left corner of the map
    void runPreview();                       // --preview play: bot plays ahead headlessly
    void drawHelp();
    void drawPauseMenu();
    void drawGameOver();
    void drawBenchmark();
    void handleMapClick();
    void cancelPlacement() { placing_ = -1; beaconStage_ = false; movingBeacon_ = -1; }
    void drawBeacon(const Vector2& p, float radius, float t, float strength);
    void updateAutoStart();
    void toggleAutoStart();
    float autoStartRemaining() const;   // seconds until auto start, or -1 if not counting

    // immediate-mode UI helpers
    bool button(const Rect& r, const char* label, bool enabled = true, float scale = 1.8f);
    void blockClicks(const Rect& r) { if (click_ && r.contains(mx_, my_)) clickUsed_ = true; }

    // benchmark
    void benchStartJob();
    void benchFrame(double frameMs);
    void benchFinish();

    GLFWwindow* win_ = nullptr;
    int fbW_ = 1280, fbH_ = 720;
    ShapeRenderer shapes_;
    SpriteRenderer spriteRenderer_;
    ShapeBatch under_, over_, ui_;
    ShapeBatch terrain_;                     // static battlefield scenery, rebuilt when the map changes
    uint64_t terrainSeed_ = UINT64_MAX;
    SpriteBatch sprites_, uiSprites_;   // world sprites (1 instanced draw), UI icons (1 instanced draw)

    GameOptions opt_;
    Simulation sim_;
    bool gameActive_ = false;
    uint64_t currentSeed_ = 0;
    int gamesStarted_ = 0;
    Difficulty difficulty_ = Difficulty::Hard;   // chosen on the select screen; Restart keeps it
    int diffCursor_ = 1;                         // keyboard highlight on the select screen

    Screen screen_ = Screen::MENU;
    Screen helpReturn_ = Screen::MENU;
    int placing_ = -1;
    int selected_ = -1;
    bool beaconStage_ = false;      // placing a Kamikaze Factory: spot chosen, now picking its beacon
    Vector2 factorySpot_;
    int movingBeacon_ = -1;         // factory id whose beacon the next map click moves
    bool fastForward_ = false;
    bool autoStart_ = false;            // UI option: queue CMD_START_ROUND after kAutoStartDelay of build phase
    uint64_t autoStartFrom_ = UINT64_MAX;   // sim tick the current countdown began (UINT64_MAX = not counting)
    bool quit_ = false;
    std::string toast_;
    double toastTime_ = 0.0;

    int threads_ = 1, maxThreads_ = 1;
    bool vsync_ = true;

    // input
    float mx_ = 0, my_ = 0;
    bool click_ = false, rclick_ = false, clickUsed_ = false, shift_ = false;
    bool interactive_ = true;
    std::vector<int> keys_;

    // world view (world -> screen pixels)
    float ppu_ = 1.0f, ox_ = 0.0f, oy_ = 0.0f;
    float worldView_[4] = {1, 1, 0, 0};
    float uiView_[4] = {1, 1, 0, 0};

    // timing / stats
    double acc_ = 0.0;
    double fps_ = 0.0, avgStepMs_ = 0.0;
    double statTimer_ = 0.0, stepMsSum_ = 0.0;
    int statFrames_ = 0, statSteps_ = 0;
    double time_ = 0.0;

    BenchState bench_;

    friend void keyCallback(GLFWwindow*, int, int, int, int);
    friend void mouseCallback(GLFWwindow*, int, int, int);
    friend void fbCallback(GLFWwindow*, int, int);
};

void keyCallback(GLFWwindow* w, int key, int, int action, int mods) {
    App* app = static_cast<App*>(glfwGetWindowUserPointer(w));
    app->shift_ = (mods & GLFW_MOD_SHIFT) != 0;
    if (action == GLFW_PRESS || action == GLFW_REPEAT) app->keys_.push_back(key);
}

void mouseCallback(GLFWwindow* w, int button, int action, int mods) {
    App* app = static_cast<App*>(glfwGetWindowUserPointer(w));
    app->shift_ = (mods & GLFW_MOD_SHIFT) != 0;
    if (action != GLFW_PRESS) return;
    if (button == GLFW_MOUSE_BUTTON_LEFT) app->click_ = true;
    if (button == GLFW_MOUSE_BUTTON_RIGHT) app->rclick_ = true;
}

void fbCallback(GLFWwindow* w, int width, int height) {
    App* app = static_cast<App*>(glfwGetWindowUserPointer(w));
    app->fbW_ = width;
    app->fbH_ = height;
}

// ============================================================ lifecycle

bool App::initWindow() {
    if (!glfwInit()) { std::fprintf(stderr, "Failed to initialize GLFW\n"); return false; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    win_ = glfwCreateWindow(1440, 860, "Swarm Commander", nullptr, nullptr);
    if (!win_) { std::fprintf(stderr, "Failed to create window (OpenGL 3.3 core required)\n"); glfwTerminate(); return false; }
    glfwMakeContextCurrent(win_);
    if (!gladLoadGL(glfwGetProcAddress)) { std::fprintf(stderr, "Failed to load OpenGL via GLAD\n"); return false; }
    std::printf("OpenGL %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    glfwSetWindowUserPointer(win_, this);
    glfwSetKeyCallback(win_, keyCallback);
    glfwSetMouseButtonCallback(win_, mouseCallback);
    glfwSetFramebufferSizeCallback(win_, fbCallback);
    glfwGetFramebufferSize(win_, &fbW_, &fbH_);
    glfwSwapInterval(vsync_ ? 1 : 0);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return shapes_.init() && spriteRenderer_.init();
}

void App::shutdown() {
    shapes_.shutdown();
    spriteRenderer_.shutdown();
    if (win_) glfwDestroyWindow(win_);
    glfwTerminate();
}

void App::setThreads(int n) {
    threads_ = std::max(1, std::min(n, maxThreads_));
#ifdef _OPENMP
    omp_set_num_threads(threads_);
#endif
}

void App::startGame(bool sameSeed) {
    if (!sameSeed) {
        if (opt_.seedGiven) currentSeed_ = opt_.seed;
        else currentSeed_ = mix64(static_cast<uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()) +
                                  static_cast<uint64_t>(gamesStarted_)) % 1000000000ULL;
    }
    ++gamesStarted_;
    const bool grid = gameActive_ ? sim_.useGrid : !opt_.noGrid;
    sim_.newGame(currentSeed_, difficulty_);
    sim_.useGrid = grid;
    gameActive_ = true;
    cancelPlacement();
    selected_ = -1;
    fastForward_ = false;
    autoStartFrom_ = UINT64_MAX;   // autoStart_ itself is a preference and survives restarts
    acc_ = 0.0;
    screen_ = Screen::PLAYING;
}

void App::saveLastReplay() {
    if (!gameActive_ || sim_.benchmark || sim_.tick == 0) return;
    if (saveReplay(sim_, kReplayFile))
        std::printf("Replay saved to %s (seed %llu, %llu ticks). Verify with --replay %s\n", kReplayFile,
                    static_cast<unsigned long long>(sim_.seed), static_cast<unsigned long long>(sim_.tick), kReplayFile);
}

void App::leaveGame() {
    if (screen_ != Screen::GAME_OVER) saveLastReplay();
    gameActive_ = false;
    screen_ = Screen::MENU;
}

// ============================================================ main loop

int App::run(const GameOptions& opt) {
    opt_ = opt;
#ifdef _OPENMP
    maxThreads_ = omp_get_num_procs();
#endif
    if (!initWindow()) { shutdown(); return 1; }
    setThreads(opt.threads > 0 ? opt.threads : maxThreads_);

    if (opt.benchmark) {
        screen_ = Screen::BENCHMARK;
        vsync_ = false;
        glfwSwapInterval(0);
        bench_.measure = std::max(30, opt.benchFrames);
        for (int n : {1000, 2500, 5000})
            for (int g = 0; g < 2; ++g)
                for (int t : {1, 2, 4, 8}) bench_.jobs.push_back({n, g == 0, t});
        benchStartJob();
    } else if (opt.preview) {
        difficulty_ = opt.difficulty;
        diffCursor_ = static_cast<int>(opt.difficulty);
        if (std::strcmp(opt.preview, "difficulty") == 0) screen_ = Screen::DIFFICULTY;
        else if (std::strcmp(opt.preview, "play") == 0) runPreview();
    } else {
        diffCursor_ = static_cast<int>(opt.difficulty);
    }

    double prev = glfwGetTime();
    while (!glfwWindowShouldClose(win_) && !quit_) {
        const double now = glfwGetTime();
        const double rawFrame = now - prev;
        const double frameTime = std::min(rawFrame, 0.25);
        prev = now;
        time_ += frameTime;

        // ---- input ----
        click_ = rclick_ = clickUsed_ = false;
        keys_.clear();
        glfwPollEvents();
        int winW = 1, winH = 1;
        glfwGetWindowSize(win_, &winW, &winH);
        double cx, cy;
        glfwGetCursorPos(win_, &cx, &cy);
        mx_ = static_cast<float>(cx * fbW_ / std::max(winW, 1));
        my_ = static_cast<float>(cy * fbH_ / std::max(winH, 1));
        for (int key : keys_) handleKey(key);

        // ---- simulation ----
        if (screen_ == Screen::PLAYING) updateAutoStart();
        if (screen_ == Screen::PLAYING) updateSimulation(frameTime);
        if (screen_ == Screen::BENCHMARK) benchFrame(rawFrame * 1000.0);
        if (gameActive_ && screen_ == Screen::PLAYING && sim_.phase == Phase::GAME_OVER) {
            screen_ = Screen::GAME_OVER;
            placing_ = selected_ = -1;
            saveLastReplay();
        }
        if (selected_ >= 0 && !sim_.findDrone(selected_)) selected_ = -1;

        // ---- render ----
        glViewport(0, 0, fbW_, fbH_);
        glClearColor(0.03f, 0.035f, 0.05f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        uiView_[0] = 2.0f / fbW_; uiView_[1] = -2.0f / fbH_; uiView_[2] = -1.0f; uiView_[3] = 1.0f;
        // Draw order: map shapes -> world sprites -> world overlays -> UI shapes -> UI sprites.
        auto flush = [&]() {
            shapes_.draw(under_, worldView_);
            spriteRenderer_.draw(sprites_, worldView_);
            shapes_.draw(over_, worldView_);
            shapes_.draw(ui_, uiView_);
            spriteRenderer_.draw(uiSprites_, uiView_);
            under_.clear(); over_.clear(); ui_.clear();
            sprites_.clear(); uiSprites_.clear();
        };
        flush();

        const bool inGame = gameActive_ && (screen_ == Screen::PLAYING || screen_ == Screen::PAUSED ||
                                            screen_ == Screen::GAME_OVER ||
                                            (screen_ == Screen::HELP && helpReturn_ != Screen::MENU));
        if (inGame) {
            computeWorldView(kPanelW, 0.0f, fbW_ - kPanelW, static_cast<float>(fbH_));
            interactive_ = (screen_ == Screen::PLAYING);
            drawLeftPanel();
            if (selected_ >= 0) drawRightPanel();
            drawWorld(interactive_);
            drawModeBadge();
            if (interactive_) handleMapClick();
            interactive_ = true;
            flush();   // overlays below go on top of the game + panel icons
            if (screen_ == Screen::PAUSED) drawPauseMenu();
            if (screen_ == Screen::GAME_OVER) drawGameOver();
            if (screen_ == Screen::HELP) drawHelp();
        } else if (screen_ == Screen::MENU) {
            drawMenu(static_cast<float>(time_));
        } else if (screen_ == Screen::DIFFICULTY) {
            drawDifficultySelect(static_cast<float>(time_));
        } else if (screen_ == Screen::HELP) {
            drawHelp();
        } else if (screen_ == Screen::BENCHMARK) {
            computeWorldView(420.0f, 0.0f, fbW_ - 420.0f, static_cast<float>(fbH_));
            interactive_ = false;
            drawWorld(false);
            interactive_ = true;
            drawBenchmark();
        }

        flush();
        if (opt_.screenshot && time_ > 2.0) {
            std::vector<uint8_t> px(static_cast<size_t>(fbW_) * fbH_ * 4), flipped(px.size());
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, fbW_, fbH_, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            for (int y = 0; y < fbH_; ++y)
                std::copy(px.begin() + static_cast<long>(y) * fbW_ * 4, px.begin() + static_cast<long>(y + 1) * fbW_ * 4,
                          flipped.begin() + static_cast<long>(fbH_ - 1 - y) * fbW_ * 4);
            for (size_t k = 3; k < flipped.size(); k += 4) flipped[k] = 255;
            std::printf("%s screenshot %s\n", sprites::writePng(opt_.screenshot, fbW_, fbH_, flipped.data()) ? "Saved" : "FAILED", opt_.screenshot);
            quit_ = true;
        }
        glfwSwapBuffers(win_);

        // ---- stats ----
        ++statFrames_;
        statTimer_ += rawFrame;
        if (statTimer_ >= 0.5) {
            fps_ = statFrames_ / statTimer_;
            if (statSteps_ > 0) avgStepMs_ = stepMsSum_ / statSteps_;
            statTimer_ = stepMsSum_ = 0.0;
            statFrames_ = statSteps_ = 0;
            char title[200];
            std::snprintf(title, sizeof(title), "Swarm Commander | drones %d | threads %d/%d | %s | FPS %.0f | update %.3f ms",
                          gameActive_ || screen_ == Screen::BENCHMARK ? sim_.totalDroneCount() : 0, threads_,
                          maxThreads_, sim_.useGrid ? "grid" : "brute force", fps_, avgStepMs_);
            glfwSetWindowTitle(win_, title);
        }
    }

    if (gameActive_ && screen_ != Screen::GAME_OVER) saveLastReplay();
    shutdown();
    return 0;
}

void App::updateSimulation(double frameTime) {
    acc_ += frameTime;
    const int perTick = fastForward_ ? kFastForwardSpeed : 1;
    int steps = 0;
    while (acc_ >= kSimDt && steps < 8) {
        for (int s = 0; s < perTick; ++s) {
            sim_.step();
            stepMsSum_ += sim_.lastStepMs;
            ++statSteps_;
        }
        acc_ -= kSimDt;
        ++steps;
    }
    if (steps == 8) acc_ = 0.0;
}

// Auto-start is purely a UI convenience: it queues the same CMD_START_ROUND the
// button does, so the command log / replays stay exact. The countdown is measured
// in sim ticks, so it freezes while paused and runs faster in fast-forward.
float App::autoStartRemaining() const {
    if (!autoStart_ || sim_.phase != Phase::BUILD || autoStartFrom_ == UINT64_MAX) return -1.0f;
    const float elapsed = static_cast<float>(sim_.tick - autoStartFrom_) * kSimDt;
    return std::max(0.0f, kAutoStartDelay * sim_.diff().autoStartDelay - elapsed);
}

void App::updateAutoStart() {
    if (!autoStart_ || sim_.phase != Phase::BUILD) { autoStartFrom_ = UINT64_MAX; return; }
    if (autoStartFrom_ == UINT64_MAX) autoStartFrom_ = sim_.tick;
    if (autoStartRemaining() <= 0.0f) {
        Command c; c.type = CMD_START_ROUND; sim_.queue(c);
        autoStartFrom_ = UINT64_MAX;
    }
}

void App::toggleAutoStart() {
    autoStart_ = !autoStart_;
    autoStartFrom_ = UINT64_MAX;   // fresh full countdown when turned on
}

void App::handleKey(int key) {
    // Global performance controls (work everywhere).
    switch (key) {
        case GLFW_KEY_LEFT_BRACKET:  setThreads(threads_ / 2); return;
        case GLFW_KEY_RIGHT_BRACKET: setThreads(threads_ * 2); return;
        case GLFW_KEY_G: if (screen_ != Screen::BENCHMARK) sim_.useGrid = !sim_.useGrid; return;
        case GLFW_KEY_V: if (screen_ != Screen::BENCHMARK) { vsync_ = !vsync_; glfwSwapInterval(vsync_ ? 1 : 0); } return;
        default: break;
    }
    switch (screen_) {
        case Screen::MENU:
            if (key == GLFW_KEY_ENTER) screen_ = Screen::DIFFICULTY;
            break;
        case Screen::DIFFICULTY:
            if (key == GLFW_KEY_ESCAPE || key == GLFW_KEY_BACKSPACE) screen_ = Screen::MENU;
            else if (key == GLFW_KEY_UP || key == GLFW_KEY_W) diffCursor_ = (diffCursor_ + kDifficultyCount - 1) % kDifficultyCount;
            else if (key == GLFW_KEY_DOWN || key == GLFW_KEY_S) diffCursor_ = (diffCursor_ + 1) % kDifficultyCount;
            else if (key >= GLFW_KEY_1 && key < GLFW_KEY_1 + kDifficultyCount) {
                difficulty_ = static_cast<Difficulty>(key - GLFW_KEY_1);
                diffCursor_ = key - GLFW_KEY_1;
                startGame(false);
            } else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_SPACE) {
                difficulty_ = static_cast<Difficulty>(diffCursor_);
                startGame(false);
            }
            break;
        case Screen::HELP:
            if (key == GLFW_KEY_ESCAPE || key == GLFW_KEY_BACKSPACE) screen_ = helpReturn_;
            break;
        case Screen::PAUSED:
            if (key == GLFW_KEY_ESCAPE) screen_ = Screen::PLAYING;
            break;
        case Screen::GAME_OVER:
            if (key == GLFW_KEY_ENTER) startGame(true);
            break;
        case Screen::BENCHMARK:
            if (key == GLFW_KEY_ESCAPE) quit_ = true;
            break;
        case Screen::PLAYING: {
            if (key == GLFW_KEY_ESCAPE) {
                if (placing_ >= 0 || movingBeacon_ >= 0) cancelPlacement();
                else { screen_ = Screen::PAUSED; acc_ = 0.0; }
            } else if (key >= GLFW_KEY_1 && key <= GLFW_KEY_4) {
                const int t = key - GLFW_KEY_1;
                if (sim_.crystals >= kDrones[t].cost) { cancelPlacement(); placing_ = t; selected_ = -1; }
            } else if (key == GLFW_KEY_SPACE) {
                Command c; c.type = CMD_START_ROUND; sim_.queue(c);
            } else if (key == GLFW_KEY_F) {
                fastForward_ = !fastForward_;
            } else if (key == GLFW_KEY_A) {
                toggleAutoStart();
            } else if (key == GLFW_KEY_H) {
                helpReturn_ = Screen::PLAYING;
                screen_ = Screen::HELP;
            } else if (selected_ >= 0) {
                const PlacedDrone* d = sim_.findDrone(selected_);
                if (!d) break;
                Command c;
                c.a = d->id;
                if (key == GLFW_KEY_B && d->type == DRONE_KAMIKAZE) { cancelPlacement(); movingBeacon_ = d->id; }
                else if (key == GLFW_KEY_DELETE || key == GLFW_KEY_BACKSPACE) { c.type = CMD_SELL; sim_.queue(c); }
                else if (key == GLFW_KEY_Z || key == GLFW_KEY_X || key == GLFW_KEY_C) {
                    c.type = CMD_UPGRADE;
                    c.b = key == GLFW_KEY_Z ? 0 : key == GLFW_KEY_X ? 1 : 2;
                    sim_.queue(c);
                }
            }
            break;
        }
    }
}

void App::computeWorldView(float ax, float ay, float aw, float ah) {
    const float margin = 12.0f;
    ppu_ = std::min((aw - 2 * margin) / kWorldW, (ah - 2 * margin) / kWorldH);
    ppu_ = std::max(ppu_, 0.05f);
    ox_ = ax + (aw - kWorldW * ppu_) * 0.5f;
    oy_ = ay + (ah - kWorldH * ppu_) * 0.5f;
    worldView_[0] = 2.0f * ppu_ / fbW_;
    worldView_[1] = -2.0f * ppu_ / fbH_;
    worldView_[2] = 2.0f * ox_ / fbW_ - 1.0f;
    worldView_[3] = 1.0f - 2.0f * oy_ / fbH_;
}

// ============================================================ world

void App::drawWorld(bool interactiveMap) {
    const float t = static_cast<float>(time_);
    // Battlefield scenery (grass, dirt roads, trees...): built once per map, copied each frame.
    if (terrainSeed_ != sim_.map.seed) {
        buildBattlefield(sim_.map, terrain_);
        terrainSeed_ = sim_.map.seed;
    }
    under_.items.insert(under_.items.end(), terrain_.items.begin(), terrain_.items.end());

    // Moving chevrons show the direction enemies travel.
    for (const Path& p : sim_.map.paths)
        for (float d = std::fmod(t * 40.0f, 80.0f); d < p.length; d += 80.0f) {
            Vector2 pos, dir;
            p.sample(d, pos, dir);
            under_.triangle(pos.x, pos.y, 6.0f, std::atan2(dir.y, dir.x), Color(0.2f, 0.14f, 0.08f, 0.35f));
        }
    // Spawn points.
    for (const Path& p : sim_.map.paths) {
        under_.circle(p.pts[0].x, p.pts[0].y, 30.0f, kBad.withAlpha(0.12f));
        under_.ring(p.pts[0].x, p.pts[0].y, 30.0f, 3.0f, kBad.withAlpha(0.7f));
    }
    // Home base (the Core): walled compound + health bar.
    HomeBase(sim_.map.core).draw(under_, over_, sim_.core.health, sim_.core.maxHealth, t);

    // Enemy drones -> sprite instances (filled in parallel), drawn in ONE instanced call
    // together with the placed drones and explosions below.
    const Swarm& e = sim_.enemies;
    const int n = e.size();
    const size_t base = sprites_.items.size();
    sprites_.items.resize(base + static_cast<size_t>(n));
    const int tickNow = static_cast<int>(sim_.tick);
    #pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i) {
        const int type = e.type[i];
        const float* tint = type == ENEMY_BOSS ? kBossTint : kEnemyTint;
        const int age = tickNow - e.lastHit[i];
        const float flash = age >= 0 && age < kHitFlashTicks ? 0.65f * (1.0f - static_cast<float>(age) / kHitFlashTicks) : 0.0f;
        const float period = type == ENEMY_BOSS ? 0.5f : 0.8f;
        const int frame = sprites::frameIndex(rotorFrame(t, e.id[i]), ledBlink(t, e.id[i], period));
        sprites_.items[base + i] = SpriteBatch::make(e.pos[i].x, e.pos[i].y, e.heading[i],
                                                     e.radius[i] * kEnemySpriteScale, sprites::SPR_ENEMY_BASIC + type,
                                                     frame, tint[0], tint[1], tint[2], 1.0f, flash);
    }
    // Health bars for the big ones.
    for (int i = 0; i < n; ++i) {
        if (e.type[i] != ENEMY_BOSS && e.type[i] != ENEMY_ARMORED) continue;
        if (e.hp[i] >= e.maxHp[i] && e.type[i] != ENEMY_BOSS) continue;
        const float w = e.radius[i] * 2.4f, f = clamp(e.hp[i] / e.maxHp[i], 0.0f, 1.0f);
        over_.rectTL(e.pos[i].x - w / 2, e.pos[i].y - e.radius[i] - 9, w, 4, Color(0, 0, 0, 0.6f));
        over_.rectTL(e.pos[i].x - w / 2, e.pos[i].y - e.radius[i] - 9, w * f, 4, kBad);
    }

    // Kamikaze Factory beacons (selected one brighter, linked to its factory).
    for (const PlacedDrone& d : sim_.drones) {
        if (d.type != DRONE_KAMIKAZE) continue;
        const bool sel = d.id == selected_;
        if (sel) dashedLine(under_, d.pos, d.beacon, 2.0f, kAccent.withAlpha(0.55f));
        drawBeacon(d.beacon, d.stats.range, t + d.id * 0.37f, sel ? 2.0f : 1.0f);
    }

    // Placed drones.
    const int hoverId = interactiveMap && placing_ < 0 && movingBeacon_ < 0 ? sim_.droneAt(screenToWorld(mx_, my_)) : -1;
    for (const PlacedDrone& d : sim_.drones) {
        // Pad + selection/range rings go UNDER the sprites.
        under_.circle(d.pos.x, d.pos.y, kDroneRadius * 0.95f, Color(0.10f, 0.20f, 0.32f, 0.35f));
        if (d.id == selected_ || d.id == hoverId)
            under_.ring(d.pos.x, d.pos.y, kDroneRadius + 5, 2.0f, d.id == selected_ ? kAccent : kDim);
        if (d.id == selected_ && d.stats.range > 0 && d.type != DRONE_KAMIKAZE) {
            under_.circle(d.pos.x, d.pos.y, d.stats.range, kAccent.withAlpha(0.06f));
            under_.ring(d.pos.x, d.pos.y, d.stats.range, 2.0f, kAccent.withAlpha(0.5f));
        }
        drawDroneSprite(sprites_, d.type, d.pos, kDroneRadius * kFriendlySpriteScale, droneFacing(d, t), t, d.ready,
                        1.0f, d.id);
        if (d.type == DRONE_KAMIKAZE) {
            // Ready drones parked on the launch rail, then the build progress bar.
            for (int r = 0; r < d.ready; ++r)
                drawKamikazeDrone(sprites_, d.pos + Vector2(-11.0f + 7.5f * (r % 4), -5.0f - 7.0f * (r / 4)), 6.5f, 0.0f,
                                  t, d.id * 7 + r);
            const float f = d.ready >= d.stats.capacity ? 1.0f : clamp(d.build / d.stats.fireInterval, 0.0f, 1.0f);
            over_.rectTL(d.pos.x - 18, d.pos.y + kDroneRadius + 5, 36, 4, Color(0, 0, 0, 0.6f));
            over_.rectTL(d.pos.x - 18, d.pos.y + kDroneRadius + 5, 36 * f, 4,
                         d.ready >= d.stats.capacity ? kDim : droneColor(DRONE_KAMIKAZE));
        }
        if (d.type == DRONE_MINER && d.stats.storage > 0) {
            const float f = clamp(d.minedThisPhase / d.stats.storage, 0.0f, 1.0f);
            over_.rectTL(d.pos.x - 16, d.pos.y + kDroneRadius + 4, 32, 4, Color(0, 0, 0, 0.6f));
            over_.rectTL(d.pos.x - 16, d.pos.y + kDroneRadius + 4, 32 * f, 4, f >= 1.0f ? kDim : kCrystal);
        }
    }

    // Projectiles.
    int projIndex = 0;
    for (const Projectile& q : sim_.projectiles) {
        ++projIndex;
        if (q.kind == PROJ_KAMIKAZE) {
            // Flying over everything: shadow on the ground, drone sprite facing its heading.
            under_.circle(q.pos.x + 6, q.pos.y + 9, 6.0f, Color(0, 0, 0, 0.3f));
            drawKamikazeDrone(sprites_, q.pos, kDroneRadius * kFriendlySpriteScale * 0.75f, std::atan2(q.vel.y, q.vel.x),
                              t, projIndex);
        } else if (q.kind == PROJ_BULLET) {
            const Vector2 tail = q.pos - q.vel.normalized() * 12.0f;
            over_.line(tail, q.pos, 2.5f, Color(1.0f, 0.95f, 0.6f, 0.9f));
        } else {
            // Shells arc: draw a shadow at the ground point and the shell lifted above it.
            const float total = Vector2::distance(q.origin, q.target);
            const float done = total > 1 ? clamp(Vector2::distance(q.origin, q.pos) / total, 0.0f, 1.0f) : 1.0f;
            const float lift = std::sin(done * kPi) * total * 0.25f;
            over_.circle(q.pos.x, q.pos.y, 4.0f, Color(0, 0, 0, 0.35f));
            over_.circle(q.pos.x, q.pos.y - lift, 5.5f, Color(1.0f, 0.6f, 0.25f));
        }
    }
    // Explosions.
    // Explosions: pixel-art sprite frames (+ a faint ring showing the blast radius).
    for (const ExplosionFx& fx : sim_.explosionFx) {
        const float k = clamp(fx.age / kExplosionFxTime, 0.0f, 1.0f);
        const int frame = std::min(sprites::kExplosionFrames - 1, static_cast<int>(k * sprites::kExplosionFrames));
        sprites_.add(fx.pos.x, fx.pos.y, 0.0f, fx.radius * 1.05f, sprites::SPR_EXPLOSION, frame, 1, 1, 1, 1.0f - 0.3f * k);
        over_.ring(fx.pos.x, fx.pos.y, fx.radius, 1.5f, Color(1.0f, 0.85f, 0.5f, 0.35f * (1 - k)));
    }
    // Crystal drops flying to the Core.
    for (const EnergyCrystal& cr : sim_.drops)
        over_.rect(cr.position.x, cr.position.y, 7, 7, kCrystal, kPi * 0.25f);

    // Beacon placement / move: factory -> cursor line + beacon ghost.
    if (interactiveMap && mx_ >= kPanelW && (beaconStage_ || movingBeacon_ >= 0)) {
        const Vector2 w = screenToWorld(mx_, my_);
        Vector2 from = factorySpot_;
        float radius = upgrade::computeStats(DRONE_KAMIKAZE, PlacedDrone().tiers).range;
        if (movingBeacon_ >= 0) {
            if (const PlacedDrone* d = sim_.findDrone(movingBeacon_)) { from = d->pos; radius = d->stats.range; }
        } else {
            drawDroneSprite(sprites_, DRONE_KAMIKAZE, from, kDroneRadius * kFriendlySpriteScale, 0.0f, t, 0, 0.6f);
        }
        dashedLine(over_, from, w, 2.0f, kAccent.withAlpha(0.8f));
        drawBeacon(w, radius, t, 2.0f);
    }
    // Placement ghost.
    else if (interactiveMap && placing_ >= 0 && mx_ >= kPanelW) {
        const Vector2 w = screenToWorld(mx_, my_);
        const bool ok = sim_.canPlace(placing_, w) && sim_.crystals >= kDrones[placing_].cost;
        const DroneStats s = upgrade::computeStats(static_cast<DroneType>(placing_), PlacedDrone().tiers);
        const Color rc = ok ? kAccent : kBad;
        if (s.range > 0 && placing_ != DRONE_KAMIKAZE) {
            over_.circle(w.x, w.y, s.range, rc.withAlpha(0.08f));
            over_.ring(w.x, w.y, s.range, 2.0f, rc.withAlpha(0.6f));
        }
        drawDroneSprite(sprites_, placing_, w, kDroneRadius * kFriendlySpriteScale, -kPi / 2, t, 0, 0.6f);
        if (!ok) over_.ring(w.x, w.y, kDroneRadius + 3, 3.0f, kBad);
    }
}

void App::drawBeacon(const Vector2& p, float radius, float t, float strength) {
    const Color c(kFriendlyTint[0], kFriendlyTint[1], kFriendlyTint[2]);
    // Strike zone on the ground.
    under_.circle(p.x, p.y, radius, c.withAlpha(0.04f * strength));
    under_.ring(p.x, p.y, radius, 1.0f + strength, c.withAlpha(0.12f + 0.16f * strength));
    // The light stick: shadow, pole, pulsing light on top.
    under_.circle(p.x + 3, p.y + 2, 4.0f, Color(0, 0, 0, 0.35f));
    over_.circle(p.x, p.y, 3.5f, Color(0.16f, 0.17f, 0.2f));
    over_.line(p, Vector2(p.x, p.y - 17), 3.4f, Color(0.14f, 0.15f, 0.18f));
    over_.line(p, Vector2(p.x, p.y - 17), 1.4f, Color(0.55f, 0.6f, 0.66f));
    const float pulse = 0.5f + 0.5f * std::sin(t * 6.0f);
    over_.circle(p.x, p.y - 18, 5.0f + 5.0f * pulse, c.withAlpha(0.35f * (1.0f - pulse) + 0.1f));
    over_.circle(p.x, p.y - 18, 3.2f, Color(0.85f, 0.95f, 1.0f));
}

void App::handleMapClick() {
    const bool inMap = mx_ >= kPanelW;
    if (rclick_) { cancelPlacement(); selected_ = -1; }
    if (!click_ || clickUsed_ || !inMap) return;
    const Vector2 w = screenToWorld(mx_, my_);
    const bool onWorld = w.x >= 0 && w.y >= 0 && w.x <= kWorldW && w.y <= kWorldH;
    if (movingBeacon_ >= 0) {   // beacon move: free, any time
        if (!onWorld) return;
        Command c; c.type = CMD_SET_BEACON; c.a = movingBeacon_; c.x = w.x; c.y = w.y;
        sim_.queue(c);
        movingBeacon_ = -1;
        return;
    }
    if (placing_ >= 0 && beaconStage_) {   // second click of a factory placement: its beacon
        if (!onWorld) return;
        if (sim_.crystals < kDrones[placing_].cost) {
            toast_ = "Not enough crystals"; toastTime_ = time_;
            cancelPlacement();
            return;
        }
        Command c; c.type = CMD_PLACE; c.a = placing_; c.x = factorySpot_.x; c.y = factorySpot_.y; c.bx = w.x; c.by = w.y;
        sim_.queue(c);
        cancelPlacement();
        return;
    }
    if (placing_ >= 0) {
        if (sim_.crystals >= kDrones[placing_].cost && sim_.canPlace(placing_, w) && placing_ == DRONE_KAMIKAZE) {
            factorySpot_ = w;
            beaconStage_ = true;
        } else if (sim_.crystals >= kDrones[placing_].cost && sim_.canPlace(placing_, w)) {
            Command c; c.type = CMD_PLACE; c.a = placing_; c.x = w.x; c.y = w.y;
            sim_.queue(c);
            if (!shift_ || sim_.crystals < 2 * kDrones[placing_].cost) placing_ = -1;
        } else {
            toast_ = sim_.crystals < kDrones[placing_].cost ? "Not enough crystals" : "Can't place there";
            toastTime_ = time_;
        }
    } else {
        selected_ = sim_.droneAt(w);
    }
}

// ============================================================ panels

bool App::button(const Rect& r, const char* label, bool enabled, float scale) {
    const bool hover = interactive_ && r.contains(mx_, my_);
    Color bg = !enabled ? Color(0.11f, 0.12f, 0.15f) : hover ? Color(0.22f, 0.42f, 0.66f) : Color(0.14f, 0.23f, 0.35f);
    ui_.rectTL(r.x, r.y, r.w, r.h, bg);
    ui_.rectOutline(r.x, r.y, r.w, r.h, 1.5f, enabled ? (hover ? kAccent : kPanelEdge) : Color(0.18f, 0.2f, 0.24f));
    float s = scale;
    const float tw = ShapeBatch::textWidth(label, s);
    if (tw > r.w - 12) s *= (r.w - 12) / tw;
    ui_.text(r.x + (r.w - ShapeBatch::textWidth(label, s)) * 0.5f, r.y + (r.h - 7.0f * s) * 0.5f, label, s,
             enabled ? kText : kDim);
    if (hover && click_) {
        clickUsed_ = true;
        return enabled;
    }
    return false;
}

void App::drawPerfBox(float x, float y, float w) {
    char buf[128];
    ui_.rectTL(x, y, w, 104, Color(0.03f, 0.04f, 0.06f, 0.9f));
    ui_.rectOutline(x, y, w, 104, 1.0f, kPanelEdge);
    ui_.text(x + 8, y + 6, "PERFORMANCE", 1.4f, kDim);
    std::snprintf(buf, sizeof(buf), "Drones: %d  (%d enemy, %d placed)", sim_.totalDroneCount(), sim_.enemies.size(),
                  static_cast<int>(sim_.drones.size()));
    ui_.textFit(x + 8, y + 24, buf, 1.4f, w - 16, kText);
    std::snprintf(buf, sizeof(buf), "Threads: %d / %d   [ ]", threads_, maxThreads_);
    ui_.text(x + 8, y + 40, buf, 1.4f, kText);
    std::snprintf(buf, sizeof(buf), "Sensing: %s   (G)", sim_.useGrid ? "spatial grid" : "brute force");
    ui_.text(x + 8, y + 56, buf, 1.4f, sim_.useGrid ? kText : kWarn);
    std::snprintf(buf, sizeof(buf), "FPS: %.0f%s", fps_, vsync_ ? "  (vsync, V)" : "  (V)");
    ui_.text(x + 8, y + 72, buf, 1.4f, kText);
    std::snprintf(buf, sizeof(buf), "Swarm update: %.3f ms", avgStepMs_);
    ui_.text(x + 8, y + 88, buf, 1.4f, kText);
}

void App::drawLeftPanel() {
    char buf[128];
    const float W = kPanelW, H = static_cast<float>(fbH_);
    ui_.rectTL(0, 0, W, H, kPanelBg);
    ui_.rectTL(W - 2, 0, 2, H, kPanelEdge);
    const float x = 14, iw = W - 28;
    float y = 12;

    ui_.text(x, y, "SWARM COMMANDER", 2.0f, kAccent);
    y += 28;
    std::snprintf(buf, sizeof(buf), "ROUND %d", sim_.round());
    ui_.text(x, y, buf, 2.4f, kText);
    const bool build = sim_.phase == Phase::BUILD;
    const char* phaseText = build ? "BUILD PHASE" : sim_.phase == Phase::ROUND ? "WAVE INCOMING" : "GAME OVER";
    ui_.text(x + iw - ShapeBatch::textWidth(phaseText, 1.5f), y + 5, phaseText, 1.5f, build ? kGood : kWarn);
    y += 32;

    // Core health.
    const float hpFrac = clamp(sim_.core.health / sim_.core.maxHealth, 0.0f, 1.0f);
    ui_.text(x, y + 2, "CORE", 1.6f, kDim);
    ui_.rectTL(x + 50, y, iw - 50, 16, Color(0.12f, 0.05f, 0.05f));
    ui_.rectTL(x + 50, y, (iw - 50) * hpFrac, 16, hpFrac > 0.3f ? kGood.scaled(0.8f) : kBad);
    std::snprintf(buf, sizeof(buf), "%.0f / %.0f", sim_.core.health, sim_.core.maxHealth);
    ui_.textCentered(x + 50 + (iw - 50) / 2, y + 3, buf, 1.4f, kText);
    y += 26;

    // Crystals + score.
    ui_.rect(x + 9, y + 11, 13, 13, kCrystal, kPi * 0.25f);
    std::snprintf(buf, sizeof(buf), "%d", sim_.crystals);
    ui_.text(x + 26, y + 2, buf, 2.6f, kCrystal);
    std::snprintf(buf, sizeof(buf), "SCORE %d", sim_.stats.score);
    ui_.text(x + iw - ShapeBatch::textWidth(buf, 1.6f), y + 6, buf, 1.6f, kText);
    y += 34;

    // Start round.
    if (build) {
        const float remaining = autoStartRemaining();
        if (remaining >= 0.0f) std::snprintf(buf, sizeof(buf), "START ROUND  (auto %.1fs)", remaining);
        else std::snprintf(buf, sizeof(buf), "START ROUND  (Space)");
        if (button({x, y, iw, 40}, buf, true, 2.0f)) {
            Command c; c.type = CMD_START_ROUND; sim_.queue(c);
        }
    } else {
        std::snprintf(buf, sizeof(buf), "Enemies: %d on map, %d incoming", sim_.enemies.size(), sim_.enemiesLeftToSpawn());
        button({x, y, iw, 40}, buf, false, 1.5f);
    }
    y += 46;
    const float half = (iw - 6) / 2;
    std::snprintf(buf, sizeof(buf), "Speed %dx (F)", fastForward_ ? kFastForwardSpeed : 1);
    if (button({x, y, half, 26}, buf, true, 1.5f)) fastForward_ = !fastForward_;
    std::snprintf(buf, sizeof(buf), "Auto: %s (A)", autoStart_ ? "ON" : "OFF");
    if (button({x + half + 6, y, half, 26}, buf, true, 1.5f)) toggleAutoStart();
    y += 38;

    // Shop.
    ui_.text(x, y, "DRONE SHOP", 1.7f, kDim);
    y += 20;
    for (int t = 0; t < DRONE_TYPE_COUNT; ++t) {
        const Rect r{x, y, iw, 60};
        const bool afford = sim_.crystals >= kDrones[t].cost;
        const bool hover = interactive_ && r.contains(mx_, my_);
        const bool active = placing_ == t;
        Color bg = active ? Color(0.16f, 0.30f, 0.45f) : hover && afford ? Color(0.13f, 0.20f, 0.29f) : Color(0.09f, 0.11f, 0.15f);
        ui_.rectTL(r.x, r.y, r.w, r.h, bg);
        ui_.rectOutline(r.x, r.y, r.w, r.h, 1.0f, active ? kAccent : kPanelEdge);
        const float a = afford ? 1.0f : 0.35f;
        // Same pixel-art sprite as on the map (2x scale, facing up).
        drawDroneSprite(uiSprites_, t, Vector2(r.x + 27, r.y + 30), 24.0f, -kPi / 2, static_cast<float>(time_),
                        0, afford ? 1.0f : 0.35f, t);
        std::snprintf(buf, sizeof(buf), "%d", kDrones[t].cost);
        const float pw = ShapeBatch::textWidth(buf, 1.9f);
        ui_.text(r.x + r.w - pw - 8, r.y + 10, buf, 1.9f, afford ? kCrystal : kBad);
        std::snprintf(buf, sizeof(buf), "%d. %s", t + 1, kDrones[t].name);
        ui_.textFit(r.x + 54, r.y + 10, buf, 1.9f, r.w - 54 - pw - 16, kText.withAlpha(a));
        ui_.textFit(r.x + 54, r.y + 36, kDrones[t].description, 1.3f, r.w - 62, kDim.withAlpha(afford ? 1.0f : 0.6f));
        if (hover && click_) {
            clickUsed_ = true;
            if (afford) { const int was = placing_; cancelPlacement(); placing_ = (was == t) ? -1 : t; selected_ = -1; }
            else { toast_ = "Not enough crystals"; toastTime_ = time_; }
        }
        y += 66;
    }

    // Context hint / toast.
    const char* hint = beaconStage_ || movingBeacon_ >= 0
                           ? "Click anywhere on the map to plant\nthe beacon. Right-click/Esc: cancel."
                       : placing_ == DRONE_KAMIKAZE
                           ? "Click to place the factory, then\nclick again to plant its beacon."
                       : placing_ >= 0 ? "Click the map to place.\nShift+click: place more. Right-click/Esc: cancel."
                                     : "Click a placed drone to upgrade or sell it.\nEsc: pause menu.  H: how to play";
    ui_.text(x, y + 2, hint, 1.25f, kDim);
    if (!toast_.empty() && time_ - toastTime_ < 1.6) ui_.text(x, y + 34, toast_.c_str(), 1.6f, kBad);

    // Bottom: performance + seed.
    std::snprintf(buf, sizeof(buf), "Seed %llu", static_cast<unsigned long long>(sim_.seed));
    ui_.text(x, H - 132, buf, 1.3f, kDim);
    drawPerfBox(x - 4, H - 114, iw + 8);
    blockClicks({0, 0, W, H});
}

void App::drawRightPanel() {
    const PlacedDrone* d = sim_.findDrone(selected_);
    if (!d) return;
    char buf[160];
    const float W = kRightPanelW, x0 = fbW_ - W - 10, x = x0 + 12, iw = W - 24;
    const DroneUpgrades& up = kUpgrades[d->type];
    const float h = 168 + up.pathCount * 84.0f + 52 + (d->type == DRONE_KAMIKAZE ? 70 : 0);
    const Rect panel{x0, 10, W, h};
    ui_.rectTL(panel.x, panel.y, panel.w, panel.h, kPanelBg);
    ui_.rectOutline(panel.x, panel.y, panel.w, panel.h, 1.5f, droneColor(d->type));
    float y = 22;

    drawDroneSprite(uiSprites_, d->type, Vector2(x + 18, y + 16), 22.0f, -kPi / 2, static_cast<float>(time_),
                    d->ready, 1.0f, d->id);
    ui_.textFit(x + 46, y + 4, kDrones[d->type].name, 2.4f, iw - 46 - 26, kText);
    if (button({x0 + W - 34, 16, 24, 24}, "X", true, 1.6f)) { selected_ = -1; return; }
    y += 44;

    // Stats.
    const DroneStats& s = d->stats;
    std::vector<std::string> lines;
    switch (d->type) {
        case DRONE_MINER:
            std::snprintf(buf, sizeof(buf), "Rate: %.2f crystals/s", s.mineRate); lines.push_back(buf);
            std::snprintf(buf, sizeof(buf), "Storage: %.0f per phase", s.storage); lines.push_back(buf);
            std::snprintf(buf, sizeof(buf), "This phase: %d / %.0f%s", d->depositedThisPhase, s.storage,
                          d->minedThisPhase >= s.storage ? "  (full)" : ""); lines.push_back(buf);
            break;
        case DRONE_GUNNER:
            std::snprintf(buf, sizeof(buf), "Damage: %.1f   Pierce: %d", s.damage, s.pierce); lines.push_back(buf);
            std::snprintf(buf, sizeof(buf), "Fire rate: %.1f shots/s", 1.0f / s.fireInterval); lines.push_back(buf);
            std::snprintf(buf, sizeof(buf), "Range: %.0f", s.range); lines.push_back(buf);
            break;
        case DRONE_BOMB:
            std::snprintf(buf, sizeof(buf), "Damage: %.1f   Blast: %.0f", s.damage, s.blastRadius); lines.push_back(buf);
            std::snprintf(buf, sizeof(buf), "Fire rate: %.2f shots/s", 1.0f / s.fireInterval); lines.push_back(buf);
            std::snprintf(buf, sizeof(buf), "Range: %.0f", s.range); lines.push_back(buf);
            break;
        case DRONE_KAMIKAZE:
            std::snprintf(buf, sizeof(buf), "Hit: %.0f   Splash: %.0f (radius %.0f)", s.damage,
                          s.damage * kFactorySplashFrac, s.blastRadius); lines.push_back(buf);
            std::snprintf(buf, sizeof(buf), "Build: %.1f s / drone   Speed: %.0f", s.fireInterval, s.projectileSpeed);
            lines.push_back(buf);
            std::snprintf(buf, sizeof(buf), "Hangar: %d / %d ready   Beacon: %.0f", d->ready, s.capacity, s.range);
            lines.push_back(buf);
            if (d->ready >= s.capacity) std::snprintf(buf, sizeof(buf), "Status: hangar full, waiting for targets");
            else std::snprintf(buf, sizeof(buf), "Status: building next drone (%.0f%%)",
                               100.0f * clamp(d->build / s.fireInterval, 0.0f, 1.0f));
            lines.push_back(buf);
            break;
        default: break;
    }
    for (const std::string& l : lines) { ui_.textFit(x, y, l.c_str(), 1.5f, iw, kText); y += 19; }
    y += 8;

    // Upgrade paths.
    const bool canBuild = kAllowBuildDuringRound || sim_.phase == Phase::BUILD;
    static const char* kKeys[] = {"Z", "X", "C"};
    for (int p = 0; p < up.pathCount; ++p) {
        const PathDef& path = up.paths[p];
        ui_.rectTL(x, y, iw, 78, Color(0.09f, 0.11f, 0.15f));
        std::snprintf(buf, sizeof(buf), "%s  [%s]", path.name, kKeys[p]);
        ui_.text(x + 8, y + 7, buf, 1.6f, kText);
        for (int k = 0; k < kTiersPerPath; ++k) {
            const Color pip = k < d->tiers[p] ? droneColor(d->type) : Color(0.22f, 0.25f, 0.3f);
            ui_.rectTL(x + iw - 14 - (kTiersPerPath - k) * 16.0f, y + 8, 12, 12, pip);
        }
        const int cost = upgrade::nextTierCost(d->type, d->tiers, p);
        const char* lock = upgrade::lockReason(d->type, d->tiers, p);
        if (cost >= 0) {
            const TierDef& tier = path.tiers[d->tiers[p]];
            std::snprintf(buf, sizeof(buf), "%s: %s", tier.name, tierText(tier, d->type).c_str());
            ui_.textFit(x + 8, y + 28, buf, 1.3f, iw - 16, kDim);
            std::snprintf(buf, sizeof(buf), "UPGRADE  %d", cost);
            if (button({x + 8, y + 46, iw - 16, 26}, buf, canBuild && sim_.crystals >= cost, 1.6f)) {
                Command c; c.type = CMD_UPGRADE; c.a = d->id; c.b = p; sim_.queue(c);
            }
        } else {
            const bool maxed = lock && std::string(lock) == "MAXED";
            ui_.text(x + 8, y + 30, maxed ? "Path maxed" : "Locked: 2 paths already upgraded", 1.35f, kDim);
        }
        y += 84;
    }

    if (d->type == DRONE_KAMIKAZE) {
        const bool moving = movingBeacon_ == d->id;
        if (button({x, y, iw, 40}, moving ? "CLICK THE MAP  (Esc: cancel)" : "MOVE BEACON  (B)", true, 2.0f)) {
            if (moving) movingBeacon_ = -1;
            else { cancelPlacement(); movingBeacon_ = d->id; }
        }
        y += 50;
    }
    std::snprintf(buf, sizeof(buf), "SELL  +%d   (Del)", sim_.sellValue(*d));
    if (button({x, y, iw, 38}, buf, canBuild, 1.8f)) {
        Command c; c.type = CMD_SELL; c.a = d->id; sim_.queue(c);
    }
    blockClicks(panel);
}

// ============================================================ screens

void App::drawMenu(float t) {
    drawMenuBackground(t);
    const float W = static_cast<float>(fbW_), H = static_cast<float>(fbH_);
    ui_.textCentered(W / 2, H * 0.18f, "SWARM COMMANDER", 6.0f, kAccent);
    ui_.textCentered(W / 2, H * 0.18f + 56, "Drone swarm tower defense  -  OpenMP + OpenGL", 1.8f, kDim);

    const float bw = 360, bh = 56, bx = W / 2 - bw / 2;
    float y = H * 0.42f;
    if (button({bx, y, bw, bh}, "START GAME", true, 2.6f)) screen_ = Screen::DIFFICULTY;
    y += bh + 16;
    if (button({bx, y, bw, bh}, "HOW TO PLAY / CONTROLS", true, 2.2f)) { helpReturn_ = Screen::MENU; screen_ = Screen::HELP; }
    y += bh + 16;
    if (button({bx, y, bw, bh}, "EXIT GAME", true, 2.6f)) quit_ = true;

    char buf[128];
    if (opt_.seedGiven) std::snprintf(buf, sizeof(buf), "Map seed: %llu (from --seed)", static_cast<unsigned long long>(opt_.seed));
    else std::snprintf(buf, sizeof(buf), "Map seed: random each game (use --seed N for a fixed map)");
    ui_.textCentered(W / 2, H - 70, buf, 1.5f, kDim);
    std::snprintf(buf, sizeof(buf), "OpenMP threads: %d / %d   ([ and ] to change)", threads_, maxThreads_);
    ui_.textCentered(W / 2, H - 48, buf, 1.5f, kDim);
}

void App::drawMenuBackground(float t) {
    const float W = static_cast<float>(fbW_), H = static_cast<float>(fbH_);
    // Decorative drifting swarm (drawn in screen space with the instanced renderer).
    computeWorldView(0, 0, W, H);
    worldView_[0] = 2.0f / W; worldView_[1] = -2.0f / H; worldView_[2] = -1.0f; worldView_[3] = 1.0f;
    for (int i = 0; i < 400; ++i) {
        const float u = hashToFloat01(mix64(static_cast<uint64_t>(i) * 3 + 1));
        const float v = hashToFloat01(mix64(static_cast<uint64_t>(i) * 3 + 2));
        const float spd = 30.0f + 60.0f * hashToFloat01(mix64(static_cast<uint64_t>(i) * 3 + 3));
        const float x = std::fmod(u * (W + 100) + t * spd, W + 100) - 50;
        const float y = v * H + std::sin(t * 0.8f + i) * 12.0f;
        const bool enemy = (i % 3 == 0);
        const int spr = enemy ? sprites::SPR_ENEMY_BASIC + (i % 4) : (i % 4);
        const float* tint = enemy ? kEnemyTint : kFriendlyTint;
        const int frame = sprites::frameIndex(rotorFrame(t, i), ledBlink(t, i, 0.9f));
        sprites_.add(x, y, std::cos(t * 0.8f + i) * 0.25f, static_cast<float>(sprites::artSize(spr)), spr, frame,
                     tint[0], tint[1], tint[2], 0.35f);
    }
}

void App::drawDifficultySelect(float t) {
    drawMenuBackground(t);
    const float W = static_cast<float>(fbW_), H = static_cast<float>(fbH_);
    ui_.textCentered(W / 2, H * 0.12f, "SELECT DIFFICULTY", 4.6f, kAccent);
    ui_.textCentered(W / 2, H * 0.12f + 48, "1 / 2 / 3 or Up/Down + Enter to choose   -   Esc: back", 1.6f, kDim);

    const float cw = std::min(640.0f, W - 80), ch = 92, cx = W / 2 - cw / 2;
    float y = H * 0.30f;
    for (int k = 0; k < kDifficultyCount; ++k) {
        const DifficultySettings& d = kDifficulties[k];
        const Color c = difficultyColor(d);
        const Rect r{cx, y, cw, ch};
        const bool hover = r.contains(mx_, my_);
        if (hover) diffCursor_ = k;
        const bool lit = diffCursor_ == k;
        ui_.rectTL(r.x, r.y, r.w, r.h, Color(0.05f, 0.06f, 0.08f, 0.92f));
        ui_.rectTL(r.x, r.y, r.w, r.h, c.withAlpha(lit ? 0.24f : 0.10f));
        ui_.rectTL(r.x, r.y, 8, r.h, c);
        ui_.rectOutline(r.x, r.y, r.w, r.h, lit ? 3.0f : 1.5f, lit ? c : c.scaled(0.55f));
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%d   %s", k + 1, d.name);
        ui_.text(r.x + 28, r.y + 16, buf, 3.4f, c);
        ui_.textFit(r.x + 28, r.y + 58, d.description, 1.65f, r.w - 44, lit ? kText : kDim);
        std::snprintf(buf, sizeof(buf), "Core %.0f HP", kCoreMaxHealth * d.coreHealth);
        ui_.text(r.x + r.w - 16 - ShapeBatch::textWidth(buf, 1.5f), r.y + 22, buf, 1.5f, kDim);
        if (hover && click_) {
            clickUsed_ = true;
            difficulty_ = static_cast<Difficulty>(k);
            startGame(false);
            return;
        }
        y += ch + 18;
    }
    y += 10;
    if (button({W / 2 - 120, y, 240, 48}, "BACK  (Esc)", true, 2.2f)) screen_ = Screen::MENU;
}

void App::drawModeBadge() {
    const DifficultySettings& d = sim_.diff();
    char buf[48];
    std::snprintf(buf, sizeof(buf), "MODE: %s", d.name);
    const float s = 1.9f, w = ShapeBatch::textWidth(buf, s) + 20, x = kPanelW + 10, y = 10;
    ui_.rectTL(x, y, w, 28, Color(0.03f, 0.04f, 0.06f, 0.85f));
    ui_.rectOutline(x, y, w, 28, 1.5f, difficultyColor(d));
    ui_.text(x + 10, y + 7, buf, s, difficultyColor(d));
}

// --preview play: fixed seed; the self-test bot plays (headless, same as --selftest)
// until the preview round has been running for a while, then the window shows it.
void App::runPreview() {
    opt_.seedGiven = true;   // fixed map so the modes are comparable
    startGame(false);
    AutoBot bot;
    uint64_t roundSeen = UINT64_MAX;
    for (int t = 0; t < 400000 && sim_.phase != Phase::GAME_OVER; ++t) {
        bot.act(sim_);
        sim_.step();
        if (sim_.round() >= opt_.previewRound && sim_.phase == Phase::ROUND) {
            if (roundSeen == UINT64_MAX) roundSeen = sim_.tick;
            if (sim_.tick - roundSeen >= static_cast<uint64_t>(opt_.previewSeconds / kSimDt)) break;
        }
    }
    std::printf("Preview: %s, round %d, %d enemies on the map\n", sim_.diff().name, sim_.round(), sim_.enemies.size());
}

void App::drawHelp() {
    const float W = static_cast<float>(fbW_), H = static_cast<float>(fbH_);
    ui_.rectTL(0, 0, W, H, Color(0.03f, 0.035f, 0.05f, 0.97f));
    ui_.textCentered(W / 2, 24, "HOW TO PLAY", 3.6f, kAccent);

    char b[200];
    std::vector<std::string> left, right;
    left.push_back("#GOAL");
    left.push_back("Enemy drones fly along the paths toward your Core.");
    left.push_back("Every enemy that reaches it damages the Core. Survive as");
    left.push_back("many rounds as you can: at 0 Core health the game is over.");
    left.push_back("");
    left.push_back("#ROUNDS");
    left.push_back("Each round begins with a BUILD PHASE: place, upgrade and");
    left.push_back("sell drones, then press START ROUND (or Space).");
    std::snprintf(b, sizeof(b), "Rounds get bigger and tougher. Every %dth round brings a", kBossEvery); left.push_back(b);
    left.push_back("Boss that splits into smaller drones when destroyed.");
    if (kAllowBuildDuringRound) left.push_back("You can keep building while a round is running.");
    left.push_back("");
    left.push_back("#CRYSTALS (the currency)");
    const DifficultySettings& hd = gameActive_ ? sim_.diff() : difficultySettings(difficulty_);
    std::snprintf(b, sizeof(b), "You start with %.0f. Earn more from:", std::round(kStartingCrystals * hd.startingCrystals));
    left.push_back(b);
    left.push_back(" - Miner Drones (deposited automatically)");
    left.push_back(" - destroyed enemies (collected automatically)");
    std::snprintf(b, sizeof(b), " - a bonus for every round you clear (%d + %d x round)", kRoundBonusBase, kRoundBonusPerRound);
    left.push_back(b);
    left.push_back("");
    left.push_back("#UPGRADES AND SELLING");
    left.push_back("Click a placed drone to open its panel on the right.");
    std::snprintf(b, sizeof(b), "Each drone has 2-3 upgrade paths with %d tiers. You can", kTiersPerPath); left.push_back(b);
    std::snprintf(b, sizeof(b), "upgrade at most %d paths per drone.", kMaxUpgradedPaths); left.push_back(b);
    std::snprintf(b, sizeof(b), "Selling refunds %.0f%% of everything you spent on it.", kSellRefund * 100); left.push_back(b);

    right.push_back("#DRONES");
    std::snprintf(b, sizeof(b), "Miner (%d): makes crystals over time, up to its storage", kDrones[0].cost); right.push_back(b);
    right.push_back("   each phase (each build phase and each round).");
    std::snprintf(b, sizeof(b), "Gunner (%d): fast single-target shots, medium range.", kDrones[1].cost); right.push_back(b);
    std::snprintf(b, sizeof(b), "Bomb (%d): slow explosive shells with splash damage.", kDrones[2].cost); right.push_back(b);
    std::snprintf(b, sizeof(b), "Kamikaze Factory (%d): builds kamikaze drones. After", kDrones[3].cost); right.push_back(b);
    right.push_back("   placing it, click again to plant its beacon. Drones fly");
    right.push_back("   to enemies in the beacon's circle and explode on impact.");
    right.push_back("");
    right.push_back("#CONTROLS");
    right.push_back("Left click     shop entry / place drone / select drone");
    right.push_back("Right click    cancel placement / deselect");
    right.push_back("1 2 3 4        pick Miner / Gunner / Bomb / Kamikaze Factory");
    right.push_back("Shift+click    place several of the same drone");
    right.push_back("Space          start the round");
    right.push_back("B              move the selected factory's beacon");
    right.push_back("Z  X  C        upgrade path 1 / 2 / 3 of selected drone");
    right.push_back("Delete         sell the selected drone");
    std::snprintf(b, sizeof(b), "F              fast-forward (%dx)", kFastForwardSpeed); right.push_back(b);
    std::snprintf(b, sizeof(b), "A              auto start rounds (after %.1fs)", kAutoStartDelay * hd.autoStartDelay);
    right.push_back(b);
    right.push_back("Esc            cancel placement / pause menu");
    right.push_back("[  ]           halve / double OpenMP threads");
    right.push_back("G              spatial grid <-> brute-force sensing");
    right.push_back("V              toggle vsync");

    const float colW = std::min(620.0f, (W - 90) / 2);
    const float x1 = W / 2 - colW - 15, x2 = W / 2 + 15;
    const float scale = std::min(1.55f, std::max(1.0f, (H - 170) / (24 * 18.5f) * 1.55f));
    const float lh = 12.0f * scale + 2.5f;
    for (int col = 0; col < 2; ++col) {
        const std::vector<std::string>& lines = col == 0 ? left : right;
        float y = 90;
        for (const std::string& l : lines) {
            if (!l.empty() && l[0] == '#') ui_.textFit(col == 0 ? x1 : x2, y, l.c_str() + 1, scale * 1.15f, colW, kWarn);
            else ui_.textFit(col == 0 ? x1 : x2, y, l.c_str(), scale, colW, kText);
            y += lh;
        }
    }
    if (button({W / 2 - 120, H - 70, 240, 48}, "BACK  (Esc)", true, 2.2f)) screen_ = helpReturn_;
}

void App::drawPauseMenu() {
    const float W = static_cast<float>(fbW_), H = static_cast<float>(fbH_);
    ui_.rectTL(0, 0, W, H, Color(0, 0, 0, 0.55f));
    const float pw = 380, ph = 330, px = W / 2 - pw / 2, py = H / 2 - ph / 2;
    ui_.rectTL(px, py, pw, ph, kPanelBg);
    ui_.rectOutline(px, py, pw, ph, 2.0f, kPanelEdge);
    ui_.textCentered(W / 2, py + 22, "PAUSED", 3.4f, kAccent);
    const float bx = px + 40, bw = pw - 80;
    float y = py + 80;
    if (button({bx, y, bw, 46}, "RESUME", true, 2.2f)) screen_ = Screen::PLAYING;
    y += 58;
    if (button({bx, y, bw, 46}, "HOW TO PLAY", true, 2.2f)) { helpReturn_ = Screen::PAUSED; screen_ = Screen::HELP; }
    y += 58;
    if (button({bx, y, bw, 46}, "MAIN MENU", true, 2.2f)) leaveGame();
    y += 58;
    if (button({bx, y, bw, 46}, "EXIT GAME", true, 2.2f)) quit_ = true;
}

void App::drawGameOver() {
    const float W = static_cast<float>(fbW_), H = static_cast<float>(fbH_);
    ui_.rectTL(0, 0, W, H, Color(0.1f, 0, 0, 0.55f));
    const float pw = 460, ph = 330, px = W / 2 - pw / 2, py = H / 2 - ph / 2;
    ui_.rectTL(px, py, pw, ph, kPanelBg);
    ui_.rectOutline(px, py, pw, ph, 2.0f, kBad);
    ui_.textCentered(W / 2, py + 24, "CORE DESTROYED", 3.6f, kBad);
    char buf[128];
    std::snprintf(buf, sizeof(buf), "You reached round %d on %s", sim_.round(), sim_.diff().name);
    ui_.textCentered(W / 2, py + 80, buf, 2.2f, kText);
    std::snprintf(buf, sizeof(buf), "Score %d   -   %d enemies destroyed", sim_.stats.score, sim_.stats.enemiesDestroyed);
    ui_.textCentered(W / 2, py + 112, buf, 1.7f, kText);
    std::snprintf(buf, sizeof(buf), "Replay saved to %s", kReplayFile);
    ui_.textCentered(W / 2, py + 140, buf, 1.4f, kDim);
    const float bx = px + 60, bw = pw - 120;
    if (button({bx, py + 180, bw, 50}, "RESTART (same map)", true, 2.2f)) startGame(true);
    if (button({bx, py + 244, bw, 50}, "MAIN MENU", true, 2.2f)) leaveGame();
}

// ============================================================ benchmark

void App::benchStartJob() {
    int drones = 0;
    bool grid = true;
    int threads = 1;
    if (bench_.stage == BenchState::FIXED) {
        const BenchState::Job& j = bench_.jobs[bench_.job];
        drones = j.drones; grid = j.grid; threads = j.threads;
        bench_.warmup = 30;
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Fixed test %zu/%zu: %d drones, %s, %d thread(s)", bench_.job + 1,
                      bench_.jobs.size(), drones, grid ? "grid" : "brute force", threads);
        bench_.status = buf;
    } else {
        static const int kThreads[] = {1, 2, 4, 8};
        drones = bench_.probe;
        threads = kThreads[bench_.threadIdx];
        bench_.warmup = 20;
        char buf[128];
        std::snprintf(buf, sizeof(buf), "60 FPS search, %d thread(s): trying %d drones", threads, drones);
        bench_.status = buf;
    }
    setThreads(threads);
    sim_.setupBenchmark(opt_.seed, drones);
    sim_.useGrid = grid;
    bench_.frame = 0;
    bench_.updSum = bench_.frameSum = 0.0;
}

void App::benchFrame(double frameMs) {
    if (bench_.stage == BenchState::DONE) return;
    sim_.step();
    stepMsSum_ += sim_.lastStepMs;
    ++statSteps_;
    ++bench_.frame;
    if (bench_.frame <= bench_.warmup) return;
    bench_.updSum += sim_.lastStepMs;
    bench_.frameSum += frameMs;
    const int measured = bench_.frame - bench_.warmup;
    const int target = bench_.stage == BenchState::FIXED ? bench_.measure : std::max(60, bench_.measure / 2);
    if (measured < target) return;

    const double upd = bench_.updSum / measured, frm = bench_.frameSum / measured;
    if (bench_.stage == BenchState::FIXED) {
        const BenchState::Job& j = bench_.jobs[bench_.job];
        double speedup = 1.0;
        for (const BenchRow& r : bench_.rows)
            if (r.test == "update" && r.drones == j.drones && r.grid == j.grid && r.threads == 1) speedup = r.updateMs / upd;
        bench_.rows.push_back({"update", j.drones, j.grid, j.threads, upd, speedup, frm, 1000.0 / frm});
        if (++bench_.job >= bench_.jobs.size()) {
            bench_.stage = BenchState::MAXSEARCH;
            bench_.threadIdx = 0;
            bench_.probe = 4000;
            bench_.lo = bench_.hi = 0;
        }
        benchStartJob();
        return;
    }

    // Max-drone search (grid on): double until 60 FPS fails, then bisect.
    const bool pass = frm <= 1000.0 / 60.0;
    if (pass) bench_.lo = bench_.probe; else bench_.hi = bench_.probe;
    int next;
    if (bench_.hi == 0) next = bench_.probe * 2;
    else next = (bench_.lo + bench_.hi) / 2;
    const bool converged = bench_.hi > 0 && (bench_.hi - bench_.lo) <= std::max(250, bench_.lo / 20);
    if (converged || next > 400000 || (bench_.hi > 0 && bench_.hi <= 500)) {
        static const int kThreads[] = {1, 2, 4, 8};
        bench_.rows.push_back({"max60", bench_.lo, true, kThreads[bench_.threadIdx], 0, 0, 0, 0});
        if (++bench_.threadIdx >= 4) { benchFinish(); return; }
        bench_.probe = std::max(1000, bench_.lo);   // more threads -> at least as many drones
        bench_.lo = bench_.hi = 0;
    } else {
        bench_.probe = next;
    }
    benchStartJob();
}

void App::benchFinish() {
    bench_.stage = BenchState::DONE;
    std::ofstream out(kBenchCsv);
    out << "test,drones,grid,threads,avg_update_ms,speedup,avg_frame_ms,fps\n";
    for (const BenchRow& r : bench_.rows)
        out << r.test << ',' << r.drones << ',' << (r.grid ? 1 : 0) << ',' << r.threads << ',' << r.updateMs << ','
            << r.speedup << ',' << r.frameMs << ',' << r.fps << '\n';
    bench_.status = std::string("Done. Results written to ") + kBenchCsv + ". Press Esc to exit.";
    if (opt_.benchAutoClose) quit_ = true;
    std::printf("\nBenchmark results (%s):\n", kBenchCsv);
    for (const BenchRow& r : bench_.rows) {
        if (r.test == "update")
            std::printf("  %5d drones  %-5s  %d thr  update %8.3f ms  speedup %5.2fx  frame %7.2f ms\n", r.drones,
                        r.grid ? "grid" : "brute", r.threads, r.updateMs, r.speedup, r.frameMs);
        else
            std::printf("  max drones at 60 FPS, %d thread(s): %d\n", r.threads, r.drones);
    }
}

void App::drawBenchmark() {
    const float H = static_cast<float>(fbH_), pw = 420;
    ui_.rectTL(0, 0, pw, H, kPanelBg);
    ui_.rectTL(pw - 2, 0, 2, H, kPanelEdge);
    ui_.text(14, 12, "BENCHMARK MODE", 2.4f, kAccent);
    ui_.textFit(14, 44, bench_.status.c_str(), 1.4f, pw - 28, bench_.stage == BenchState::DONE ? kGood : kWarn);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "Live: %d drones   update %.3f ms   FPS %.0f", sim_.totalDroneCount(), avgStepMs_, fps_);
    ui_.textFit(14, 66, buf, 1.4f, pw - 28, kText);

    float y = 96;
    ui_.text(14, y, "DRONES  SENSING  THR   UPDATE ms   SPEEDUP", 1.35f, kDim);
    y += 18;
    for (const BenchRow& r : bench_.rows) {
        if (r.test != "update") continue;
        std::snprintf(buf, sizeof(buf), "%6d  %-7s  %3d   %9.3f   %6.2fx", r.drones, r.grid ? "grid" : "brute",
                      r.threads, r.updateMs, r.speedup);
        ui_.text(14, y, buf, 1.35f, r.grid ? kText : kWarn);
        y += 16.5f;
    }
    y += 10;
    ui_.text(14, y, "MAX DRONES HOLDING 60 FPS (grid)", 1.35f, kDim);
    y += 18;
    for (const BenchRow& r : bench_.rows) {
        if (r.test != "max60") continue;
        std::snprintf(buf, sizeof(buf), "%d thread(s): %d drones", r.threads, r.drones);
        ui_.text(14, y, buf, 1.4f, kGood);
        y += 17;
    }
    ui_.text(14, H - 24, "Esc: quit", 1.4f, kDim);
}

}  // namespace

int runGame(const GameOptions& options) {
    App app;
    return app.run(options);
}
