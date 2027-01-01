#pragma once
#include "audio.h"
#include "online.h"
#include "render.h"
#include "settings.h"
#include <atomic>
#include <thread>

enum Mode : uint8_t { M_MENU, M_CUP, M_SINGLE, M_TRIAL };
enum Phase : uint8_t { P_LOADING, P_INTRO, P_RACE, P_OVER };
enum Screen : uint8_t { SC_NONE, SC_MAIN, SC_SETUP, SC_SETTINGS, SC_VIDEO, SC_CAMERA, SC_CONTROLS, SC_BINDS, SC_AUDIO, SC_PAUSE, SC_RESULT, SC_PODIUM, SC_HELP, SC_JOIN, SC_PADS, SC_LAN, SC_LOBBY, SC_CODE, SC_COUNT };

enum Tip : uint8_t { TIP_NONE, TIP_TRICK, TIP_HOVER, TIP_DRIFT, TIP_BOOST, TIP_REVERSE, TIP_COUNT };

// Someone at the screen: their controller, their car, and the camera that follows it
struct Player {
    bool in = false, ready = false;   // on the join screen
    uint8_t body = 0, colour = 0;
    int navX = 0, navY = 0;
    float navTime = 0;
    int car = 0;
    const Pad* pad = &input.solo;
    Camera cam;
    V3 dir{1, 0, 0}, up{0, 0, 1};     // where the camera looks along the road, and its idea of up
    float far = 0, wide = 0, shake = 0, rear = 0, orbit = 0, aloft = 0;
    bool fresh = true;                // the camera jumps to its place instead of gliding there
    // Steering that builds up while a direction is held, and the help for a remote or a keyboard
    float steer = 0, build = 0, heldFor = 0, driftFor = 0, latch = 0, aimFor = 0;
    int8_t aim = 0;                   // which way the next item goes
    int way = 0;
    bool upHeld = false;              // Up was already down as the car left the ground
    bool auto_ = false;               // a drift the game started by itself
    bool away = false;                // in a race between devices, a bot drives until something is pressed
    bool blocked = false;             // OK that closed a menu does not also use an item
    float x = 0, y = 0, w = 1280, h = 720, W = 1280, H = 720;  // its part of the screen, and the size of its interface
    char note[44] = "";               // what just happened to it
    uint32_t noteColor = 0;
    float noteTime = 0, flash = 0, slot = 0, chip = 0, place = 0, warned = 0;
    uint32_t flashColor = 0;
    Tip tip = TIP_NONE;               // which buttons would help right now, for how long, and how often it was said
    float tipTime = 0, tipWait = 0, stuck = 0;
    uint8_t tipSeen[TIP_COUNT] = {};
};
constexpr uint32_t PLAYER_COLOR[lan::SEATS] = {0xffd21f, 0x7dffb2, 0xff4fa8, 0xb79bff, 0xff9d5c, 0x5ce1ff, 0xd8ff5c, 0xff8f8f, 0x8fb4ff, 0xf0b3ff};  // by the number of the player
constexpr int NUM_NAMES = 40;         // of the bots

struct Stats2 { float fps = 0, simMs = 0, lagMs = 0; int ticks = 0; };

// Order of work, every frame: read input, run every tick that is due, then draw a moment
// between the last two ticks. Ticks take input by its timestamps, so a slow or a fast picture
// never changes how the cars handle.
class Game {
public:
    ~Game() { if (worker.joinable()) worker.join(); }
    void init(const char* saveDir, int64_t now);
    int update(int64_t now);          // returns ticks run
    int ahead(int64_t now);           // only those whose time is over already, while there is time to spare
    void render(int w, int h);
    void pause(bool gone = false);    // app lost focus, or left the screen altogether
    bool online() const { return net.s.role != lan::OFF; }  // talks to other devices, so it has to go on
    void resync(int64_t now);         // after a gap in time
    int frameLimit() const;           // frames a second, 0 for as many as the screen shows
    bool quit = false, videoChanged = false;
    bool hdrScreen = false;           // whether the screen takes HDR
    bool hdrSlow = false;             // it was switched off because races ran slowly with it
    bool racing() const { return mode != M_MENU && phase == P_RACE && screen == SC_NONE; }
    void tell(int car, uint32_t color, const char* fmt, ...);
    Stats2 stats;
    // For tests
    const Snapshot& now() const { return cur; }
    Mode mode = M_MENU;
    Phase phase = P_LOADING;
    Screen screen = SC_MAIN;
    bool autopilot = false;           // a bot drives for the players
    bool inStep = true;               // ticks fall into step with the pictures, see update()
    Race race;
    void start(Mode m, int trackId);
    bool loading() const { return busy; }
    Online net;
    uint8_t who[MAX_CARS] = {};       // which player drives each car, from 1. 0: a bot
private:
    // Races between devices (online.cpp)
    void netOpen();
    void netEnter();
    bool netTaken(int colour, const Player* but) const;
    void netAdd(int32_t device);
    void netRemove(int p);
    void netPicks();
    void netOff();
    void netLobby();
    void netEnd();
    void netLeave(const char* word = nullptr);
    int netSpare() const;
    bool netSeat(int machine);
    void netStart(Mode m, int trackId);
    void netRules();
    void netReset();
    void netCars();
    void netBegin();
    void netWho(const uint8_t* now);
    void netSeats();
    void netUpdate(int64_t now);
    void netPacket(int machine, lan::Wire& w);
    void netSend();
    bool netTick();
    const Drive& netDrive(int car) const;
    void netLog();
    void netOwn();
    void netInputs(uint32_t frame);
    void netKeep(uint32_t frame);
    void netPredict();
    void netCorrect();
    void naming(int car);
    int64_t step() const;             // how long a tick lasts
    void tick();
    void next();
    void load(int id, bool mirror);
    void loaded();
    void line();                      // everyone to the grid
    void control(int p, KartInput& c);
    int driver(int car) const { for (int p = 0; p < numPlayers; p++) if (players[p].car == car) return p; return -1; }  // -1 for a bot, and for a player at another screen
    int number(int car) const { return net.on ? who[car] - 1 : driver(car); }  // of the player who drives it, wherever they are, or -1
    void layout();
    float loud(V3 p) const;
    void events(const RaceEvents& ev);
    void effects();
    void springs();
    void sound();
    void burst(V3 centre, V3 carry, V3 a, V3 b, int n, float speed, float size, float life, uint32_t c);
    void shock(V3 at, V3 n, float size, uint32_t color);
    void emit(V3 p, V3 v, float size, float life, uint32_t c);
    void spark(V3 p, V3 v, float size, float life, uint32_t c, V3 dash);
    void over();
    void camera(Player& p, const Snapshot& s, float dt);
    void flight(Camera& cam, float t) const;       // over the track, for the menu and before a race
    void world();
    void nameplates(const Snapshot& s, const Player& p);
    void hud(const Snapshot& s, Player& p);        // what belongs to one player
    void advise(Player& p);
    void tips(const Player& p);                    // the buttons, as they are on what this player holds
    void board(const Snapshot& s);                 // what they share
    void map(float x, float y, float size, const Snapshot* s, int id, bool mirror, float width);
    // menus (menu.cpp)
    void open(Screen s);
    void back();
    void menuKey(const InputEvent& e);
    void menuMove(int dx, int dy, bool repeat);
    void menuTick();
    void menuDraw();
    void setupDraw();
    void resultDraw();
    void podiumDraw();
    void previews();
    bool joinKey(const InputEvent& e);
    void joinMove(Player& p, int dx, int dy);
    void joinTick();
    void joinDraw();
    void lobbyDraw();
    bool codeKey(const InputEvent& e);
    void codeDraw();
    char typed[lan::CODE + 1] = "";     // the code on SC_CODE, which stays for the next time
    void padsTick();
    void padsDraw();
    void close();
    int joined() const { int n = 0; for (const Player& p : players) n += p.in; return n; }
    bool allReady(int least = 2) const { for (const Player& p : players) if (p.in && !p.ready) return false; return joined() >= least; }
    bool menuCovers() const { return screen != SC_NONE && screen != SC_MAIN && screen != SC_PAUSE && screen != SC_RESULT; }
    void activate(int act);

    int64_t tickTime = 0, lastFrame = 0, tickCount = 0;
    float alpha = 0, frameDt = 0;
    Snapshot prev, cur;
    RaceEvents ev;
    KartInput in[MAX_CARS];
    float overTime = 0, loadTime = 0, lineTime = 0;
    uint8_t bodies[MAX_CARS] = {}, colours[MAX_CARS] = {}, bot[MAX_CARS] = {};  // bot: the name of whoever drives when no player does
    char names[MAX_CARS][12] = {};
    int points[MAX_CARS] = {}, gained[MAX_CARS] = {};
    int cup = 0, leg = 0;                          // which cup, and which of its four races
    int trackId = 0;
    bool mirror = false, newRace = false, newLap = false, setupSplit = false;
    Mode setup = M_CUP;
    Trail trails[MAX_CARS];
    Particle parts[MAX_PARTICLES] = {};
    int partNext = 0;
    float partDue = 0;             // what is owed of the next voxel, see emit
    Shock shocks[MAX_SHOCKS];
    int shockNext = 0;
    Sway sway[MAX_CARS];
    uint32_t trickRng = 0x2545f491;
    uint32_t rng = 7;
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng & 0xffff) / 32768.f - 1; }
    Player players[MAX_PLAYERS];
    int numPlayers = 1;
    float time = 0;

    // The track is made on its own thread while the loading screen moves
    std::thread worker;
    std::atomic<bool> busy{false}, done{false};
    int loadedId = -1;
    bool loadedMirror = false, waiting = false;    // waiting: a race starts when it is ready
    void outlines();
    static constexpr int OUTLINE = 144, WAY = 18;
    void wayOnMap(const Cut& c, V3* at) const;      // WAY places along another way, from the middle of the road to the middle of the road
    struct Outline { float x[OUTLINE], y[OUTLINE], w, h; int n; } outline[NUM_TRACKS] = {};  // for the maps, fitted into a square of 1
    float mapX = 0, mapY = 0, mapK = 1;            // from the world to the outline of the current track
    // Where a place in the world is on that. The outlines are those of the tracks as they are, and a mirrored one is turned over as it is drawn
    V3 onMap(V3 p) const { return {(p.x - mapX) * mapK, ((loadedMirror ? -p.y : p.y) - mapY) * mapK, 0}; }

    Screen stack[6];
    int depth = 0, sel = 0, selOf[SC_COUNT] = {}, bindSlot = 0, scroll = 0;
    int navX = 0, navY = 0;
    float deaf = 0;                   // seconds in which the page after a match between devices ignores every press
    bool held = false;                // and whether a stick is still held from it, which moves nothing until it is let go
    float navTime = 0, waitBind = 0, enter = 0, bump = 0;  // enter and bump are menu motion, fading to 0
    bool settingsDirty = false;
};
