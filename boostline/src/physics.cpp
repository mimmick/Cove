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
uint8_t bodyOf[MAX_CARS], demoMask = 0;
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

// A pinch: the ball caught between a car and the arena, which shoots it out faster than the car came in. A little help:
// a car just off the line is drawn to it by a hair, and a squeeze that nearly makes it does. Weaker than for a reset.
struct Pinch { int car = -1, wait = 0, carAge = 99, wallAge = 99; float into = 0; V3 wall; float drawn[MAX_CARS] = {}; int rest = 0; } pinch;
bool pinchHelp = true;
constexpr float PINCH_DRAW = 20, PINCH_INTO = 700, PINCH_FAST = 1.25f, PINCH_NEARLY = 1.05f, PINCH_LEAST = 1700;
void pinchDraw(int i) {
    const auto& s = cars[i]->_internalState;
    const V3 ball = v(arena->ball->_internalState.pos), n = ball - keepInside(ball, 160), to = ball - v(s.pos), vel = v(s.vel);
    float& drawn = pinch.drawn[i];
    if (len(n) < 20 || s.isOnGround || s.isDemoed || dot(to, to) > 350 * 350 || dot(vel, norm(n)) < PINCH_INTO) { drawn = 0; return; }
    const V3 side = to - norm(n) * dot(to, norm(n));
    if (len(side) < 50 || drawn >= PINCH_DRAW) return;
    const float add = fminf(200 * TICK_DT, PINCH_DRAW - drawn);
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
        }
    }
    if (!p.wait && p.car >= 0 && p.carAge <= 2 && p.wallAge <= 2 && -dot(was[p.car], p.wall) > PINCH_INTO) p.wait = 7;
    if (!p.wait || --p.wait) return -1;
    auto& b = arena->ball->_rigidBody;
    const float fast = b.getLinearVelocity().length() * BT_TO_UU, want = fmaxf(p.into * PINCH_FAST, PINCH_LEAST);
    if (fast < want) {
        if (!pinchHelp || fast < fmaxf(p.into * PINCH_NEARLY, PINCH_LEAST)) return -1;
        b.setLinearVelocity(b.getLinearVelocity() * (want / fast));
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
                for (int k = 0; k < numCars; k++) if (cars[k] == by) demoBy[i] = int8_t(k);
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
        c.steer *= steerTrim(fabsf(cars[i]->_internalState.vel.Dot(cars[i]->_internalState.rotMat.forward)));
        if (freeBoost && i == 0) cars[i]->_internalState.boost = MAX_BOOST;
        boostBefore[i] = cars[i]->_internalState.boost;
        if (magnetOn) magnetPull(i);
        if (pinchHelp) pinchDraw(i);
        was[i] = v(cars[i]->_internalState.vel);
    }
    demoMask = 0;
    memset(demoBy, -1, sizeof demoBy);
    arena->Step(1);
    ev.pinch = pinchCheck(was);
    read(o);

    float dv = len(o.ballVel - before - V3(0, 0, -650 * TICK_DT));
    bool touched = false;
    for (int i = 0; i < numCars; i++) {
        const rs::CarState& s = cars[i]->_internalState;
        if (s.ballHitInfo.isValid && s.ballHitInfo.tickCountWhenHit != lastHitTick[i]) {
            lastHitTick[i] = s.ballHitInfo.tickCountWhenHit;
            touched = true;
            ev.lastTouch = i;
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
