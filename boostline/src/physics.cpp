// The only file that touches RocketSim (MIT, third_party/RocketSim).
#include "physics.h"
#include "arena_mesh.h"
#include "../third_party/RocketSim/src/RocketSim.h"
#include "../third_party/RocketSim/src/Sim/Arena/Arena.h"
#include <thread>

namespace rs = RocketSim;
namespace {
rs::Arena* arena = nullptr;
rs::Car* cars[MAX_CARS];
int numCars = 0, blueCars = 0, scored = -1;
bool freeBoost = false;
uint8_t bodyOf[MAX_CARS], demoMask = 0, boomMask = 0;
int8_t demoBy[MAX_CARS];
bool wasJumping[MAX_CARS], wasDemoed[MAX_CARS], wasGrounded[MAX_CARS], onWheels[MAX_CARS];
uint64_t lastHitTick[MAX_CARS];
int sinceDodge[MAX_CARS];          // ticks since a car dodged, for telling a wave dash from a flip
bool wasFlipped[MAX_CARS];
float slideTime[MAX_CARS];         // seconds of powersliding so far
LightWall walls[MAX_CARS];
int wallTick = 0, safe[MAX_CARS];  // safe: ticks left in which walls cannot hurt a car that has just come back
bool wallsOff = false;             // while everyone floats after a goal

// Flip resets, made a little easier. Belly to the ball in mid-air, the wheels are drawn to it very slightly, two of
// them on it count as a touch, and afterwards the two drift apart by a share of what the pull added.
struct Magnet { float pull = 0, turn = 0; int rest = 0; } magnet[MAX_CARS];
bool magnetOn = true;
constexpr float PULL_MOST = 50, TURN_MOST = .5f;  // uu/s and radians a second it may add in all

// The pinball parts, and the powers that cars carry
struct Power {
    bool aura = false, overload = false;
    float boomer = 0, reboot = 0;
    int sinceJump = 999, sinceHit = 999;  // ticks
    bool doubled = false;
    float hit = 1;                        // how much harder the touch under way is
} power[MAX_CARS];
float boomerBack[arcade::BOOMERS];        // seconds until each one is there again
uint8_t targetsHit[2];
int lastBy = -1, bumperRest = 0, targetRest = 0;  // the rests are ticks
bool pinball = true;
constexpr float HIT_POWER[4] = {1, 1.1f, 1.2f, 1.35f};
constexpr float KICK = 900;               // uu/s that a jump off the ball gives it
constexpr float HIT_WINDOW = .35f;        // seconds after the start of a flip in which it still counts as timed right

V3 v(const rs::Vec& a) { return {a.x, a.y, a.z}; }
const rs::CarConfig& config(int body) {
    static const rs::CarConfig* const C[NUM_BODIES] = {&rs::CAR_CONFIG_OCTANE, &rs::CAR_CONFIG_DOMINUS, &rs::CAR_CONFIG_PLANK, &rs::CAR_CONFIG_HYBRID, &rs::CAR_CONFIG_MERC, &rs::CAR_CONFIG_BREAKOUT,
                                                       &rs::CAR_CONFIG_BREAKOUT, &rs::CAR_CONFIG_OCTANE, &rs::CAR_CONFIG_HYBRID, &rs::CAR_CONFIG_DOMINUS};
    return *C[body];
}
// The published turning table and RocketSim's own steering curve disagree by up to
// 2.2% at some speeds. This nudge of 1% at most lands within 1.5% of both.
float steerTrim(float speed) {
    static const float K[][2] = {{0, 1}, {500, .995f}, {1000, 1.008f}, {1500, 1}, {1750, .99f}, {2300, 1.008f}};
    for (int i = 1; i < 6; i++)
        if (speed <= K[i][0]) return lerpf(K[i - 1][1], K[i][1], (speed - K[i - 1][0]) / (K[i][0] - K[i - 1][0]));
    return K[5][1];
}
// How many wheels rest on something that can move: the ball or a car
int wheelsOnBody(const rs::Car* c) {
    int n = 0;
    for (int w = 0; w < 4; w++) {
        const auto& wi = c->_bulletVehicle.m_wheelInfo[w];
        n += wi.m_raycastInfo.m_isInContact && !wi.m_isInContactWithWorld;
    }
    return n;
}

// How a car's belly meets the ball: how far below it the ball is, how far off centre, and how fast they close
struct Meet { V3 to, off; float down, side, closing; };
Meet meeting(const rs::Car* c) {
    const auto &a = c->_rigidBody, &b = arena->ball->_rigidBody;
    const btVector3 d = (b.getWorldTransform().getOrigin() - a.getWorldTransform().getOrigin()) * BT_TO_UU, u = a.getWorldTransform().getBasis().getColumn(2);
    const btVector3 r = (b.getLinearVelocity() - a.getLinearVelocity()) * BT_TO_UU;
    Meet m;
    m.to = V3(d.x(), d.y(), d.z());
    const V3 up(u.x(), u.y(), u.z());
    m.down = -dot(m.to, up);
    m.off = m.to + up * m.down;
    m.side = len(m.off);
    m.closing = dot(V3(r.x(), r.y(), r.z()), up);
    return m;
}
void magnetPull(int i) {
    Magnet& g = magnet[i];
    if (g.rest > 0) { g.rest--; return; }
    const auto& s = cars[i]->_internalState;
    const Meet m = meeting(cars[i]);
    const bool near = !s.isDemoed && !s.isOnGround && !s.isFlipping && !s.isJumping && arena->ball->_rigidBody.getWorldTransform().getOrigin().z() * BT_TO_UU > 150 &&
                      m.down > 60 && m.down < 210 && m.side < 85 && m.side < m.down * .6f && m.closing > -60;
    if (!near) { g = Magnet(); return; }
    auto& body = cars[i]->_rigidBody;
    const btVector3 u = body.getWorldTransform().getBasis().getColumn(2);
    const V3 down(-u.x(), -u.y(), -u.z());
    const float k = clampf((210 - m.down) / 80, .3f, 1), add = fminf(500 * k * TICK_DT, PULL_MOST - g.pull);
    if (add > 0) {
        const V3 p = norm(down * m.down + m.off * 1.8f) * (add * UU_TO_BT);
        body.setLinearVelocity(body.getLinearVelocity() + btVector3(p.x, p.y, p.z));
        g.pull += add;
    }
    const V3 axis = cross(down, norm(m.to));  // turns the wheels towards the ball
    const float spin = fminf(len(axis) * 24 * k * TICK_DT, TURN_MOST - g.turn);
    if (spin > 0 && len(axis) > .02f) {
        const V3 w = norm(axis) * spin;
        body.setAngularVelocity(body.getAngularVelocity() + btVector3(w.x, w.y, w.z));
        g.turn += spin;
    }
}
// Two wheels on the ball bring the flip back, where Rocket League asks for three
bool magnetTouch(int i) {
    auto& s = cars[i]->_internalState;
    if (magnet[i].rest || s.isDemoed || s.isOnGround || s.isFlipping || s.isJumping || !(s.hasJumped || s.hasFlipped || s.hasDoubleJumped)) return false;
    const Meet m = meeting(cars[i]);
    int wheels = 0;
    for (bool w : s.wheelsWithContact) wheels += w;
    if (arena->ball->_rigidBody.getWorldTransform().getOrigin().z() * BT_TO_UU < 150 || wheels < 2 || m.side > 42 || m.down < 60 || m.down > 128) return false;
    s.hasJumped = s.hasFlipped = s.hasDoubleJumped = false;
    s.jumpTime = s.flipTime = s.airTimeSinceJump = 0;
    return true;
}
void magnetRelease(int i) {
    Magnet& g = magnet[i];
    const float apart = g.pull * .45f;  // uu/s between them, shared by weight as in any collision
    g = Magnet();
    g.rest = TICK_HZ / 2;
    if (apart <= 0) return;
    auto &a = cars[i]->_rigidBody, &b = arena->ball->_rigidBody;
    const V3 n = norm(meeting(cars[i]).to) * (apart * UU_TO_BT);
    const btVector3 p(n.x, n.y, n.z);
    const float share = b.getInvMass() / (a.getInvMass() + b.getInvMass());
    b.setLinearVelocity(b.getLinearVelocity() + p * share);
    a.setLinearVelocity(a.getLinearVelocity() - p * (1 - share));
}

// A pinch: the ball caught between a car and the arena, which shoots it out faster than the car came in. With a lot of
// help: a car coming in off the line is drawn to it, and any firm squeeze counts, even when the car or the ball gets there
// a moment late.
struct Pinch { int car = -1, wait = 0, carAge = 99, wallAge = 99; float into = 0; V3 wall, at; float drawn[MAX_CARS] = {}; int rest = 0; } pinch;
bool pinchHelp = true;
constexpr float PINCH_DRAW = 160, PINCH_INTO = 600, PINCH_SIDE = 55, PINCH_FAST = 1.45f, PINCH_LEAST = 2200;
constexpr int PINCH_LATE = 8;  // ticks
void pinchDraw(int i) {
    const auto& s = cars[i]->_internalState;
    const V3 ball = v(arena->ball->_internalState.pos), n = ball - keepInside(ball, 160), to = ball - v(s.pos), vel = v(s.vel);
    float& drawn = pinch.drawn[i];
    if (len(n) < 20 || s.isOnGround || s.isDemoed || dot(to, to) > 500 * 500 || dot(vel, norm(n)) < PINCH_INTO) { drawn = 0; return; }
    const V3 side = to - norm(n) * dot(to, norm(n));
    if (len(side) < 25 || drawn >= PINCH_DRAW) return;
    const float add = fminf(1100 * TICK_DT, PINCH_DRAW - drawn);
    const V3 p = norm(side) * (add * UU_TO_BT);
    auto& body = cars[i]->_rigidBody;
    body.setLinearVelocity(body.getLinearVelocity() + btVector3(p.x, p.y, p.z));
    drawn += add;
}
// After a step. `was` holds how fast the cars went before it. Returns the car whose pinch has just come off.
int pinchCheck(const V3* was) {
    Pinch& p = pinch;
    if (p.rest > 0) { p.rest--; return -1; }
    p.carAge++; p.wallAge++;
    auto* d = arena->_bulletWorld.getDispatcher();
    const btCollisionObject* ball = &arena->ball->_rigidBody;
    for (int k = 0; k < d->getNumManifolds(); k++) {
        const btPersistentManifold* m = d->getManifoldByIndexInternal(k);
        const bool first = m->getBody0() == ball;
        if (!m->getNumContacts() || (!first && m->getBody1() != ball)) continue;
        const btCollisionObject* other = first ? m->getBody1() : m->getBody0();
        if (other->isStaticObject()) {
            const btVector3 n = m->getContactPoint(0).m_normalWorldOnB * (first ? 1 : -1);  // away from the arena
            p.wall = V3(n.x(), n.y(), n.z());
            p.wallAge = 0;
        } else for (int i = 0; i < numCars; i++) if (other == &cars[i]->_rigidBody) {
            if (p.carAge > 12 || p.car != i) { p.car = i; p.into = 0; }
            p.into = fmaxf(p.into, len(was[i]));
            p.carAge = 0;
            p.at = v(arena->ball->_internalState.pos) - v(cars[i]->_internalState.pos);
        }
    }
    if (!p.wait && p.car >= 0 && p.carAge <= PINCH_LATE && p.wallAge <= PINCH_LATE && -dot(was[p.car], p.wall) > PINCH_INTO &&
        len(p.at - p.wall * dot(p.at, p.wall)) < PINCH_SIDE) p.wait = 5;
    if (!p.wait || --p.wait) return -1;
    auto& b = arena->ball->_rigidBody;
    const btVector3 v0 = b.getLinearVelocity() * BT_TO_UU;
    const V3 out(v0.x(), v0.y(), v0.z());
    const float fast = len(out), want = fmaxf(p.into * PINCH_FAST, PINCH_LEAST);
    if (!pinchHelp && fast < want) return -1;
    if (fast < want) {  // out along the way it was going, and clear of the wall
        const V3 to = norm(out + p.wall * (fast * .35f + 60)) * want;
        b.setLinearVelocity(btVector3(to.x, to.y, to.z) * UU_TO_BT);
    }
    p.rest = TICK_HZ / 2;
    return p.car;
}
// Powersliding fills the tank as drifting does in Driftline: a share of a full one each second, slowly at first
// and then faster. Only while the car really goes sideways, and not while it burns boost.
void slideRefill(int i, bool held) {
    auto& s = cars[i]->_internalState;
    const float side = fabsf(s.vel.Dot(s.rotMat.right));
    if (!held || !s.isOnGround || s.isDemoed || s.isBoosting || side < 150 || wheelsOnBody(cars[i])) { slideTime[i] = fmaxf(0, slideTime[i] - 4 * TICK_DT); return; }
    slideTime[i] += TICK_DT;
    s.boost = fminf(MAX_BOOST, s.boost + (.07f + .15f * fminf(slideTime[i], 3.2f)) * MAX_BOOST * clampf(side / 500, .5f, 1) * TICK_DT);
}

// What kind of shot a car makes on the ball at this moment
HitKind hitKind(int i, V3 ball) {
    const auto& s = cars[i]->_internalState;
    const V3 half = v(cars[i]->config.hitboxSize) * .5f, f = v(s.rotMat.forward), u = v(s.rotMat.up);
    const V3 off = v(cars[i]->config.hitboxPosOffset), d = ball - (v(s.pos) + f * off.x + u * off.z);
    const float along = dot(d, f), up = dot(d, u);
    const bool belly = up < -half.z && fabsf(along) < half.x + 25, flip = s.isFlipping && s.flipTime <= HIT_WINDOW;
    if (belly && !s.isOnGround && (flip || power[i].sinceJump <= 24)) return HIT_PURPLE;
    return !flip ? HIT_PLAIN : along < -half.x * .4f ? HIT_GOLD : HIT_RED;
}
// After a step: a touch by a car that carries a power, or a shot of one of the special kinds, sends the ball off harder.
// `rest` is how fast the ball would go had nobody touched it.
void hitPower(V3 rest, TickEvents& ev) {
    auto& ball = arena->ball->_rigidBody;
    const btVector3 now = ball.getLinearVelocity() * BT_TO_UU, at = ball.getWorldTransform().getOrigin() * BT_TO_UU;
    const V3 dv = V3(now.x(), now.y(), now.z()) - rest;
    float most = 1;
    auto use = [&](int i, HitKind kind) {  // everything that car i puts into this touch
        Power& p = power[i];
        ev.hit = kind;
        p.hit = HIT_POWER[kind];
        if (p.aura) { p.hit *= arcade::AURA_POWER; ev.aura |= 1 << i; }
        if (p.boomer > 0) { p.hit *= arcade::BOOMER_POWER; p.boomer = 0; ev.boomed |= 1 << i; }
        p.sinceHit = 0;
        return p.hit;
    };
    int kicker = -1;
    for (int i = 0; i < numCars; i++) {
        Power& p = power[i];
        p.sinceHit++;
        const auto& s = cars[i]->_internalState;
        const bool jumped = p.sinceJump > 0 && s.isJumping, flipped = s.isFlipping && s.flipTime < 1.5f * TICK_DT;
        if ((jumped || flipped || (s.hasDoubleJumped && !p.doubled)) && !s.isDemoed && p.sinceHit > 12) {
            const Meet m = meeting(cars[i]);  // wheels do not push what they stand on, so a jump off the ball kicks it here
            if (m.down > 60 && m.down < 140 && m.side < 75) kicker = i;
        }
        p.sinceJump = s.isJumping || (s.hasDoubleJumped && !p.doubled) ? 0 : p.sinceJump + 1;
        p.doubled = s.hasDoubleJumped;
        const auto& info = s.ballHitInfo;
        if (!info.isValid || info.tickCountWhenHit == lastHitTick[i]) continue;
        if (p.sinceHit > 12) {  // a new touch. A gentle one, as in a dribble, costs nothing
            if (len(dv) < 150) continue;
            use(i, hitKind(i, V3(at.x(), at.y(), at.z())));
        }
        p.sinceHit = 0;
        most = fmaxf(most, p.hit);
    }
    if (kicker >= 0) {
        most = 1;
        ev.lastTouch = kicker;
    }
    if (most == 1 && kicker < 0) return;
    V3 to = rest + dv * most;
    if (kicker >= 0) to += norm(meeting(cars[kicker]).to) * (KICK * use(kicker, HIT_PURPLE));
    if (len(to) > arcade::BALL_TOP) to = norm(to) * arcade::BALL_TOP;
    ball.setLinearVelocity(btVector3(to.x, to.y, to.z) * UU_TO_BT);
}
// Before a step: what overloaded and rebooting cars can still do
void overloaded(int i, TickEvents& ev) {
    Power& p = power[i];
    auto& c = cars[i]->controls;
    auto& s = cars[i]->_internalState;
    cars[i]->boomer = p.boomer > 0;
    if (p.overload && s.boost <= 0 && !s.isDemoed) {
        p.overload = false;
        p.reboot = arcade::REBOOT;
        ev.down |= 1 << i;
    }
    if (p.overload) { c.throttle = 1; c.boost = true; c.handbrake = false; }
    else if (p.reboot > 0) {
        c.boost = false;
        c.throttle *= arcade::REBOOT_THROTTLE;
        if ((p.reboot -= TICK_DT) <= 0) { p.reboot = 0; ev.up |= 1 << i; }
    }
    cars[i]->noPickup = p.overload || p.reboot > 0;
}
// After a step: pick-ups, targets, and powers that end
void pinballParts(const Snapshot& o, TickEvents& ev) {
    for (int i = 0; i < numCars; i++) {
        Power& p = power[i];
        const auto& s = cars[i]->_internalState;
        if (p.boomer > 0) p.boomer = fmaxf(0, p.boomer - TICK_DT);
        if (ev.reset >> i & 1) p.aura = true;
        else if (s.isDemoed || (onWheels[i] && (o.cars[i].pos.z < 60 || len(o.cars[i].pos - o.ballPos) > 180)) || (s.hasDoubleJumped && p.sinceJump > 24) || (s.hasFlipped && !s.isFlipping)) p.aura = false;  // a flip carries it to its end
        if (s.isDemoed) p.boomer = 0;
    }
    for (int k = 0; k < arcade::BOOMERS; k++) {
        if (boomerBack[k] > 0) { boomerBack[k] -= TICK_DT; continue; }
        for (int i = 0; i < numCars; i++)
            if (!o.cars[i].demoed && len(o.cars[i].pos - arcade::boomerPos(k)) < arcade::BOOMER_REACH) {
                power[i].boomer = arcade::BOOMER_TIME;
                boomerBack[k] = arcade::BOOMER_BACK;
                ev.boomer |= 1 << i;
                break;
            }
    }
    if (targetRest > 0) targetRest--;
    if (lastBy < 0 || targetRest) return;
    const int team = lastBy >= blueCars;
    for (int k = 0; k < arcade::TARGETS; k++) {
        if (targetsHit[team] >> k & 1 || len(o.ballPos - arcade::targetPos(k)) > arcade::TARGET_R + arcade::BALL_R + arcade::TARGET_NEAR) continue;
        targetsHit[team] |= 1 << k;
        ev.target = k;
        if (targetsHit[team] != (1 << arcade::TARGETS) - 1) continue;
        targetsHit[team] = 0;
        ev.overload = 1 - team;
        targetRest = 2 * TICK_HZ;  // time for the ball to clear them
        for (int i = 0; i < numCars; i++)
            if ((i >= blueCars) != team && !(freeBoost && i == 0)) { power[i].overload = true; power[i].reboot = 0; }
        break;
    }
}

void build() {
    ArenaMesh m;
    buildArena(m);
    // Hand the generated arena over in RocketSim's in-memory mesh format:
    // counts, triangle indices, then vertices in Bullet units.
    rs::FileData d;
    auto put = [&](const void* p, size_t n) {
        const ::byte* b = (const ::byte*)p;
        d.insert(d.end(), b, b + n);
    };
    int32_t nt = int32_t(m.tris.size()), nv = int32_t(m.verts.size());
    d.reserve(8 + nt * 12 + nv * 12);
    put(&nt, 4);
    put(&nv, 4);
    for (auto& t : m.tris) {
        int32_t i[3] = {t.a, t.b, t.c};
        put(i, 12);
    }
    for (auto& p : m.verts) {
        float f[3] = {p.x * UU_TO_BT, p.y * UU_TO_BT, p.z * UU_TO_BT};
        put(f, 12);
    }
    std::map<rs::GameMode, std::vector<rs::FileData>> files;
    files[rs::GameMode::SOCCAR].push_back(std::move(d));
    rs::InitFromMem(files, true);

    rs::ArenaConfig cfg;
    cfg.memWeightMode = rs::ArenaMemWeightMode::LIGHT;
    cfg.noBallRot = false;  // the ball is drawn, so it has to spin
    cfg.maxObjects = 32;
    cfg.minPos = {-5600, -field::GOAL_Y - 200, 0};
    cfg.maxPos = {5600, field::GOAL_Y + 200, field::H + 200};
    // The usual pads, moved to fit the longer, narrower field, and one above each big one that fills the tank
    using namespace rs::RLConst::BoostPads;
    constexpr float LONGER = field::Y / 5120;
    cfg.useCustomBoostPads = true;
    auto pad = [&](rs::Vec p, bool big) { p.y *= LONGER; p.x *= field::halfWidth(p.y) / 4096; cfg.customBoostPads.push_back({p, big}); };
    for (rs::Vec p : LOCS_BIG_SOCCAR) pad(p, true);
    for (rs::Vec p : LOCS_SMALL_SOCCAR) pad(p, false);
    for (rs::Vec p : LOCS_BIG_SOCCAR) cfg.customBoostPads.push_back({{p.x * field::halfWidth(p.y * LONGER) / 4096, p.y * LONGER, field::H - p.z}, true, MAX_BOOST});
    arena = rs::Arena::Create(rs::GameMode::SOCCAR, cfg, TICK_HZ);
    rs::MutatorConfig rules = arena->GetMutatorConfig();
    rules.goalBaseThresholdY = field::Y + 4.25f;
    arena->SetMutatorConfig(rules);
    arena->SetGoalScoreCallback([](rs::Arena*, rs::Team t, void*) { scored = int(t); }, nullptr);
    arena->SetCarBumpCallback([](rs::Arena*, rs::Car* by, rs::Car* victim, bool demo, void*) {
        if (!demo) return;
        for (int i = 0; i < numCars; i++)
            if (cars[i] == victim) {
                demoMask |= 1 << i;
                for (int k = 0; k < numCars; k++)
                    if (cars[k] == by) { demoBy[i] = int8_t(k); if (power[k].boomer > 0) { power[k].boomer = 0; boomMask |= 1 << k; } }
            }
    }, nullptr);
}
std::thread builder;
}  // namespace

void physics::prepare() {
    if (!arena && !builder.joinable()) builder = std::thread(build);
}
void physics::init() {
    prepare();
    if (builder.joinable()) builder.join();
}

void physics::newMatch(int blue, int orange, const uint8_t* bodies, float dz, int players) {
    // Building an arena is slow on a TV, so one is kept and only the cars change
    for (int i = 0; i < numCars; i++) arena->RemoveCar(cars[i]->id);
    numCars = blue + orange;
    blueCars = blue;
    for (int i = 0; i < numCars; i++) {
        bodyOf[i] = bodies[i];
        rs::CarConfig c = config(bodies[i]);
        if (players >> i & 1) c.dodgeDeadzone = dz;
        cars[i] = arena->AddCar(i < blue ? rs::Team::BLUE : rs::Team::ORANGE, c);
        wasJumping[i] = wasDemoed[i] = false;
        wasGrounded[i] = onWheels[i] = true;
        lastHitTick[i] = 0;
        magnet[i] = Magnet();
        sinceDodge[i] = TICK_HZ;
        slideTime[i] = 0;
    }
    memset(targetsHit, 0, sizeof targetsHit);
    pinch = Pinch();
    kickoff();
}

void physics::gravity(bool on) {
    rs::MutatorConfig rules = arena->GetMutatorConfig();
    const float g = on ? rs::RLConst::GRAVITY_Z : 0;
    if (rules.gravity.z == g) return;
    rules.gravity.z = g;
    wallsOff = !on;
    if (wallsOff) for (LightWall& w : walls) memset(w.on, 0, sizeof w.on);
    arena->SetMutatorConfig(rules);
    // The world passes gravity on only to bodies that are awake, and a ball that is not moving sleeps
    const btVector3 pull(0, 0, g * UU_TO_BT);
    arena->ball->_rigidBody.setGravity(pull);
    for (int i = 0; i < numCars; i++) cars[i]->_rigidBody.setGravity(pull);
}
void physics::kickoff() {
    gravity(true);
    for (LightWall& w : walls) memset(w.on, 0, sizeof w.on);
    memset(safe, 0, sizeof safe);
    for (Power& p : power) p = Power();
    memset(boomerBack, 0, sizeof boomerBack);
    lastBy = -1;
    targetRest = 0;
    arena->ResetToRandomKickoff();
    scored = -1;
}
void physics::setUnlimitedBoost(bool on) { freeBoost = on; }

void physics::placeBall(V3 p, V3 vel) {
    rs::BallState b;
    b.pos = {p.x, p.y, p.z};
    b.vel = {vel.x, vel.y, vel.z};
    arena->ball->SetState(b);
}

void physics::blast(V3 c) {
    for (int i = 0; i < numCars; i++) {
        rs::CarState s = cars[i]->GetState();
        V3 d = v(s.pos) - c;
        float r = len(d);
        if (s.isDemoed || r > 2200) continue;
        V3 k = norm(d + V3(0, 0, 200)) * (1700 * (1 - r / 2200));
        s.vel += rs::Vec(k.x, k.y, k.z);
        cars[i]->SetState(s);
    }
}

static void readPowers(Snapshot& o) {
    for (int i = 0; i < numCars; i++) {
        CarView& c = o.cars[i];
        c.aura = power[i].aura;
        c.overload = power[i].overload;
        c.reboot = power[i].reboot;
        c.boomer = power[i].boomer;
    }
    o.boomers = 0;
    for (int k = 0; k < arcade::BOOMERS; k++) if (boomerBack[k] <= 0) o.boomers |= 1 << k;
    memcpy(o.targets, targetsHit, sizeof targetsHit);
}
void physics::read(Snapshot& o) {
    rs::BallState b = arena->ball->GetState();
    o.ballPos = v(b.pos);
    o.ballVel = v(b.vel);
    o.ballRot = {v(b.rotMat.forward), v(b.rotMat.right), v(b.rotMat.up)};
    o.numCars = numCars;
    for (int i = 0; i < numCars; i++) {
        rs::CarState s = cars[i]->GetState();
        CarView& c = o.cars[i];
        c.pos = v(s.pos);
        c.vel = v(s.vel);
        c.rot = {v(s.rotMat.forward), v(s.rotMat.right), v(s.rotMat.up)};
        c.boost = s.boost;
        c.steer = cars[i]->_bulletVehicle.m_wheelInfo[0].m_steerAngle;
        for (int w = 0; w < 4; w++) {
            const auto& wi = cars[i]->_bulletVehicle.m_wheelInfo[w];
            const auto& wc = w < 2 ? cars[i]->config.frontWheels : cars[i]->config.backWheels;
            float centre = wi.m_chassisConnectionPointCS.z() * BT_TO_UU - wi.m_raycastInfo.m_suspensionLength * BT_TO_UU;
            c.wheel[w] = clampf(centre - (wc.wheelRadius - 17), -7, 7);
        }
        c.body = bodyOf[i];
        c.team = i < blueCars ? 0 : 1;
        c.onGround = s.isOnGround;
        c.boosting = s.isBoosting;
        c.supersonic = s.isSupersonic;
        c.demoed = s.isDemoed;
        c.canFlip = s.HasFlipOrJump();
        c.flipLeft = s.isOnGround || !s.hasJumped ? 1 : clampf(1 - s.airTimeSinceJump / rs::RLConst::DOUBLEJUMP_MAX_DELAY, 0, 1);
    }
    o.pads = 0;
    const auto& pads = arena->GetBoostPads();
    for (size_t i = 0; i < pads.size(); i++)
        if (pads[i]->_internalState.isActive) o.pads |= 1ull << i;
    readPowers(o);
}

const LightWall& physics::wall(int car) { return walls[car]; }

// Whether the wall between two posts goes through a car, tested in the car's own frame
static bool cuts(V3 a, V3 b, V3 up, const CarView& c, const CarShape& sh) {
    const V3 o = c.pos + c.rot.f * sh.offset.x + c.rot.u * sh.offset.z, mid = up * ((LightWall::HIGH + LightWall::LOW) / 2);
    a = a + mid - o; b = b + mid - o;
    const float half = (LightWall::HIGH - LightWall::LOW) / 2;
    float t0 = 0, t1 = 1;
    const V3 axis[3] = {c.rot.f, c.rot.r, c.rot.u};
    const float size[3] = {sh.size.x / 2, sh.size.y / 2, sh.size.z / 2};
    for (int k = 0; k < 3; k++) {
        const float p = dot(a, axis[k]), d = dot(b, axis[k]) - p, reach = size[k] + fabsf(dot(up, axis[k])) * half;
        if (fabsf(d) < .01f) { if (fabsf(p) > reach) return false; continue; }
        const float u = (-reach - p) / d, w = (reach - p) / d;
        t0 = fmaxf(t0, fminf(u, w));
        t1 = fminf(t1, fmaxf(u, w));
        if (t0 > t1) return false;
    }
    return true;
}
static void lightWalls(Snapshot& o, TickEvents& ev) {
    if (wallsOff) return;
    if (++wallTick % LightWall::TICKS == 0)
        for (int i = 0; i < numCars; i++) {
            const CarView& c = o.cars[i];
            LightWall& w = walls[i];
            w.p[w.head] = c.pos - c.rot.f * LightWall::TAIL;
            w.up[w.head] = c.rot.u;
            w.on[w.head] = c.supersonic && c.boosting && !c.demoed;
            w.head = (w.head + 1) % LightWall::N;
        }
    for (int i = 0; i < numCars; i++) {
        CarView& c = o.cars[i];
        if (c.demoed) { safe[i] = TICK_HZ; continue; }
        if (safe[i] > 0) { safe[i]--; continue; }
        const CarShape sh = physics::shape(c.body);
        for (int k = 0; k < numCars; k++) {
            const LightWall& w = walls[k];
            if (k == i) continue;
            for (int j = 1; j < LightWall::N - 1; j++) {
                const V3 a = w.p[w.at(j)], b = w.p[w.at(j + 1)], d = a - c.pos;
                if (dot(d, d) > 220 * 220 || !w.solid(j) || !cuts(a, b, w.up[w.at(j)], c, sh)) continue;
                if (o.cars[k].team != c.team) {
                    cars[i]->Demolish();
                    c.demoed = true;
                    demoMask |= 1 << i;
                    ev.walled |= 1 << i;
                    demoBy[i] = int8_t(k);
                    break;
                }
                // A team-mate's wall is solid: out the way it came, with a little bounce
                V3 n = norm(cross(b - a, w.up[w.at(j)]));
                float deep = dot(c.pos - a, n);
                if (deep < 0) { n = -n; deep = -deep; }
                deep = fabsf(dot(c.rot.f, n)) * sh.size.x / 2 + fabsf(dot(c.rot.r, n)) * sh.size.y / 2 + fabsf(dot(c.rot.u, n)) * sh.size.z / 2 - deep;
                const float in = dot(c.vel, n);
                V3 push = n * clampf(deep, 0, 12), hit = in < 0 ? n * (-1.3f * in) : V3();
                rs::CarState s = cars[i]->GetState();
                s.pos += rs::Vec(push.x, push.y, push.z);
                s.vel += rs::Vec(hit.x, hit.y, hit.z);
                cars[i]->SetState(s);
                c.pos += push;
                c.vel += hit;
                if (in < -200) ev.bounced |= 1 << i;
                break;
            }
            if (c.demoed) break;
        }
    }
}

void physics::tick(const CarInput* in, Snapshot& o, TickEvents& ev) {
    ev = TickEvents();
    V3 before = v(arena->ball->GetState().vel);
    if (bumperRest > 0) bumperRest--;
    else if (pinball) {
        const V3 at = v(arena->ball->_internalState.pos);
        ev.bumper = arcade::bumperShot(at, before, 2 + len(before) * TICK_DT);
        if (ev.bumper >= 0) {
            arena->ball->_rigidBody.setLinearVelocity(btVector3(before.x, before.y, before.z) * UU_TO_BT);
            bumperRest = 12;
        }
    }
    const V3 rest = before + V3(0, 0, rs::RLConst::GRAVITY_Z * TICK_DT);
    float boostBefore[MAX_CARS];
    V3 was[MAX_CARS];
    for (int i = 0; i < numCars; i++) {
        rs::CarControls& c = cars[i]->controls;
        c.throttle = in[i].throttle;
        c.steer = in[i].steer;
        c.pitch = in[i].pitch;
        c.yaw = in[i].yaw;
        c.roll = in[i].roll;
        c.jump = in[i].jump;
        c.boost = in[i].boost;
        c.handbrake = in[i].slide;
        c.ClampFix();
        overloaded(i, ev);
        c.steer *= steerTrim(fabsf(cars[i]->_internalState.vel.Dot(cars[i]->_internalState.rotMat.forward)));
        if (freeBoost && i == 0) cars[i]->_internalState.boost = MAX_BOOST;
        boostBefore[i] = cars[i]->_internalState.boost;
        if (magnetOn) magnetPull(i);
        if (pinchHelp) pinchDraw(i);
        was[i] = v(cars[i]->_internalState.vel);
    }
    demoMask = boomMask = 0;
    memset(demoBy, -1, sizeof demoBy);
    arena->Step(1);
    hitPower(rest, ev);
    ev.pinch = pinchCheck(was);
    ev.boomed |= boomMask;
    read(o);

    float dv = len(o.ballVel - before - V3(0, 0, -650 * TICK_DT));
    bool touched = ev.lastTouch >= 0;  // a jump off it counts
    if (touched) lastBy = ev.lastTouch;
    for (int i = 0; i < numCars; i++) {
        const rs::CarState& s = cars[i]->_internalState;
        if (s.ballHitInfo.isValid && s.ballHitInfo.tickCountWhenHit != lastHitTick[i]) {
            lastHitTick[i] = s.ballHitInfo.tickCountWhenHit;
            touched = true;
            ev.lastTouch = lastBy = i;
        }
        if (s.isJumping && !wasJumping[i]) ev.jumped |= 1 << i;
        wasJumping[i] = s.isJumping;
        float gain = s.boost - boostBefore[i];
        if (gain > 0.5f && !s.isDemoed && !wasDemoed[i]) (gain > 36.5f ? ev.padBig : ev.padSmall) |= 1 << i;
        wasDemoed[i] = s.isDemoed;
        slideRefill(i, in[i].slide);
        o.cars[i].boost = s.boost;
        sinceDodge[i] = s.isFlipping && s.hasFlipped && !wasFlipped[i] ? 0 : sinceDodge[i] + 1;
        wasFlipped[i] = s.hasFlipped;
        if (s.isOnGround && !wasGrounded[i] && sinceDodge[i] < TICK_HZ / 4 && !s.isDemoed && !wheelsOnBody(cars[i]) && len(v(s.vel)) > 500) {
            ev.waved |= 1 << i;
            sinceDodge[i] = TICK_HZ;
        }
        const bool close = magnetOn && magnetTouch(i);
        if (close || (s.isOnGround && !wasGrounded[i] && !onWheels[i] && wheelsOnBody(cars[i]) >= 3 && !magnet[i].rest)) {
            magnetRelease(i);
            ev.reset |= 1 << i;
            V3 at;
            int n = 0;
            for (int w = 0; w < 4; w++) {
                const auto& ray = cars[i]->_bulletVehicle.m_wheelInfo[w].m_raycastInfo;
                if (!ray.m_isInContact) continue;
                at += V3(ray.m_contactPointWS.x(), ray.m_contactPointWS.y(), ray.m_contactPointWS.z()) * BT_TO_UU;
                n++;
            }
            at = n ? at * (1.f / n) : o.ballPos + norm(o.cars[i].pos - o.ballPos) * 93;
            if (close) o.cars[i].canFlip = true;
            const V3 d = at - o.ballPos;
            if (len(d) < 130) {
                ev.resetBall |= 1 << i;
                ev.resetN[i] = norm(d);
                ev.resetAt[i] = o.ballPos + ev.resetN[i] * 93;
            } else {
                ev.resetN[i] = o.cars[i].rot.u;
                ev.resetAt[i] = at;
            }
        }
        wasGrounded[i] = s.isOnGround;
        if (s.isOnGround) onWheels[i] = wheelsOnBody(cars[i]) == 0;  // the arena counts as landing, a ball does not
        else onWheels[i] = false;
    }
    if (touched) ev.ballHit = dv; else if (dv > 120) ev.ballBounce = dv;
    lightWalls(o, ev);
    if (!wallsOff) pinballParts(o, ev);
    readPowers(o);
    ev.demoed = demoMask;
    memcpy(ev.demoBy, demoBy, sizeof demoBy);
    ev.goalFor = scored;
    scored = -1;
}

CarShape physics::shape(int body) {
    const rs::CarConfig& c = config(body);
    return {v(c.hitboxSize), v(c.hitboxPosOffset), v(c.frontWheels.connectionPointOffset),
            v(c.backWheels.connectionPointOffset), c.frontWheels.wheelRadius, c.backWheels.wheelRadius};
}
V3 physics::padPos(int i) { return v(arena->GetBoostPads()[i]->config.pos); }
bool physics::padBig(int i) { return arena->GetBoostPads()[i]->config.isBig; }
#ifdef BOOSTLINE_TEST
void testPower(int i, bool aura, bool overload, float boomer, float reboot) { power[i].aura = aura; power[i].overload = overload; power[i].boomer = boomer; power[i].reboot = reboot; }
void testMagnet(bool on) { magnetOn = on; }
void testPinch(bool on) { pinchHelp = on; }
float testPull() { return magnet[0].pull; }
void testSpent() { auto& s = cars[0]->_internalState; s.hasJumped = s.hasFlipped = true; s.airTimeSinceJump = 5; }
void testPlaceCar() {
    rs::CarState s;
    s.pos = {0, -3000, 17};
    s.rotMat = rs::Angle(float(M_PI) / 2, 0, 0).ToRotMat();
    cars[0]->SetState(s);
}
void testSetCar(int i, V3 pos, V3 vel, float yaw, float pitch, float roll) {
    rs::CarState s;
    s.pos = {pos.x, pos.y, pos.z};
    s.vel = {vel.x, vel.y, vel.z};
    s.rotMat = rs::Angle(yaw, pitch, roll).ToRotMat();
    s.boost = 100;
    s.isOnGround = false;
    cars[i]->SetState(s);
}
void testDrive(V3 pos, V3 vel, float yaw, float pitch, float roll) {
    const float had = cars[0]->GetState().boost;
    testSetCar(0, pos, vel, yaw, pitch, roll);
    cars[0]->_internalState.boost = had;
}
void testEmpty() { cars[0]->_internalState.boost = 0; }
// Lifts the car as it is, with its jump still counting
void testLift(float z, float up) {
    rs::CarState s = cars[0]->GetState();
    s.pos.z = z; s.vel.z = up;
    cars[0]->SetState(s);
}
// Puts a car back at the origin with its speed corrected, so a turn can be measured at a steady speed
void testHold(float speed) {
    rs::CarState s = cars[0]->GetState();
    float k = speed / s.vel.Length();
    s.vel.x *= k; s.vel.y *= k;
    s.pos.x = s.pos.y = 0;
    cars[0]->SetState(s);
}
#endif
