#pragma once
#include "common.h"

// The pinball side of the arena: where its parts are and what a bumper does to the ball. No physics engine is needed
// for this, so the renderer and the bots use it as well.
namespace arcade {
constexpr int WALL_BUMPERS = 6, BUMPERS = 12, BOOMERS = 2, TARGETS = 3;

// Flat discs of light that only the ball runs into. Each side wall has three, which fire it at a target on a backboard: one near the ceiling
// in the middle, and a lower one on either side of that. Six on the floor, two on the halfway line and one by each corner, send it up to
// just below the ceiling. All of them send it towards the goal that the team which touched it last attacks.
constexpr float BUMPER_R = 230, BUMPER_RIM = 1.13f, BUMPER_RISE = 22, WALL_SIZE = .9f, LIFT_SIZE = .875f, LIFT_RISE = 6;  // the rim is a share of the radius
constexpr float BUMPER_BOOST = 1.2f, BALL_TOP = 6000, BALL_R = 91.25f;
constexpr float LIFT_TOP = field::H - 3 * BALL_R;  // where the middle of the ball turns: one ball short of touching
constexpr float LIFT_KEEP = .5f, LIFT_DRIFT = 450;  // the share of its way along the floor that it keeps, and the least it moves by
inline V3 bumperPos(int i) {
    if (i >= WALL_BUMPERS) {
        constexpr float L[3][2] = {{1900, 0}, {2100, -4800}, {2100, 4800}};
        const float* at = L[(i - WALL_BUMPERS) / 2];
        return {i & 1 ? at[0] : -at[0], at[1], 0};
    }
    constexpr float W[3][2] = {{-3300, 760}, {0, 1420}, {3300, 760}};
    const float *at = W[i / 2], x = field::halfWidth(at[0]);
    return {i & 1 ? x : -x, at[0], at[1]};
}
inline V3 bumperNormal(int i) {
    if (i >= WALL_BUMPERS) return {0, 0, 1};
    const float y = bumperPos(i).y, s = i & 1 ? -1.f : 1.f;  // beyond the middle third the walls lean in
    return fabsf(y) < field::FLAT ? V3(s, 0, 0) : V3(s * field::SIDE_C, y > 0 ? -field::SIDE_S : field::SIDE_S, 0);
}
// One that has just been hit is tired for a while: it still works, but it is smaller and has another colour, until it cools down
constexpr float TIRED_TIME = 15, TIRED_SIZE = .8f, TIRED_IN = .2f, TIRED_OUT = 3;  // seconds in all, its size, and how long it takes to get there and back
struct Bumpers {
    float rest[BUMPERS] = {};  // seconds until each one is itself again
    uint8_t aim[WALL_BUMPERS] = {1, 1, 1, 1, 1, 1};  // the target that each one shoots at next
    int8_t by = -1;  // the team that touched the ball last, or -1
};
inline float tired(float rest) { return rest <= 0 ? 0 : fminf(1, fminf((TIRED_TIME - rest) / TIRED_IN, rest / TIRED_OUT)); }  // 0 to 1
inline float bumperSize(int i, float rest = 0) { return (i < WALL_BUMPERS ? WALL_SIZE : LIFT_SIZE) * (1 - (1 - TIRED_SIZE) * tired(rest)); }
inline float bumperRise(int i) { return i < WALL_BUMPERS ? BUMPER_RISE : LIFT_RISE; }
// They work without a touch: once the middle of the ball is over them, or over the eighth more that REACH adds all
// round, with less than its own height between the two, or a fifth of that over those on the floor
constexpr float REACH = 1.125f, CLOSE = 3 * BALL_R, LIFT_CLOSE = 1.4f * BALL_R;

// Boost pads. On the floor, two curves from goal to goal are cut into short pieces with a big pad in each, and a run by either side
// wall joins them at the halfway line, where two more big ones lie. The middle of the field has only small ones. One big pad is on
// each side wall, below the bumper in its middle, and those on the ceiling fill the whole tank. Each place here stands for the four that mirror it
constexpr float WALL_PAD_Z = 850, PAD_IN = 73;  // how far a pad's own place is from its surface
inline V3 padSpot(int i) {
    constexpr float L[10][2] = {{3000, 450}, {2250, 2800},
                                {476, 380}, {930, 760}, {1892, 1780}, {2155, 2280}, {2155, 3320}, {1891, 3820}, {2940, 1000}, {2650, 1450}};
    const float x = i & 1 ? 1 : -1, y = i & 2 ? 1 : -1;
    if (i < WALL_PADS) return {x * L[i / 4][0], y * L[i / 4][1], i < 8 ? PAD_IN : 70};
    if (i < CEILING_PADS) return {x * (field::halfWidth(0) - PAD_IN), 0, WALL_PAD_Z};
    if (i < CEILING_PADS + 2) return {x * L[0][0], 0, field::H - PAD_IN};
    return {x * L[1][0], (i < CEILING_PADS + 4 ? -1 : 1) * L[1][1], field::H - PAD_IN};
}

// BOOMER: one hangs from the ceiling above each goal
constexpr float BOOMER_TIME = 20, BOOMER_WARN = 3, BOOMER_BACK = 17, BOOMER_POWER = 2, BOOMER_REACH = 230;
inline V3 boomerPos(int i) { return {0, (i ? 1 : -1) * (field::Y - 640), field::H - 120}; }

// Three targets on each back wall, which cover it like a turtle's shell: a plate over the crossbar, up to the ceiling, and one on
// either side of the goal, down to the floor and round into the corner. A team that sends the ball into all three on the wall it
// attacks overloads the other one. Each is an outline in x and z, as seen from the middle of the field, laid onto the wall behind it.
constexpr float PLATE_TOP = field::H - 3 * BALL_R, REBOOT = 6, FUEL = 50 /* boost that an overload adds, so that nobody has an empty tank to burn */, REBOOT_THROTTLE = .5f;
constexpr int PLATE_MOST = 6;
struct Plate { int n; float p[PLATE_MOST][2]; };
constexpr Plate PLATE[2] = {{4, {{950, 24}, {950, 905}, {1925, PLATE_TOP}, {2600, 24}}},  // the one on the right. The left one mirrors it
                            {6, {{-885, 912}, {-1860, PLATE_TOP}, {-762, PLATE_TOP + 150}, {762, PLATE_TOP + 150}, {1860, PLATE_TOP}, {885, 912}}}};
// The spot on each that bumpers aim at
inline V3 targetPos(int team, int i) {
    const float x = (i - 1) * 1500.f, y = field::Y - field::END_TAN * fmaxf(0, fabsf(x) - field::BEND);
    return {x, team ? -y : y, i == 1 ? 1330.f : 620.f};
}
inline V3 targetNormal(int team, int i) { return {(1 - i) * field::END_S, (team ? 1 : -1) * (i == 1 ? 1 : field::END_C), 0}; }
// How far p is from the wall that they lie on, with its curves into the floor and the ceiling
inline float plateGap(int team, V3 p) {
    const float x = fabsf(p.x), y = team ? -p.y : p.y;
    const field::Wall &c = field::WALLS[2], &e = field::WALLS[3];
    const float d = fminf(fminf(field::Y - y, e.d - x * e.nx - y * e.ny), c.d - x * c.nx - y * c.ny);
    for (int k = 0; k < 2; k++) {
        const float r = k ? field::RAMP_TOP : field::RAMP_BACK, z = r - (k ? field::H - p.z : p.z);
        if (z > 0 && d < r) return r - sqrtf((r - d) * (r - d) + z * z);
    }
    return d;
}
constexpr float TARGET_NEAR = 1.55f * BALL_R /* the ball touches it, with room for its rounded seams */, TARGET_AHEAD = 2 * BALL_R, TARGET_FORCE = 300 /* it goes into it this fast, so it is as good as there */,
                TARGET_RIM = 45;  // how far outside a plate the middle of the ball may be: its side is over it then
// Which target a ball at p that moves by v hits, or -1. Anywhere on a plate counts, at any speed, rolling along it included. Where two plates meet it is the one that has more of it
inline int targetAt(int team, V3 p, V3 v) {
    const float gap = plateGap(team, p);
    if (gap > TARGET_AHEAD) return -1;
    // Where on the wall the ball is, up to its curves and out into the corner
    float x = fabsf(p.x), z = p.z;
    const float y = team ? -p.y : p.y;
    const field::Wall &c = field::WALLS[2], &e = field::WALLS[3];
    const float back = field::Y - y, end = e.d - x * e.nx - y * e.ny, corner = c.d - x * c.nx - y * c.ny, d = fminf(back, fminf(end, corner));
    const V3 out = d == corner ? V3(c.nx, c.ny, 0) : d == end ? V3(e.nx, e.ny, 0) : V3(0, 1, 0);
    if (gap > TARGET_NEAR && (p.x < 0 ? -v.x : v.x) * out.x + (team ? -v.y : v.y) * out.y < TARGET_FORCE) return -1;
    x += out.x * d;
    for (int k = 0; k < 2; k++) {
        const float r = k ? field::RAMP_TOP : field::RAMP_BACK, up = r - (k ? field::H - p.z : p.z);
        if (up > 0 && d < r) { const float at = r - r * up / sqrtf((r - d) * (r - d) + up * up); z = k ? field::H - at : at; }
    }
    if (z < PLATE[0].p[0][1]) return -1;  // still on the floor
    int best = -1;
    float least = TARGET_RIM;
    for (int i = 0; i < 2; i++) {
        const Plate& t = PLATE[i];
        float over = -1e9f;
        for (int k = 0; k < t.n; k++) {  // they go round clockwise
            const float *a = t.p[k], *b = t.p[(k + 1) % t.n], ex = b[0] - a[0], ez = b[1] - a[1];
            over = fmaxf(over, (ex * (z - a[1]) - ez * (x - a[0])) / sqrtf(ex * ex + ez * ez));
        }
        if (over < least) { least = over; best = i ? 1 : p.x > 0 ? 2 : 0; }
    }
    return best;
}

// A red shot with a Boomer makes the ball dangerous: it demolishes the other team's cars and rolls on. A flip that began less
// than PARRY ago survives it and ends it.
constexpr float DANGER_TIME = 6, DANGER_LEAST = 700, PARRY = .35f;  // seconds, the speed below which it cools off, seconds
// Each goal has a box in front of it, as in Rematch, that goes up nearly to the ceiling. The car of the defending team that is
// farthest back in there is its goalkeeper: its boost never runs down, and a ball that it touches in any way sticks to it,
// over the goal line too, until its next flip, which flings the ball the way it flips, or HOLD_TIME is up. With the ball it can fly
// out of the box and is still the goalkeeper, until a wheel touches anything out there. It has two jumps or flips in the air, one to get to the ball and one to throw it.
// Its floor comes to a shallow point in front and widens towards the back, where the corner walls close it.
constexpr float KEEP_X = 1500 /* half its width at the front */, KEEP_DEPTH = 2550, KEEP_POINT = 293 /* how much further it reaches in the middle */, KEEP_FLARE = .606f,
                KEEP_Z = field::H - 3 * BALL_R /* a ball and a half below the ceiling */, KEEP_TOUCH = 55, HOLD_TIME = 6, FLING = 2700;
// Its edges: the two halves of the front, then the sides. x * a + off * b + c is how far a point `off` in front of the goal line is outside
struct BoxEdge { float a, b, c; };
constexpr BoxEdge BOX[4] = {{.191710f, .981452f, -2790.27f}, {-.191710f, .981452f, -2790.27f}, {.855221f, .518264f, -2604.40f}, {-.855221f, .518264f, -2604.40f}};
inline float outOfBox(float x, float off) {
    float most = -1e9f;
    for (const BoxEdge& e : BOX) most = fmaxf(most, x * e.a + off * e.b + e.c);
    return most;
}
// Whether a car at p is in it. Any part over the painted line counts, which is KEEP_TOUCH from the car's middle
inline bool inBox(int team, V3 p, float over = KEEP_TOUCH) { return p.z < KEEP_Z + over && outOfBox(p.x, field::Y - (team ? p.y : -p.y)) < over; }
// A team pinch: two cars of a team hit the ball at once from different sides. It leaves faster, and its way is bent by a share of
// what is missing towards the nearest inside corner of the other goal
constexpr float SQUEEZE_BOOST = 1.2f, SQUEEZE_AIM = .3f, SQUEEZE_SPREAD = .55f /* cosine of the least angle between them */, SQUEEZE_CLOSE = 500 /* the least speed at which they close */;
constexpr int SQUEEZE_LATE = 14;  // ticks between the two touches
constexpr float NUDGE = 55, NUDGE_MOST = 240;  // uu/s each second that a bot may push itself sideways while it boosts in the air: NUDGE on Rookie and as much again
                                               // with every level, up to a quarter of what boost gives. It turns the way they fly and adds no speed, and less the nearer it is to the way the car faces
constexpr float HOME_REFILL = 14;  // boost a second in a car's own half, while it is not using any
constexpr float GROW = 1.35f;  // how much bigger a car is while it has a Boomer
constexpr float AURA_POWER = 1.3f;
// Help with red shots. A car in the air that flips or boosts towards the ball is drawn onto it: from RED_REACH away, by RED_PULL uu/s each second and
// RED_MOST in all. When it then hits a red shot it bounces back by RED_BACK of what the pull gave it and RED_KICK of what the ball got
constexpr float RED_REACH = 650, RED_PULL = 4000, RED_MOST = 650, RED_BACK = .5f, RED_KICK = .07f, RED_BACK_MOST = 320;
constexpr int RED_LATE = 14;  // ticks after a touch in which a flip still makes it a red shot

// The bumper that a ball at p moving by v sets off within `seconds`, or -1. One that has just been sent off is too fast to do it again
int bumperAt(V3 p, V3 v, float seconds, const Bumpers& b);
// The same, and v becomes its way out. Off a wall: 20% faster, or just fast enough if that is not, in an arc that meets the target it
// aims at, on the backboard that b.by attacks, or the one that the ball was heading for if nobody has touched it. Off the floor: up to
// LIFT_TOP, with half of its old speed along the floor, turned round if that was the wrong way.
int bumperShot(V3 p, V3& v, float seconds, const Bumpers& b);
}
