// The rules of a race: laps, places, Mystery Boxes and what comes out of them, light walls and hazards.
// It runs tick by tick and knows nothing of the screen or of who holds a controller.
#pragma once
#include "bot.h"

enum ItemKind : uint8_t {
    IT_NONE,
    IT_DISC,     // flies ahead and ricochets off the walls
    IT_SEEKER,   // follows the road to the car in front
    IT_GLITCH,   // dropped on the road
    IT_WALL,     // a light wall that stands for a while
    IT_SHIELD,   // takes one hit
    IT_SURGE,    // a burst of speed
    IT_EMP,      // slows everyone else down
    IT_PURGE,    // hunts the leader
    IT_CLOCK,    // overclocked: fast, and nothing can hurt it
    IT_UPLINK,   // carried along the road by a stream of light
    IT_COUNT
};
struct ItemInfo { const char* name; const char* about; uint32_t color; };
extern const ItemInfo ITEMS[IT_COUNT];

struct Shot {   // something loose on the track
    ItemKind kind = IT_NONE;
    int8_t owner = 0, target = -1;
    int8_t way = -1;    // the route or backdoor it is in. s counts from the beginning of that, as in Feature
    uint8_t bounces = 0;
    float s = 0, lat = 0, vs = 0, vlat = 0, age = 0;
    float fly = 0;      // what is left of its way through the air, from 1 to 0, when it has been thrown ahead
    float drifts = 0;   // how fast one that follows the road moves across it, for a guest
    V3 pos, n;
};
constexpr int MAX_SHOTS = 32;
constexpr float UPLINK_TIME = 14;  // seconds that one carries a car, on the clock of the physics

struct LightWall {
    static constexpr float LOW = -4, HIGH = 54, HIGH_CAR = 45;  // from the wheels up. A cycle leaves one, and a car two that are 15% lower
    static constexpr float high(int body) { return slim(body) ? HIGH : HIGH_CAR; }
    static constexpr float row(int body) { return slim(body) ? 0 : 31.f; }  // from the middle of a car to each of its rows of wheels
    static constexpr int N = 96, TICKS = 3;  // a post every three ticks: more than the item needs
    struct Post { V3 p, up, r; float until = 0; uint8_t kind = 0; } post[N];  // kind: 0 none, 1 supersonic, 2 the item
    int head = 0;                            // the next post to write
    float lit = 0;                           // when the last of it goes out
    V3 lo, hi;                               // the box that all of it fits in
};
struct Racer {
    ItemKind item = IT_NONE, spare = IT_NONE;  // the one it has had for longer, which goes first, and the next
    uint8_t spares = 0;
    uint8_t count = 0, place = 0, lap = 0;   // lap: 0 before the line, then 1 to LAPS
    bool human = false, done = false, wrongWay = false;
    float roll = 0;               // seconds until the box shows what is inside
    float shield = 0, walling = 0;  // seconds left
    float clash = 0;              // seconds until touching a light wall throws sparks again
    float draft = 0;              // how long it has been in somebody's slipstream. Below 0: a rest after the last one
    float time = 0, lapStart = 0, best = 0, last = 0;  // seconds
    float back = 0;               // seconds spent going the wrong way
    float warn = 0;               // something is about to hit it: how close, 0 to 1
    int points = 0;
};
enum FxKind : uint8_t { FX_BOX, FX_GOT, FX_USE, FX_HIT, FX_BLOCK, FX_BLAST, FX_EMP, FX_BOUNCE, FX_LAP, FX_LAST, FX_FINISH, FX_DRAFT, FX_START, FX_CUT, FX_SLAM, FX_DATA,
                        FX_POPUP, FX_VIRUS, FX_TROJAN, FX_CLASH, FX_STALL, FX_SCRAPE, FX_SHIFT, FX_TOSS, FX_HONK };
// A rival says something to a player. What it is about travels as the item: nothing when it has come past, a tracer when it
// has paid them back, malware when they have hit it
struct Fx { FxKind kind; int8_t car, by; ItemKind item; V3 at; };  // by: a car, or -2 and below for a hazard, -2 - its kind
struct RaceEvents : KartEvents {
    Fx fx[32];
    int n = 0;
    void add(FxKind k, int car, V3 at, ItemKind item = IT_NONE, int by = -1) { if (n < 32) fx[n++] = {k, int8_t(car), int8_t(by), item, at}; }
};
constexpr int POINTS[MAX_CARS] = {20, 17, 15, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};

// What the screen shows, copied after every tick so that two of them can be blended
struct Snapshot {
    Kart kart[MAX_CARS];
    V3 shot[MAX_SHOTS];
    float clock = 0;              // seconds since the start, for everything that moves by itself
    Turnover phase;                  // and what changes from lap to lap
};

class Race {
public:
    Track track;
    int cars = 0, speedClass = 1, skill = 1;
    bool fudge = true;            // off only in tests
    bool trial = false;           // alone against the clock
    // The start: how long the accelerator has been held when the lights go out. Just right is from the second light on
    static constexpr float REV_SOME = .2f, REV_BEST = 1.25f, REV_MOST = 2.05f;
    static int revved(float v) { return v > REV_MOST ? 3 : v >= REV_BEST ? 2 : v > REV_SOME ? 1 : 0; }
    float revs[MAX_CARS] = {};
    // A perfect one is worth a great push, and any other the more the longer it was held
    void ignite(int i, float held, RaceEvents& ev);
    // Nobody leaves walls of light until the field has come apart a little
    static constexpr float NO_WALLS = 5;
    bool lays(int i) const { const Kart& k = physics::kart(i); return clock >= NO_WALLS && (racer[i].walling > 0 || k.supersonic || k.charge > 0) && k.gone <= 0 && k.spin <= 0; }
    bool running = false;         // the countdown is over
    Turnover phase;                  // goes by the lap that the leader is in
    float clock = 0;              // seconds since GO. Negative before it
    Racer racer[MAX_CARS];
    Shot shots[MAX_SHOTS];
    LightWall walls[MAX_CARS];
    static constexpr int MAX_DROPS = 96;
    struct Drop { V3 from, to, n; float age = 99; };  // a module knocked out of a car: it hops to its place in a ring and lies there
    static constexpr float DROP_HOP = .55f, DROP_LIFE = 10;
    Drop drops[MAX_DROPS];
    float cubeWait[160] = {};     // seconds until each cube is back
    float dataWait[Track::MAX_DATA] = {};  // and each module
    float lure[64] = {};          // and each trojan
    Bot bots[MAX_CARS];
    // The bots drive in two or three packs, the first of them the smallest, some seconds apart. Dealt out for every race
    static constexpr int PACKS = 3;
    struct Pack { int size = 0; float gap = 0, at = 0; } pack[PACKS];  // gap: seconds behind the one ahead. at: where its middle is
    // Two rivals race the players for real: about as good as them, always near, and the same through a cup. One or two others
    // who happen to be close keep company as well
    static constexpr int RIVALS = 2;
    int8_t rival[RIVALS] = {-1, -1};
    bool isRival(int i) const { return i >= 0 && (rival[0] == i || rival[1] == i); }
    int packs = 0, odd = 0;       // odd: turns the packs' choice of ways
    // The rivals adapt to the player, by a little: from -1 for somebody who has trouble keeping up to 1 for somebody who
    // is always far in front. What earlier races told, and what this one does
    float level = 0, mood = 0;
    float fit() const { static constexpr float LEAST[3] = {-1, -.7f, -.25f}; return fudge && !trial ? clampf(level + mood, LEAST[skill], 1) : 0; }
    float learn() const;          // the level for the next race, from how this one ended
    float calm[MAX_CARS] = {};    // seconds until the bots aim at this player again

    void load(int id, bool mirror) { track.build(id, mirror); physics::load(track); }
    // slots: where each car stands on the grid. same: the bots drive as well or as badly as in the race before
    void start(int n, const uint8_t* bodies, const uint8_t* slots, const bool* human, int cls, int botSkill, bool timeTrial, uint32_t seed, bool same = false);
    void tick(KartInput* in, RaceEvents& ev);   // fills in the bots' input
    void copy(Snapshot& s) const;
    bool humansDone() const { for (int i = 0; i < cars; i++) if (racer[i].human && !racer[i].done) return false; return true; }
    void finish();                // gives everyone still driving the place they are in
    int order[MAX_CARS] = {};     // cars by place
    // Where hazards are at a moment. h: how high a press hangs, 0 to 1
    struct Danger { V3 pos; Basis rot; float s, lat, h, air = 0; };  // air: how far above the road a machine of the traffic is
    Danger danger(const Hazard& z, float t, int part = 0) const;  // h: how high, or how much of it there is, 0 to 1
    std::vector<Danger> traffic;                                  // all parts of all the city's machines right now, and the first of each hazard's
    std::vector<int> first;
    // A machine of the traffic that somebody invincible has run into goes up, rolls over once, comes down on its wheels,
    // shakes itself, and then makes up for the time it has lost
    struct Toss {
        static constexpr float AIR = 1.25f, REST = .95f, BACK = 4.2f, NEXT = .12f, HIGH = 560;  // NEXT: how much later each part of it follows
        float at = -99, lag = 0;  // when it was hit, and how many seconds it was behind by then
        int8_t part = 0, turn = 1;
        bool solid = true;        // cars can drive on it again
        float since(float t, int j) const { return t - at - NEXT * fabsf(float(j - part)); }
        bool flies(float t, int j) const { const float x = since(t, j); return x >= 0 && x < AIR; }
        float late(float t) const;  // how many seconds behind it is
    };
    std::vector<Toss> toss;                                       // of each hazard
    float late(const Hazard& z, float t) const { const size_t n = &z - track.hazards.data(); return n < toss.size() ? toss[n].late(t) : 0; }
    std::vector<uint8_t> away;                                    // which of them have nobody near: those move every third tick only
    uint32_t hauled = 0;                                          // ticks
    // Between devices, see online.h. A guest follows what the host decides: nobody is hit, wins an item or finishes here
    bool guest = false;
    void follow(KartInput* in, RaceEvents& ev, bool again, bool still);  // again: a tick that has been before. still: the clock has yet to start
    void wire(lan::Wire& w, int ahead);                           // all but the cars. ahead: how many ticks ago it was so
    void drive(int i, bool human);                                // somebody takes a car over from a bot, or leaves it to one
    float gap(const Shot& q, const Kart& k) const;                // how far in front of a loose thing a car is
    float there(const Hazard& z) const { return Feature::present(z.laps, phase); }
    static float distance(const Track& t, float from, float to);  // along the track, the short way round
private:
    void use(int i, int8_t aim, RaceEvents& ev);
    bool hit(int i, int by, bool tumble, ItemKind with, RaceEvents& ev);
    Shot& shoot(ItemKind k, int owner, float ahead, float vs, float vlat, int target = -1);
    void settle(Shot& q);         // from the road into a route, or out of one, where it has got to
    void moveShots(RaceEvents& ev);
    void fly(Shot& q);            // and what they do without anybody near, for a guest
    void layWalls();
    void moveWalls(RaceEvents& ev);
    void dangers(RaceEvents& ev);
    void haul(bool again = false);  // moves the car carriers, and whatever rides on the traffic
    void modules(RaceEvents& ev);
    void places();
    void read();                  // how the best of the players is doing
    void field();                 // who drives how well
    void split();                 // who drives in which pack
    void herd();                  // where the packs are
    void meet(bool anew);         // who the rivals are
    float honked[MAX_CARS] = {};  // seconds until this one says something again
    void honk(int i, int to, ItemKind about, RaceEvents& ev);
    void company();               // who stays near which player
    float rein(int i, float& off) const;  // how much faster or slower a bot has to go to stay in its place
    ItemKind draw(int i, uint8_t& n);  // and how many of it
    // Bots race round the players, by a little: from 0 to 1 for how far one is behind the best of them, and down
    // to -1 for how far ahead. Within sight of each other everybody drives as they are
    float slack(int i) const;
    float nudge[MAX_CARS] = {};   // seconds until a bot that has dropped back may get another push
    bool itemHeld[MAX_CARS] = {};
    float asked[MAX_CARS] = {};   // a press that came a moment too early is kept until it can be answered
    int8_t aimed[MAX_CARS] = {};
    float stall[MAX_CARS] = {};   // wheels that spin on the spot after revving too long
    int ticks = 0, nextDrop = 0;
    uint32_t rng = 1;
    uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
};
