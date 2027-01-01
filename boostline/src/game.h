#pragma once
#include <algorithm>
#include "audio.h"
#include "bot.h"
#include "online.h"
#include "render.h"
#include "replay.h"
#include "settings.h"

enum Mode : uint8_t { M_MENU, M_MATCH, M_FREE };
enum Phase : uint8_t { P_COUNTDOWN, P_LIVE, P_GOAL, P_OVER, P_REPLAY };
enum Screen : uint8_t { SC_NONE, SC_MAIN, SC_PLAY, SC_SETTINGS, SC_VIDEO, SC_CAMERA, SC_CONTROLS, SC_BINDS, SC_AUDIO, SC_PAUSE, SC_RESULT, SC_HELP, SC_FREE, SC_JOIN, SC_SPLIT, SC_DRILLS, SC_DEVICES,
                        SC_LAN, SC_LOBBY, SC_LAN_MATCH, SC_CODE };

// Someone at the screen: their controller, their car, and the camera that follows it
struct Player {
    bool in = false, ready = false;   // on the join screen
    uint8_t body = 0, team = 0;
    int navX = 0, navY = 0;
    float navTime = 0;
    int car = 0;
    const Pad* pad = &input;
    Camera cam;
    float steep = 0;                  // 1 while the view points far up, fading for a moment afterwards
    float yaw = 0, pitch = 0;         // where the camera is headed, before the right stick is added
    float blend = 0, run = 0, fast = 0, lookYaw = 0, lookPitch = 0, shake = 0;
    float idle = 0;                   // seconds since they touched anything, and whether a bot drives for them
    bool away = false;
    bool skip = false;                // wants no more of the replay
    float seek = 0;                   // 1 while the ball is out of view, with a short fade
    const char* cheer = nullptr;      // a word for what they have just done
    uint32_t cheerColor = 0;
    float cheerTime = 0;
    struct Award { const char* what; int points; float t; } awards[3] = {};  // what they have just been given points for, newest first
    bool ballCam = true, rear = false, camDown = false, jumpBlocked = false;
    float x = 0, y = 0, w = 1280, h = 720, W = 1280, H = 720;  // its part of the screen, and the size of its interface
};
constexpr uint32_t PLAYER_COLOR[MAX_CARS] = {0xffd21f, 0x7dffb2, 0xff4fa8, 0xb79bff, 0xff9d5c, 0x5ce1ff, 0xd8ff5c, 0xff8f8f, 0x8fb4ff, 0xf0b3ff};  // by the number of the player

// What each car has done in a match. The points are Rocket League's, and some of its own for what only this game has.
struct Tally { int points = 0; uint8_t goals = 0, assists = 0, saves = 0, shots = 0, demos = 0, targets = 0; };
namespace points {
constexpr int GOAL = 100, FANCY = 20, OVERTIME = 25, TRIPLE = 25, ASSIST = 50, SHOT = 10, CENTRE = 10, CLEAR = 20, HIT = 2, SEVENTH = 20;
constexpr int SAVE = 50, EPIC = 75, KEEPER_SAVE = 20, KEEPER_EPIC = 30;  // a goalkeeper has it easier
constexpr int TARGET = 20, ALL_TARGETS = 25, PARRY = 20, SQUEEZE = 15;
}

struct Stats { float fps = 0, simMs = 0, frameMs = 0; int ticks = 0; };

// Order of work, every frame: read input, run every 120 Hz tick that is due,
// then draw. Ticks take input events by their timestamps, so a slow or fast
// frame rate never changes how the car handles.
class Game {
public:
    void init(const char* saveDir, int64_t now);
    int update(int64_t now);          // returns ticks run
    void render(int w, int h);
    void pause(bool gone = false);    // app lost focus, or left the screen
    bool online() const { return net.s.role != lan::OFF; }  // talks to other devices, so it has to go on
    void resync(int64_t now);         // after a gap in time
    bool quit = false, videoChanged = false;
    void notice(const char* text);    // a line across the top of the screen for a moment
    bool hdrScreen = false;           // whether the screen takes HDR
    bool hdrSlow = false;             // whether it was turned off because it made a match stutter
    bool playing() const { return screen == SC_NONE && phase != P_OVER; }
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
    void playerInput(Player& p, CarInput& c);
    int seat(int car) const { for (int p = 0; p < numPlayers; p++) if (players[p].car == car) return p; return -1; }   // whose car it is, or -1 for a bot's
    int driver(int car) const { const int p = seat(car); return p < 0 || autopilot || players[p].away ? -1 : p; }  // -1 while a bot drives it
    bool human(int car) const { return seat(car) >= 0 ? driver(car) >= 0 : who[car] && !(net.away >> car & 1); }  // here or on another device
    bool allAway() const { for (int i = 0; i < cur.numCars; i++) if (const int p = seat(i); who[i] && !(p >= 0 ? players[p].away : net.away >> i & 1)) return false; return true; }
    void swapDriver(int car, bool human);  // from a bot to a player, or back
    void idlers();               // a bot drives for whoever has touched nothing for a while
    static constexpr float IDLE = 10;
    void layout();
    float loud(V3 p) const;
    audio::Place ear(V3 p) const;
    void hear(Sfx s, V3 p, float gain) const;  // from where it is
    void engines() const;
    void events(const TickEvents& ev);
    void burst(V3 centre, V3 carry, V3 a, V3 b, int n, float speed, float size, float life, uint32_t c);
    void crowd(Sfx what, float gain, float wait);
    void hideBall();
    void drill(const InputEvent& e);
    void drill(int k);           // 0 to 3: lob, on the roof, pass, shot. 4 brings the ball back
    void devices();              // notices controllers that come and go
    void touched(int by, bool caught = false);
    void award(int car, int points, const char* what = nullptr);  // one without a name shows only in the total
    void judge(int by, const BallPath& was, const BallPath& now);  // points for a touch
    void saved(int by, bool epic);
    void scored(int team);
    void results();              // the table after a match
    // goal replays (replays.cpp)
    void replayStart();
    void replayTick();
    void replayCut(int clip);
    void replayView();
    void replayEnd();
    void afterGoal();            // on to the next kickoff, or the end of the match
    void replayCamera(const Snapshot& s, float dt);
    void exhaust(int car);       // the flame of one that boosts
    void leaveTrails();
    int side(bool everyone = false) const;
    float botLevel(int team) const;
    float levelOf(int car) const;
    static constexpr float MATES = .4f;  // how much better the bots on the side of the players are
    void react();
    void adapt(int winner, float by);  // after a goal, and more after a match
    void nameplates(const Snapshot& s, const Player& p);
    void feedAdd(int by, int on, const char* what);
    void emit(V3 p, V3 v, float size, float life, uint32_t c);
    void camera(Player& p, const Snapshot& s, float dt);
    void hud(const Snapshot& s, const Player& p);   // what belongs to one player
    void board();                                   // what they share
    // menus (menu.cpp)
    void open(Screen s);
    void back();
    void menuKey(const InputEvent& e);
    void menuMove(int dx, int dy, bool repeat);
    void menuTick();
    void menuDraw();
    bool joinKey(const InputEvent& e);
    void joinMove(Player& p, int dx, int dy);
    static constexpr int PLATES = 6;  // cars in a row under the menu. The row follows the chosen one
    static int firstPlate() { return std::max(0, std::min(cfg.i(S_BODY) - PLATES / 2, NUM_BODIES - PLATES)); }
    void joinTick();
    void joinDraw();
    int joined() const { int n = 0; for (const Player& p : players) n += p.in; return n; }
    bool allReady() const { for (const Player& p : players) if (p.in && !p.ready) return false; return joined() > (screen != SC_LOBBY); }
    bool menuCovers() const;
    void world();
    void activate(int act);
    // matches between devices (online.cpp)
    void netOpen();
    void netEnter();
    void netAdd(int32_t device);
    void netRemove(int p);
    void netPicks();
    void netLobby();
    void netEnd();
    void netLeave(const char* word = nullptr);
    void netStart();
    void netRules();
    void netBegin();
    void netWho(const LineUp& l);
    void netSeats();
    void netUpdate(int64_t now);
    void netPacket(int machine, lan::Wire& w);
    void netSend();
    bool netTick();
    const Drive& netDrive(int car) const;
    void netLog();
    void netSay(Say::Kind kind, int by, int on, int n, const char* text = "", V3 at = {});
    void netOwn();
    void netInputs(uint32_t frame);
    void netKeep(uint32_t frame);
    void netPredict();
    void netTold();
    void netWorld();
    void netCorrect();
    void netOver();
    void lobbyDraw();
    bool codeKey(const InputEvent& e);
    void codeDraw();
    char typed[lan::CODE + 1] = "";     // the code on SC_CODE, which stays for the next time
    Online net;
    void botNames(char (*names)[12]);
    void naming(int car, const char* bot);

    int64_t tickTime = 0, lastFrame = 0;
    int64_t tickCount = 0;
    int trailTick = 0;
    float alpha = 0, frameDt = 0;
    Snapshot prev, cur;
    TickEvents ev;
    CarInput in[MAX_CARS];
    Bot bots[MAX_CARS];
    BallPath path;
    float clock = 300, phaseTime = 0;
    bool overtime = false, clockRunning = false;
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
    float crowdGain = 0;         // how strongly the stands reacted last
    CarBits offBall = 0, offRoof = 0;  // cars in the air since a flip reset, or since they let go of the ceiling
    Flash hot, flash[MAX_CARS];  // the colour of the last special shot, on the ball and on the cars
    Mark mark;
    int64_t markTime = 0;        // the tick it was set
    BallTail tail;
    float bumped[arcade::BUMPERS] = {}, pinched = 0;
    void special(const TickEvents& ev);
    void ripple(V3 at, V3 n, uint32_t color, bool ball);
    CarBits stunt = 0;           // cars whose last touch came out of one of those
    Tally tally[MAX_CARS];
    int64_t shotTime[MAX_CARS] = {}, clearTime[MAX_CARS] = {}, centreTime[MAX_CARS] = {}, hitTime[MAX_CARS] = {};
    CarBits aerial = 0, distant = 0, backwards = 0;  // cars whose last touch was one of those
    Replay replay;
    struct Clip { float from, to, speed; int8_t car; const char* what; float shot = -9; } clips[4];  // shot: when the ball was hit, in slow motion
    float pace() const;          // how fast the replay runs right now
    int numClips = 0, clip = 0;
    float replayAt = 0, replayRest = 0;  // where in the recording it is, and the seconds to stay after the goal
    int replayFrame = 0;
    int scorer = -1, helper = -1;        // of the last goal. Without a scorer it was an own goal
    float goalSpeed = 0;
    V3 goalAt;
    Player eyes;                         // the view of a replay
    int64_t passTime[2] = {}, assistTime[2] = {}, saveTime[MAX_CARS] = {};
    CarBits resets = 0;          // cars whose flip in hand came from the ball
    Pulse pulses[MAX_PULSES];
    int pulseNext = 0;
    char names[MAX_CARS][12] = {};
    uint8_t who[MAX_CARS] = {};  // the number of the player whose car it is, on this device or another, or 0 for a bot
    float shot = 0;              // free play: how fast the ball last left the car
    int goals = 0;
    Trail trails[MAX_CARS];
    Particle parts[MAX_PARTICLES] = {};
    int partNext = 0;
    int dustFor = 0;
    Flare flare;                 // what the lights of the arena are doing
    float goalT = 9, alarm[2] = {};  // seconds since a goal, and how far each half has turned
    static constexpr float GOAL_LIGHTS = 3.4f;
    float mood = 0, waveT = 9, dust = 0, hue = 0, hueTo = 0;  // no gravity, seconds since it went, and whose colour the ball has: -1 blue, 1 orange
    V3 waveAt;
    uint32_t rng = 7;
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng & 0xffff) / 32768.f - 1; }
    Player players[MAX_PLAYERS];
    int numPlayers = 1;          // sharing the screen in this match
    float time = 0, wheelSpin[MAX_CARS] = {};
    Sway sway[MAX_CARS];
    void springs();

    Screen stack[6];
    int depth = 0, sel = 0, selOf[24] = {}, bindSlot = 0, scroll = 0;
    int navX = 0, navY = 0;
    float deaf = 0;                   // seconds in which the page after a match between devices ignores every press
    bool held = false;                // and whether a stick is still held from it, which moves nothing until it is let go
    float navTime = 0, waitBind = 0, enter = 0, bump = 0;  // enter and bump are menu motion, fading to 0
    bool settingsDirty = false;
    int menuBy = 0;              // the player who pressed last in a menu
    bool gone = false, hinted = false;  // a controller was lost, and the split screen hint was given
    int drillWait = -1;          // chosen in the menu, for the next tick
};
