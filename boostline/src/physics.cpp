// The only file that touches RocketSim (MIT, third_party/RocketSim).
#include "physics.h"
#include "arena_mesh.h"
#include "../third_party/RocketSim/src/RocketSim.h"
#include "../third_party/RocketSim/src/Sim/Arena/Arena.h"

namespace rs = RocketSim;
namespace {
rs::Arena* arena = nullptr;
rs::Car* cars[MAX_CARS];
int numCars = 0, blueCars = 0, scored = -1;
bool freeBoost = false;
uint8_t bodyOf[MAX_CARS], demoMask = 0;
bool wasJumping[MAX_CARS], wasDemoed[MAX_CARS];
uint64_t lastHitTick[MAX_CARS];

V3 v(const rs::Vec& a) { return {a.x, a.y, a.z}; }
const rs::CarConfig& config(int body) {
    return body == 1 ? rs::CAR_CONFIG_DOMINUS : body == 2 ? rs::CAR_CONFIG_PLANK : rs::CAR_CONFIG_OCTANE;
}
}  // namespace

void physics::init() {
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
    arena = rs::Arena::Create(rs::GameMode::SOCCAR, cfg, TICK_HZ);
    arena->SetGoalScoreCallback([](rs::Arena*, rs::Team t, void*) { scored = int(t); }, nullptr);
    arena->SetCarBumpCallback([](rs::Arena*, rs::Car*, rs::Car* victim, bool demo, void*) {
        if (demo) for (int i = 0; i < numCars; i++) if (cars[i] == victim) demoMask |= 1 << i;
    }, nullptr);
}

void physics::newMatch(int blue, int orange, const uint8_t* bodies, float dz) {
    // Building an arena is slow on a TV, so one is kept and only the cars change
    for (int i = 0; i < numCars; i++) arena->RemoveCar(cars[i]->id);
    numCars = blue + orange;
    blueCars = blue;
    for (int i = 0; i < numCars; i++) {
        bodyOf[i] = bodies[i];
        rs::CarConfig c = config(bodies[i]);
        if (i == 0) c.dodgeDeadzone = dz;
        cars[i] = arena->AddCar(i < blue ? rs::Team::BLUE : rs::Team::ORANGE, c);
        wasJumping[i] = wasDemoed[i] = false;
        lastHitTick[i] = 0;
    }
    kickoff();
}

void physics::kickoff() {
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
    }
    o.pads = 0;
    const auto& pads = arena->GetBoostPads();
    for (size_t i = 0; i < pads.size(); i++)
        if (pads[i]->_internalState.isActive) o.pads |= 1ull << i;
}

void physics::tick(const CarInput* in, Snapshot& o, TickEvents& ev) {
    ev = TickEvents();
    V3 before = v(arena->ball->GetState().vel);
    float boostBefore[MAX_CARS];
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
        if (freeBoost && i == 0) cars[i]->_internalState.boost = 100;
        boostBefore[i] = cars[i]->_internalState.boost;
    }
    demoMask = 0;
    arena->Step(1);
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
        if (gain > 0.5f && !s.isDemoed && !wasDemoed[i]) (gain > 12.5f ? ev.padBig : ev.padSmall) |= 1 << i;
        wasDemoed[i] = s.isDemoed;
    }
    if (touched) ev.ballHit = dv; else if (dv > 120) ev.ballBounce = dv;
    ev.demoed = demoMask;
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
void testPlaceCar() {
    rs::CarState s;
    s.pos = {0, -3000, 17};
    s.rotMat = rs::Angle(float(M_PI) / 2, 0, 0).ToRotMat();
    cars[0]->SetState(s);
}
#endif
