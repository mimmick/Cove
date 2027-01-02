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
uint8_t bodyOf[MAX_CARS];
CarBits demoMask = 0, boomMask = 0;
int8_t demoBy[MAX_CARS];
bool wasJumping[MAX_CARS], wasDemoed[MAX_CARS], wasGrounded[MAX_CARS], onWheels[MAX_CARS];
uint64_t lastHitTick[MAX_CARS];
int sinceDodge[MAX_CARS];          // ticks since a car dodged, for telling a wave dash from a flip
bool wasFlipped[MAX_CARS], wasDoubled[MAX_CARS];
float slideTime[MAX_CARS];         // seconds of powersliding so far
LightWall walls[MAX_CARS];
int wallTick = 0, safe[MAX_CARS];  // safe: ticks left in which walls cannot hurt a car that has just come back
bool wallsOff = false;             // while everyone floats after a goal

// Flip resets, made a little easier. Belly to the ball in mid-air, the wheels are drawn to it very slightly, two of
// them on it count as a touch, and afterwards the two drift apart by a share of what the pull added.
struct Magnet { float pull = 0, turn = 0; int rest = 0; } magnet[MAX_CARS];
bool magnetOn = true, redHelp = true;
constexpr float PULL_MOST = 50, TURN_MOST = .5f;  // uu/s and radians a second it may add in all

// The pinball parts, and the powers that cars carry
struct Power {
    bool aura = false, overload = false;
    float boomer = 0, reboot = 0;
    int sinceJump = 999, sinceHit = 999, plainAge = 999;  // ticks
    bool doubled = false;
    float hit = 1;                        // how much harder the touch under way is
    float drawn = 0;                      // uu/s that the pull towards a red shot has given it
    V3 plain;                             // what its last touch without a colour gave the ball, in case a flip follows
    bool boomed = false;                  // and whether that had a Boomer in it
} power[MAX_CARS];
int dangerBy = -1;                       // see Snapshot
bool dangerLain = false;                 // whether the dangerous ball was pressed against something a step ago
float danger = 0;
int keeperOf[2] = {-1, -1};              // the goalkeeper of each team
struct Hold { int by = -1, rest = 0, safe = 0, team = 0; float left = 0, flip = 9; V3 at, way, arm; } hold;  // the ball in a goalkeeper's hands: where it sits on the car, the way it is held out in the air, and where it is now, from the car
bool spare[MAX_CARS];                    // a goalkeeper's second flip in the air
float grow[MAX_CARS] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
bool copy = false;                       // see physics::replica
float boomerBack[arcade::BOOMERS];        // seconds until each one is there again
uint8_t targetsHit[2];
int lastBy = -1, bumperRest = 0, targetRest = 0;  // the rests are ticks
arcade::Bumpers bumpers;
bool pinball = true;
constexpr float HIT_POWER[5] = {1, 1.1f, 1.2f, 1.35f, arcade::SQUEEZE_BOOST};
constexpr float KICK = 900;               // uu/s that a jump off the ball gives it
constexpr float HIT_WINDOW = .35f, RED_WINDOW = .65f;  // seconds after the start of a flip in which it still counts as timed right. All of it does for a red one

// Every wheel looks for the ground once a tick. Bullet goes through the whole arena from the top each time. This keeps the few
// triangles around a car, which stay the same for a good many ticks, and finds the same point on them or on the floor. Where
// the ball or another car is within reach of a wheel, Bullet does it
struct Wheels final : btVehicleRaycaster {
    static constexpr int MOST = 96;
    static constexpr float ROOM = 230 * UU_TO_BT;
    struct Face { btVector3 a, b, c, n, lo, hi; };
    struct Gather final : btTriangleCallback {
        Wheels* w;
        void processTriangle(btVector3* t, int, int) override {
            if (w->count == MOST) { w->full = true; return; }
            Face& f = w->face[w->count++];
            const btVector3 M(.02f, .02f, .02f);
            f.a = f.lo = f.hi = t[0]; f.b = t[1]; f.c = t[2];
            f.n = (t[1] - t[0]).cross(t[2] - t[0]);
            for (int i : {1, 2}) { f.lo.setMin(t[i]); f.hi.setMax(t[i]); }
            f.lo -= M; f.hi += M;
        }
    };
    Face face[MOST];
    int count = 0, others = 0;
    bool full = false, ready = false;
    const btBroadphaseProxy* near[MAX_CARS];  // what else is around
    btVector3 lo, hi, mid{0, 0, 0};
    btVehicleRaycaster* usual = nullptr;

    // Before a tick
    void begin(int car) {
        const btVector3 p = cars[car]->_rigidBody.getWorldTransform().m_origin;
        constexpr float NEAR = 420 * UU_TO_BT;
        mid = p + cars[car]->_rigidBody.m_linearVelocity * .03f;  // room ahead, for the ticks to come
        others = 0;
        auto add = [&](const btRigidBody& b) { if (p.distance2(b.getWorldTransform().m_origin) < NEAR * NEAR) near[others++] = b.getBroadphaseHandle(); };
        add(arena->ball->_rigidBody);
        for (int i = 0; i < numCars; i++) if (i != car) add(cars[i]->_rigidBody);
    }
    void* castRay(const btVector3& from, const btVector3& to, const btCollisionObject* me, btVehicleRaycasterResult& out) override {
        btVector3 a = from, b = from;
        a.setMin(to); b.setMax(to);
        for (int i = 0; i < others; i++) if (TestAabbAgainstAabb2(a, b, near[i]->m_aabbMin, near[i]->m_aabbMax)) return usual->castRay(from, to, me, out);
        if (!ready || a.x() < lo.x() || a.y() < lo.y() || a.z() < lo.z() || b.x() > hi.x() || b.y() > hi.y() || b.z() > hi.z()) {
            const btVector3 half(ROOM, ROOM, ROOM);
            lo = mid - half; hi = mid + half;
            count = 0;
            full = false;
            Gather g;
            g.w = this;
            for (auto* shape : arena->_worldCollisionBvhShapes) shape->processAllTriangles(&g, lo, hi);
            ready = true;
        }
        if (full) return usual->castRay(from, to, me, out);
        float best = 1;
        btVector3 normal;
        btRigidBody* hit = nullptr;
        for (btRigidBody* r : arena->_worldCollisionRBs) {  // the floor, the ceiling and the planes behind the side walls
            if (r->getCollisionShape()->getShapeType() != STATIC_PLANE_PROXYTYPE) continue;
            const btVector3& n = static_cast<const btStaticPlaneShape*>(r->getCollisionShape())->getPlaneNormal();
            const float d = n.dot(r->getWorldTransform().m_origin), da = n.dot(from) - d, db = n.dot(to) - d;
            if (da * db >= 0 || da / (da - db) >= best) continue;
            best = da / (da - db); hit = r; normal = da > 0 ? n : -n;
        }
        const Face* on = nullptr;
        bool under = false;
        for (int i = 0; i < count; i++) {  // as in btTriangleRaycastCallback
            const Face& f = face[i];
            if (!TestAabbAgainstAabb2(a, b, f.lo, f.hi)) continue;
            const float d = f.a.dot(f.n), da = f.n.dot(from) - d, db = f.n.dot(to) - d;
            if (da * db >= 0) continue;
            const float t = da / (da - db);
            if (t >= best) continue;
            const float edge = f.n.length2() * -.0001f;
            btVector3 p;
            p.setInterpolate3(from, to, t);
            const btVector3 pa = f.a - p, pb = f.b - p, pc = f.c - p;
            if (pa.cross(pb).dot(f.n) < edge || pb.cross(pc).dot(f.n) < edge || pc.cross(pa).dot(f.n) < edge) continue;
            best = t; on = &f; under = da <= 0;
        }
        if (on) { normal = on->n.normalized(); if (under) normal = -normal; hit = arena->_worldCollisionRBs[0]; }
        if (!hit) return nullptr;
        out.m_hitPointInWorld.setInterpolate3(from, to, best);
        out.m_hitNormalInWorld = normal;
        out.m_distFraction = best;
        return hit;
    }
} wheels[MAX_CARS];

V3 v(const rs::Vec& a) { return {a.x, a.y, a.z}; }
const rs::CarConfig& config(int body) {
    static const rs::CarConfig* const C[NUM_BODIES] = {&rs::CAR_CONFIG_OCTANE, &rs::CAR_CONFIG_DOMINUS, &rs::CAR_CONFIG_PLANK, &rs::CAR_CONFIG_HYBRID, &rs::CAR_CONFIG_MERC, &rs::CAR_CONFIG_BREAKOUT,
                                                       &rs::CAR_CONFIG_BREAKOUT, &rs::CAR_CONFIG_OCTANE, &rs::CAR_CONFIG_HYBRID, &rs::CAR_CONFIG_DOMINUS,
                                                       &rs::CAR_CONFIG_BREAKOUT, &rs::CAR_CONFIG_HYBRID, &rs::CAR_CONFIG_DOMINUS, &rs::CAR_CONFIG_MERC, &rs::CAR_CONFIG_PLANK, &rs::CAR_CONFIG_OCTANE};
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
bool wheelsDown(const rs::Car* c) {  // whether any of them touches the arena
    for (int w = 0; w < 4; w++) if (c->_bulletVehicle.m_wheelInfo[w].m_isInContactWithWorld) return true;
    return false;
}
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

// A red shot is easier too: once a car is in the air and boosts or flips towards the ball, it is drawn onto it
void redDraw(int i, bool boosts) {
    float& drawn = power[i].drawn;
    const auto& s = cars[i]->_internalState;
    const V3 to = v(arena->ball->_internalState.pos) - v(s.pos), r = v(s.vel) - v(arena->ball->_internalState.vel), u = v(s.rotMat.up);
    const float d = len(to), in = dot(r, to) / fmaxf(d, 1);  // how fast they close
    if (s.isOnGround || s.isDemoed || s.isJumping || !(s.isFlipping || (boosts && s.boost > 0)) || d > arcade::RED_REACH || in < 150 || in < .6f * len(r)) { if (power[i].sinceHit > 12) drawn = 0; return; }
    if (drawn >= arcade::RED_MOST || power[i].sinceHit <= 12) return;
    if (!s.isFlipping && dot(to, u) < -.75f * d) return;  // wheels first it is after a flip reset, which has a pull of its own
    const V3 miss = to - norm(r) * dot(to, norm(r));       // mostly onto the line, and a little faster along it
    const float add = fminf(arcade::RED_PULL * clampf((arcade::RED_REACH - d) / 160, .35f, 1) * TICK_DT, arcade::RED_MOST - drawn);
    const V3 p = norm(norm(to) + miss * (1 / 50.f)) * (add * UU_TO_BT);
    auto& body = cars[i]->_rigidBody;
    body.setLinearVelocity(body.getLinearVelocity() + btVector3(p.x, p.y, p.z));
    drawn += add;
}
void redBounce(int i, float hit) {
    const float back = fminf(power[i].drawn * arcade::RED_BACK + hit * arcade::RED_KICK, arcade::RED_BACK_MOST);
    power[i].drawn = 0;
    const V3 p = norm(v(cars[i]->_internalState.pos) - v(arena->ball->_internalState.pos)) * (back * UU_TO_BT);
    auto& body = cars[i]->_rigidBody;
    body.setLinearVelocity(body.getLinearVelocity() + btVector3(p.x, p.y, p.z));
}

// A pinch: the ball caught between a car and the arena, which shoots it out faster than the car came in. With a lot of
// help: a car coming in off the line is drawn to it, and any firm squeeze counts, even when the car or the ball gets there
// a moment late.
struct Pinch { int car = -1, wait = 0, carAge = 99, wallAge = 99; float into = 0; V3 wall, at; float drawn[MAX_CARS] = {}; int rest = 0; } pinch;
bool pinchHelp = true;
constexpr float PINCH_DRAW = 420, PINCH_INTO = 350, PINCH_SIDE = 95, PINCH_FAST = 1.45f, PINCH_LEAST = 2200;
constexpr int PINCH_LATE = 18;  // ticks
void pinchDraw(int i) {
    const auto& s = cars[i]->_internalState;
    const V3 ball = v(arena->ball->_internalState.pos), n = ball - keepInside(ball, 230), to = ball - v(s.pos), vel = v(s.vel);
    float& drawn = pinch.drawn[i];
    if (len(n) < 20 || s.isOnGround || s.isDemoed || dot(to, to) > 800 * 800 || dot(vel, norm(n)) < PINCH_INTO) { drawn = 0; return; }
    const V3 side = to - norm(n) * dot(to, norm(n));
    if (len(side) < 25 || drawn >= PINCH_DRAW) return;
    const float add = fminf(2400 * TICK_DT, PINCH_DRAW - drawn);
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
// A team pinch, after a step. It waits until the ball has come free of both cars
struct Squeeze { int age[MAX_CARS] = {99, 99, 99, 99, 99, 99, 99, 99, 99, 99}, a = -1, b = -1, wait = 0, rest = 0; V3 from[MAX_CARS], vel[MAX_CARS], push; } squeeze;
void squeezeCheck(const V3* was, TickEvents& ev) {
    Squeeze& q = squeeze;
    auto& ball = arena->ball->_rigidBody;
    const V3 at = v(ball.getWorldTransform().getOrigin() * BT_TO_UU);
    for (int i = 0; i < numCars; i++) {
        const auto& s = cars[i]->_internalState;
        if (q.age[i] < 99) q.age[i]++;
        if (!s.ballHitInfo.isValid || s.ballHitInfo.tickCountWhenHit == lastHitTick[i]) continue;
        if (q.age[i] > 3) { q.vel[i] = was[i]; q.from[i] = norm(v(s.pos) - at); }  // how it came in
        q.age[i] = 0;
    }
    if (q.rest > 0) { q.rest--; return; }
    for (int i = 0; i < numCars && !q.wait; i++) for (int k = 0; k < numCars; k++) {
        const auto& mate = cars[k]->_internalState;
        if (i == k || (i < blueCars) != (k < blueCars) || q.age[i] || mate.isDemoed) continue;  // i touches it now
        const bool both = q.age[k] <= arcade::SQUEEZE_LATE;
        if (!both) {  // the first one knocks the ball away, so a team-mate who was about to be there counts as well
            const V3 to = at - v(mate.pos), go = v(mate.vel);
            const float fast = len(go), along = fast > 1 ? dot(to, go) / fast : 0;
            if (along < 0 || along - 150 > fast * arcade::SQUEEZE_LATE * TICK_DT || len(to - go * (along / fmaxf(fast, 1))) > 110) continue;
            q.from[k] = norm(to * -1);
            q.vel[k] = go;
        }
        if (dot(q.from[i], q.from[k]) > arcade::SQUEEZE_SPREAD || dot(q.vel[k] - q.vel[i], norm(q.from[i] - q.from[k])) < arcade::SQUEEZE_CLOSE) continue;
        q.a = i; q.b = k; q.wait = 4;
        q.push = both ? V3() : q.vel[k] * 1.25f;  // about what its touch would have given
        break;
    }
    if (!q.wait || --q.wait) return;
    q.rest = TICK_HZ / 2;
    const btVector3 now = ball.getLinearVelocity() * BT_TO_UU;
    V3 way = V3(now.x(), now.y(), now.z()) + q.push;
    const float speed = len(way), side = q.a < blueCars ? 1.f : -1.f;
    if (speed < 300) return;
    way = way * (1 / speed);
    const float fast = fminf(speed * arcade::SQUEEZE_BOOST, arcade::BALL_TOP);
    V3 best;
    float near = -2;
    for (float x : {-1.f, 1.f}) for (float z : {150.f, field::GOAL_Z - 160}) {  // the corner that it is nearest to already, allowing for the fall on its way there
        V3 to = V3(x * (field::GOAL_X - 170), side * (field::Y + 60), z) - at;
        const float T = len(to) / fast;
        if (T < 2.5f) to.z += 325 * T * T;
        const V3 n = norm(to);
        if (dot(n, way) > near) { near = dot(n, way); best = n; }
    }
    if (near > 0) {
        const float a = acosf(fminf(near, 1)) * arcade::SQUEEZE_AIM;
        const V3 across = best - way * near;
        if (len(across) > .001f) way = way * cosf(a) + norm(across) * sinf(a);
    }
    way = way * fast;
    ball.setLinearVelocity(btVector3(way.x, way.y, way.z) * UU_TO_BT);
    ev.hit = HIT_TEAM;
    ev.lastTouch = q.a;
    ev.partner = q.b;
}
// Powersliding fills the tank as drifting does in Driftline: a share of a full one each second, slowly at first
// and then faster. Only while the car really goes sideways, and not while it burns boost.
bool slideRefill(int i, bool held) {
    auto& s = cars[i]->_internalState;
    const float side = fabsf(s.vel.Dot(s.rotMat.right));
    if (!held || !s.isOnGround || s.isDemoed || s.isBoosting || side < 150 || wheelsOnBody(cars[i])) { slideTime[i] = fmaxf(0, slideTime[i] - 4 * TICK_DT); return false; }
    slideTime[i] += TICK_DT;
    s.boost = fminf(MAX_BOOST, s.boost + (.07f + .15f * fminf(slideTime[i], 3.2f)) * MAX_BOOST * clampf(side / 500, .5f, 1) * TICK_DT);
    return true;
}

// What the bots asked for: only across the way they boost, only in the air and only while the boost is on. It bends the way they fly
// and never makes them any faster
V3 nudges[MAX_CARS];
void nudged(int i) {
    const auto& s = cars[i]->_internalState;
    const V3 f = v(s.rotMat.forward), across = nudges[i] - f * dot(nudges[i], f);
    const float much = len(across);
    nudges[i] = V3();
    if (much < 1 || s.isOnGround || s.isDemoed || !cars[i]->controls.boost || s.boost <= 0) return;
    const V3 p = across * (fminf(1, arcade::NUDGE_MOST / much) * TICK_DT * UU_TO_BT);
    const btVector3 was = cars[i]->_rigidBody.getLinearVelocity();
    btVector3 now = was + btVector3(p.x, p.y, p.z);
    if (now.length2() > was.length2()) now *= was.length() / now.length();
    cars[i]->_rigidBody.setLinearVelocity(now);
}

// The ceiling charges a car too, slowly, for as long as its wheels are on it and it does not burn boost
void ceilingRefill(int i) {
    auto& s = cars[i]->_internalState;
    if (!s.isOnGround || s.isDemoed || s.isBoosting || s.pos.z < field::H - 60 || s.rotMat.up.z > -.8f || wheelsOnBody(cars[i])) return;
    s.boost = fminf(MAX_BOOST, s.boost + .07f * MAX_BOOST * TICK_DT);
}

// And its own half does, wherever in it the car is
void homeRefill(int i) {
    auto& s = cars[i]->_internalState;
    if (s.isDemoed || s.isBoosting || (i < blueCars ? s.pos.y >= 0 : s.pos.y <= 0)) return;
    s.boost = fminf(MAX_BOOST, s.boost + arcade::HOME_REFILL * TICK_DT);
}

// The box round a car, from its middle: half its size and its offset
V3 halfBox(int i) { return v(cars[i]->config.hitboxSize) * (.5f * grow[i]); }
V3 boxOff(int i) { return v(cars[i]->config.hitboxPosOffset) * grow[i] + V3(0, 0, 17 * (grow[i] - 1)); }  // it grows up from the ground
// A car with a Boomer swells up within a quarter of a second, and its hitbox with it
void swell(int i) {
    const float to = power[i].boomer > 0 ? arcade::GROW : 1, step = (arcade::GROW - 1) * 4 * TICK_DT;
    if (grow[i] == to) return;
    grow[i] = grow[i] < to ? fminf(to, grow[i] + step) : fmaxf(to, grow[i] - step);
    rs::Car& c = *cars[i];
    c._childHitboxShape = btBoxShape(c.config.hitboxSize * UU_TO_BT * (.5f * grow[i]));
    btTransform t;
    t.setIdentity();
    const V3 off = boxOff(i) * UU_TO_BT;
    t.setOrigin(btVector3(off.x, off.y, off.z));
    c._compoundShape.updateChildTransform(0, t);
}
bool keeps(int i) { return keeperOf[i >= blueCars] == i; }
void keepers() {
    for (int team = 0; team < 2; team++) {
        auto fit = [&](int i) { const auto& s = cars[i]->_internalState; return !s.isDemoed && !wallsOff && arcade::inBox(team, v(s.pos)); };
        const int now = keeperOf[team];
        if (now >= 0 && fit(now)) continue;  // whoever keeps goal does so until they leave the box
        if (now >= 0 && hold.by == now && !cars[now]->_internalState.isDemoed && !wheelsDown(cars[now])) continue;  // or with the ball, until they land
        int best = -1;
        float back = -1e9f;
        for (int i = team ? blueCars : 0; i < (team ? numCars : blueCars); i++) {
            const auto& s = cars[i]->_internalState;
            if (!fit(i)) continue;
            const float y = team ? s.pos.y : -s.pos.y;
            if (y > back) { back = y; best = i; }
        }
        keeperOf[team] = best;
    }
}
// Whether the holder and the ball can touch. In its hands, and for a moment after, they do not
bool parted[MAX_CARS];
void apart(int i, bool on) {
    parted[i] = on;
    auto &c = cars[i]->_rigidBody, &b = arena->ball->_rigidBody;
    c.setIgnoreCollisionCheck(&b, on);
    b.setIgnoreCollisionCheck(&c, on);
    if (on && b.getBroadphaseHandle()) arena->_bulletWorld.getPairCache()->cleanProxyFromPairs(b.getBroadphaseHandle(), arena->_bulletWorld.getDispatcher());
}
// Before a step: a goalkeeper that has used its flip or its second jump can press for another one
void againInAir(int i) {
    auto& s = cars[i]->_internalState;
    if (s.isOnGround || s.isDemoed) { spare[i] = true; return; }
    if (!spare[i] || !keeps(i) || !(s.hasFlipped || s.hasDoubleJumped) || !cars[i]->controls.jump || s.lastControls.jump) return;
    spare[i] = s.hasFlipped = s.hasDoubleJumped = s.isFlipping = false;
    s.flipTime = s.airTimeSinceJump = 0;
}
void letGo() {
    hold.by = -1;
    hold.rest = TICK_HZ;
}
// After a step: a goalkeeper that has just touched the ball, wheels and flips included, holds on to it
bool catches(TickEvents& ev) {
    if (hold.by >= 0) return true;
    if (hold.rest > 0 || dangerBy >= 0 || scored >= 0) return false;
    for (int i : keeperOf) {
        if (i < 0) continue;
        const auto& s = cars[i]->_internalState;
        if (s.isDemoed || power[i].overload || power[i].reboot > 0) continue;
        const V3 d = v(arena->ball->_rigidBody.getWorldTransform().getOrigin() * BT_TO_UU) - v(s.pos), half = halfBox(i), off = boxOff(i);
        const V3 local = V3(dot(d, v(s.rotMat.forward)), dot(d, v(s.rotMat.right)), dot(d, v(s.rotMat.up))) - off;
        const V3 on(clampf(local.x, -half.x, half.x), clampf(local.y, -half.y, half.y), clampf(local.z, -half.z, half.z));
        const bool hit = s.ballHitInfo.isValid && s.ballHitInfo.tickCountWhenHit != lastHitTick[i];
        if (!hit && len(local - on) > arcade::BALL_R + 24) continue;  // as far as its wheels reach
        hold = Hold();
        hold.by = i;
        hold.team = i >= blueCars;
        hold.flip = s.isFlipping ? s.flipTime : 9;
        hold.way = norm(flat(v(s.rotMat.forward)) * (s.rotMat.up.z < 0 ? -1.f : 1.f) + V3(0, 0, .3f));
        hold.left = arcade::HOLD_TIME;
        hold.at = local.z < 0 || s.isFlipping ? V3(half.x + arcade::BALL_R + 5, 0, 0) + off : on + norm(local - on) * (arcade::BALL_R + 5) + off;
        hold.at.z = fmaxf(hold.at.z, 80);  // clear of the floor
        hold.arm = d;
        apart(i, true);
        ev.caught = i;
        return true;
    }
    return false;
}
// Before a step: a held ball goes where the car takes it, though never through a wall
void holdBall(TickEvents& ev) {
    if (hold.safe > 0) hold.safe--;
    if (hold.rest > 0 && --hold.rest == TICK_HZ * 2 / 3) for (int i = 0; i < numCars; i++) apart(i, false);
    const int i = hold.by;
    if (i < 0) return;
    const auto& s = cars[i]->_internalState;
    auto& ball = arena->ball->_rigidBody;
    auto send = [&](V3 to) { ball.setLinearVelocity(btVector3(to.x, to.y, to.z) * UU_TO_BT); };
    const V3 f = v(s.rotMat.forward), rt = v(s.rotMat.right), u = v(s.rotMat.up);
    // On its wheels the ball goes round with the car. In the air it floats ahead of the nose and a little lower, so that it is not in
    // the way, and follows only where the nose goes on average: rolls, spins and flips leave it where it is
    const bool ground = s.isOnGround && u.z > -.2f;
    if (!s.isFlipping) hold.way = norm(hold.way + f * ((ground ? 20 : 3) * TICK_DT));
    V3 to = ground ? f * hold.at.x + rt * hold.at.y + u * hold.at.z : hold.way * (halfBox(i).x + arcade::BALL_R + 25) - V3(0, 0, 45);
    to.z = fmaxf(to.z, arcade::BALL_R + 4 - s.pos.z);
    const V3 arm = hold.arm + (to - hold.arm) * ((ground ? 24 : 7) * TICK_DT), swing = (arm - hold.arm) * float(TICK_HZ);
    hold.arm = arm;
    const V3 miss = v(s.pos) + arm - v(arena->ball->_internalState.pos);
    const bool fresh = s.isFlipping && s.flipTime < hold.flip;  // not the flip that caught it
    hold.flip = s.isFlipping ? s.flipTime : 9;
    if (fresh) {
        const auto& turn = s.flipRelTorque;
        V3 to = f * turn.y - rt * turn.x;
        if (len(to) < .1f) to = f;
        to = norm(to);
        to.z = fmaxf(to.z, .14f);
        send(norm(to) * fminf(arcade::BALL_TOP, arcade::FLING + .6f * fmaxf(0, dot(v(s.vel), to))));
        letGo();
        hold.safe = TICK_HZ * 6 / 10;  // time to get out of the goal, if that is where it was
        ev.flung = i;
        return;
    }
    hold.left -= TICK_DT;
    if (hold.left <= 0 || !keeps(i) || s.isDemoed || len(miss) > 320) {
        send(v(s.vel) + V3(0, 0, 150));
        letGo();
        ev.dropped = i;
        return;
    }
    V3 pull = miss * 40;
    if (len(pull) > 2500) pull = norm(pull) * 2500;
    send(v(s.vel) + swing + pull + V3(0, 0, -rs::RLConst::GRAVITY_Z * TICK_DT));
}

// Before a step: a dangerous ball takes out the opponents that it is about to touch, so that it goes on as if they were air
void dangerBall(TickEvents& ev) {
    if (dangerBy < 0) return;
    const V3 at = v(arena->ball->_internalState.pos), vel = v(arena->ball->_internalState.vel);
    if ((danger -= TICK_DT) <= 0 || len(vel) < arcade::DANGER_LEAST || scored >= 0) { danger = 0; dangerBy = -1; return; }
    for (int i = 0; i < numCars; i++) {
        const auto& s = cars[i]->_internalState;
        if (cars[i]->team == cars[dangerBy]->team || s.isDemoed) continue;
        // From the ball to the nearest point of the car's box, in the car's own frame
        const V3 off = boxOff(i), half = halfBox(i), f = v(s.rotMat.forward), rt = v(s.rotMat.right), u = v(s.rotMat.up);
        const V3 d = at - (v(s.pos) + f * off.x + u * off.z);
        const V3 gap(fmaxf(fabsf(dot(d, f)) - half.x, 0), fmaxf(fabsf(dot(d, rt)) - half.y, 0), fmaxf(fabsf(dot(d, u)) - half.z, 0));
        if (len(gap) > arcade::BALL_R + 4 + len(vel - v(s.vel)) * 1.5f * TICK_DT) continue;
        if (s.isFlipping && s.flipTime <= arcade::PARRY) {
            ev.parried |= 1 << i;
            danger = 0;
            dangerBy = -1;
            return;
        }
        cars[i]->Demolish();
        demoMask |= 1 << i;
        demoBy[i] = int8_t(dangerBy);
        danger = 0;
        dangerBy = -1;
        return;
    }
}
// After a step: it is an ordinary ball again after the first thing it meets, `met` being a car. The hit that made it dangerous
// does not count, nor does the floor that it was lying on. `push` is how much the step changed its speed, gravity aside.
void dangerMet(const TickEvents& ev, bool met, float push) {
    if (ev.danger >= 0) dangerLain = true;
    if (dangerBy < 0 || ev.danger >= 0) return;
    const bool lies = push > 5;  // the air slows it by 1 at most
    if (met || ev.bumper >= 0 || (lies && !dangerLain && power[dangerBy].sinceHit > 0)) { danger = 0; dangerBy = -1; }
    dangerLain = lies;
}
// The ceiling holds on to a car that drives along it fast enough, for a little longer than Rocket League's does. Its grip fades from
// GRIP seconds on, so that every car comes off in the end
float roofTime[MAX_CARS];
constexpr float GRIP = 1.2f, GRIP_FADE = 1.2f, GRIP_SPEED = 700;
void ceilingGrip(int i) {
    const auto& s = cars[i]->_internalState;
    const auto& c = cars[i]->controls;
    if (!s.isOnGround || s.isDemoed || s.pos.z < field::H - 60 || s.rotMat.up.z > -.8f || wheelsOnBody(cars[i])) { roofTime[i] = 0; return; }
    roofTime[i] += TICK_DT;
    if (c.throttle <= 0 || c.jump || s.vel.Dot(s.rotMat.forward) < GRIP_SPEED) return;
    auto& body = cars[i]->_rigidBody;
    body.setLinearVelocity(body.getLinearVelocity() + btVector3(0, 0, 420 * clampf(1 - (roofTime[i] - GRIP) / GRIP_FADE, 0, 1) * TICK_DT * UU_TO_BT));
}

// What kind of shot a car makes on the ball at this moment
HitKind hitKind(int i, V3 ball) {
    const auto& s = cars[i]->_internalState;
    const V3 half = halfBox(i), f = v(s.rotMat.forward), u = v(s.rotMat.up);
    const V3 off = boxOff(i), d = ball - (v(s.pos) + f * off.x + u * off.z);
    const float along = dot(d, f), up = dot(d, u);
    const bool belly = up < -half.z && fabsf(along) < half.x + 25, flip = s.isFlipping && s.flipTime <= HIT_WINDOW;
    const bool nose = s.isFlipping && s.flipTime <= RED_WINDOW;
    if (belly && !s.isOnGround && (flip || power[i].sinceJump <= 24)) return HIT_PURPLE;
    return flip && along < -half.x * .4f ? HIT_GOLD : nose && along >= -half.x * .4f ? HIT_RED : HIT_PLAIN;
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
        if (p.boomer > 0) { p.hit *= arcade::BOOMER_POWER; p.boomer = 0; ev.boomed |= 1 << i; if (kind == HIT_RED) { ev.danger = dangerBy = i; danger = arcade::DANGER_TIME; } }
        p.sinceHit = 0;
        return p.hit;
    };
    int kicker = -1, late = -1;
    for (int i = 0; i < numCars; i++) {
        Power& p = power[i];
        p.sinceHit++;
        const auto& s = cars[i]->_internalState;
        const bool jumped = p.sinceJump > 0 && s.isJumping, flipped = s.isFlipping && s.flipTime < 1.5f * TICK_DT;
        if ((jumped || flipped || (s.hasDoubleJumped && !p.doubled)) && !s.isDemoed && p.sinceHit > 12) {
            const Meet m = meeting(cars[i]);  // wheels do not push what they stand on, so a jump off the ball kicks it here
            if (m.down > 60 && m.down < 140 && m.side < 75) kicker = i;
        }
        if (flipped && p.plainAge <= arcade::RED_LATE && !s.isDemoed && kicker != i && hitKind(i, V3(at.x(), at.y(), at.z())) == HIT_RED) late = i;
        p.plainAge++;
        p.sinceJump = s.isJumping || (s.hasDoubleJumped && !p.doubled) ? 0 : p.sinceJump + 1;
        p.doubled = s.hasDoubleJumped;
        const auto& info = s.ballHitInfo;
        if (!info.isValid || info.tickCountWhenHit == lastHitTick[i]) continue;
        if (p.sinceHit > 12) {  // a new touch. A gentle one, as in a dribble, costs nothing
            if (len(dv) < 150) continue;
            const bool boomer = p.boomer > 0;
            const HitKind kind = hitKind(i, V3(at.x(), at.y(), at.z()));
            use(i, kind);
            if (kind == HIT_RED) redBounce(i, len(dv)); else if (kind == HIT_PLAIN) { p.plain = dv * p.hit; p.plainAge = 0; p.boomed = boomer; }
        }
        p.sinceHit = 0;
        most = fmaxf(most, p.hit);
    }
    if (kicker >= 0) {
        most = 1;
        ev.lastTouch = kicker;
    }
    if (late >= 0 && (kicker >= 0 || most > 1)) late = -1;
    if (most == 1 && kicker < 0 && late < 0) return;
    V3 to = rest + dv * most;
    if (late >= 0) {  // the flip came a moment after the touch: that counts as well
        Power& p = power[late];
        to += p.plain * (HIT_POWER[HIT_RED] - 1);
        ev.hit = HIT_RED;
        ev.lastTouch = late;
        if (p.boomed) { ev.danger = dangerBy = late; danger = arcade::DANGER_TIME; }
        redBounce(late, len(p.plain));
        p.plainAge = 999;
    }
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
// Lets go of the ceiling: just clear of it, where the wheels no longer reach, and on the way down
#ifdef BOOSTLINE_TEST
static uint32_t leagueSeed=0;
void seedLeague(uint32_t seed) { leagueSeed=seed; }
static uint32_t leagueRand() { leagueSeed=leagueSeed*1664525u+1013904223u; return leagueSeed; }
#endif
uint8_t drawTarget() {  // which one a bumper shoots at: the middle one half of the time
    #ifdef BOOSTLINE_TEST
    const int k = leagueSeed ? int((leagueRand()>>16)%4) : rs::Math::RandInt(0,4);
#else
    const int k = rs::Math::RandInt(0, 4);
#endif
    return k > 1 ? 1 : k ? 2 : 0;
}
void drop(int i) {
    auto& body = cars[i]->_rigidBody;
    btTransform t = body.getWorldTransform();
    t.getOrigin().setZ(t.getOrigin().z() - 45 * UU_TO_BT);
    body.setWorldTransform(t);
    btVector3 v = body.getLinearVelocity();
    v.setZ(fminf(v.z(), -300 * UU_TO_BT));
    body.setLinearVelocity(v);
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
                if (!cars[i]->noPickup) cars[i]->_internalState.boost = MAX_BOOST;
                if (cars[i]->_internalState.isOnGround && o.cars[i].rot.u.z < -.5f) drop(i);
                boomerBack[k] = arcade::BOOMER_BACK;
                ev.boomer |= 1 << i;
                break;
            }
    }
    if (targetRest > 0) targetRest--;
    if (lastBy < 0 || targetRest || hold.by >= 0) return;
    const int team = lastBy >= blueCars, at = arcade::targetAt(team, o.ballPos, o.ballVel);
    for (int k = 0; k < arcade::TARGETS; k++) {
        if (k != at || targetsHit[team] >> k & 1) continue;
        targetsHit[team] |= 1 << k;
        ev.target = k;
        if (targetsHit[team] != (1 << arcade::TARGETS) - 1) continue;
        targetsHit[team] = 0;
        ev.overload = 1 - team;
        targetRest = 2 * TICK_HZ;  // time for the ball to clear them
        for (int i = 0; i < numCars; i++)
            if ((i >= blueCars) != team && !(freeBoost && i == 0)) {
                power[i].overload = true;
                power[i].reboot = 0;
                float& boost = cars[i]->_internalState.boost;
                if (!cars[i]->_internalState.isDemoed) boost = fminf(MAX_BOOST, boost + arcade::FUEL);
            }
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
    static_assert(field::H == rs::RLConst::ARENA_HEIGHT);  // the ceiling that things hit is the one that is drawn
    cfg.maxPos = {5600, field::GOAL_Y + 200, field::H + 200};
    cfg.useCustomBoostPads = true;
    for (int i = 0; i < NUM_PADS; i++) {
        const V3 p = arcade::padSpot(i);
        cfg.customBoostPads.push_back({{p.x, p.y, p.z}, i < 8 || i >= WALL_PADS, i >= CEILING_PADS ? MAX_BOOST : 0});
    }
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
    for (int i = 0; i < numCars; i++) {
        apart(i, false);  // the ball must not remember a car that is gone
        arena->RemoveCar(cars[i]->id);
    }
    numCars = blue + orange;
    blueCars = blue;
    for (int i = 0; i < numCars; i++) {
        bodyOf[i] = bodies[i];
        rs::CarConfig c = config(bodies[i]);
        if (players >> i & 1) c.dodgeDeadzone = dz;
        cars[i] = arena->AddCar(i < blue ? rs::Team::BLUE : rs::Team::ORANGE, c);
        wheels[i].usual = cars[i]->_bulletVehicle.m_vehicleRaycaster;
        wheels[i].ready = false;
        cars[i]->_bulletVehicle.m_vehicleRaycaster = &wheels[i];
        wasJumping[i] = wasDemoed[i] = false;
        wasGrounded[i] = onWheels[i] = true;
        lastHitTick[i] = 0;
        grow[i] = 1;
        magnet[i] = Magnet();
        sinceDodge[i] = TICK_HZ;
        slideTime[i] = 0;
    }
    memset(targetsHit, 0, sizeof targetsHit);
    pinch = Pinch();
    squeeze = Squeeze();
    kickoff();
}

#ifdef BOOSTLINE_TEST
void testLeagueSeed(uint32_t seed) { seedLeague(seed); }
#endif
void physics::gravity(bool on) {
    rs::MutatorConfig rules = arena->GetMutatorConfig();
    const float g = on ? rs::RLConst::GRAVITY_Z : 0;
    if (rules.gravity.z == g) return;
    rules.gravity.z = g;
    wallsOff = !on;
    if (wallsOff) clearWalls();
    arena->SetMutatorConfig(rules);
    // The world passes gravity on only to bodies that are awake, and a ball that is not moving sleeps
    const btVector3 pull(0, 0, g * UU_TO_BT);
    arena->ball->_rigidBody.setGravity(pull);
    for (int i = 0; i < numCars; i++) cars[i]->_rigidBody.setGravity(pull);
}
void physics::clearWalls() { for (LightWall& w : walls) { w.lit = w.broken = 0; w.falling = 0; w.cut = 0; } }
void physics::breakWall(int car) {
    LightWall& w = walls[car];
    w.broken = w.lit;
    w.lit = 0;
    w.falling = LightWall::CRUMBLE;
}
void physics::kickoff() {
    gravity(true);
    clearWalls();
    memset(safe, 0, sizeof safe);
    for (Power& p : power) p = Power();
    memset(boomerBack, 0, sizeof boomerBack);
    dangerBy = -1;
    danger = 0;
    for (int i = 0; i < numCars; i++) apart(i, false);
    hold = Hold();
    keeperOf[0] = keeperOf[1] = -1;
    lastBy = -1;
    targetRest = 0;
    memset(bumpers.rest, 0, sizeof bumpers.rest);
    for (uint8_t& a : bumpers.aim) a = drawTarget();
#ifdef BOOSTLINE_TEST
    if(leagueSeed) arena->ResetToRandomKickoff(int(leagueRand()&0x7fffffff));
    else
#endif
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

void physics::nudge(int car, V3 push) { nudges[car] = push; }
void physics::turnBall(V3 vel) { arena->ball->_rigidBody.setLinearVelocity(btVector3(vel.x, vel.y, vel.z) * UU_TO_BT); }

bool physics::nextBounce(V3& at, V3& normal, float& seconds) {
    struct Sweep : btCollisionWorld::ConvexResultCallback {
        btVector3 way, point, normal;
        bool needsCollision(btBroadphaseProxy* o) const override { return static_cast<btCollisionObject*>(o->m_clientObject)->isStaticObject(); }
        btScalar addSingleResult(btCollisionWorld::LocalConvexResult& r, bool world) override {
            const btVector3 n = world ? r.m_hitNormalLocal : r.m_hitCollisionObject->getWorldTransform().getBasis() * r.m_hitNormalLocal;
            if (n.dot(way) > -.01f * way.length()) return 1;  // it is leaving this one
            m_closestHitFraction = r.m_hitFraction;
            normal = n;
            point = r.m_hitPointLocal;
            return m_closestHitFraction;
        }
    };
    const btSphereShape ball((arcade::BALL_R - 1) * UU_TO_BT);
    const btRigidBody& body = arena->ball->_rigidBody;
    V3 p = v(arena->ball->_internalState.pos);
    const btVector3 now = body.getLinearVelocity() * BT_TO_UU;
    V3 vel(now.x(), now.y(), now.z());
    if (len(vel) < 100) return false;
    constexpr float DT = 1 / 24.f;
    for (int i = 0; i < 5 * 24; i++) {
        const V3 to = p + vel * DT + V3(0, 0, rs::RLConst::GRAVITY_Z * DT * DT / 2);
        const btVector3 a = btVector3(p.x, p.y, p.z) * UU_TO_BT, b = btVector3(to.x, to.y, to.z) * UU_TO_BT;
        for (int k = 0; k < 4 && pinball; k++) {  // a bumper sends the ball off before it gets to the surface under it
            const V3 q = p + (to - p) * (k / 4.f);
            const int n = arcade::bumperAt(q, vel, DT / 4, bumpers);
            if (n < 0) continue;
            normal = arcade::bumperNormal(n);
            at = q - normal * dot(q - arcade::bumperPos(n), normal);
            seconds = (i + k / 4.f) * DT;
            return true;
        }
        Sweep s;
        s.way = b - a;
        arena->_bulletWorld.convexSweepTest(&ball, btTransform(btQuaternion::getIdentity(), a), btTransform(btQuaternion::getIdentity(), b), s);
        if (s.hasHit()) {
            at = V3(s.point.x(), s.point.y(), s.point.z()) * BT_TO_UU;
            normal = V3(s.normal.x(), s.normal.y(), s.normal.z());
            seconds = (i + s.m_closestHitFraction) * DT;
            return true;
        }
        p = to;
        vel.z += rs::RLConst::GRAVITY_Z * DT;
        vel = vel * (1 - .0305f * DT);
    }
    return false;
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
    o.holder = int8_t(hold.by);
    o.hold = hold.by >= 0 ? hold.left : 0;
    for (int i = 0; i < numCars; i++) {
        CarView& c = o.cars[i];
        c.size = grow[i];
        c.keeper = keeps(i);
        if (c.keeper && !c.overload && c.reboot <= 0) c.boost = MAX_BOOST;
    }
    o.dangerBy = int8_t(dangerBy);
    o.danger = danger;
    o.boomers = 0;
    for (int k = 0; k < arcade::BOOMERS; k++) if ((o.boomerIn[k] = fmaxf(0, boomerBack[k])) <= 0) o.boomers |= 1 << k;
    memcpy(o.targets, targetsHit, sizeof targetsHit);
    o.bumpers = bumpers;
    o.bumpers.by = int8_t(lastBy < 0 ? -1 : lastBy >= blueCars);
}
void physics::read(Snapshot& o) {
    rs::BallState b = arena->ball->GetState();
    o.ballPos = v(b.pos);
    o.ballVel = v(b.vel);
    o.ballSpin = v(b.angVel);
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
        c.canFlip = s.HasFlipOrJump() || (spare[i] && keeps(i));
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
static bool cuts(V3 a, V3 b, V3 up, float top, const CarView& c, const CarShape& sh) {
    const V3 o = c.pos + c.rot.f * sh.offset.x + c.rot.u * sh.offset.z, mid = up * ((top + LightWall::LOW) / 2);
    a = a + mid - o; b = b + mid - o;
    const float half = (top - LightWall::LOW) / 2;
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
void physics::layWalls(const Snapshot& s) {
    for (LightWall& w : walls) if (w.falling) w.falling--;
    if (++wallTick % LightWall::TICKS) return;
    for (int i = 0; i < numCars; i++) {
        const CarView& c = s.cars[i];
        LightWall& w = walls[i];
        w.p[w.head] = c.pos - c.rot.f * LightWall::TAIL;
        w.up[w.head] = c.rot.u;
        w.r[w.head] = c.rot.r;
        w.lit = w.lit << 1 | uint64_t(c.supersonic && c.boosting && !c.demoed) << 1;
        w.broken <<= 1;
        w.cut = c.overload ? uint8_t(std::min(LightWall::N - LightWall::SHORT, w.cut + 5)) : uint8_t(0);  // it draws in, and grows back as the car lays more
        w.lit &= (2ull << (LightWall::N - w.cut)) - 1;
        w.head = (w.head + 1) % LightWall::N;
    }
}
static void lightWalls(Snapshot& o, TickEvents& ev) {
    if (wallsOff) return;
    physics::layWalls(o);
    for (int i = 0; i < numCars; i++) {
        CarView& c = o.cars[i];
        if (c.demoed) { safe[i] = TICK_HZ; continue; }
        if (safe[i] > 0) { safe[i]--; continue; }
        CarShape sh = physics::shape(c.body);
        sh.size = sh.size * grow[i];
        sh.offset = boxOff(i);
        for (int k = 0; k < numCars; k++) {
            const LightWall& w = walls[k];
            if (k == i) continue;
            const float row = LightWall::row(o.cars[k].body), top = LightWall::high(o.cars[k].body);
            for (uint64_t some = w.standing(LightWall::N - 1); some;) {
                const int j = LightWall::next(some);
                const int from = w.at(j), to = w.at(j + 1);
                V3 a = w.p[from], b = w.p[to];
                const V3 d = a - c.pos;
                if (dot(d, d) > 330 * 330) continue;
                const float near = dot(d, w.r[from]) > 0 ? -row : row;  // of two walls, the one on this car's side comes first
                bool hit = false;
                for (float s : {near, -near}) {
                    a = w.p[from] + w.r[from] * s; b = w.p[to] + w.r[to] * s;
                    if ((hit = cuts(a, b, w.up[from], top, c, sh)) || row <= 0) break;
                }
                if (!hit) continue;
                ev.broke |= 1 << k;
                physics::breakWall(k);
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
                V3 push = n * clampf(deep, 0, 12), back = in < 0 ? n * (-1.3f * in) : V3();
                rs::CarState s = cars[i]->GetState();
                s.pos += rs::Vec(push.x, push.y, push.z);
                s.vel += rs::Vec(back.x, back.y, back.z);
                cars[i]->SetState(s);
                c.pos += push;
                c.vel += back;
                if (in < -200) { ev.bounced |= 1 << i; ev.sparkAt[i] = c.pos - n * (sh.size.y / 2); ev.sparkN[i] = n; }
                break;
            }
            if (c.demoed) break;
        }
    }
}

void physics::tick(const CarInput* in, Snapshot& o, TickEvents& ev) {
    ev = TickEvents();
    if (pinball) holdBall(ev);
    V3 before = v(arena->ball->GetState().vel);
    for (float& r : bumpers.rest) r = fmaxf(0, r - TICK_DT);
    if (bumperRest > 0) bumperRest--;
    else if (pinball && hold.by < 0) {
        const V3 at = v(arena->ball->_internalState.pos);
        bumpers.by = int8_t(lastBy < 0 ? -1 : lastBy >= blueCars);
        ev.bumper = arcade::bumperShot(at, before, TICK_DT, bumpers);
        if (ev.bumper >= 0) {
            arena->ball->_rigidBody.setLinearVelocity(btVector3(before.x, before.y, before.z) * UU_TO_BT);
            bumperRest = 12;
            float& rest = bumpers.rest[ev.bumper];
            rest = rest > 0 ? arcade::TIRED_TIME - arcade::TIRED_IN : arcade::TIRED_TIME;
            if (ev.bumper < arcade::WALL_BUMPERS) bumpers.aim[ev.bumper] = drawTarget();
        }
    }
    const V3 rest = before + V3(0, 0, rs::RLConst::GRAVITY_Z * TICK_DT);
    float boostBefore[MAX_CARS], kept[MAX_CARS];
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
        againInAir(i);
        c.steer *= steerTrim(fabsf(cars[i]->_internalState.vel.Dot(cars[i]->_internalState.rotMat.forward)));
        if (freeBoost && i == 0) cars[i]->_internalState.boost = MAX_BOOST;
        kept[i] = cars[i]->_internalState.boost;
        const bool endless = keeps(i) && !power[i].overload && power[i].reboot <= 0;
        if (endless) cars[i]->_internalState.boost = MAX_BOOST; else kept[i] = -1;
        boostBefore[i] = cars[i]->_internalState.boost;
        swell(i);
        if (magnetOn && hold.by < 0) magnetPull(i);
        if (pinchHelp && hold.by < 0) pinchDraw(i);
        if (redHelp && hold.by < 0) redDraw(i, c.boost);
        ceilingGrip(i);
        nudged(i);
        was[i] = v(cars[i]->_internalState.vel);
    }
    demoMask = boomMask = 0;
    memset(demoBy, -1, sizeof demoBy);
    if (!copy) dangerBall(ev);
    for (int i = 0; i < numCars; i++) wheels[i].begin(i);
    arena->Step(1);
    for (int i = 0; i < numCars; i++) if (kept[i] >= 0) boostBefore[i] = cars[i]->_internalState.boost = kept[i];
    if (pinball) keepers();
    const bool held = pinball && catches(ev);
    if (held || (hold.safe > 0 && scored != hold.team)) scored = -1;  // thrown into the other goal it counts at once
    if (held) pinch.wait = 0;
    bool met = false;  // a car touching the dangerous ball, other than the end of the hit that made it so
    for (int i = 0; i < numCars && dangerBy >= 0; i++) {
        const auto& hit = cars[i]->_internalState.ballHitInfo;
        met |= hit.isValid && hit.tickCountWhenHit != lastHitTick[i] && (i != dangerBy || power[i].sinceHit > 12);
    }
    if (!held) {
        hitPower(rest, ev);
        ev.pinch = pinchCheck(was);
        squeezeCheck(was, ev);
    }
    ev.boomed |= boomMask;
    read(o);

    float dv = len(o.ballVel - before - V3(0, 0, -650 * TICK_DT));
    bool touched = ev.lastTouch >= 0;  // a jump off it counts
    if (touched) lastBy = ev.lastTouch;
    dangerMet(ev, met || touched, dv);
    for (int i = 0; i < numCars; i++) {
        const rs::CarState& s = cars[i]->_internalState;
        if (s.ballHitInfo.isValid && s.ballHitInfo.tickCountWhenHit != lastHitTick[i]) {
            lastHitTick[i] = s.ballHitInfo.tickCountWhenHit;
            touched = true;
            ev.lastTouch = lastBy = i;
        }
        if ((s.isJumping && !wasJumping[i]) || (s.hasDoubleJumped && !wasDoubled[i])) ev.jumped |= 1 << i;
        wasDoubled[i] = s.hasDoubleJumped;
        wasJumping[i] = s.isJumping;
        float gain = s.boost - boostBefore[i];
        if (gain > 0.5f && !s.isDemoed && !wasDemoed[i]) (gain > 36.5f ? ev.padBig : ev.padSmall) |= 1 << i;
        wasDemoed[i] = s.isDemoed;
        o.cars[i].drifts = false;
        if (!cars[i]->noPickup) { o.cars[i].drifts = slideRefill(i, in[i].slide); ceilingRefill(i); homeRefill(i); }
        o.cars[i].boost = s.boost;
        if (s.isFlipping && s.hasFlipped && !wasFlipped[i]) ev.flipped |= 1 << i;
        sinceDodge[i] = s.isFlipping && s.hasFlipped && !wasFlipped[i] ? 0 : sinceDodge[i] + 1;
        wasFlipped[i] = s.hasFlipped;
        if (s.isOnGround && !wasGrounded[i] && sinceDodge[i] < TICK_HZ / 4 && !s.isDemoed && !wheelsOnBody(cars[i]) && len(v(s.vel)) > 500) {
            ev.waved |= 1 << i;
            sinceDodge[i] = TICK_HZ;
        }
        const bool close = magnetOn && hold.by < 0 && magnetTouch(i);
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
    if (touched) ev.ballHit = dv; else if (dv > 120 && !held && ev.flung < 0) ev.ballBounce = dv;
    if (!copy) lightWalls(o, ev);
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

// ---- Between devices ----------------------------------------------------------
namespace {
struct Moment {
    struct Own {
        rs::CarState state;
        rs::CarControls controls;
        bool boomer, noPickup;
    } car[MAX_CARS];
    rs::BallState ball;
    bool stuck;
    struct { bool on; float wait; uint32_t by; } pad[NUM_PADS];
    uint64_t tick;
};
// Everything in this file that changes while a match runs, apart from the light walls
template <class F> void each(F f) {
    f(demoMask); f(boomMask); f(demoBy); f(wasJumping); f(wasDemoed); f(wasGrounded); f(onWheels); f(lastHitTick); f(sinceDodge); f(wasFlipped); f(wasDoubled); f(slideTime); f(safe);
    f(magnet); f(power); f(dangerBy); f(dangerLain); f(danger); f(keeperOf); f(hold); f(spare); f(grow); f(boomerBack); f(targetsHit); f(lastBy); f(bumperRest); f(targetRest); f(bumpers);
    f(pinch); f(squeeze); f(roofTime);
}
void reshape(int i) {  // makes the hitbox as large as grow says
    rs::Car& c = *cars[i];
    c._childHitboxShape = btBoxShape(c.config.hitboxSize * UU_TO_BT * (.5f * grow[i]));
    btTransform t;
    t.setIdentity();
    const V3 off = boxOff(i) * UU_TO_BT;
    t.setOrigin(btVector3(off.x, off.y, off.z));
    c._compoundShape.updateChildTransform(0, t);
}
void hands() {  // only the ball in a goalkeeper's hands, or just out of them, passes through a car
    for (int i = 0; i < numCars; i++) {
        const bool on = i == hold.by || (hold.by < 0 && hold.rest > TICK_HZ * 2 / 3 && parted[i]);
        if (parted[i] != on) apart(i, on);
    }
}
// A turn in four numbers of two bytes
void turnIo(lan::Wire& w, rs::RotMat& m) {
    float q[4] = {};
    if (!w.in) {
        btQuaternion t;
        btMatrix3x3(m).getRotation(t);
        q[0] = t.x(); q[1] = t.y(); q[2] = t.z(); q[3] = t.w();
    }
    for (float& x : q) w.part<int16_t>(x, 32767);
    if (!w.in) return;
    btQuaternion t(q[0], q[1], q[2], q[3]);
    if (t.length2() < .5f) t = btQuaternion::getIdentity();
    m = btMatrix3x3(t.normalized());
}
void placeIo(lan::Wire& w, rs::Vec& p) {
    w(p.x); w(p.y); w(p.z);
    if (w.in) { p.x = clampf(p.x, -5500, 5500); p.y = clampf(p.y, -9000, 9000); p.z = clampf(p.z, -200, 3000); }
}
void moveIo(lan::Wire& w, rs::Vec& p, float k) { w.part<int16_t>(p.x, k); w.part<int16_t>(p.y, k); w.part<int16_t>(p.z, k); }
void v3Io(lan::Wire& w, V3& p, float k) { w.part<int16_t>(p.x, k); w.part<int16_t>(p.y, k); w.part<int16_t>(p.z, k); }
template <class... B> void bits(lan::Wire& w, B&... b) {
    static_assert(sizeof...(b) <= 16);
    uint16_t all = 0;
    int k = 0;
    if (!w.in) ((all |= uint16_t(b ? 1 << k : 0), k++), ...);
    w(all);
    k = 0;
    if (w.in) ((b = all >> k++ & 1), ...);
}
void carNo(lan::Wire& w, int& i) { int8_t n = int8_t(i); w(n); i = n >= 0 && n < numCars ? n : -1; }
}  // namespace

void physics::dodgeDeadzone(int car, float dz) { cars[car]->config.dodgeDeadzone = clampf(dz, .05f, 1); }
void physics::replica(bool on) { copy = on; }
size_t physics::momentSize() {
    size_t n = sizeof(Moment);
    each([&](auto& x) { n += sizeof x; });
    return (n + alignof(Moment) - 1) / alignof(Moment) * alignof(Moment);  // so that many of them fit behind one another
}
void physics::save(void* to) {
    Moment& m = *static_cast<Moment*>(to);
    for (int i = 0; i < numCars; i++) m.car[i] = {cars[i]->GetState(), cars[i]->controls, cars[i]->boomer, cars[i]->noPickup};
    m.ball = arena->ball->GetState();
    m.stuck = arena->ball->_groundStickApplied;
    const auto& pads = arena->GetBoostPads();
    for (int i = 0; i < NUM_PADS; i++) m.pad[i] = {pads[i]->_internalState.isActive, pads[i]->_internalState.cooldown, pads[i]->_internalState.prevLockedCarID};
    m.tick = arena->tickCount;
    char* p = static_cast<char*>(to) + sizeof(Moment);
    each([&](auto& x) { memcpy(p, static_cast<const void*>(&x), sizeof x); p += sizeof x; });
}
void physics::load(const void* from) {
    const Moment& m = *static_cast<const Moment*>(from);
    float size[MAX_CARS];
    memcpy(size, grow, sizeof size);
    const char* p = static_cast<const char*>(from) + sizeof(Moment);
    each([&](auto& x) { memcpy(static_cast<void*>(&x), p, sizeof x); p += sizeof x; });
    for (int i = 0; i < numCars; i++) {
        cars[i]->SetState(m.car[i].state);
        cars[i]->controls = m.car[i].controls;
        cars[i]->boomer = m.car[i].boomer;
        cars[i]->noPickup = m.car[i].noPickup;
        if (size[i] != grow[i]) reshape(i);
    }
    arena->ball->SetState(m.ball);
    arena->ball->_groundStickApplied = m.stuck;
    const auto& pads = arena->GetBoostPads();
    for (int i = 0; i < NUM_PADS; i++) { auto& s = pads[i]->_internalState; s.isActive = m.pad[i].on; s.cooldown = m.pad[i].wait; s.prevLockedCarID = m.pad[i].by; }
    arena->tickCount = m.tick;
    hands();
}

void physics::wire(lan::Wire& w) {
    bool floats = wallsOff;
    bits(w, floats);
    if (w.in) gravity(!floats);
    // The ball, and what becomes of it
    rs::BallState b = arena->ball->GetState();
    placeIo(w, b.pos); moveIo(w, b.vel, 5); moveIo(w, b.angVel, 4000); turnIo(w, b.rotMat);
    if (w.in) arena->ball->SetState(b);
    carNo(w, hold.by); carNo(w, dangerBy); carNo(w, keeperOf[0]); carNo(w, keeperOf[1]); carNo(w, lastBy);
    if (hold.by >= 0) { w.part<uint16_t>(hold.left, 1000); v3Io(w, hold.at, 50); v3Io(w, hold.arm, 50); v3Io(w, hold.way, 30000); if (w.in) hold.team = hold.by >= blueCars; }
    w.part<uint16_t>(danger, 1000);
    if (w.in && dangerBy < 0) danger = 0;
    w(targetsHit[0]); w(targetsHit[1]);
    for (float& t : boomerBack) w.part<uint8_t>(t, 10);
    for (float& t : bumpers.rest) w.part<uint8_t>(t, 16);
    for (uint8_t& a : bumpers.aim) { w(a); if (a >= arcade::TARGETS) a = 1; }
    uint64_t on = 0;
    const auto& pads = arena->GetBoostPads();
    for (int i = 0; i < NUM_PADS; i++) on |= uint64_t(pads[i]->_internalState.isActive) << i;
    w(on);
    if (w.in) for (int i = 0; i < NUM_PADS; i++) {  // a pad comes back when the host says so
        auto& s = pads[i]->_internalState;
        s.isActive = on >> i & 1;
        s.cooldown = s.isActive ? 0 : fmaxf(s.cooldown, 1);
    }
    for (int i = 0; i < numCars; i++) {
        rs::Car& c = *cars[i];
        rs::CarState s = c.GetState();
        Power& p = power[i];
        placeIo(w, s.pos); moveIo(w, s.vel, 10); moveIo(w, s.angVel, 4000); turnIo(w, s.rotMat);
        bits(w, s.isOnGround, s.hasJumped, s.hasDoubleJumped, s.hasFlipped, s.isFlipping, s.isJumping, s.isBoosting, s.isSupersonic, s.isAutoFlipping, s.isDemoed, s.lastControls.jump, p.aura, p.overload, spare[i], c.noPickup, onWheels[i]);
        w.part<uint16_t>(s.boost, 300);
        for (float* t : {&s.jumpTime, &s.flipTime, &s.airTimeSinceJump, &s.boostingTime, &s.supersonicTime, &s.demoRespawnTimer, &p.boomer, &p.reboot}) w.part<uint16_t>(*t, 2000);
        w.part<uint8_t>(s.handbrakeVal, 255);
        w.part<int16_t>(s.flipRelTorque.x, 10000); w.part<int16_t>(s.flipRelTorque.y, 10000);
        if (!w.in) continue;
        if (s.isDemoed) s.demoRespawnTimer = fmaxf(s.demoRespawnTimer, .5f);  // only the host knows where it comes back
        c.SetState(s);
        c.boomer = p.boomer > 0;
        wasDemoed[i] = s.isDemoed;
    }
    if (w.in) hands();
}
#ifdef BOOSTLINE_TEST
void testPower(int i, bool aura, bool overload, float boomer, float reboot) { power[i].aura = aura; power[i].overload = overload; power[i].boomer = boomer; power[i].reboot = reboot; }
void testDanger(int by) { dangerBy = by; danger = arcade::DANGER_TIME; }
void testBoost(int i, float boost) { cars[i]->_internalState.boost = boost; }
void testTouch(int team) { lastBy = team ? blueCars : 0; }
void testMagnet(bool on) { magnetOn = on; }
void testRed(bool on) { redHelp = on; }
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
