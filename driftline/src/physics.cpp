// Driving. The only file that touches RocketSim (MIT), which it shares with Boostline: the same car,
// suspension, tyres, boost and collisions, run once a tick. What a kart racer needs
// on top is here: the locked drift, hovering, gravity that follows the road, and coming back after a fall.
#include "physics.h"
#include "../../boostline/third_party/RocketSim/src/RocketSim.h"
#include "../../boostline/third_party/RocketSim/src/Sim/Arena/Arena.h"
#include "../../boostline/third_party/RocketSim/libsrc/bullet3-3.24/BulletCollision/CollisionDispatch/btInternalEdgeUtility.h"
#include "../../boostline/third_party/RocketSim/libsrc/bullet3-3.24/BulletCollision/CollisionShapes/btTriangleInfoMap.h"
#include "../../boostline/third_party/RocketSim/libsrc/bullet3-3.24/BulletCollision/CollisionShapes/btTriangleIndexVertexArray.h"
#include "../../boostline/third_party/RocketSim/libsrc/bullet3-3.24/BulletCollision/CollisionShapes/btConvexHullShape.h"
#include "../../boostline/third_party/RocketSim/libsrc/bullet3-3.24/BulletCollision/CollisionShapes/btCompoundShape.h"
#include <memory>

namespace rs = RocketSim;

//                                  top   accel  grip  drift
const Stats STATS[NUM_BODIES] = {{0.999f, 1.00f, 1.00f, 1.00f},   // Extra Life
                                 {1.018f, 0.86f, 0.94f, 1.06f},   // Final Boss
                                 {1.005f, 0.93f, 1.08f, 0.95f},   // Egg Hunter
                                 {1.000f, 1.08f, 1.04f, 0.98f},   // Level Six
                                 {1.011f, 0.82f, 0.92f, 1.04f},   // Gatecrasher
                                 {1.007f, 0.96f, 0.97f, 1.14f},   // Disc Jockey
                                 {1.007f, 1.03f, 0.91f, 1.12f},   // Glowdillo
                                 {0.996f, 1.16f, 1.08f, 0.94f},   // Third Key
                                 {1.002f, 1.06f, 0.97f, 1.08f},   // Insert Coin
                                 {1.005f, 0.92f, 0.95f, 1.16f},   // Glitchzilla
                                 {0.995f, 1.12f, 0.88f, 1.15f},   // Solo Queue
                                 {0.999f, 1.10f, 1.04f, 1.00f},   // Side Quest
                                 {1.009f, 0.80f, 0.93f, 1.03f},   // Lag Spike
                                 {1.007f, 0.95f, 1.12f, 1.02f},   // Steam Punk'd
                                 {1.005f, 1.02f, 0.95f, 1.10f},   // Beta Build
                                 {0.997f, 1.18f, 1.10f, 0.90f}};  // Rage Quit

namespace {
const float& DT = TICK_DT;
#ifdef TICK_TEST
const int STEPS = getenv("STEPS") ? atoi(getenv("STEPS")) : 2;
#else
constexpr int STEPS = 2;  // springs and collisions go twice a tick: in one step a nose would dive into the foot of a ramp
#endif
constexpr float G = 650, MAGNET = 1080, HOP = 130, STUN = 1.5f, THROWN = 1.9f, BACK = 1.5f, MAX_RISE = 650, DRY = 5;

// The road as Bullet wants it. One track is in memory at a time.
struct World {
    TrackMesh mesh;
    std::vector<btVector3> points;
    struct Part {
        std::vector<int> index;
        std::unique_ptr<btTriangleIndexVertexArray> tris;
        std::unique_ptr<btBvhTriangleMeshShape> shape;
        std::unique_ptr<btTriangleInfoMap> edges;
        std::unique_ptr<btRigidBody> body;
    } part[2];  // the ground, and the walls beside it
    int floor = 0;
    std::vector<int16_t> beside;
};
constexpr int WALL_GROUP = 1 << 14;  // only the bodies of cars are in it. The rays that carry the wheels are not
std::unique_ptr<World> world;
// The car carriers. For Bullet they stand still: a car on one is moved into its frame for the length of a step and
// back out again, so that wheels and springs feel a ramp that does not move
struct Carriers {
    btConvexHullShape part[4][3];
    btCompoundShape shape[4]{btCompoundShape(false), btCompoundShape(false), btCompoundShape(false), btCompoundShape(false)};  // three parts need no tree
    std::unique_ptr<btRigidBody> body[Track::CARRIERS];
    V3 pos[Track::CARRIERS], vel[Track::CARRIERS], spin[Track::CARRIERS];
    uint8_t deck[Track::CARRIERS];
    Basis rot[Track::CARRIERS];
    bool there[Track::CARRIERS] = {};
};
Carriers* carriers = nullptr;
rs::Arena* arena = nullptr;
rs::Car* cars[MAX_CARS];
Kart karts[MAX_CARS];
struct Mind {  // what only this file needs to know about a car
    bool hopHeld = false, hopping = false, wasGround = true;
    float hop = 0, off = 0, stuck = 0, align = 0, lastSafe = 0, dashWait = 0, tipped = 0, ramp = 0, chain = 0, launch = 0, kick = 0, swing = 0, keep = 0, kept = 0, flung = 0, look = 0;
    V3 before;
    int8_t on = -1;  // the carrier it is on, or about to drive up
} mind[MAX_CARS];
const Track* track = nullptr;
int numCars = 0, speedClass = 1;
float clock_ = 0;   // the race's own, and its lap
Turnover phase;
bool held = false;
uint16_t bumps = 0;

// Every wheel looks for the road once a tick. Bullet goes through the whole track from the top each time, for each of the
// 64 wheels. This one keeps the triangles around a car, which stay the same for a good many ticks, and finds the same
// point on them. Where another car or a carrier is within reach of a wheel, Bullet does it
struct Wheels final : btVehicleRaycaster {
    static constexpr int MOST = 96;
    static constexpr float ROOM = 230 * UU_TO_BT, TALL = 150 * UU_TO_BT;
    struct Face { btVector3 a, b, c, n; float x0, x1, y0, y1; };
    struct Gather final : btTriangleCallback {
        Wheels* w;
        void processTriangle(btVector3* t, int, int) override {
            if (w->count == MOST) { w->full = true; return; }
            Face& f = w->face[w->count++];
            f.a = t[0]; f.b = t[1]; f.c = t[2];
            f.n = (t[1] - t[0]).cross(t[2] - t[0]);
            constexpr float M = .02f;
            f.x0 = fminf(t[0].x(), fminf(t[1].x(), t[2].x())) - M; f.x1 = fmaxf(t[0].x(), fmaxf(t[1].x(), t[2].x())) + M;
            f.y0 = fminf(t[0].y(), fminf(t[1].y(), t[2].y())) - M; f.y1 = fmaxf(t[0].y(), fmaxf(t[1].y(), t[2].y())) + M;
        }
    };
    Face face[MOST];
    int count = 0;
    bool full = false, ready = false;
    const btBroadphaseProxy* near[MAX_CARS + Track::CARRIERS];  // what else is around
    int others = 0;
    btVector3 lo, hi, mid{0, 0, 0};
    btVehicleRaycaster* usual = nullptr;

    void* castRay(const btVector3& from, const btVector3& to, const btCollisionObject* me, btVehicleRaycasterResult& out) override {
        btVector3 a = from, b = from;
        a.setMin(to); b.setMax(to);
        for (int i = 0; i < others; i++) if (TestAabbAgainstAabb2(a, b, near[i]->m_aabbMin, near[i]->m_aabbMax)) return usual->castRay(from, to, me, out);
        if (!ready || a.x() < lo.x() || a.y() < lo.y() || a.z() < lo.z() || b.x() > hi.x() || b.y() > hi.y() || b.z() > hi.z()) {
            const btVector3 half(ROOM, ROOM, TALL);
            lo = mid - half; hi = mid + half;
            count = 0;
            full = false;
            Gather g;
            g.w = this;
            world->part[0].shape->processAllTriangles(&g, lo, hi);
            ready = true;
        }
        if (full) return usual->castRay(from, to, me, out);
        const Face* hit = nullptr;
        float best = 1;
        bool under = false;
        for (int i = 0; i < count; i++) {  // as in btTriangleRaycastCallback
            const Face& f = face[i];
            if (b.x() < f.x0 || a.x() > f.x1 || b.y() < f.y0 || a.y() > f.y1) continue;
            const float d = f.a.dot(f.n), da = f.n.dot(from) - d, db = f.n.dot(to) - d;
            if (da * db >= 0) continue;
            const float t = da / (da - db);
            if (t >= best) continue;
            const float edge = f.n.length2() * -.0001f;
            btVector3 p;
            p.setInterpolate3(from, to, t);
            const btVector3 pa = f.a - p, pb = f.b - p, pc = f.c - p;
            if (pa.cross(pb).dot(f.n) < edge || pb.cross(pc).dot(f.n) < edge || pc.cross(pa).dot(f.n) < edge) continue;
            best = t; hit = &f; under = da <= 0;
        }
        if (!hit) return nullptr;
        out.m_hitPointInWorld.setInterpolate3(from, to, best);
        out.m_hitNormalInWorld = hit->n.normalized();
        if (under) out.m_hitNormalInWorld = -out.m_hitNormalInWorld;
        out.m_distFraction = best;
        return world->part[0].body.get();
    }
};
Wheels wheels[MAX_CARS];

V3 v(const btVector3& a) { return {a.x(), a.y(), a.z()}; }
btVector3 b3(V3 a) { return {a.x, a.y, a.z}; }
const rs::CarConfig& config(int body) {
    static const rs::CarConfig* const C[NUM_BODIES] = {&rs::CAR_CONFIG_OCTANE, &rs::CAR_CONFIG_DOMINUS, &rs::CAR_CONFIG_PLANK, &rs::CAR_CONFIG_HYBRID, &rs::CAR_CONFIG_MERC, &rs::CAR_CONFIG_BREAKOUT,
                                                       &rs::CAR_CONFIG_BREAKOUT, &rs::CAR_CONFIG_OCTANE, &rs::CAR_CONFIG_HYBRID, &rs::CAR_CONFIG_DOMINUS,
                                                       &rs::CAR_CONFIG_BREAKOUT, &rs::CAR_CONFIG_HYBRID, &rs::CAR_CONFIG_DOMINUS, &rs::CAR_CONFIG_MERC, &rs::CAR_CONFIG_PLANK, &rs::CAR_CONFIG_OCTANE};
    return *C[body];
}

void place(int i, V3 pos, const Basis& b, V3 vel) {
    rs::CarState s;
    s.pos = {pos.x, pos.y, pos.z};
    s.vel = {vel.x, vel.y, vel.z};
    s.rotMat = rs::RotMat(rs::Vec(b.f.x, b.f.y, b.f.z), rs::Vec(b.r.x, b.r.y, b.r.z), rs::Vec(b.u.x, b.u.y, b.u.z));
    s.isOnGround = true;
    s.boost = karts[i].boost;
    cars[i]->SetState(s);
}
void read(int i) {
    const rs::Car& c = *cars[i];
    Kart& k = karts[i];
    const btTransform& t = c._rigidBody.getWorldTransform();
    const btMatrix3x3& m = t.m_basis;
    k.pos = v(t.m_origin) * BT_TO_UU;
    k.vel = v(c._rigidBody.m_linearVelocity) * BT_TO_UU;
    k.rot = {v(m.getColumn(0)), v(m.getColumn(1)), v(m.getColumn(2))};
    k.onGround = c._internalState.isOnGround;
    for (int w = 0; w < 4; w++) {
        const auto& wi = c._bulletVehicle.m_wheelInfo[w];
        const auto& wc = w < 2 ? c.config.frontWheels : c.config.backWheels;
        const float centre = wi.m_chassisConnectionPointCS.z() * BT_TO_UU - wi.m_raycastInfo.m_suspensionLength * BT_TO_UU;
        k.wheel[w] = clampf(centre - (wc.wheelRadius - 17), -7, 7);
    }
}

// Where a car comes back: the last place it was safely on the road, or beyond the gap it fell into
float returnPoint(const Kart& k, const Mind& m) {
    const int n = track->n();
    int i = int(m.lastSafe / track->length * n);
    for (int j = 0; j < 14; j++)
        if (track->sample[track->wrap(i + j)].flags & TF_GAP) {
            i += j;
            while (track->sample[track->wrap(i)].flags & TF_GAP) i++;
            i += 3;
            break;
        }
    (void)k;
    while (track->sample[track->wrap(i - 2)].flags & TF_GAP) i++;
    float s = track->sample[track->wrap(i)].s;
    for (const Feature& f : track->features)  // not inside a ramp
        if (f.kind == FT_RAMP && f.way < 0) { const float d = s - f.s; if (d > -150 && d < f.len + 60) s = track->wrapS(f.s - 350); }
    return s;
}

void release(int i, KartEvents& ev) {
    Kart& k = karts[i];
    if (!k.drift) return;
    if (const float kick = driftKick(k.driftTime); kick > 0 && k.onGround && k.spin <= 0) {
        k.free = fmaxf(k.free, kick / 290);  // and the boost to carry it on, for .3 to .9 seconds
        mind[i].kick = kick;
        ev.kicked |= 1 << i;
    }
    k.drift = 0;
    k.driftTime = 0;
    k.tier = 0;
    mind[i].align = .42f;
}

constexpr float COAST = 210, GLIDE = .3f * COAST;  // how fast speed that nothing keeps up is lost, in uu/s2, on the road and in the air: momentum is worth something here
constexpr float PUSH = 690, PUSH_AIR = 490;        // how hard boost pushes
constexpr float TRICKED = 1.35f * EARNED;          // what a landed trick gives

void drive(int i, const KartInput& in, KartEvents& ev) {
    Kart& k = karts[i];
    Mind& m = mind[i];
    rs::Car& car = *cars[i];
    btRigidBody& body = car._rigidBody;
    const Stats& st = STATS[k.body];
    rs::CarControls& c = car.controls;
    c = rs::CarControls();

    if (k.coil > 0 && k.coil <= DT) k.free = fmaxf(k.free, .6f);  // thrown out of a chamber
    for (float* t : {&k.coil, &k.free, &k.charge, &k.slow, &k.virus, &k.start, &k.spin, &m.keep, &m.align, &m.dashWait, &m.ramp, &m.chain, &m.flung}) *t = fmaxf(0, *t - DT);
    for (float* t : {&k.safe, &m.launch}) *t = fmaxf(0, *t - realDt);
    const Sample road = track->road(k.at);
    const bool back = k.at.cut >= 0;  // in a backdoor: nothing on the road next to it applies
    const bool above = fabsf(k.at.lat) < road.half + 300 && k.at.up > -120;
    // The wheels would happily climb a wall. That counts as being in the air, and it is brought down again
    const bool climbing = k.onGround && above && k.at.up > 55 && k.spin <= 0 && dot(k.rot.u, road.u) < .35f;
    // Thrown up by a kicker it is off the ground at once, drifting or not. A drift would hold it down otherwise
    const bool ground = k.onGround && !climbing && m.flung <= 1.2f;

    // Which way is down. On magnetic road it is into the road, so loops and ceilings feel level.
    // It holds on far out, so that a jump on a wall or a ceiling comes back to it: once in its grip a car stays there until it is well clear
    k.mag = road.flags & TF_MAG && (above || (k.mag && k.at.up > -200 && fabsf(k.at.lat) < road.half + 1200)) && k.at.up < (k.mag ? 2600 : 1500);
    const float pulls = k.mag && !ground ? MAGNET : G;
    const V3 fall = k.mag ? -road.u : V3(0, 0, -1);
    k.down = norm(k.down + (fall - k.down) * fminf(1, DT * (k.mag ? 14 : 7)));

    // A full load of modules pulls 40% harder and drives 5.6% faster
    const float gear = 1 + .0035f * k.data, pull = st.accel * (1 + .025f * k.data);
    const float top = CLASS_TOP[speedClass] * gear * (k.at.cut >= 0 ? lerpf(1, track->cuts[k.at.cut].quick, .5f) : 1) * (k.charge > 0 ? 1.04f * SURE : 1) * (k.start > 0 && k.perfect ? 1.08f : 1) * (k.slow > 0 ? .62f : k.virus > 0 ? .76f : 1);
    float base = CLASS_BASE[speedClass] * gear * st.top * k.pace * (k.slow > 0 ? .62f : k.virus > 0 ? .76f : 1);
    if (k.at.cut >= 0) base *= track->cuts[k.at.cut].quick;
    if (k.charge > 0) base = fmaxf(base, top * .93f);
    const bool stunned = k.spin > 0;
    const V3 up = ground ? k.rot.u : -k.down;
    V3 vel = k.vel;
    const float rise = dot(vel, up);
    V3 along = vel - up * rise;
    float speed = len(along);
    const float ahead = dot(vel, k.rot.f);

    bool door = road.flags & (k.at.lat < 0 ? TF_DOOR_L : TF_DOOR_R);  // beside the way into a cut, or out of it
    if (door) for (const Cut& q : track->cuts) if (!q.open(phase) && q.side * k.at.lat > 0 && track->wrap(k.at.i - q.mouth[0].first + 1) <= q.mouth[0].cols() + 2) door = false;  // its gate is shut
    k.rough = ground && !door && m.on < 0 && (k.at.lat < -road.half - 20 || k.at.lat > road.half + 20);
    float belt = 0;
    if (ground && m.on < 0)
        for (const Feature& f : track->features) {
            if (f.kind != FT_SLUDGE && f.kind != FT_BELT) continue;
            const float d = -track->ahead(k.at, f.way, f.s);
            if (d < 0 || d > f.len) continue;
            const float y = (k.at.lat - f.here(clock_, phase)) / f.w;
            if (f.kind == FT_BELT) { if (fabsf(y) < 1) belt = f.run(phase); continue; }
            // Its shape is rounded at both ends
            const float x = d / f.len * 2 - 1;
            k.rough |= f.there(phase) > .5f && x * x + y * y * (1 - .25f * x * x) < 1;
        }
    if (belt != 0 && !held) {  // the floor itself moves, and takes the car along
        const float go = dot(vel, road.f);
        base += belt * .45f;
        // Against the race it only slows a car down, and never stops one
        const float share = belt > 0 ? (go > top + 250 ? 0.f : 1.f) : clampf((go - 350) / 600, 0, 1);
        vel += road.f * (clampf(belt * 2.2f, -900, 1800) * share * DT);
        along = vel - up * dot(vel, up);
        speed = len(along);
    }
    const bool wants = in.boost && !stunned && k.slow <= 0 && !held;
    const bool charged = k.free > 0 || k.charge > 0 || k.coil > 0;

    // Leaving and meeting the ground
    if (ground) {
        if (!m.wasGround && k.air > .1f) {
            ev.landed |= 1 << i;
            if (k.trick > 0) { k.free = fmaxf(k.free, TRICKED * (.55f + .15f * k.stunt + .1f * (k.casts - 1))); k.boost += (MAX_BOOST - k.boost) * .5f * TRICKED; ev.tricked |= 1 << i; k.trick = 0; }
        }
        k.air = 0;
    } else {
        k.air += DT;
        if (k.trick > 0) k.trick += DT;
    }
    // A press just before or after leaving a ramp is a trick
    const bool pressed = in.hop && !m.hopHeld;
    m.hopHeld = in.hop;
    // The window is wide on both sides of the edge. On a ramp, or just before a ramp or a gap, a press waits for the
    // edge instead of hopping, so that pressing early is as good as pressing late
    if (m.on >= 0 && k.at.up > 60) m.ramp = .35f;
    bool edge = m.ramp > 0;
    if (pressed && ground && !edge) {
        const float ahead = fmaxf(200, speed * .28f);
        for (const Feature& f : track->features) {
            if (f.kind != FT_RAMP && f.kind != FT_KICK) continue;
            const float d = track->ahead(k.at, f.way, f.s);
            if (d < ahead && d > -f.len && fabsf(f.lat - k.at.lat) < f.w + 30 && fabsf(in.steer) < .6f) edge = true;
        }
        if (!back) for (float d = 0; d < speed * .45f; d += Track::STEP) edge |= (track->at(k.at.s + d).flags & TF_GAP) != 0;
    }
    if (pressed) m.hop = edge ? .75f : .35f; else m.hop = fmaxf(0, m.hop - realDt);
    const float lift = dot(k.vel, -k.down);
    if (!ground && lift > 90 && !m.hopping && k.air < .1f) m.launch = .6f;
    // How long until it comes down, if nothing holds it up
    auto falls = [&] {
        constexpr float STEP = .05f, WHEELS = 30;  // the wheels touch first, a little above where it comes to rest
        float fall = 0, was = 1e6f;
        Track::Place at = k.at;
        for (V3 p = k.pos, v = vel; fall < 2.2f;) {
            fall += STEP;
            p += v * STEP + k.down * (pulls * STEP * STEP / 2); v += k.down * (pulls * STEP);
            at = at.cut >= 0 ? track->locate(p, at) : track->locate(p, at.i);
            if (at.up < was && at.up < WHEELS && at.up > -120) return fall - STEP * clampf((WHEELS - at.up) / fmaxf(was - at.up, 1), 0, 1);
            was = at.up;
        }
        return fall;
    };
    if (!ground) {
        k.land = fmaxf(0, k.land - DT);
        if (k.air <= .04f || (m.look -= DT) <= 0) { k.land = falls(); m.look = .1f; k.stuntTime = k.trick + k.land; }
    }
    const int8_t side = in.steer > .35f ? 1 : in.steer < -.35f ? -1 : 0, tip = in.pitch > .4f ? 1 : in.pitch < -.4f ? -1 : 0;
    const bool first = !ground && m.launch > 0 && k.air > .02f && m.hop > 0 && !m.hopping && k.trick <= 0 && !stunned;
    // In the air another press begins the next trick from wherever the car is in this one, and so does another direction
    // while the button stays down
    const bool turned = in.hop && (side || tip) && (side != k.askSide || tip != k.askPitch) && k.trick > RECAST;
    const bool again = !ground && k.trick > RECAST && !stunned && k.land > ROOM && k.casts < MAX_CASTS && (pressed || turned);
    if (first || again) {
        // Speed and modules together decide how much it dares
        if (first) { k.stunt = uint8_t(clampf((speed - 1080) / 400 + k.data * .09f, 0, 3)); k.casts = 0; }
        k.askSide = side; k.askPitch = tip;
        k.way = side ? side : again ? int8_t(-k.way) : (k.moves + i) & 1 ? -1 : 1;
        k.moves++; k.casts++;
        // It goes a little the way it is thrown: a flip backwards floats, one forwards carries on, and a whip slides aside
        const float push = 1.f / k.casts;
        if (!held && !k.mag) {
            if (tip > 0) vel += k.down * (-60 * push);
            if (tip < 0 && speed < top) vel += norm(along) * (90 * push);
            if (side) vel += cross(-k.down, norm(along)) * (side * 110 * push);
        }
        k.land = falls(); m.look = .1f;
        k.stuntTime = k.land;
        k.trick = DT; ev.tricks |= 1 << i; m.hop = 0;
    }

    if (ground && !stunned && !held) {
        if (m.hopping && k.vel.x == k.vel.x && m.off > .06f) m.hopping = false;
        if (pressed && !k.drift && !edge) {
            vel += up * HOP;
            m.hopping = true;
            m.off = 0;
            ev.hopped |= 1 << i;
        } else if (in.hop && !k.drift && !m.hopping && fabsf(in.steer) > .3f && speed > 650 && !k.rough) {
            k.drift = in.steer > 0 ? 1 : -1;
            k.driftTime = 0;
            k.arc = DRIFT_WIDE;
            k.tier = 0;
            ev.drifted |= 1 << i;
        }
    }
    if (m.hopping) { m.off += DT; if (m.off > .7f) m.hopping = false; }
    if (k.drift && (!in.hop || stunned || speed < 520 || (!ground && k.air > .45f) || (k.rough && !charged))) release(i, ev);
    if (m.kick > 0) {
        const float now = len(along), more = clampf(top - now, 0, m.kick);
        if (now > 1) { along += along * (more / now); speed += more; vel = along + up * rise; }
        m.kick = 0;
    }

    // The engine rolls a car over onto whatever it touches. Onto the road that helps, but not onto a wall
    auto& touch = car._internalState.worldContact;
    if (touch.hasContact && above && dot(V3(touch.contactNormal.x, touch.contactNormal.y, touch.contactNormal.z), track->normal(road, clampf(k.at.lat, -road.half, road.half))) < .5f) touch.hasContact = false;

    c.throttle = held || climbing ? 0 : stunned ? .01f : in.throttle;
    if (k.slow > 0) c.throttle = clampf(c.throttle, -1, 1);

    // An empty meter gives nothing. Without this, what trickles back would leak out again at once while the button is held
    if (k.boost <= 0) k.dry = true;
    else if (k.dry && k.boost >= (in.boost ? 20 : DRY)) k.dry = false;
    const bool fuel = k.boost > 0 && !k.dry;
    float want = k.rough && !charged && !(wants && fuel) ? base * .52f : base;
    if (k.supersonic && charged) want = top;

    // Boost: from the meter, or free from dashes, drifts, tricks and items
    const bool meter = wants && !charged && fuel;
    k.hover = !ground && k.air > .16f && wants && (fuel || charged);
    k.boosting = !stunned && ((ground && (meter || charged)) || k.hover || (!ground && (k.free > 0 || k.coil > 0)));
    if (k.virus > 0) k.boost = fmaxf(0, k.boost - 26 * DT);
    else if (!k.boosting && !held && !stunned) k.boost = fminf(MAX_BOOST, k.boost + 1.6f * EARNED * realDt);  // it recharges by itself, slowly
    if (meter) k.boost = fmaxf(0, k.boost - (k.hover ? 22 : 33.3f) * DT);
    car._internalState.boost = 0;  // the engine's own tank is not used, so that every kind of boost works the same way

    if (ground && !held) {
        if (stunned) {
            const float slow = fmaxf(0, 1 - 1.2f * DT);
            vel = up * rise + along * slow;
        } else if (k.drift) {
            // The locked drift. The car travels on an arc that the stick tightens or widens, with its nose
            // turned in. The tyres are let go, as in a powerslide, and the arc is held here instead.
            const float into = clampf(in.steer * k.drift, -1, 1), in01 = .5f + .5f * into;
            // It leans into the arc over a moment, and carries its weight when the stick changes: a slide, not a rail
            const float bite = driftBite(k.driftTime);
            k.arc += (driftArc(into) * bite * st.grip - k.arc) * fminf(1, DT * 7 * bite);
            // Sliding tyres pass on only part of what the meter gives: about .6 of it, more in a wide drift and less in a sharp one
            const float share = meter ? lerpf(.75f, .45f, in01) : 1, own = want * .985f;
            const float curve = k.arc * k.drift, cap = k.boosting ? lerpf(own, top, share) : own;
            speed += clampf(cap - speed, -240 * DT, (k.boosting ? lerpf(620 * pull, PUSH, share) : 620 * pull) * DT);
            const V3 way = turn(norm(along), up, curve * speed * DT);
            vel = way * speed + up * fminf(rise, 0);
            const V3 nose = turn(way, up, k.drift * lerpf(.14f, .50f, in01) * fminf(1, .3f + k.driftTime * 1.5f)), flatF = norm(k.rot.f - up * dot(k.rot.f, up));
            const float off = asinf(clampf(dot(cross(flatF, nose), up), -1, 1));
            btVector3 spin = body.m_angularVelocity;
            const V3 w = v(spin);
            const float turnRate = clampf(curve * speed + off * 6.5f, -4.2f, 4.2f);
            body.m_angularVelocity = b3(w + up * (turnRate - dot(w, up)));
            c.handbrake = true;
            c.throttle = .01f;
            k.driftTime += DT;
            // Slow at first, then quicker and quicker. Easing off the corner fills it more slowly
            k.boost = fminf(MAX_BOOST, k.boost + EARNED * (7 + 15 * fminf(k.driftTime, 3.2f)) * lerpf(.5f, 1.05f, in01) * st.drift * DT);
            const float held = k.driftTime / tempo;
            const int tier = held >= DRIFT_FULL ? 3 : held >= DRIFT_MORE ? 2 : held >= DRIFT_PAYS ? 1 : 0;
            if (tier > k.tier) ev.tierUp |= 1 << i;
            k.tier = uint8_t(tier);
            c.steer = -.5f * k.drift + in.steer * .5f;
            m.swing = 0;
        } else {
            c.steer = clampf(in.steer * st.grip, -1, 1) * STEER;
            if (fabsf(m.swing) > .01f) {  // knocked off a light wall: the nose comes round within a moment
                const V3 w = v(body.m_angularVelocity);
                const float rate = clampf(m.swing * 12, -5, 5);
                body.m_angularVelocity = b3(w + up * (rate - dot(w, up)));
                m.swing -= rate * DT;
            }
            if (m.keep > 0 && in.throttle >= 0 && speed > 300 && speed < m.kept) {  // until it has, sliding tyres cost it nothing
                vel += along * (m.kept / speed - 1);
                along = along * (m.kept / speed);
                speed = m.kept;
            }
            if (in.throttle > 0) {
                if (ahead > want) c.throttle = .01f;
                const float reach = k.boosting ? top : want;
                const float gain = k.start > 0 ? k.perfect ? 1900 : 1250 : k.boosting ? PUSH : ahead > 1000 ? 420 * pull : 260 * pull;
                if (ahead < reach && ahead > -200) vel += k.rot.f * fminf(gain * DT, reach - ahead);
            }
            if (in.throttle == 0 && ahead > 320) {  // off the gas it rolls on: the engine's own brake would take twice as much
                c.throttle = .01f;
                if (ahead <= want) vel += k.rot.f * (-COAST * DT);
            }
            if (ahead > (k.boosting ? top : want)) vel += k.rot.f * fmaxf(-(k.rough ? 1000.f : COAST) * DT, (k.boosting ? top : want) - ahead);
            // Nose against a wall: it swings round to follow the road, so that nobody has to reverse
            const float out = k.at.lat > 0 ? 1.f : -1.f, facingOut = dot(k.rot.f, road.r) * out;
            if (in.throttle > 0 && speed < 700 && !door && fabsf(k.at.lat) > road.half + (out > 0 ? road.outR : road.outL) - 170 && facingOut > .12f) {
                const float way = dot(k.rot.f, road.f) > -.2f ? 1 : -1;
                const V3 w = v(body.m_angularVelocity);
                body.m_angularVelocity = b3(w + up * (-out * way * 3.2f - dot(w, up)));
                vel += (road.r * (-out * 260 * DT) + road.f * (way * 500 * DT));
            }
            if (m.align > 0 && speed > 300) {  // out of a drift the speed swings round to where the nose points
                const V3 nose = norm(k.rot.f - up * dot(k.rot.f, up)), way = norm(along);
                const float off = asinf(clampf(dot(cross(way, nose), up), -1, 1));
                const V3 now = vel - up * dot(vel, up);
                vel = turn(norm(now), up, off * fminf(1, DT * 6.5f)) * len(now) + up * dot(vel, up);
            }
        }
    } else if (!held) {
        // In the air the car stays level by itself. With boost in hand it hovers: it falls slowly and can be steered.
        const float weight = k.hover ? (k.mag ? .46f : .23f) : 1;
        if (climbing) vel += k.down * (2200 * DT) + road.r * ((k.at.lat > 0 ? -900.f : 900.f) * DT);
        if (lift > MAX_RISE) vel += k.down * ((lift - MAX_RISE) * fminf(1, 12 * DT));  // no wall or half-pipe throws it out of the track
        vel += k.down * ((weight - 1) * pulls * DT);
        V3 level = -k.down;
        if (above && k.at.up < 500 && dot(road.u, level) > .3f) level = norm(level + track->normal(road, clampf(k.at.lat, -road.half, road.half)) * 1.5f);
        V3 head = norm(along);
        if (k.hover) {
            const V3 side = cross(-k.down, norm(k.rot.f + k.down * dot(k.rot.f, -k.down)));
            vel += side * (in.steer * 950 * DT) + -k.down * (in.pitch * 420 * DT);
            const float fly = dot(vel, head);
            if (fly < top) vel += head * fminf(PUSH_AIR * DT, top - fly);
        } else if (k.free > 0 && speed < top) vel += head * (630 * DT);
        if (const float over = dot(vel, head) - (k.boosting ? top : want); over > 0 && !stunned) {  // the air takes less from it than the road does
            c.throttle = clampf(c.throttle, -1, .01f);
            vel += head * -fminf(GLIDE * DT, over);
        }
        if (!back && (road.flags & TF_GAP || track->sample[track->wrap(k.at.i - 12)].flags & TF_GAP)) {  // a jump leans towards its landing
            const float off = fabsf(k.at.lat) - road.half * .55f;
            vel += road.r * (-dot(vel, road.r) * fminf(1, 1.1f * DT));
            if (off > 0) vel += road.r * ((k.at.lat > 0 ? -1.f : 1.f) * fminf(off * 4, 1600) * DT);
            // and everybody gets there: whoever is slow is carried
            const float go = dot(vel, road.f);
            if (go > 300 && go < 2000) { vel += road.f * (1100 * DT); if (dot(vel, k.down) > 0) vel += k.down * (-.45f * G * DT); }
        }
        if (back && k.at.up < 2000) {  // a route holds on to whoever jumps on it, or its bends would leave them in the air
            const float off = fabsf(k.at.lat) - road.half * .4f;
            const V3 flat = vel - road.u * dot(vel, road.u);
            const float turn1 = asinf(clampf(dot(cross(norm(flat), road.f), road.u), -1, 1));
            if (len(flat) > 300 && dot(flat, road.f) > 0) vel += turn(flat, road.u, turn1 * fminf(1, 5 * DT)) - flat;
            if (off > 0) vel += road.r * ((k.at.lat > 0 ? -1.f : 1.f) * fminf(off * 9, 3000) * DT);
            if (k.at.up > 160) vel += k.down * (fminf((k.at.up - 160) * 5, 1500) * DT);
        }
        head = turn(head, -k.down, in.steer * (k.hover ? .3f : .16f));
        if (speed < 200) head = k.rot.f;
        level = norm(level + cross(level, head) * (in.steer * (k.hover ? .38f : .06f)) - head * (k.hover ? in.pitch * .22f : 0));
        {
            if (stunned) head = norm(k.rot.f - level * dot(k.rot.f, level));  // which way it turns is seen to below
            const V3 err = cross(k.rot.u, level) + cross(k.rot.f, norm(head - level * dot(head, level))) * .8f;
            const V3 w = v(body.m_angularVelocity);
            body.m_angularVelocity = b3(w + (err * 7 - w) * fminf(1, DT * 12));
        }
    }
    // Where a wall starts again behind the way into a backdoor nobody runs into its end: they are led past it. On which
    // side is up to them: whoever steers for the opening is helped into it, and never turned away from it
    if (!held && k.at.up < 250)
        for (const Cut& q : track->cuts) {
            const Cut::Mouth& o = q.mouth[0];
            if (!q.open(phase)) continue;
            const V3 to = o.at(0, o.cols()) - k.pos;
            if (dot(to, to) > 1500 * 1500 || speed < 100) continue;
            const Sample& e = track->sample[track->wrap(o.last)];
            const float d = dot(to, e.f), go = dot(vel, e.f), off = -dot(to, e.r);
            if (d < -60 || d > 1400 || go < 100) continue;
            const float t = fmaxf(d, 0) / go + .02f, then = off + dot(vel, e.r) * t, room = 110;
            const float stick = in.steer * q.side, heading = dot(vel, e.r) * q.side / go, in0 = then * q.side;  // in0: how far inside the opening it would pass the wall's end
            const bool enters = stick > .2f || (heading > .1f && stick > -.2f);
            if (enters ? in0 >= room || in0 < (stick > .6f && heading > .03f ? -420 : -room) || d < 120 && in0 < 0 : fabsf(then) >= room) continue;
            // The whole car turns with it, or its tyres would hold it back
            const float turned = clampf(((enters ? q.side : then < 0 ? -1 : 1) * room - then) / t / go * fminf(1, DT * 14), -4 * DT, 4 * DT);
            vel = turn(vel, up, turned);
            const V3 w = v(body.m_angularVelocity);
            body.m_angularVelocity = b3(w + up * (turned / DT - dot(w, up) * .5f));
        }
    // Walls and rails turn a car along them before it touches: against so many flat pieces it would catch on a joint now
    // and then and stop dead. n: away from the wall, near: how far away it is, keep: how much of the lost speed it gets back
    auto glance = [&](V3 n, float near, float keep) {
        const float into = -dot(vel, n), room = 44 * fabsf(dot(k.rot.r, n)) + 60 * fabsf(dot(k.rot.f, n)) + 4 + fmaxf(into, 0) * DT - near;  // by the next tick
        if (room <= 0) return;
        if (into > 0) {
            const float was = len(vel);
            vel += n * (into + fminf(into * .3f, 240));  // and a little back
            const float now = len(vel);
            if (now > was * .25f) vel = vel * (lerpf(now, was, keep) / now);
            if (now > 300 && !stunned) {  // and the nose comes round
                const float off = asinf(clampf(dot(cross(k.rot.f, norm(vel)), up), -1, 1));
                const V3 w = v(body.m_angularVelocity);
                body.m_angularVelocity = b3(w + up * (clampf(off * 9, -5, 5) - dot(w, up)));
            }
        }
        vel += n * fminf(room * 6, 300);
        if (into > 250) ev.scraped |= 1 << i;
    };
    if (!held && !back && !(road.flags & TF_GAP) && k.at.up > -80 && k.at.up < 2 * Track::CATCH) {
        const float s = k.at.lat < 0 ? -1.f : 1.f;
        if (!door && !(road.flags & (s < 0 ? TF_OPEN_L : TF_OPEN_R))) {
            const float near = road.half + (s < 0 ? road.outL : road.outR) - fabsf(k.at.lat);
            // Whoever is already through the opening of a backdoor has the wall behind them, and it does not pull them back
            bool through = false;
            if (near < 0)
                for (const Cut& q : track->cuts) for (const Cut::Mouth& o : q.mouth) {
                    const V3 to = o.at(Cut::Mouth::ROWS / 2, o.cols() / 2) - k.pos;
                    through |= s * q.side > 0 && dot(to, to) < 1500 * 1500;
                }
            if (!through) glance(road.r * -s, near, .3f);
            // Above what can be seen of it nobody slides along: it hands them back to the road, down and inwards
            const float over = k.at.up - Track::height(road, s * road.half) - Track::WALL;
            if (!ground && !through && near < 260 && over > 0 && m.flung <= 0) {
                const float k1 = fminf(over / 80, 1) * (1 - fmaxf(near, 0) / 260), climb = -dot(vel, k.down);
                vel += (k.down * 1500 - road.r * (s * 700)) * (k1 * DT);
                if (climb > 0) vel += k.down * (climb * k1 * fminf(1, 9 * DT));
            }
        }
    }
    if (!held)
        for (const Cut& q : track->cuts) {
            if (back && &q != &track->cuts[k.at.cut]) continue;
            const V3 a = q.mouth[0].at(0, 0) - k.pos, b = q.mouth[1].at(0, 0) - k.pos;
            if (k.at.cut < 0 && dot(a, a) > 1800 * 1800 && dot(b, b) > 1800 * 1800) continue;
            for (const auto& rail : q.rail)
                for (size_t j = 0; j + 1 < rail.size(); j++) {
                    const V3 p = k.pos - rail[j];
                    if (dot(p, p) > 700 * 700) continue;
                    const V3 way = rail[j + 1] - rail[j];
                    V3 off = p - way * clampf(dot(p, way) / dot(way, way), 0, 1);
                    const float high = dot(off, up);
                    off = off - up * high;
                    const float d = len(off);
                    if (d < 120 && d > .1f && high > -80 && high < Track::CATCH) glance(off * (1 / d), d, .75f);
                }
        }
    // Hit: it whirls about and comes out of it the way the race goes, on its wheels and rolling. What is seen of the
    // whirl is a whole number of turns, over a little before the car can be driven again
    if (stunned && !held) {
        const float all = k.tumble ? THROWN : STUN, t = clampf((1 - k.spin / all) / .88f, 0, 1);
        k.spun = 2 * float(M_PI) * (1 - powf(1 - t, 1.6f));
        const V3 way = norm(road.f - up * dot(road.f, up)), nose = norm(k.rot.f - up * dot(k.rot.f, up));
        auto off = [&](V3 from) { const float s = dot(cross(from, way), up); return dot(from, way) > 0 ? asinf(clampf(s, -1, 1)) : s < 0 ? -float(M_PI) / 2 : float(M_PI) / 2; };
        const V3 w = v(body.m_angularVelocity), flat = vel - up * dot(vel, up);
        body.m_angularVelocity = b3(w + up * ((clampf(off(nose) * 5, -6, 6) - dot(w, up)) * fminf(1, DT * 12)));
        const float pace = len(flat), roll = dot(flat, way);
        if (pace > 60) vel += turn(flat, up, off(flat * (1 / pace)) * fminf(1, 3.5f * DT)) - flat;
        if (roll < 620) vel += way * fminf(900 * DT, 620 - roll);
    } else k.spun = 0;
    if (held) { vel = up * rise; body.m_angularVelocity.setZero(); }

    // Panels, pads, chambers and ramps
    const bool wasCharging = k.charging;
    k.charging = false;
    if (!held && !stunned && k.at.up < 420)
        for (const Feature& f : track->features) {
            if (f.kind != FT_CHAMBER && f.kind != FT_CHARGE) continue;
            const float d = -track->ahead(k.at, f.way, f.s);
            if (d < 0 || d > f.len || fabsf(k.at.lat - f.lat) > f.w + 30) continue;
            if (f.kind == FT_CHARGE) {
                if (!ground) continue;
                k.charging = true;
                if (!wasCharging) ev.charged |= 1 << i;
                k.boost = fminf(MAX_BOOST, k.boost + 130 * DT);
            } else if (dot(k.rot.f, road.f) > .3f && k.slow <= 0) {
                if (k.coil <= 0) ev.coiled |= 1 << i;
                k.coil = .1f;
                k.boost = fminf(MAX_BOOST, k.boost + 60 * DT);
                const float go = dot(vel, road.f), full = top * 1.05f * SURE;
                if (go < full) vel += road.f * fminf(1900 * DT, full - go);
                if (!k.drift) vel += road.r * clampf((f.lat - k.at.lat) * 2.5f - dot(vel, road.r), -700 * DT, 700 * DT);  // and towards the middle
            }
        }
    if (!held && m.on < 0 && (ground || (k.at.up < 150 && !climbing)))
        for (const Feature& f : track->features) {
            if (f.kind != FT_KICK && (!ground || (f.kind != FT_DASH && f.kind != FT_RAMP))) continue;
            const float d = -track->ahead(k.at, f.way, f.s);
            if (d < -20 || d > f.len || fabsf(k.at.lat - f.here(clock_, phase)) > f.w + 25 || f.there(phase) < .6f) continue;
            if (!ground && k.at.up > 65 + 58 * clampf(d / f.len, 0, 1)) continue;  // a kicker also catches whoever skims over it
            if (f.kind == FT_DASH && m.dashWait <= 0 && !stunned) {
                k.free = fmaxf(k.free, .95f);
                m.dashWait = .4f;
                ev.dashed |= 1 << i;
                if (ahead > 0) vel += k.rot.f * fmaxf(0, fminf(450, top - ahead));
            } else if (f.kind == FT_RAMP) m.ramp = .35f;
            else if (f.kind == FT_KICK && m.flung <= 0 && !stunned && dot(vel, road.f) > 700) {
                // Straight up, whichever way the ground leans here, and a little back towards the middle
                const float in = -dot(vel, road.r) * (k.at.lat > 0 ? 1.f : -1.f);
                vel += -k.down * (580 - dot(vel, -k.down)) + road.r * ((k.at.lat > 0 ? -1.f : 1.f) * fmaxf(0, 230 - in));
                m.flung = 1.4f;
                m.ramp = .35f;
                m.launch = .6f;
                ev.flung |= 1 << i;
            }
        }

    body.m_linearVelocity = b3(vel * UU_TO_BT);
    body.setGravity(b3(k.down * (pulls * UU_TO_BT)));
    m.wasGround = ground;
    m.before = vel;
    c.ClampFix();
}

void after(int i, KartEvents& ev) {
    Kart& k = karts[i];
    Mind& m = mind[i];
    read(i);
    k.steer = cars[i]->_bulletVehicle.m_wheelInfo[0].m_steerAngle;
    if (k.drift) k.steer = -.3f * k.drift;
    k.roll = fmodf(k.roll + dot(k.vel, k.rot.f) * DT / 15, 2 * float(M_PI));
    const Track::Place was = k.at;
    k.at = track->locate(k.pos, was);
    float d = k.at.s - was.s;
    if (d > track->length / 2) d -= track->length;
    if (d < -track->length / 2) d += track->length;
    k.progress += d;
    const Sample road = track->road(k.at);
    const bool back = k.at.cut >= 0;

    const float speed = len(k.vel), top = CLASS_TOP[speedClass];
    const bool fast = k.supersonic ? speed > top * .915f : speed > top * .955f;
    if (fast && !k.supersonic && k.boosting) ev.sonic |= 1 << i;
    k.supersonic = fast && (k.supersonic || k.boosting) && k.spin <= 0;

    // What a wall or another car took away in one tick
    const float lost = len(k.vel - m.before) - 4500 * DT;  // less what tyres alone can do
    if (lost > 140 && !held) {
        ev.hard[i] = lost;
        const V3 hit = k.vel - m.before;
        if (fabsf(dot(hit, k.rot.u)) < lost * .7f) {
            ev.scraped |= 1 << i;
            if (lost > 700) release(i, ev), k.drift = 0;
        }
    }

    if (k.onGround && !back && !(road.flags & TF_GAP) && fabsf(k.at.lat) < road.half) m.lastSafe = k.at.s;
    // Pushed into a ramp from behind or from the side: it is set down on top
    if (!held && speed < 1100)
        for (const Feature& f : track->features) {
            if (f.kind != FT_RAMP) continue;
            const float x = -track->ahead(k.at, f.way, f.s), over = f.h * x / f.len - k.at.up;
            if (x < 40 || x > f.len || over < 40 || fabsf(k.at.lat - f.lat) > f.w - 20) continue;
            place(i, k.pos + road.u * (over + 30), {road.f, road.r, road.u}, road.f * fmaxf(speed, 500));
            read(i);
            break;
        }
    // Off the edge, or on its side with no way back
    const bool under = k.at.up < -700 || (k.at.up < -250 && fabsf(k.at.lat) < road.half + 1500 && !(road.flags & TF_GAP)) || fabsf(k.at.lat) > road.half + 2600 || k.at.up > 5000;
    const V3 upright = k.at.up < 400 && k.mag ? road.u : -k.down;
    m.tipped = !held && k.spin <= 0 && dot(k.rot.u, upright) < .35f && speed < 500 ? m.tipped + DT : 0;
    // Wedged against something with the throttle open
    m.stuck = !held && fabsf(cars[i]->controls.throttle) > .3f && speed < 220 && k.spin <= 0 ? m.stuck + DT : 0;
    if (under || m.tipped > .8f || m.stuck > 2) physics::lose(i, ev);
}
// Only the upper side of the road is solid, and only the inner side of the walls of the stretch a car is on. Without
// this it would hit the underside of a road that passes over it, or the tall unseen part of a wall from another level.
ContactAddedCallback usual = nullptr;
bool touches(const btCollisionObjectWrapper* a, const btCollisionObjectWrapper* b, int index) {
    if (!world) return true;
    const btCollisionObject* o = b->getCollisionObject();
    const int part = o == world->part[0].body.get() ? 0 : o == world->part[1].body.get() ? 1 : -1;
    if (part < 0 || index < 0 || size_t(index) * 3 + 2 >= world->part[part].index.size() || (part == 0 && index >= world->floor)) return true;
    for (int i = 0; i < numCars; i++) {
        if (&cars[i]->_rigidBody != a->getCollisionObject()) continue;
        if (part == 1) {
            const int n = track->n(), d = abs(world->beside[index] - karts[i].at.i) % n;
            if (karts[i].at.cut < 0 && std::min(d, n - d) > 14) return false;
        }
        const int* t = &world->part[part].index[index * 3];
        const V3 p = v(world->points[t[0]]), in = -norm(cross(v(world->points[t[1]]) - p, v(world->points[t[2]]) - p));
        return dot(v(a->getWorldTransform().getOrigin()) - p, in) > 0;
    }
    return true;
}
bool contact(btManifoldPoint& p, const btCollisionObjectWrapper* a, int partA, int indexA, const btCollisionObjectWrapper* b, int partB, int indexB) {
    if (touches(a, b, indexB) && touches(b, a, indexA)) return usual(p, a, partA, indexA, b, partB, indexB);
    p.m_distance1 = 100;  // too far apart to matter, and so far off that Bullet drops it when it looks again
    p.m_localPointB = btVector3(1e4f, 1e4f, 1e4f);
    p.m_combinedFriction = p.m_combinedRestitution = 0;
    return true;
}
}  // namespace

void physics::prepare() {
    if (arena) return;
    rs::InitFromMem({}, true);
    rs::ArenaConfig cfg;
    cfg.memWeightMode = rs::ArenaMemWeightMode::LIGHT;
    cfg.useCustomBroadphase = false;
    arena = rs::Arena::Create(rs::GameMode::THE_VOID, cfg, 60);
    arena->_bulletWorld.removeCollisionObject(&arena->ball->_rigidBody);  // no ball in a race
    usual = gContactAddedCallback;
    gContactAddedCallback = contact;
    rs::MutatorConfig rules = arena->GetMutatorConfig();
    rules.demoMode = rs::DemoMode::DISABLED;
    rules.bumpForceScale = .3f;
    rules.carWorldFriction = .08f;     // cars slide along walls instead of stopping at them
    rules.carWorldRestitution = .12f;
    arena->SetMutatorConfig(rules);
    arena->SetCarBumpCallback([](rs::Arena*, rs::Car* by, rs::Car* victim, bool, void*) {
        for (int i = 0; i < numCars; i++) if (cars[i] == by || cars[i] == victim) bumps |= 1 << i;
    }, nullptr);
    carriers = new Carriers;  // for good, like the arena
    Carriers& c = *carriers;
    for (int k = 0; k < 4; k++)
        for (int j = 0; j < 3; j++) {
            const Deck& d = DECKS[k];
            btConvexHullShape& h = c.part[k][j];
            for (float y : {-d.w, d.w})
                for (int e = j; e < j + 2; e++) for (float z : {fminf(d.z[0], 0) - 20, d.z[e] - (e ? 0 : 8)}) h.addPoint(b3(V3(d.x[e], y, z) * UU_TO_BT), false);
            h.recalcLocalAabb();
            h.setMargin(.02f);
            c.shape[k].addChildShape(btTransform::getIdentity(), &h);
        }
    for (auto& b : c.body) {
        b = std::make_unique<btRigidBody>(0.f, nullptr, &c.shape[0]);
        b->setRestitution(rs::RLConst::ARENA_COLLISION_BASE_RESTITUTION);
        b->setFriction(rs::RLConst::ARENA_COLLISION_BASE_FRICTION);
        b->setRollingFriction(0);
        b->setUserPointer(arena);
    }
}

void physics::carrier(int n, int deck, V3 pos, const Basis& r, V3 vel, V3 spin) {
    if (n >= Track::CARRIERS) return;
    Carriers& c = *carriers;
    const bool there = deck >= 0;
    c.pos[n] = pos; c.rot[n] = r; c.vel[n] = vel; c.spin[n] = spin;
    if (there) { c.deck[n] = uint8_t(deck); if (!c.there[n]) c.body[n]->setCollisionShape(&c.shape[deck]); }
    btRigidBody* b = c.body[n].get();
    if (there != c.there[n]) {
        if (there) arena->_bulletWorld.addRigidBody(b); else arena->_bulletWorld.removeCollisionObject(b);
        c.there[n] = there;
    }
    if (!there) return;
    btTransform t;
    t.setOrigin(b3(pos * UU_TO_BT));
    t.setBasis(btMatrix3x3(r.f.x, r.r.x, r.u.x, r.f.y, r.r.y, r.u.y, r.f.z, r.r.z, r.u.z));
    b->setWorldTransform(t);
    arena->_bulletWorld.updateSingleAabb(b);
}

void physics::load(const Track& t) {
    prepare();
    while (numCars) arena->RemoveCar(cars[--numCars]->id);
    for (int n = 0; n < Track::CARRIERS; n++) carrier(n, -1, {}, {}, {}, {});
    if (world) { for (auto& p : world->part) if (p.body) arena->_bulletWorld.removeCollisionObject(p.body.get()); world.reset(); }
    world = std::make_unique<World>();
    World& w = *world;
    t.collision(w.mesh);
    w.points.reserve(w.mesh.verts.size());
    for (V3 p : w.mesh.verts) w.points.push_back(b3(p * UU_TO_BT));
    for (int k = 0; k < 2; k++) {
        World::Part& p = w.part[k];
        const std::vector<Tri>& tris = k ? w.mesh.walls : w.mesh.tris;
        if (tris.empty()) continue;
        p.index.reserve(tris.size() * 3);
        for (const Tri& q : tris) { p.index.push_back(q.a); p.index.push_back(q.b); p.index.push_back(q.c); }
        p.tris = std::make_unique<btTriangleIndexVertexArray>(int(tris.size()), p.index.data(), int(3 * sizeof(int)), int(w.points.size()), (btScalar*)w.points.data(), int(sizeof(btVector3)));
        p.shape = std::make_unique<btBvhTriangleMeshShape>(p.tris.get(), true);
        {   // Bullet looks for the triangles near a car in every one of some hundred parts of its tree, one after another, which is
            // meant for another machine. Told that it is all one part, it goes down from the root, and finds the same in the same order
            btOptimizedBvh* tree = p.shape->getOptimizedBvh();
            auto& parts = tree->getSubtreeInfoArray();
            btBvhSubtreeInfo all;
            all.setAabbFromQuantizeNode(tree->getQuantizedNodeArray()[0]);
            all.m_rootNodeIndex = 0;
            all.m_subtreeSize = tree->getQuantizedNodeArray().size();
            parts.resize(0);
            parts.push_back(all);
        }
        p.edges = std::make_unique<btTriangleInfoMap>();
        btGenerateInternalEdgeInfo(p.shape.get(), p.edges.get());
        p.shape->setTriangleInfoMap(p.edges.get());
        p.body = std::make_unique<btRigidBody>(0.f, nullptr, p.shape.get());
        p.body->setRestitution(rs::RLConst::ARENA_COLLISION_BASE_RESTITUTION);
        p.body->setFriction(rs::RLConst::ARENA_COLLISION_BASE_FRICTION);
        p.body->setRollingFriction(0);
        p.body->setUserPointer(arena);
        if (k) arena->_bulletWorld.addRigidBody(p.body.get(), btBroadphaseProxy::StaticFilter, WALL_GROUP);
        else arena->_bulletWorld.addRigidBody(p.body.get());
    }
    w.floor = w.mesh.floor;
    w.beside = std::move(w.mesh.beside);
    w.mesh = TrackMesh();
    track = &t;
}

void physics::grid(const Track& t, int n, const uint8_t* bodies, const uint8_t* slots, int cls) {
    while (numCars) arena->RemoveCar(cars[--numCars]->id);
    track = &t;
    speedClass = cls;
    setTempo(cls);
    for (numCars = 0; numCars < n; numCars++) {
        const int i = numCars;
        cars[i] = arena->AddCar(i & 1 ? rs::Team::ORANGE : rs::Team::BLUE, config(bodies[i]));
        cars[i]->_rigidBody.getBroadphaseHandle()->m_collisionFilterGroup |= WALL_GROUP;
        wheels[i].usual = cars[i]->_bulletVehicle.m_vehicleRaycaster;
        wheels[i].ready = false;
        cars[i]->_bulletVehicle.m_vehicleRaycaster = &wheels[i];
        karts[i] = Kart();
        mind[i] = Mind();
        Kart& k = karts[i];
        k.body = bodies[i];
        const int slot = slots[i];
        const float s = -190 - GRID_ROW * (slot / 4) - 85.f * (slot % 4), lat = GRID_LANE * (slot % 4 - 1.5f);
        const Sample at = t.at(s);
        place(i, t.surface(at, lat) + at.u * 18, {at.f, at.r, at.u}, {});
        k.at = t.locate(t.surface(at, lat), -1);
        k.progress = k.at.s - t.length;
        mind[i].lastSafe = k.at.s;
        read(i);
    }
}
void physics::hold(bool on) { held = on; }
void physics::now(float clock, const Turnover& p) { clock_ = clock; phase = p; }
Kart& physics::kart(int i) { return karts[i]; }

void physics::hurt(int i, bool tumble, KartEvents& ev) {
    Kart& k = karts[i];
    if (k.spin > 0 || k.safe > 0 || k.charge > 0 || k.ride > 0 || k.gone > 0) return;
    k.spin = tumble ? THROWN : STUN;
    k.tumble = tumble;
    k.safe = k.spin / tempo + 1.4f;
    k.free = 0;
    k.trick = 0;
    k.drift = 0;
    k.driftTime = 0;
    k.tier = 0;
    k.supersonic = false;
    k.boost = fmaxf(0, k.boost - 15);
    k.spill = uint8_t(k.spill + (k.data + 1) / 2);
    k.data /= 2;
    k.coil = 0;
    k.charging = false;
    if (tumble) {
        push(i, -k.down * 520 - k.vel * .6f);
    }
    ev.spun |= 1 << i;
}
void physics::push(int i, V3 p) {
    cars[i]->_rigidBody.m_linearVelocity += b3(p * UU_TO_BT);
    karts[i].vel += p;
}
void physics::deflect(int i, V3 to) {
    Kart& k = karts[i];
    const V3 up = k.rot.u, was = norm(k.vel - up * dot(k.vel, up)), now = norm(to - up * dot(to, up));
    mind[i].swing = asinf(clampf(dot(cross(was, now), up), -1, 1));
    push(i, to - k.vel);
    mind[i].keep = .35f; mind[i].kept = len(to);
}
void physics::put(int i, V3 pos, const Basis& b, V3 vel) { mind[i].swing = mind[i].keep = mind[i].align = 0; place(i, pos, b, vel); read(i); }
void physics::lose(int i, KartEvents& ev) {
    Kart& k = karts[i];
    if (k.gone > 0) return;
    k.gone = BACK;
    k.drift = 0; k.tier = 0; k.free = 0; k.spin = 0; k.trick = 0; k.charge = 0; k.ride = 0; k.coil = 0; k.start = 0;
    k.data = uint8_t(k.data > 3 ? k.data - 3 : 0);
    k.boosting = k.supersonic = k.hover = k.charging = false;
    ev.fell |= 1 << i;
    cars[i]->_rigidBody.m_linearVelocity.setZero();
}

void physics::tick(const KartInput* in, KartEvents& ev) {
    bumps = 0;
    for (int i = 0; i < numCars; i++) {
        Kart& k = karts[i];
        if (k.gone > 0 || k.ride > 0) {
            // Off the track, or carried along the middle of it by an uplink
            cars[i]->_internalState.isDemoed = true;
            cars[i]->_internalState.demoRespawnTimer = 9;
            const Track::Place was = k.at;
            if (k.at.cut >= 0) { const float s = k.at.s; k.at = Track::Place(); k.at.s = s; k.at.i = int(s / track->length * track->n()) % track->n(); }  // both go on on the road itself
            if (k.gone > 0) {
                k.gone -= realDt;
                if (k.gone > 0) { k.vel = k.vel * .9f; continue; }
                k.gone = 0;
                const Sample s = track->at(returnPoint(k, mind[i]));
                const float lat = clampf(s.line, -s.half * .4f, s.half * .4f);
                const V3 p = track->surface(s, lat) + s.u * 70;
                k.down = s.flags & TF_MAG ? -s.u : V3(0, 0, -1);
                mind[i] = Mind();
                mind[i].lastSafe = s.s;
                k.at = track->locate(p, -1);
                k.safe = 1.6f;
                k.free = .5f;
                place(i, p, {s.f, s.r, s.u}, s.f * (CLASS_BASE[speedClass] * .55f));
                read(i);
                ev.back |= 1 << i;
            } else {
                k.ride -= DT;
                const float go = CLASS_TOP[speedClass] * 1.05f * SURE;
                const Sample s = track->at(k.at.s + go * DT);
                k.at.lat += clampf(s.line * .6f - k.at.lat, -900 * DT, 900 * DT);
                const V3 p = track->surface(s, k.at.lat) + s.u * 40;
                k.vel = s.f * go;
                k.pos = p;
                k.rot = {s.f, s.r, s.u};
                k.down = s.flags & TF_MAG ? -s.u : V3(0, 0, -1);
                k.at.s = s.s;
                k.at.i = int(s.s / track->length * track->n()) % track->n();
                k.at.up = 40;
                k.boosting = k.supersonic = true;
                k.onGround = false;
                if (!(s.flags & TF_GAP)) mind[i].lastSafe = s.s;
                if (k.ride <= 0) {
                    bool inside = false;  // nor within a ramp
                    for (const Feature& f : track->features) if (f.kind == FT_RAMP && f.way < 0) { const float d = track->ahead(k.at, -1, f.s); inside |= d < 120 && d > -f.len - 120 && fabsf(f.lat - k.at.lat) < f.w + 90; }
                    if (s.flags & TF_GAP || inside) k.ride = DT;  // not over a drop
                    else { k.ride = 0; k.safe = 1; k.free = .5f; mind[i] = Mind(); mind[i].lastSafe = s.s; place(i, p, k.rot, k.vel); read(i); }
                } else place(i, p, k.rot, k.vel);
            }
            float d = k.at.s - was.s;
            if (d > track->length / 2) d -= track->length;
            if (d < -track->length / 2) d += track->length;
            k.progress += d;
            if (k.gone > 0 || k.ride > 0) { cars[i]->_internalState.isDemoed = true; cars[i]->_internalState.demoRespawnTimer = 9; continue; }
            cars[i]->_internalState.isDemoed = false;
        }
        drive(i, in[i], ev);
    }
    auto carry = [&](int i, float way) {  // into its carrier's frame, and out of it a step later
        const int n = mind[i].on;
        const V3 go = carriers->vel[n] + cross(carriers->spin[n], karts[i].pos - carriers->pos[n]);
        btRigidBody& b = cars[i]->_rigidBody;
        b.m_linearVelocity += b3(go * (way * UU_TO_BT));
        if (way > 0) { b.getWorldTransform().m_origin += b3(go * (DT * UU_TO_BT)); b.m_interpolationWorldTransform = b.getWorldTransform(); }
    };
    for (int i = 0; i < numCars; i++) {
        Mind& m = mind[i];
        m.on = -1;
        if (karts[i].gone > 0 || karts[i].ride > 0) continue;
        for (int n = 0; n < Track::CARRIERS; n++) {
            if (!carriers->there[n]) continue;
            const V3 d = karts[i].pos - carriers->pos[n];
            const float x = dot(d, carriers->rot[n].f), y = dot(d, carriers->rot[n].r), z = dot(d, carriers->rot[n].u);
            const Deck& e = DECKS[carriers->deck[n]];
            if (x > e.x[0] - 70 && x < e.x[3] + 60 && fabsf(y) < e.w + 60 && z > e.top(x) * .5f - 20 && z < e.top(x) + 120) { m.on = int8_t(n); carry(i, -1); break; }
        }
    }
    for (int i = 0; i < numCars; i++) {
        const btRigidBody& b = cars[i]->_rigidBody;
        const btVector3 p = b.getWorldTransform().m_origin;
        Wheels& w = wheels[i];
        w.others = 0;
        w.mid = p + b.m_linearVelocity * .03f;  // room ahead, for the ticks to come
        constexpr float NEAR = 330 * UU_TO_BT, BIG = (Hazard::END + 500) * UU_TO_BT;
        for (int j = 0; j < numCars; j++) if (i != j && p.distance2(cars[j]->_rigidBody.getWorldTransform().m_origin) < NEAR * NEAR) w.near[w.others++] = cars[j]->_rigidBody.getBroadphaseHandle();
        for (int n = 0; n < Track::CARRIERS; n++) if (carriers->there[n] && p.distance2(b3(carriers->pos[n] * UU_TO_BT)) < BIG * BIG) w.near[w.others++] = carriers->body[n]->getBroadphaseHandle();
    }
    arena->tickTime = DT / STEPS;
    arena->Step(STEPS);
    for (int i = 0; i < numCars; i++) if (mind[i].on >= 0) carry(i, 1);
    for (int i = 0; i < numCars; i++) if (karts[i].gone <= 0 && karts[i].ride <= 0) after(i, ev);
    ev.bumped = bumps;
}

CarShape physics::shape(int body) {
    const rs::CarConfig& c = config(body);
    auto w = [](const rs::Vec& a) { return V3(a.x, a.y, a.z); };
    return {w(c.hitboxSize), w(c.hitboxPosOffset), w(c.frontWheels.connectionPointOffset), w(c.backWheels.connectionPointOffset), c.frontWheels.wheelRadius, c.backWheels.wheelRadius};
}

// ---- Between devices ----------------------------------------------------------
namespace {
struct Moment {
    struct Own { rs::CarState state; rs::CarControls controls; Kart kart; Mind mind; } car[MAX_CARS];
    bool held;
};
void turnIo(lan::Wire& w, rs::RotMat& m) {  // a turn in four numbers of two bytes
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
void moveIo(lan::Wire& w, rs::Vec& p, float k) { w.part<int16_t>(p.x, k); w.part<int16_t>(p.y, k); w.part<int16_t>(p.z, k); }
template <class... B> void bits(lan::Wire& w, B&... b) {
    static_assert(sizeof...(b) <= 16);
    uint16_t all = 0;
    int k = 0;
    if (!w.in) ((all |= uint16_t(b ? 1 << k : 0), k++), ...);
    w(all);
    k = 0;
    if (w.in) ((b = all >> k++ & 1), ...);
}
void out(int i) {  // whether the engine leaves this car alone
    auto& s = cars[i]->_internalState;
    s.isDemoed = karts[i].gone > 0 || karts[i].ride > 0;
    s.demoRespawnTimer = s.isDemoed ? 9 : 0;
}
}  // namespace

size_t physics::momentSize() { return sizeof(Moment); }
void physics::save(void* to) {
    Moment& m = *static_cast<Moment*>(to);
    for (int i = 0; i < numCars; i++) m.car[i] = {cars[i]->GetState(), cars[i]->controls, karts[i], mind[i]};
    m.held = held;
}
void physics::load(const void* from) {
    const Moment& m = *static_cast<const Moment*>(from);
    for (int i = 0; i < numCars; i++) {
        cars[i]->SetState(m.car[i].state);
        cars[i]->controls = m.car[i].controls;
        karts[i] = m.car[i].kart;
        mind[i] = m.car[i].mind;
    }
    held = m.held;
}
void physics::wire(lan::Wire& w, int i) {
    rs::Car& c = *cars[i];
    rs::CarState s = c.GetState();
    Kart& k = karts[i];
    Mind& m = mind[i];
    w(s.pos.x); w(s.pos.y); w(s.pos.z);
    if (w.in) for (float* x : {&s.pos.x, &s.pos.y, &s.pos.z}) *x = clampf(*x, -300000, 300000);
    if (!w.in) s.vel = {k.vel.x, k.vel.y, k.vel.z};  // while it is off the track or carried only this one counts
    moveIo(w, s.vel, 6); moveIo(w, s.angVel, 4000); turnIo(w, s.rotMat);
    for (float* x : {&k.down.x, &k.down.y, &k.down.z}) w.part<int8_t>(*x, 127);
    w.part<uint16_t>(k.boost, 600);
    w.part<uint16_t>(k.pace, 30000);
    w.part<int16_t>(k.arc, 3e7f);
    w(k.progress);
    float safe = m.lastSafe;
    w.part<uint16_t>(safe, .2f);
    w(k.data); w(k.moves);
    bits(w, k.dry, k.charging, k.onGround, k.boosting, k.supersonic, k.hover, k.rough, k.mag, k.tumble, k.perfect, m.hopHeld, m.hopping, m.wasGround);
    uint8_t a = uint8_t((k.drift + 1) | (k.askSide + 1) << 2 | (k.askPitch + 1) << 4 | (k.way > 0) << 6), b = uint8_t(k.tier | k.stunt << 2 | k.casts << 4);
    w(a); w(b);
    w.part<uint8_t>(s.handbrakeVal, 255);
    uint16_t at = uint16_t(k.at.i);
    Track::Place was = k.at;
    w(at); w(was.cut); w(was.j);
    // Clocks that stand still take no room
    struct Some { float* v; float k; };
    const Some some[] = {{&k.driftTime, 2000}, {&k.free, 2000}, {&k.air, 2000}, {&k.trick, 2000}, {&k.stuntTime, 2000}, {&k.land, 2000}, {&k.spin, 2000}, {&k.spun, 2000}, {&k.safe, 2000}, {&k.gone, 2000},
                         {&k.charge, 2000}, {&k.slow, 2000}, {&k.start, 2000}, {&k.virus, 2000}, {&k.ride, 2000}, {&k.coil, 2000}, {&m.hop, 2000}, {&m.off, 2000}, {&m.stuck, 2000}, {&m.align, 2000}, {&m.dashWait, 2000},
                         {&m.tipped, 2000}, {&m.ramp, 2000}, {&m.launch, 2000}, {&m.kick, 100}, {&m.keep, 2000}, {&m.kept, 15}, {&m.flung, 2000}, {&m.look, 2000}, {&m.swing, 10000}};
    uint32_t has = 0;
    if (!w.in) for (size_t j = 0; j < sizeof some / sizeof *some; j++) has |= uint32_t(lrintf(*some[j].v * some[j].k) != 0) << j;
    w(has);
    for (size_t j = 0; j < sizeof some / sizeof *some; j++) {
        if (!(has >> j & 1)) { if (w.in) *some[j].v = 0; }
        else if (some[j].v == &m.swing) w.part<int16_t>(*some[j].v, some[j].k);
        else w.part<uint16_t>(*some[j].v, some[j].k);
    }
    if (!w.in) return;
    const int cut = was.cut;
    if (at >= track->n() || cut < -1 || cut >= int(track->cuts.size()) || (cut >= 0 && (was.j < 0 || was.j >= int(track->cuts[cut].sample.size())))) { w.ok = false; return; }
    k.drift = int8_t(std::min(a & 3, 2) - 1); k.askSide = int8_t(std::min(a >> 2 & 3, 2) - 1); k.askPitch = int8_t(std::min(a >> 4 & 3, 2) - 1); k.way = a >> 6 & 1 ? 1 : -1;
    k.tier = b & 3; k.stunt = b >> 2 & 3; k.casts = b >> 4;
    k.data = uint8_t(std::min<int>(k.data, FULL_DATA));
    k.boost = fminf(k.boost, MAX_BOOST);
    k.down = norm(k.down);
    m.lastSafe = fminf(safe, track->length - 1);
    const V3 pos(s.pos.x, s.pos.y, s.pos.z), vel(s.vel.x, s.vel.y, s.vel.z);
    s.isOnGround = k.onGround;
    if (k.gone > 0) s.vel = rs::Vec();
    c.SetState(s);
    out(i);
    k.pos = pos; k.vel = vel;
    k.rot = {{s.rotMat.forward.x, s.rotMat.forward.y, s.rotMat.forward.z}, {s.rotMat.right.x, s.rotMat.right.y, s.rotMat.right.z}, {s.rotMat.up.x, s.rotMat.up.y, s.rotMat.up.z}};
    was.i = at;
    const float lat = k.at.lat;
    k.at = track->locate(pos, was);
    if (k.ride > 0) { k.at.up = 40; if (fabsf(k.at.lat) > 3000) k.at.lat = lat; }
    m.before = vel;
}
