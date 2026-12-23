#pragma once
#include "audio.h"
#include "bot.h"
#include "render.h"
#include "settings.h"

enum Mode : uint8_t { M_MENU, M_MATCH, M_FREE };
enum Phase : uint8_t { P_COUNTDOWN, P_LIVE, P_GOAL, P_OVER };
enum Screen : uint8_t { SC_NONE, SC_MAIN, SC_PLAY, SC_SETTINGS, SC_VIDEO, SC_CAMERA, SC_CONTROLS, SC_BINDS, SC_AUDIO, SC_PAUSE, SC_RESULT, SC_HELP, SC_FREE };

struct Stats { float fps = 0, simMs = 0, frameMs = 0; int ticks = 0; };

// Order of work, every frame: read input, run every 120 Hz tick that is due,
// then draw. Ticks take input events by their timestamps, so a slow or fast
// frame rate never changes how the car handles.
class Game {
public:
    void init(const char* saveDir, int64_t now);
    int update(int64_t now);          // returns ticks run
    void render(int w, int h);
    void pause();                     // app lost focus
    void resync(int64_t now);         // after a gap in time
    bool quit = false, videoChanged = false;
    Stats stats;
    // For tests
    const Snapshot& now() const { return cur; }
    int score[2] = {};
    Mode mode = M_MENU;
    Phase phase = P_LIVE;
    Screen screen = SC_MAIN;
    bool autopilot = false;
    void start(Mode m);
private:
    void tick();
    void kickoff();
    void playerInput(CarInput& c);
    void events(const TickEvents& ev);
    void burst(V3 centre, V3 carry, V3 a, V3 b, int n, float speed, float size, float life, uint32_t c);
    void notice(const char* text);
    void crowd(Sfx what, float gain, float wait);
    void hideBall();
    void drill(const InputEvent& e);
    void touched(int by);
    void nameplates(const Snapshot& s);
    void feedAdd(int by, int on, const char* what);
    void emit(V3 p, V3 v, float size, float life, uint32_t c);
    void camera(const Snapshot& s, float dt);
    void hud(const Snapshot& s);
    // menus (menu.cpp)
    void open(Screen s);
    void back();
    void menuKey(const InputEvent& e);
    void menuMove(int dx, int dy, bool repeat);
    void menuTick();
    void menuDraw();
    bool menuCovers() const;
    void world();
    void activate(int act);

    int64_t tickTime = 0, lastFrame = 0;
    int64_t tickCount = 0;
    float alpha = 0, frameDt = 0;
    Snapshot prev, cur;
    TickEvents ev;
    CarInput in[MAX_CARS];
    Bot bots[MAX_CARS];
    BallPath path;
    float clock = 300, phaseTime = 0;
    bool overtime = false, clockRunning = false, jumpBlocked = false;
    int lastGoal = 0;
    char banner[40] = "";
    float bannerTime = 0;
    char note[40] = "";
    float noteTime = 0;
    struct Feed { int8_t by, on; uint8_t byTeam, onTeam; const char* what; float t; } feed[4] = {};  // newest first
    int touch[2] = {-1, -1};     // the last car of each team on the ball
    int passer[2] = {-1, -1};    // the same, forgotten once the other team wins the ball
    int assist[2] = {-1, -1};    // who passed to them
    int64_t crowdTime = 0;
    int64_t passTime[2] = {}, assistTime[2] = {}, saveTime[MAX_CARS] = {};
    uint8_t resets = 0;          // cars whose flip in hand came from the ball
    Pulse pulses[MAX_PULSES];
    int pulseNext = 0;
    char names[MAX_CARS][12] = {};
    float shot = 0;              // free play: how fast the ball last left the car
    int goals = 0;
    Trail trails[MAX_CARS];
    Particle parts[MAX_PARTICLES] = {};
    int partNext = 0;
    uint32_t rng = 7;
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng & 0xffff) / 32768.f - 1; }
    Camera cam;
    V3 camDir{0, 1, 0};
    float camBlend = 0, camRun = 0, camFast = 0, lookYaw = 0, lookPitch = 0, shake = 0, time = 0, wheelSpin[MAX_CARS] = {};
    bool ballCam = true, rearDown = false;

    Screen stack[6];
    int depth = 0, sel = 0, selOf[16] = {}, bindSlot = 0, scroll = 0;
    int navX = 0, navY = 0;
    float navTime = 0, waitBind = 0, enter = 0, bump = 0;  // enter and bump are menu motion, fading to 0
    bool settingsDirty = false;
};
