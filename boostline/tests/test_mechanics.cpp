// Handling against published Rocket League measurements, then every mechanic, driven by controller input alone.
#include "../src/bot.h"
#include "../src/foresight.h"
#include <cstdio>
#include <initializer_list>
static int fails = 0;
#define CHECK(c, ...) do { bool ok = (c); if (!ok) fails++; printf(ok ? "ok    " : "FAIL  "); printf(__VA_ARGS__); puts(""); } while (0)
void testBoost(int i, float boost);
void testTouch(int team);  // as if that team had touched the ball last
void testPower(int i, bool aura, bool overload, float boomer, float reboot);
void testDanger(int by);
void testSetCar(int i, V3 pos, V3 vel, float yaw, float pitch, float roll);
void testHold(float speed);
void testLift(float z, float up);
void testEmpty();
void testDrive(V3 pos, V3 vel, float yaw, float pitch, float roll);  // as testSetCar, but keeps the boost it has
static Snapshot s;
static TickEvents ev;
static CarInput in[MAX_CARS];
static const CarView& me = s.cars[0];
static const float PI = float(M_PI);
static uint8_t resets, waves;
static int pinches;
static void run(int n) { for (int i = 0; i < n; i++) { physics::tick(in, s, ev); resets |= ev.reset; waves |= ev.waved; pinches += ev.pinch == 0; } }
static void put(V3 pos, V3 vel = {}, float yaw = 0, float pitch = 0, float roll = 0) {
    physics::placeBall({3000, 4200, 1800}, {});
    testSetCar(0, pos, vel, yaw, pitch, roll);
    in[0] = CarInput();
    resets = waves = 0;
}
static void onFloor(float speed, V3 at = {-2500, 0, 17}) {
    put(at);
    run(40);
    physics::placeBall({3000, 4200, 1800}, {});
    if (speed) testSetCar(0, {at.x, at.y, me.pos.z}, {speed, 0, 0}, 0, 0, 0);
}
static void near(const char* what, float got, float want, float pct = 1.5f) {
    float off = 100 * (got / want - 1);
    CHECK(fabsf(off) <= pct, "%-26s %9.3f, Rocket League %9.3f (%+.2f%%)", what, got, want, off);
}
static void jump(int hold = 3, int gap = 4) { in[0].jump = true; run(hold); in[0].jump = false; run(gap); }

static void handling() {
    static const float TURN[][2] = {{500, 3.98f}, {1000, 2.35f}, {1500, 1.38f}, {1750, 1.10f}, {2300, .88f}};
    for (auto& t : TURN) {
        onFloor(t[0], {0, 0, 17});
        in[0].steer = 1;
        in[0].throttle = t[0] < 1400 ? .2f : 1;
        float turned = 0, gone = 0;
        for (int i = 0; i < 400; i++) {
            testHold(t[0]);
            physics::read(s);
            V3 a = me.vel, p = me.pos;
            run(1);
            if (i < 200) continue;
            turned += atan2f(a.x * me.vel.y - a.y * me.vel.x, a.x * me.vel.x + a.y * me.vel.y);
            gone += len(me.pos - p);
        }
        char n[40];
        snprintf(n, sizeof n, "turn at %.0f (1/km)", t[0]);
        near(n, turned / gone * 1000, t[1]);
    }
    auto pull = [](float v, float throttle, bool boost) {
        onFloor(v);
        in[0].throttle = throttle; in[0].boost = boost;
        run(4);
        float a = me.vel.x;
        run(1);
        return V3((me.vel.x - a) * TICK_HZ, a, 0);
    };
    for (float v : {200.f, 700.f, 1200.f}) {
        V3 r = pull(v, 1, false);
        char n[40];
        snprintf(n, sizeof n, "throttle at %.0f", v);
        near(n, r.x, 1600 - 1440 * r.y / 1400);
    }
    near("coasting", pull(1000, 0, false).x, -525);
    near("braking", pull(1500, -1, false).x, -3500);
    near("boost", pull(1500, 1, true).x, 991.667f);
    onFloor(0); in[0].throttle = 1; run(400); near("top speed", len(me.vel), 1410);
    in[0].boost = true; onFloor(0); in[0].throttle = 1; in[0].boost = true; run(330); near("top speed with boost", len(me.vel), 2300);
    onFloor(0); jump(24, 3); float z = me.vel.z; in[0].jump = true; run(1); near("second jump", me.vel.z - z + 650 * TICK_DT, 291.667f);

    // Rotation in the air, read from how far the nose has moved after a few ticks
    static const float SPIN[3] = {12.46f, 9.11f, 38.34f};
    for (int k = 0; k < 3; k++) {
        put({0, 0, 1000}, {0, 0, 300});
        (k == 0 ? in[0].pitch : k == 1 ? in[0].yaw : in[0].roll) = 1;
        Basis a = me.rot;
        testSetCar(0, {0, 0, 1000}, {0, 0, 300}, 0, 0, 0);
        run(1);
        a = me.rot;
        const int N = 12;
        run(N);
        float ang = k < 2 ? acosf(clampf(dot(a.f, me.rot.f), -1, 1)) : acosf(clampf(dot(a.u, me.rot.u), -1, 1));
        // The published model, stepped the same way. Only roll is damped while its key is held.
        float w = SPIN[k] * TICK_DT, want = 0;
        for (int i = 0; i < N; i++) { w = fminf(w + (SPIN[k] - (k == 2 ? 4.794f * w : 0)) * TICK_DT, 5.5f); want += w * TICK_DT; }
        near(k == 0 ? "pitch turned (rad)" : k == 1 ? "yaw turned (rad)" : "roll turned (rad)", ang, want);
    }
    put({0, 0, 1000}, {0, 0, 300}); in[0].boost = true; run(2); float a = me.vel.x; run(20); near("boost in the air", (me.vel.x - a) * 6, 1058.33f);
    put({0, 0, 1000}, {0, 0, 300}); in[0].throttle = 1; run(2); a = me.vel.x; run(20); near("throttle in the air", (me.vel.x - a) * 6, 66.667f);
    static const struct { const char* n; float p, y, v, want, grow; } DODGE[] = {
        {"front flip", -1, 0, 1000, 500, 0}, {"back flip", 1, 0, 0, 533.33f, 1.5f}, {"side flip", 0, 1, 0, 500, .9f}, {"side flip at 1000", 0, 1, 1000, 500, .9f}, {"back flip at 1000", 1, 0, 1000, 533.33f, 1.5f}};
    for (auto& d : DODGE) {
        onFloor(d.v);
        jump(3, 6);
        V3 b = me.vel;
        in[0].jump = true; in[0].pitch = d.p; in[0].yaw = d.y;
        run(1);
        near(d.n, len(flat(me.vel - b)), d.want * (1 + d.grow * len(flat(b)) / 2300));
    }
}

static void mechanics() {
    // Wave dash: hop, lean back against the dash, then dodge just as the wheels come down
    static const char* WAY[8] = {"forward", "forward right", "right", "back right", "back", "back left", "left", "forward left"};
    for (int k = 0; k < 8; k++) {
        float t = k * PI / 4, fx = cosf(t), fy = sinf(t);
        onFloor(0, {0, 0, 17});
        jump(3, 0);
        in[0].pitch = fx * .9f; in[0].roll = -fy * .5f;
        run(k % 4 == 2 ? 14 : 18);
        in[0] = CarInput();
        while (me.vel.z > -150 || me.pos.z > 44) { run(1); if (me.onGround) break; }
        bool air = !me.onGround;
        V3 b = me.vel;
        in[0].jump = true; in[0].pitch = -fx; in[0].yaw = fy;
        run(2);
        in[0] = CarInput();
        in[0].slide = true;  // sideways dashes keep their speed on the slide button, as in Rocket League
        run(40);
        V3 gain = me.vel - b;
        float along = gain.x * fx + gain.y * fy;
        CHECK(air && along > 300 && me.onGround && me.rot.u.z > .95f, "wave dash %-14s +%.0f uu/s, back on its wheels", WAY[k], along);
        CHECK(waves & 1, "it is seen as a wave dash");
    }
    // Flip reset: flip already spent, then all four wheels meet the ball in mid-air
    onFloor(0, {0, 0, 17});
    jump(3, 4); in[0].jump = true; in[0].pitch = -1; run(2); in[0].jump = false; run(10);
    bool spent = !me.canFlip;
    CarView before = me;
    CHECK(spent, "a used flip is gone until the wheels touch something");
    put({0, 0, 1500}, {0, 0, 200}, 0, 0, PI);
    physics::placeBall({0, 0, 1500 + 150}, {0, 0, -100});
    run(60);
    CHECK(resets & 1, "flip reset off the ball is seen");
    in[0].roll = 0; run(170);
    CHECK(!me.onGround && me.canFlip && me.flipLeft == 1, "the flip stays ready with no timer");
    V3 v = me.vel;
    in[0].jump = true; in[0].yaw = 1; run(1);
    CHECK(len(flat(me.vel - v)) > 450, "and works: +%.0f uu/s", len(flat(me.vel - v)));
    // Landing on the floor is not a flip reset
    put({0, 0, 300}); run(150);
    CHECK(!resets && me.onGround, "landing on the floor is not called a flip reset");

    // Speed flip: a diagonal flip cancelled by pulling back, against boosting alone and an ordinary flip
    float dist[3];
    for (int k = 0; k < 3; k++) {
        onFloor(0, {-2900, 0, 17});
        in[0].throttle = 1; in[0].boost = true;
        run(66);
        int used = 66;
        if (k) {
            if (k == 2) { in[0].steer = -.35f; run(6); in[0].steer = 0; }
            jump(6, 3);
            in[0].jump = true; in[0].pitch = -1; in[0].yaw = k == 2 ? .6f : 0;
            run(1);
            in[0].jump = false; in[0].yaw = 0; in[0].pitch = k == 2 ? 1 : 0;
            run(78);
            in[0].pitch = 0;
            used += k == 2 ? 94 : 88;
        }
        run(200 - used);
        dist[k] = me.pos.x + 2900;
    }
    CHECK(dist[2] > dist[0] + 200 && dist[2] > dist[1] + 200 && me.rot.f.x > .95f && len(me.vel) > 2290,
          "speed flip covers %.0f uu in 1.67 s (boost alone %.0f, plain flip %.0f)", dist[2], dist[0], dist[1]);
    // Half flip: back flip, cancel, air roll upright, now facing the other way
    onFloor(0, {0, 0, 17});
    in[0].throttle = -1; run(60);
    jump(3, 3);
    in[0].jump = true; in[0].pitch = 1; run(1);
    in[0].jump = false; run(28);
    in[0].pitch = -1; run(20);
    in[0].roll = 1; run(45);
    in[0] = CarInput(); run(60);
    CHECK(me.onGround && me.rot.f.x < -.8f && me.rot.u.z > .95f, "half flip turns the car round (facing %.2f, speed %.0f)", me.rot.f.x, len(me.vel));
    // Stall: opposite yaw and roll cancel the dodge but not the hang time
    put({0, 0, 900}, {500, 0, 100});
    in[0].jump = true; in[0].yaw = 1; in[0].roll = -1; v = {}; run(1);
    CHECK(fabsf(me.vel.y) < 5 && !me.canFlip, "stall spends the flip with no sideways push");
    // Air roll both ways
    for (float r : {-1.f, 1.f}) { put({0, 0, 900}, {0, 0, 300}); in[0].roll = r; run(20); CHECK(fabsf(me.rot.r.z) > .3f, "air roll %s", r < 0 ? "left" : "right"); }
    // Double jump beats a single one
    float top[2] = {};
    for (int k = 0; k < 2; k++) { onFloor(0); in[0].jump = true; run(24); in[0].jump = false; run(2); in[0].jump = k; for (int i = 0; i < 150; i++) { run(1); top[k] = fmaxf(top[k], me.pos.z); } }
    CHECK(top[1] > top[0] + 150, "double jump reaches %.0f, single %.0f", top[1], top[0]);
    // Powerslide: tighter than steering, with sideways slip
    float yaw[2], slip[2];
    for (int k = 0; k < 2; k++) { onFloor(1200); in[0].steer = 1; in[0].throttle = 1; in[0].slide = k; run(70); yaw[k] = fabsf(atan2f(me.rot.f.y, me.rot.f.x)); slip[k] = fabsf(dot(me.vel, me.rot.r)); }
    CHECK(yaw[1] > yaw[0] * 1.2f && slip[1] > slip[0] * 3, "powerslide turns %.0f degrees where steering turns %.0f", yaw[1] * 180 / PI, yaw[0] * 180 / PI);
    // Ceiling shot: driving off the ceiling keeps the flip for as long as the fall lasts
    put({0, 0, field::H - 17}, {1200, 0, 0}, 0, 0, PI); in[0].throttle = 1; run(2);
    bool stuck = me.onGround;
    in[0].throttle = 0; in[0].jump = false; in[0].roll = 1; run(200);
   CHECK(stuck && !me.onGround && me.canFlip && me.flipLeft == 1, "ceiling drop keeps the flip after %.1f s", 200 / 120.f);
    // Wall jump and air dribble start
    put({field::X - 17, 0, 700}, {0, 1000, 0}, PI / 2, 0, PI / 2); in[0].throttle = 1; run(20);
    bool wall = me.onGround;
    jump(10, 10);
   CHECK(wall && !me.onGround && me.vel.x < -200 && me.canFlip, "jumping off a wall, flip ready");
    // Fast aerial: jump, boost, jump again, nose up
    onFloor(0); in[0].jump = in[0].boost = true; in[0].pitch = 1; run(24); in[0].jump = false; run(2); in[0].jump = true; in[0].pitch = 0; run(1); in[0].jump = false; in[0].pitch = .4f; run(60);
    CHECK(me.pos.z > 420, "fast aerial reaches %.0f within 0.75 s", me.pos.z);
    // Roof landing: a jump press rights the car
    put({0, 0, 60}, {}, 0, 0, PI); run(90); in[0].jump = true; run(5); in[0].jump = false; run(200);
    CHECK(me.rot.u.z > .95f, "a car on its roof rights itself");
    // Inside a goal: up the back wall, round onto the roof and out over the line. As in Rocket League,
    // a car holds on upside down only for a while, so the wheels may let go on the way out
    using namespace field;
    put({200, Y + 100, 17}, {0, 1000, 0}, PI / 2); in[0].throttle = 1; in[0].boost = true;
    run(1);
    int off = 0, n = 0;
    float highest = 0;
    for (; n < 360 && me.pos.y > Y - 20; n++) { run(1); if (n > 5 && (me.pos.y > Y + 500 || highest < 700)) off += !me.onGround; highest = fmaxf(highest, me.pos.z); }
    CHECK(n < 360 && off == 0 && me.pos.z > GOAL_Z - 160, "drives up the back of a goal, along its roof (z %.0f) and out in %.1f s", highest, n / 120.f);
    // The squishy save: jump off the goal's roof and flip into a ball that is about to cross the line
    bool saved = false, scored = false;
    put({0, Y + 100, 17}, {0, 1000, 0}, PI / 2); in[0].throttle = 1; in[0].boost = true;
    for (int i = 0; i < 360 && !(me.pos.z > GOAL_Z - 40 && me.pos.y < Y + 330); i++) run(1);
    physics::placeBall({0, Y - 560, GOAL_Z - 330}, {0, 1000, 180});
    in[0].jump = true; run(10); in[0].jump = false; run(4);
    in[0].pitch = -1; in[0].jump = true; run(2); in[0].jump = false; in[0].pitch = 0;
    for (int i = 0; i < 100; i++) { run(1); scored |= ev.goalFor >= 0; saved |= ev.lastTouch == 0 && s.ballVel.y < 0; }
    CHECK(saved && !scored, "squishy save: off the goal's roof and into the ball, which leaves at %.0f uu/s", s.ballVel.y);
    // Up a side wall of the goal
    put({500, Y + 420, 17}, {900, 0, 0}, 0); in[0].throttle = 1; in[0].boost = true;
    off = 0; highest = 0;
    for (int i = 0; i < 130; i++) { run(1); if (i > 5) off += !me.onGround; highest = fmaxf(highest, me.pos.z); }
    CHECK(off == 0 && highest > GOAL_Z - 30, "drives up the side of a goal and onto its roof (z %.0f)", highest);
    // The flip timer: 1.25 s in Rocket League, 1.5 s longer here
    auto late = [&](float wait) {
        put({0, 0, 17}); run(20); jump(3, 3);
        testLift(1700, 750);
        run(int(wait * 120));
        in[0].pitch = -1; in[0].jump = true; run(3); in[0].jump = false; run(12);
        return me.vel.x;
    };
    const float early = late(2.5f), gone = late(2.9f);
    CHECK(early > 400 && gone < 60, "a flip still works 2.5 s after the jump (%+.0f uu/s) and not after 2.9 s (%+.0f)", early, gone);
    // Boost: 200 at most, 100 from a big pad, a full tank from the one on the ceiling above it
    physics::kickoff();
    put({physics::padPos(0).x, -600, 17}, {0, 1200, 0}, PI / 2); run(1);
    in[0].throttle = 1; run(100);
    const float low = me.boost;
    CHECK(low > 190, "a big pad on top of 100 gives %.0f", low);
    do { physics::kickoff(); run(1); } while (me.keeper);  // it can start in its own box
    CHECK(fabsf(me.boost - 33.33f) < 1, "a kickoff starts with %.0f", me.boost);
    testLift(1200, 300); in[0] = CarInput(); in[0].boost = true; run(140);  // away from every pad
    const float empty = me.boost;
    V3 roof; for (int i = CEILING_PADS; i < NUM_PADS; i++) { roof = physics::padPos(i); if (roof.z > 2000 && roof.x < 0 && roof.y > 1000) break; }
    testDrive({roof.x, roof.y - 500, H - 17}, {0, 1200, 0}, PI / 2, 0, PI); in[0] = CarInput(); in[0].throttle = 1; run(80);
    CHECK(empty < 1 && me.boost == MAX_BOOST, "a ceiling pad fills an empty tank to %.0f", me.boost);
    int small = 0;
    while (physics::padBig(small) || fabsf(physics::padPos(small).x) > 500 || physics::padPos(small).y < 0) small++;
    const V3 pad = physics::padPos(small);
    testDrive({pad.x, pad.y - 250, 17}, {0, 900, 0}, PI / 2, 0, 0); in[0] = CarInput();
    testLift(17, 0); testEmpty();
    run(1); const float had = me.boost; run(40);
    CHECK(fabsf(me.boost - had - 36) < 3, "a small pad gives %.0f", me.boost - had);
    // The one halfway up a side wall, from below and from the side
    for (int way = 0; way < 2; way++) {
        const V3 on = physics::padPos(WALL_PADS + 1);
        physics::kickoff();
        testDrive(way ? V3(field::X - 17, on.y - 500, on.z + 120) : V3(field::X - 17, on.y, on.z - 400), way ? V3(0, 1100, 0) : V3(0, 0, 1100), way ? PI / 2 : 0, way ? 0 : PI / 2, way ? PI / 2 : 0);
        in[0] = CarInput(); testEmpty(); run(1);
        const float before = me.boost; run(60);
        CHECK(before < 1 && me.boost > 99 && me.boost < 110, "a pad on the side wall gives %.0f %s", me.boost, way ? "to a car that drives along it" : "to a car on its way up");
    }
    // Nobody stands on one at a kickoff
    float near = 9999;
    for (int k = 0; k < 40; k++) { physics::kickoff(); run(1); for (int i = 0; i < s.numCars; i++) for (int j = 0; j < WALL_PADS; j++) near = fminf(near, len(s.cars[i].pos - physics::padPos(j)) - (physics::padBig(j) ? 208 : 144)); }
    CHECK(near > 60, "no car starts on a boost pad (%.0f uu to spare)", near);
    // Demolition, and who did it
    uint8_t b[2] = {0, 0};
    physics::newMatch(1, 1, b, .5f);
    put({-1500, 0, 17}, {2300, 0, 0}); testSetCar(1, {0, 0, 17}, {}, PI / 2, 0, 0);
    in[0].throttle = 1; in[0].boost = true;
    int by = -1;
    for (int i = 0; i < 120; i++) { run(1); if (ev.demoed & 2) by = ev.demoBy[1]; }
    CHECK(by == 0, "a supersonic hit demolishes, and the attacker is known");
    // Light walls: boosting at supersonic speed leaves one behind
    auto lay = [&](float speed) {  // car 0 drives along X, leaving a wall across x = 0
        physics::kickoff();
        put({-900, 0, 17}, {speed, 0, 0}); testSetCar(1, {0, -2500, 17}, {}, PI / 2, 0, 0);
        in[1] = CarInput(); in[0].throttle = 1; in[0].boost = true; run(90); in[0].boost = false;
    };
    auto cross = [&](int wait) {  // then car 1 drives across it. Returns whether the wall got it
        run(wait);
        testSetCar(1, {0, -500, 17}, {0, 1400, 0}, PI / 2, 0, 0);
        in[1].throttle = 1;
        int hit = 0;
        for (int i = 0; i < 80; i++) { run(1); if (ev.walled & 2) hit = 1 + ev.demoBy[1]; }
        return hit;
    };
    lay(2300);
    const int first = cross(0);
    CHECK(first == 1, "a light wall demolishes an opponent and names its owner");
    lay(2300);
    const int after = cross(480);
    CHECK(!after, "the wall is gone after four seconds");
    lay(2300);
    CHECK(physics::wall(0).lit && !physics::wall(0).falling, "it stands until somebody runs into it");
    cross(0);
    CHECK(!physics::wall(0).lit && !physics::wall(0).broken == !physics::wall(0).falling, "and then all of it falls apart");
    {   // Its length, as posts. Overloaded, a third of that
        int posts[2];
        for (int k = 0; k < 2; k++) {
            physics::kickoff();
            for (int i = 0; i < 700; i++) {
                if (i % 200 == 0) { testSetCar(0, {0, -4000, 1000}, {0, 2300, 0}, PI / 2, 0, 0); testPower(0, false, k, 0, 0); }
                testBoost(0, 150); in[0] = CarInput(); in[0].boost = true; run(1);
            }
            posts[k] = __builtin_popcountll(physics::wall(0).lit & ((1ull << LightWall::N) - 2));
        }
        testPower(0, false, false, 0, 0);
        CHECK(posts[0] > 50 && posts[1] <= LightWall::SHORT && posts[1] > LightWall::SHORT / 2, "an overload makes it a third as long (%d posts instead of %d)", posts[1], posts[0]);
    }
    lay(1200);
    const int slow = cross(0);
    CHECK(!slow, "boosting below supersonic speed leaves nothing to hit");
    lay(2300);
    testSetCar(1, {0, -2500, 17}, {}, PI / 2, 0, 0);
    testSetCar(0, {0, -500, 17}, {0, 1400, 0}, PI / 2, 0, 0); in[0].boost = false; run(80);
    CHECK(!me.demoed && me.pos.y > 300, "its owner drives through it");
    physics::newMatch(2, 0, b, .5f);
    lay(2300);
    const int mate = cross(0);
    CHECK(!mate && !s.cars[1].demoed && !physics::wall(0).lit, "a team-mate bounces off it and breaks it too (at y %.0f)", s.cars[1].pos.y);
}
void testMagnet(bool on);
void testRed(bool on);
void testPinch(bool on);
void testSpent();
static void assists() {
    // How often a flip reset and a pinch come off with the help and without, in the same 400 tries
    auto r = [] { return rand() / float(RAND_MAX) * 2 - 1; };
    float resetRate[2], pinchRate[2];
    for (int on = 0; on < 2; on++) {
        testMagnet(on); testPinch(on);
        int got = 0;
        pinches = 0;
        srand(7);
        for (int k = 0; k < 400; k++) {
            const float off = r() * 40, off2 = r() * 40, up = 260 + 300 * fabsf(r()), tilt = r() * .3f;
            put({0, 0, 1200}, {0, 0, up}, 0, r() * .3f, PI + tilt); testSpent();
            physics::placeBall({off, off2, 1440}, {0, 0, 200});
            for (int i = 0; i < 100; i++) {
                run(1);
                if (resets & 1) { got++; break; }
            }
        }
        resetRate[on] = got / 4.f;
        pinches = 0;
        srand(7);
        const V3 n(-field::END_S, -field::END_C, 0), side(field::END_C, -field::END_S, 0);
        for (int k = 0; k < 1200; k++) {
            const float a = r() * PI, rad = 50 + 50 * r(), sp = 1650 + 450 * r();
            const V3 ball = V3(1500, field::Y - field::END_TAN * (1500 - field::BEND), 900) + n * (113 + 20 * r());
            put(ball + n * 260 + side * (cosf(a) * rad) + V3(0, 0, sinf(a) * rad), n * -sp, atan2f(field::END_C, field::END_S), r() * .3f, r());
            physics::placeBall(ball, {});
            run(70);
        }
        pinchRate[on] = pinches / 12.f;
    }
    testMagnet(true); testPinch(true);
    CHECK(resetRate[1] > resetRate[0] && resetRate[1] < 90, "flip resets come off in %.0f%% of rough tries, %.0f%% without help", resetRate[1], resetRate[0]);
    CHECK(pinchRate[1] > 95 && pinchRate[0] < 5, "pinches in %.1f%%, %.1f%% without help", pinchRate[1], pinchRate[0]);
}
static void marker() {
    // Where the ball is said to hit next, against where it does
    auto r = [] { return rand() / float(RAND_MAX) * 2 - 1; };
    srand(3);
    float worst = 0, late = 0; int none = 0, checked = 0;
    for (int k = 0; k < 300; k++) {
        put({0, 6000, 17}); testSetCar(0, {0, -7500, 17}, {}, 0, 0, 0);
        physics::placeBall({r() * 2800, r() * 5000, 1100 + r() * 850}, norm(V3(r(), r(), r())) * (1800 + 1700 * fabsf(r()))); run(1);
        V3 at, n; float t;
        if (!physics::nextBounce(at, n, t)) { none++; continue; }
        if (t < .1f) continue;
        for (int i = 0; i < 700; i++) {
            const V3 was = s.ballVel; run(1);
            if (len(s.ballVel - was - V3(0, 0, -650 * TICK_DT)) < 25 && ev.bumper < 0) continue;
            const V3 off = s.ballPos - at;  // a bumper works at a distance, so only sideways counts
            worst = fmaxf(worst, ev.bumper < 0 ? len(off - n * 91) : len(off - n * dot(off, n))); late = fmaxf(late, fabsf((i + 1) * TICK_DT - t)); checked++;
            break;
        }
    }
    CHECK(checked > 250 && !none && worst < 90 && late < .05f, "the marker is within %.0f uu and %.2f s of the next bounce, over %d shots", worst, late, checked);
}
static void extras() {
    // A full flip and a jump are not wave dashes
    onFloor(1000, {0, 0, 17}); jump(3, 8); in[0].jump = true; in[0].pitch = -1; run(3); in[0] = CarInput(); run(200);
    CHECK(!waves && me.onGround, "a full front flip is not a wave dash");
    onFloor(1000, {0, 0, 17}); jump(3, 200);
    CHECK(!waves, "neither is landing from a jump");
    // Powersliding fills the tank, slowly at first
    auto slide = [](bool held, bool boost, float steer) {
        onFloor(1400, {-900, 1100, 17}); testEmpty();
        in[0].slide = held; in[0].boost = boost; in[0].steer = steer; in[0].throttle = 1;
        run(60); const float half = me.boost; bool pad = false;
        for (int i = 0; i < 60; i++) { run(1); pad |= (ev.padSmall | ev.padBig) & 1; }
        if (!boost) CHECK(me.drifts == (held && steer != 0), "and it shows that it recharges exactly while it does");
        printf("      after half a second %.1f, after one %.1f\n", half, me.boost);
        CHECK(!pad, "and it does not sound like a boost pad");
        return me.boost;
    };
    const float got = slide(true, false, 1);
    CHECK(got > 5 && got < 45, "one second of powersliding brings %.1f boost", got);
    CHECK(slide(true, false, 0) < .5f, "holding the button in a straight line brings none");
    CHECK(slide(false, false, 1) < .5f, "nor does turning without it");
    CHECK(slide(true, true, 1) < got, "nor does it pay for boosting");
}
// The coloured shots, and the pinball side of the arena
static void pinball() {
    using namespace arcade;
    using namespace field;
    // Shots: a flip into the ball with the nose, one that meets it with the tail, and a jump off it with the belly
    auto shot = [](HitKind want, const char* name, float yaw, float pitch, V3 at, V3 vel, V3 ball, float stick, int wait = 0) {
        put(at, vel, yaw, pitch, 0);
        physics::placeBall(ball, {});
        HitKind got = HIT_PLAIN;
        in[0] = CarInput(); run(wait); in[0].jump = true; in[0].pitch = stick; run(1);
        if (ev.lastTouch == 0) got = ev.hit;
        for (int i = 0; i < 45; i++) { in[0].jump = false; run(1); if (ev.lastTouch == 0 && ev.hit) got = ev.hit; }
        CHECK(got == want, "%s: kind %d, the ball leaves at %.0f uu/s", name, got, len(s.ballVel));
    };
    shot(HIT_RED, "a front flip into the ball is a red shot", 0, 0, {0, 0, 1000}, {900, 0, 0}, {330, 0, 1010}, -1);
    shot(HIT_GOLD, "a back flip into it a gold one", PI, 0, {0, 0, 1000}, {900, 0, 0}, {330, 0, 1010}, 1);
    shot(HIT_PURPLE, "a jump off it a purple one", 0, 0, {0, 0, 1140}, {0, 0, -250}, {0, 0, 1000}, 0, 11);
    put({0, 0, 17}, {1200, 0, 0}); physics::placeBall({500, 0, 93}, {}); in[0].throttle = 1;
    int kinds = 0; for (int i = 0; i < 60; i++) { run(1); kinds += ev.hit != HIT_PLAIN; }
    CHECK(!kinds && s.ballVel.x > 800, "driving into it has no colour");
    {   // Two of a team hit it at once from either side: 20% faster, and bent by 30% towards the nearest corner of the goal
        const uint8_t body[4] = {}; int found = 0, fair = 0, early = 0; float share = 9, least = 9e9f, alone = 0;
        for (int k = 0; k < 24; k++) {
            const bool foes = k >= 20; const int other = foes ? 2 : 1, late = k % 4 * 6; const float a = .75f + .1f * (k % 3), x = -900 + 90.f * k;
            physics::newMatch(2, 2, body, .5f, 0); testSetCar(2, {-3000, 6000, 17}, {}, 0, 0, 0); testSetCar(3, {3000, 6000, 17}, {}, 0, 0, 0); testSetCar(1, {3000, -6000, 17}, {}, 0, 0, 0);
            const V3 ball(x, 2500, 93); physics::placeBall(ball, {}); for (CarInput& i : in) i = CarInput();
            auto from = [&](int car, float s0, float more) { const V3 d(sinf(a) * -s0, cosf(a), 0); testSetCar(car, ball - d * (500 + more) - V3(0, 0, 76), d * 1500, atan2f(d.y, d.x), 0, 0); in[car].throttle = 1; };
            from(0, 1, 0); from(other, -1, 1500 * late / 120.f);
            V3 was; bool got = false;
            for (int t = 0; t < 70; t++) {
                was = s.ballVel; run(1);
                if (ev.hit != HIT_TEAM) continue;
                got = true; const V3 n = norm(was), g = norm(s.ballVel);
                least = fminf(least, len(s.ballVel));
                float near = -1, then = 0; for (float cx : {-1.f, 1.f}) for (float z : {150.f, GOAL_Z - 160}) { V3 to = V3(cx * (GOAL_X - 170), Y + 60, z) - s.ballPos; const float T = len(to) / len(s.ballVel); to.z += 325 * T * T; to = norm(to); if (dot(to, n) > near) { near = dot(to, n); then = dot(to, g); } }
                if (!late) share = fminf(share, 1 - acosf(fminf(then, 1)) / acosf(fminf(near, 1)));
                early += ev.partner < 0 || ev.lastTouch < 0 || ev.partner == ev.lastTouch;
            }
            if (foes) { fair += !got; alone = fmaxf(alone, len(s.ballVel)); } else if (late <= 12) found += got; else early += got;
        }
        CHECK(found == 15 && fair == 4 && !early && least > 2600 && fabsf(share - .3f) < .03f, "two team-mates at once make a team pinch (%d of 15, opponents never %d of 4, too late never %d): at least %.0f uu/s, bent by %.0f%%", found, fair, early, least, share * 100);
        physics::newMatch(1, 1, body, .5f, 0); physics::read(s); for (CarInput& i : in) i = CarInput();
    }
    // A flip reset: 30% more power until the flip is over or the wheels are down
    auto reset = [] { put({0, 0, 1200}, {0, 0, 400}, 0, 0, PI); testSpent(); physics::placeBall({0, 0, 1420}, {0, 0, 200}); for (int i = 0; i < 60 && !me.aura; i++) run(1); return me.aura; };
    CHECK(reset(), "a flip reset charges the car");
    run(30);
    in[0].pitch = -1; in[0].jump = true; run(2); in[0].jump = false; run(20);
    const bool during = me.aura; physics::placeBall({3000, 4200, 1800}, {}); run(90);
    CHECK(during && !me.aura, "the charge lasts through the flip it brings, and no longer");
    reset(); run(20); testDrive({0, -2000, 60}, {0, 0, -300}, 0, 0, 0); run(40);
    CHECK(!me.aura, "or until the car lands");
    // Bumpers: 20% faster, or just fast enough, onto one of three targets, for the end that the last team to touch it attacks
    float worst = 0, slowest = 9, fastest = 0; int hits = 0, bad = 0, tries = 0, team = 0, at3[3] = {}, fifth = 0;
    for (int b = 0; b < WALL_BUMPERS; b++) for (float vy : {-1500.f, -400.f, 400.f, 1500.f}) for (float vx : {900.f, 1700.f, 2600.f}) {
        const V3 at = bumperPos(b); const float s0 = at.x > 0 ? 1.f : -1.f, T = 700 / vx;
        const float startY = at.y - vy * T;
        if (fabsf(startY) + fabsf(at.x) - 900 > CORNER - 300 || fabsf(startY) > Y - 300) continue;  // no room for this one
        put({0, 0, 17}); testSetCar(0, {0, 6000, 17}, {}, 0, 0, 0); testTouch(team ^= 1); run(1);
        const int aim = s.bumpers.aim[b]; at3[aim]++;
        physics::placeBall({at.x - s0 * 900, startY, at.z + 325 * T * T - 100 * T}, {s0 * vx, vy, 100});
        bool on = false; tries++;
        for (int i = 0; i < 480; i++) {
            const float speed = len(s.ballVel); run(1);
            if (ev.bumper == b) { on = true; hits++; const float k = len(s.ballVel) / speed; slowest = fminf(slowest, k); fastest = fmaxf(fastest, k); fifth += k < 1.21f; }
            else if (on && ev.ballBounce > 60) {
                const V3 miss = s.ballPos - targetPos(s.ballPos.y < 0, aim) - targetNormal(s.ballPos.y < 0, aim) * BALL_R;
                if (len(miss) > 200) printf("bumper %d at %.0f %.0f %.0f, aim %d, met %.0f %.0f %.0f\n", b, at.x, at.y, at.z, aim, s.ballPos.x, s.ballPos.y, s.ballPos.z);
                worst = fmaxf(worst, len(miss));
                bad += (s.ballPos.y < 0) != team; break;
            }
        }
    }
    CHECK(hits == tries && !bad && worst < 300, "%d of %d balls off a bumper meet the target it aims at within %.0f of its middle", hits, tries, worst);
    CHECK(slowest > 1.15f && slowest < 1.22f && at3[1] > at3[0] && at3[1] > at3[2] && at3[0] && at3[2], "a bumper makes a ball %.0f%% faster, %d of %d times, and the slowest %.1f times (%d %d %d at each target)", slowest * 100 - 100, fifth, hits, fastest, at3[0], at3[1], at3[2]);
    // They reach an eighth past their rim, and up to a ball's height above them without a touch, those on the floor a fifth of that
    int right = 0, asked = 0;
    for (int b = 0; b < BUMPERS; b++) for (float past : {.5f, 1.1f, 1.16f}) for (float gap : {20.f, 45.f, 172.f, 195.f}) for (int way = 0; way < 4; way++) {
        const V3 n = bumperNormal(b), y = fabsf(n.z) > .5f ? V3(0, 1, 0) : norm(cross(V3(0, 0, 1), n)), z = cross(n, y);
        const V3 p = bumperPos(b) + (y * cosf(way * PI / 2) + z * sinf(way * PI / 2)) * (BUMPER_R * BUMPER_RIM * bumperSize(b) * past) + n * (bumperRise(b) + BALL_R + gap);
        physics::kickoff(); put({0, 0, 17}); physics::placeBall({0, 0, 1300}, {}); run(13);  // time for the last one to be ready again
        physics::placeBall(p, {}); run(1);
        asked++; right += (ev.bumper == b) == (past < 1.12f && gap < (b < WALL_BUMPERS ? 180 : 36));
    }
    CHECK(right == asked, "bumpers work up to an eighth past their rim and a ball's height above them (%d of %d)", right, asked);
    {   // A hit makes one a fifth smaller, for a quarter of a minute. It still works
        physics::kickoff(); put({0, 0, 17});
        const V3 n = bumperNormal(0), edge = bumperPos(0) + cross(n, V3(0, 0, 1)) * (BUMPER_R * BUMPER_RIM * bumperSize(0)) + n * 130;
        auto hit = [&](V3 p) { physics::placeBall({0, 0, 1300}, {}); run(13); physics::placeBall(p, {}); run(1); const bool on = ev.bumper == 0; physics::placeBall({0, 0, 1300}, {}); return on; };
        const bool first = hit(edge); run(60); const float small = bumperSize(0, s.bumpers.rest[0]) / bumperSize(0);
        const bool less = !hit(edge), still = hit(bumperPos(0) + n * 130); int t = 0;
        while (s.bumpers.rest[0] > 0 && t < 3000) { physics::placeBall({0, 0, 1300}, {}); run(1); t++; }
        CHECK(first && less && still && fabsf(small - .8f) < .01f && fabsf(t / 120.f - TIRED_TIME) < .4f && hit(edge), "a bumper that is hit shrinks to %.0f%% and is itself again after %.1f s", small * 100, t / 120.f);
        physics::kickoff();
    }
    // Floor bumpers: up to one ball short of the ceiling, with a little of the way it was going
    float low = 9999, top = 0, keep = 0; int lifts = 0, sent = 0;
    for (int b = WALL_BUMPERS; b < BUMPERS; b++) for (int way = 0; way < 4; way++) for (float v0 : {300.f, 1200.f, 2500.f}) for (float h : {0.f, 700.f}) {
        const V3 at = bumperPos(b), d(cosf(way * PI / 2 + .3f), sinf(way * PI / 2 + .3f), 0);
        const float T = h > 0 ? sqrtf(2 * h / 650) : .5f;
        const V3 from = at - d * (v0 * T + (h > 0 ? 0 : 300)) + V3(0, 0, 93 + h);
        if (fabsf(from.x) > halfWidth(from.y) - 200 || fabsf(from.y) > Y - 300 || fabsf(from.x) + fabsf(from.y) > CORNER - 300) continue;  // no room for this one
        sent++;
        const int side = sent & 1; testTouch(side);
        physics::placeBall(from, d * v0);
        testSetCar(0, {0, 6000, 17}, {}, 0, 0, 0);
        if (s.numCars > 1) testSetCar(1, {600, 6000, 17}, {}, 0, 0, 0);  // wherever the kickoff put it, it can be in the way
        bool on = false, walled = false; float peak = 0;
        for (int i = 0; i < 600; i++) {
            const V3 was = s.ballVel; run(1);
            if (ev.bumper == b && !on) { on = true; lifts++; keep = fmaxf(keep, len(flat(s.ballVel) - norm(V3(was.x, fabsf(was.y) * (side ? -1 : 1), 0)) * fmaxf(LIFT_DRIFT, len(flat(was)) * LIFT_KEEP))); }
            if (on) { walled |= ev.ballBounce > 0; peak = fmaxf(peak, s.ballPos.z); if (s.ballVel.z < -50) break; }
        }
        if (walled) continue;  // a fast one can meet a side wall on its way up
        low = fminf(low, peak); top = fmaxf(top, peak);
    }
    CHECK(lifts == sent && sent > 36 && low > LIFT_TOP - 25 && top < LIFT_TOP + 25, "%d of %d balls off a floor bumper turn %.0f to %.0f below the ceiling", lifts, sent, H - BALL_R - top, H - BALL_R - low);
    CHECK(keep < 15, "and keep half of their speed along the floor, towards the right goal (within %.0f uu/s)", keep);
    physics::kickoff(); run(60);
    // Cars pass through all of them
    float slowed = 0;
    for (int b = 0; b < BUMPERS; b++) {
        const V3 at = bumperPos(b); const bool floor = b >= WALL_BUMPERS; const float s0 = at.x > 0 ? 1.f : -1.f;
        const V3 n = bumperNormal(b), go = floor ? V3(0, 1, 0) : V3(-n.y * s0, n.x * s0, 0) * -1, from = floor ? at + V3(0, -600, 17) : at + n * 17 - go * 400;
        physics::placeBall({0, 6000, 1500}, {}); in[0] = CarInput(); in[0].throttle = 1;
        testSetCar(0, from, go * 1400, atan2f(go.y, go.x), 0, floor ? 0 : s0 * PI / 2);
        run(60);
        slowed = fmaxf(slowed, 1400 - len(me.vel));
    }
    CHECK(slowed < 60, "a car drives through every bumper (at most %.0f uu/s slower)", slowed);
    // The ceiling refills boost
    in[0] = CarInput(); physics::placeBall({0, 6000, 93}, {}); testSetCar(0, {1500, 1000, H - 17}, {0, 1400, 0}, PI / 2, 0, PI); in[0].throttle = 1; run(12); testBoost(0, 20); run(120);
    const float roofed = me.boost; const bool stuck = me.onGround && me.pos.z > H - 40;
    in[0].boost = true; run(30); const float burnt = me.boost; in[0] = CarInput();
    CHECK(stuck && roofed > 32 && roofed < 36 && burnt < roofed, "a second on the ceiling gives %.0f boost, unless it is being burnt", roofed - 20);
    // It lets go of a slow car almost at once, and of any car within a few seconds
    float hung[2];
    for (int k = 0; k < 2; k++) {
        testSetCar(0, {1500, 1000, H - 17}, {0, k ? 2000.f : 500.f, 0}, PI / 2, 0, PI); in[0].throttle = 1;
        int n = 0; do { run(1); n++; } while (me.pos.z > H - 60 && n < 600);
        hung[k] = n / 120.f;
    }
    CHECK(hung[0] < .8f && hung[1] > 1.5f && hung[1] < 3, "the ceiling holds a slow car for %.1f s and a fast one for %.1f s", hung[0], hung[1]);
    // The car's own half fills the tank slowly, on the ground and in the air
    float home[3];
    for (int k = 0; k < 3; k++) {
        in[0] = CarInput(); testSetCar(0, {1200, k == 1 ? 3000.f : -3000.f, k == 2 ? 1800.f : 17.f}, {}, 0, 0, 0); run(1); testBoost(0, 20); run(120); home[k] = me.boost - 20;
    }
    CHECK(fabsf(home[0] - HOME_REFILL) < .2f && fabsf(home[1]) < .1f && fabsf(home[2] - HOME_REFILL) < .2f, "a second in its own half gives %.1f boost, in the other %.1f, in the air at home %.1f", home[0], home[1], home[2]);
    // The little sideways push that bots get: only in the air, and only with the boost on. It turns the car's way and never speeds it up
    float moved[3];
    for (int k = 0; k < 3; k++) {
        in[0] = CarInput(); testSetCar(0, {0, 0, k == 2 ? 17.f : 1500.f}, {0, 1400, 0}, PI / 2, 0, 0); testBoost(0, 200); run(2);
        const float x0 = me.vel.x; in[0].boost = k != 1;
        for (int i = 0; i < 60; i++) { physics::nudge(0, {900, 900, 0}); run(1); }
        moved[k] = me.vel.x - x0;
    }
    float ends[2];
    for (int k = 0; k < 2; k++) {
        in[0] = CarInput(); testSetCar(0, {0, 0, 1500}, {900, 900, 0}, PI / 2, 0, 0); testBoost(0, 200); run(2); in[0].boost = true;
        for (int i = 0; i < 50; i++) { if (k) physics::nudge(0, {900, 0, 0}); run(1); }
        ends[k] = len(me.vel);
    }
    const float gain = ends[1] - ends[0];
    CHECK(gain < 1, "and it is no faster for it, even when it pushes along (%.1f uu/s)", gain);
    CHECK(moved[0] > NUDGE_MOST * .4f && moved[0] < NUDGE_MOST / 2 + 1 && fabsf(moved[1]) < 1 && fabsf(moved[2]) < 5, "half a second of boost in the air pushes a bot at most %.0f uu/s sideways, %.0f without boost, %.0f on the ground", moved[0], moved[1], moved[2]);
    // What bots do with the drift button: taps for a tight turn, sliding out of an awkward landing, and wave dashes
    auto steer = [&](float grip, V3 from, V3 vel, float yaw, V3 to, int most, int& ticks, float& speed) {
        testSetCar(0, from, vel, yaw, 0, 0); testBoost(0, 0); run(1);
        Bot b; b.grip = grip; b.gain = 3.2f; b.aimAt = to; b.down = false;
        int waved = 0;
        for (ticks = 0; ticks < most && len(flat(to - me.pos)) > 140; ticks++) { b.out = CarInput(); b.out.throttle = 1; b.act(s, 0); in[0] = b.out; run(1); waved += ev.waved & 1; }
        speed = len(me.vel); in[0] = CarInput();
        return waved;
    };
    float turn[4] = {}, speed, slow;
    int took2;
    for (int k = 0; k < 4; k++)
        for (float v : {800.f, 1400.f, 2000.f}) for (float a : {.6f, 1.1f, 1.7f, 2.6f}) for (float far : {900.f, 1800.f}) {
            steer(float(k), {0, 0, 17}, {0, v, 0}, PI / 2, {sinf(a) * far, cosf(a) * far, 17}, 720, took2, speed);
            turn[k] += took2 / 120.f / 24;
        }
    CHECK(turn[0] < 2 && turn[1] < turn[0] && turn[2] < turn[1] && turn[3] < turn[2] && turn[3] < 1.7f, "bots take a bend in %.2f s, %.2f, %.2f and %.2f from Rookie to Legend", turn[0], turn[1], turn[2], turn[3]);
    const int waved = steer(3, {0, -4000, 300}, {0, 1100, 0}, PI / 2, {0, 4500, 17}, 150, took2, speed), none = steer(0, {0, -4000, 300}, {0, 1100, 0}, PI / 2, {0, 4500, 17}, 150, took2, slow);
    CHECK(waved == 1 && !none && speed > slow + 200, "it lands in a wave dash, %.0f uu/s faster", speed - slow);
    // What the bots think a situation is worth: the same for both teams with the sign turned round, and more near the other goal
    {
        Snapshot now = s; BallPath road; now.numCars = 2; now.cars[0] = now.cars[1] = me;
        now.cars[0].team = 0; now.cars[1].team = 1; now.cars[0].pos = {0, -1000, 17}; now.cars[1].pos = {0, 1000, 17};
        now.cars[0].vel = now.cars[1].vel = {};
        auto worth = [&](float y, float vy, int team) { now.ballPos = {0, y, 93}; now.ballVel = {0, vy, 0}; predictBall(now, road); timeCars(now, road, 3); return foresight::value(now, road, team); };
        const float good = worth(4000, 2000, 0), bad = worth(-4000, -2000, 0), theirs = worth(4000, 2000, 1);
        CHECK(good > .3f && bad < -.3f && fabsf(good + theirs) < .001f, "a ball rolling into the other goal is worth %.2f, into its own %.2f, and %.2f to the others", good, bad, theirs);
    }
    // A Boomer fills it, and the ceiling lets go at once
    in[0] = CarInput(); testSetCar(0, {0, arcade::boomerPos(0).y + 500, H - 17}, {0, -1400, 0}, -PI / 2, 0, PI); in[0].throttle = 1; testBoost(0, 5);
    int took = -1, loose = -1; float filled = 0;
    for (int i = 0; i < 120; i++) { run(1); if (ev.boomer & 1) took = i; if (took >= 0 && i == took + 1) filled = me.boost; if (took >= 0 && loose < 0 && !me.onGround) loose = i - took; if (took >= 0 && i > took + 3 && i < took + 15 && me.onGround) loose = 99; }
    CHECK(took >= 0 && filled > 195 && loose >= 0 && loose <= 3, "a Boomer fills the tank to %.0f and drops the car within %d ticks", filled, loose);
    in[0] = CarInput();
    // BOOMER: twice the power for one hit, a sure demolition, gone after ten seconds
    uint8_t body[2] = {0, 0};
    auto strike = [&](bool boom) {
        physics::newMatch(1, 1, body, .5f);
        testSetCar(1, {0, -3000, 17}, {}, 0, 0, 0);
        testSetCar(0, boom ? boomerPos(1) : V3(0, 3000, 1000), {}, 0, 0, 0); run(1);
        const bool has = me.boomer > 0;
        put({0, 0, 1000}, {1100, 0, 100}); physics::placeBall({330, 0, 1000}, {}); in[0] = CarInput(); run(30);
        CHECK(has == boom && me.boomer == 0, "a hit spends the Boomer");
        return len(s.ballVel);
    };
    // A red shot with one makes the ball dangerous to the other team, unless they parry it with a flip
    auto danger = [&](int team, float flipAt) {
        physics::newMatch(1, 1, body, .5f);
        testSetCar(1, {0, 0, 17}, {}, -PI / 2, 0, 0); in[0] = in[1] = CarInput(); testPower(0, false, false, 9, 0);
        put({-600, 3000, 1000}, {900, 0, 100}); physics::placeBall({-270, 3000, 1010}, {});
        in[0].pitch = -1; in[0].jump = true; int made = 0;
        for (int i = 0; i < 20; i++) { run(1); in[0].jump = false; made |= ev.danger == 0; }
        made = made && s.danger > 0;  // the end of the same hit does not take it away
        if (team == 0) { testSetCar(0, {0, 0, 17}, {}, 0, 0, 0); testSetCar(1, {0, 6000, 17}, {}, 0, 0, 0); }
        const int who = team ? 1 : 0;
        physics::placeBall({0, -2500, 400}, {0, 2500, 0});  // through the air, onto the car
        float speed = 0; int out = 0;
        for (int i = 0; i < 150; i++) {
            const float left = (-150 - s.ballPos.y) / 2500;
            in[who].jump = flipAt > 0 && (left < flipAt + .12f && (left > flipAt + .05f || left < flipAt) && left > flipAt - .04f);
            in[who].pitch = in[who].jump ? -1 : 0;
            const float was = s.ballVel.y; run(1);
            if (ev.parried >> who & 1) out |= 2;
            if (ev.demoed >> who & 1) { out |= 1; speed = s.ballVel.y / was; }
        }
        in[0] = in[1] = CarInput();
        return made ? out + (speed > .98f ? 4 : 0) + (s.danger > 0 ? 8 : 0) : -1;
    };
    int dead = danger(1, 0), parried = danger(1, .1f), early = danger(1, .55f), mate = danger(0, 0);
    CHECK(dead == 5, "a dangerous ball demolishes an opponent, flies on and is an ordinary one again (%d)", dead);
    {   // so it is after a wall, the floor and a bumper, but not while it only flies
        auto ends = [&](V3 at, V3 v) {
            physics::newMatch(1, 1, body, .5f); testSetCar(0, {3000, 5000, 17}, {}, 0, 0, 0); testSetCar(1, {-3000, 5000, 17}, {}, 0, 0, 0); run(1);
            physics::placeBall(at, v); testDanger(0);
            int t = 0; bool met = false;
            do { run(1); t++; met = ev.ballBounce > 0 || ev.bumper >= 0; } while (s.danger > 0 && t < 400);
            return met && s.danger == 0 ? t : -1;
        };
        const int wall = ends({3000, 800, 1300}, {2000, 0, 0}), floor = ends({0, 0, 600}, {1000, 0, 0}), pin = ends(bumperPos(WALL_BUMPERS) + V3(0, 0, 500), {0, 0, -900});
        CHECK(wall > 20 && floor > 100 && pin > 5, "or after the first wall, floor or bumper it meets (%d, %d and %d ticks)", wall, floor, pin);
        physics::newMatch(1, 1, body, .5f); testSetCar(1, {-3000, 5000, 17}, {}, 0, 0, 0); put({0, 0, 17}); run(1); physics::placeBall({0, 0, 400}, {0, 0, -900}); testDanger(0); int t = 0;
        do { run(1); t++; } while (s.danger > 0 && t < 60);
        CHECK(t > 10 && t < 50, "or after a car of either team touches it (%d ticks)", t);
    }
    CHECK(parried == 2 && early == 5, "a flip just in time parries it, and one half a second early does not (%d, %d)", parried, early);
    CHECK(mate == 0, "it leaves its own team alone (%d)", mate);
    const float plain = strike(false), doubled = strike(true);
    CHECK(doubled > plain * 1.8f && doubled < plain * 2.15f, "a Boomer hits twice as hard (%.0f against %.0f uu/s)", doubled, plain);
    in[1] = CarInput();
    auto bump = [&](bool boom) {
        physics::newMatch(1, 1, body, .5f);
        testSetCar(0, boom ? boomerPos(0) : V3(0, 3000, 1000), {}, 0, 0, 0); run(1);
        testSetCar(1, {0, 2000, 17}, {}, PI / 2, 0, 0); put({-500, 2000, 17}, {1000, 0, 0}); in[0] = CarInput(); in[0].throttle = 1;
        for (int i = 0; i < 60; i++) { run(1); if (ev.demoed & 2) return (ev.boomed & 1) ? 2 : 1; }
        return 0;
    };
    const int off = bump(false), on = bump(true);
    CHECK(off == 0 && on == 2, "bumping an opponent with it is a demolition at any speed (%d, %d)", off, on);
    testSetCar(0, boomerPos(1), {}, 0, 0, 0); run(1);
    const float had = me.boomer; run(120); const float full = me.boomer; run(2220); const float left = me.boomer; run(70);
    CHECK(had > 19.9f && had <= 20 && fabsf(had - 1 - full) < .01f && left > .4f && me.boomer == 0, "it lasts twenty seconds, which start to run at once");
    testSetCar(0, boomerPos(1), {}, 0, 0, 0); run(1); testSetCar(0, {0, 0, 17}, {}, 0, 0, 0); run(1);
    const float gone = s.boomerIn[1]; run(16 * 120); const bool still = !(s.boomers >> 1 & 1); run(130);
    CHECK(gone > 16.9f && still && s.boomers >> 1 & 1, "and another one hangs there 17 seconds after that");
    // A bot's hit may come out nearer to what it meant, by more on every level, and no faster or slower
    float bent[5] = {}, faster = 0; int away = 0;
    for (int level = 0; level < 5; level++) for (int k = 0; k < 60; k++) {
        Bot b; b.role = FIRST; b.intent = {0, Y, k % 2 ? 330.f : 0.f};
        TickEvents hit; hit.ballHit = 900; hit.lastTouch = 0;
        Snapshot now = s; now.holder = -1; now.cars[0].vel = {}; now.cars[0].pos = {0, 0, 0}; now.ballPos = {k * 90.f - 2700, -2000, 300};
        now.ballVel = V3(sinf(k * .2f - 6), cosf(k * .2f - 6), .2f) * 1900;
        const V3 was = now.ballVel, to = norm(flat(b.intent - now.ballPos));
        for (int touch = 0; touch < 5; touch++) b.finish(now, hit, level);  // one contact lasts for several ticks
        bent[level] = fmaxf(bent[level], acosf(fminf(1, dot(norm(was), norm(now.ballVel)))) * 180 / PI);
        faster = fmaxf(faster, fabsf(len(now.ballVel) - len(was)));
        away += !(k % 2) && dot(norm(flat(now.ballVel)), to) < dot(norm(flat(was)), to) - 1e-4f;
    }
    constexpr float caps[] = {1.25f, 3, 6.5f, 11.5f, 17.5f};
    bool withinCaps = true;
    for (int i = 0; i < BOT_SKILLS; ++i) {
        withinCaps &= fabsf(bent[i] - caps[i]) < .05f;
        Bot b;
        CarView car{};
        car.rot.f = {1, 0, 0};
        b.air = 32;
        b.airLeft = .5f;
        b.airTarget = {0, 500, 300};
        b.strength = fminf(NUDGE * (1+i), NUDGE_MOST);
        b.fly(car, {});
        CHECK(fabsf(len(b.push) - .5f*b.strength) < .01f, "level %d lateral assist is halved", i);
    }
    CHECK(withinCaps && faster < 1 && !away, "a bot's hit turns by at most %.1f, %.1f, %.1f, %.1f and %.1f degrees, always closer to what it meant, at the same speed", bent[0], bent[1], bent[2], bent[3], bent[4]);
    {   // The faster and higher it is, the less of that it gets, but for a defender
        float turned[3];
        for (int k = 0; k < 3; k++) {
            Bot b; b.role = FIRST; b.intent = {0, Y, 330}; b.guard = k == 2; b.style2 = 100; // isolate the assist envelope from tactical shot selection
            TickEvents hit; hit.ballHit = 900; hit.lastTouch = 0;
            Snapshot now = s; now.holder = -1; now.ballPos = {0, -2000, 300}; now.ballVel = V3(.6f, .8f, .1f) * 1900;
            now.cars[0].vel = {0, k ? 2200.f : 0.f, 0}; now.cars[0].pos = {0, 0, k ? 1300.f : 17.f};
            const V3 was = now.ballVel;
            b.finish(now, hit, 3);
            turned[k] = acosf(fminf(1, dot(norm(was), norm(now.ballVel)))) * 180 / PI;
        }
        CHECK(turned[1] < turned[0] * .35f && turned[2] > 9.9f, "a fast, high Legend's hit turns by %.1f degrees instead of %.1f, and a defender's by %.1f", turned[1], turned[0], turned[2]);
    }
    {   // Pass bonus doubles the cap up to 10 degrees without reducing higher caps
        float most[4] = {};
        for (int level = 0; level < 4; level++) for (int k = 0; k < 40; k++) {
            Bot b; b.role = FIRST; b.pass = 1; b.toPlayer = true; b.intent = {0, 2000, 0};
            TickEvents hit; hit.ballHit = 900; hit.lastTouch = 0;
            Snapshot now = s; now.holder = -1; now.cars[0].vel = {}; now.cars[0].pos = {0, 0, 17}; now.ballPos = {0, -2000, 300}; now.ballVel = V3(sinf(k * .03f), cosf(k * .03f), .2f) * 1900;
            const V3 was = now.ballVel;
            for (int touch = 0; touch < 5; touch++) b.finish(now, hit, level);
            most[level] = fmaxf(most[level], acosf(fminf(1, dot(norm(was), norm(now.ballVel)))) * 180 / PI);
        }
        CHECK(fabsf(most[3]-11.5f)<.05f && fabsf(most[2]-10)<.05f && fabsf(most[1]-6)<.05f && fabsf(most[0]-2.5f)<.05f, "a pass to a player turns by at most %.1f, %.1f, %.1f and %.1f degrees", most[0], most[1], most[2], most[3]);
    }
    {   // Support contacts can choose a useful direction, but cannot add energy or exceed the reduced assist envelope.
        float maxTurn=0, maxSpeedError=0;
        for(int k=0;k<24;k++){
            Bot b; b.role=SECOND; b.profile=31; b.touchPlan=5; b.guard=true; b.style2=0;
            Snapshot now=s; now.holder=-1; now.ballPos={200,-1800,220};
            now.ballVel=V3(sinf(k*.26f),cosf(k*.26f),.15f)*1800;
            TickEvents hit;hit.ballHit=900;hit.lastTouch=0;
            const V3 was=now.ballVel;
            for(int t=0;t<5;t++) b.finish(now,hit,4);
            maxTurn=fmaxf(maxTurn,acosf(clampf(dot(norm(was),norm(now.ballVel)),-1,1))*180/PI);
            maxSpeedError=fmaxf(maxSpeedError,fabsf(len(was)-len(now.ballVel)));
        }
        CHECK(maxTurn<=17.55f && maxSpeedError<1 && maxTurn>1.f,
              "support touch choices respect the reduced 17.5-degree envelope (%.2f degrees, %.3f speed error)",maxTurn,maxSpeedError);
    }
    {   // A bot flips within a tenth of a second of a flip reset
        physics::newMatch(1, 1, body, .5f); testSetCar(1, {-3000, 5000, 17}, {}, 0, 0, 0); in[0] = in[1] = CarInput();
        put({0, 0, 1200}, {0, 300, 0}); testSpent(); physics::placeBall({0, 0, 1050}, {0, 300, 60});
        Bot b; int got = -1, used = -1;
        for (int i = 0; i < 90 && used < 0; i++) {
            const bool had = me.canFlip;
            b.act(s, 0); in[0] = got < 0 ? CarInput() : b.out; run(1);
            if (ev.reset & 1 && got < 0) { got = i; b.fresh(s, 0); }
            else if (got >= 0 && had && !me.canFlip && !me.onGround) used = i - got;
        }
        CHECK(got >= 0 && used > 0 && used <= 12, "a bot flips %d ticks after a flip reset", used);
        in[0] = CarInput();
    }
    {   // Anywhere on the three plates of a back wall counts, slow or fast, straight on or along it
        struct Go { float into, along; }; int tries = 0, found = 0, wrong = 0, by[3] = {}, of[3] = {}; float worst[3] = {};
        for (int team = 0; team < 2; team++) for (int k = 0; k < TARGETS; k++) for (int gx = 0; gx < 9; gx++) for (int gz = 0; gz < 6; gz++) for (Go go : {Go{250, 0}, Go{700, 500}, Go{2500, -900}}) {
            const float x = k == 1 ? -1840 + 460.f * gx : (k - 1) * (960 + 200.f * gx), z = k == 1 ? 960 + 200.f * gz : 100 + 330.f * gz, ax = fabsf(x);
            const Plate& t = PLATE[k == 1]; bool on = true;
            for (int e = 0; e < t.n; e++) { const float *a = t.p[e], *b = t.p[(e + 1) % t.n]; on &= (b[0] - a[0]) * (z - a[1]) - (b[1] - a[1]) * (ax - a[0]) <= 0; }
            if (!on) continue;
            const Wall &c = WALLS[2], &w = WALLS[3]; const float y1 = (w.d - ax * w.nx) / w.ny, y2 = (c.d - ax * c.nx) / c.ny, y = fminf(Y, fminf(y1, y2));
            V3 n = y == Y ? V3(0, -1, 0) : y == y1 ? V3(-w.nx, -w.ny, 0) : V3(-c.nx, -c.ny, 0); if (x < 0) n.x = -n.x;
            V3 at(x, y, z); if (team) { at.y = -at.y; n.y = -n.y; }
            const V3 side(n.y, -n.x, 0); const float T = 250 / go.into;
            physics::newMatch(1, 1, body, .5f); testSetCar(0, {0, 0, 17}, {}, 0, 0, 0); testSetCar(1, {300, 0, 17}, {}, 0, 0, 0); in[0] = in[1] = CarInput(); testTouch(team);
            physics::placeBall(at + n * (250 + BALL_R) - side * (go.along * T), n * -go.into + side * go.along + V3(0, 0, 325 * T));
            int got = -1; for (int i = 0; i < 130 && got < 0; i++) { run(1); got = ev.target; }
            tries++; of[k]++; if (got == k) { found++; by[k]++; } else if (got >= 0) wrong++;
        }
        CHECK(found > tries * .97f && wrong < tries / 50, "a ball counts anywhere on the plates: %d of %d (%d/%d left, %d/%d middle, %d/%d right), %d on the plate next to it", found, tries, by[0], of[0], by[1], of[1], by[2], of[2], wrong);
        // but not in the goal, on the floor in front of them, or in the middle of the field
        int bad = 0; for (float x = -2100; x <= 2100; x += 100) { bad += targetAt(0, {x, Y - 420, 93}, {0, 900, 0}) >= 0; if (fabsf(x) < GOAL_X - 95) for (float z : {93.f, 400.f, GOAL_Z - 95}) bad += targetAt(0, {x, Y - 60, z}, {0, 2000, 0}) >= 0; }
        CHECK(!bad, "and nowhere else (%d)", bad);
    }
    {   // Red shots, with and without the pull: a car that boosts or flips at the ball, off to one side by so much, and presses a little early or late
        int reds[2][2] = {}, all = 0; float back = 0, none = 0;
        for (int help = 0; help < 2; help++) for (int boosts = 0; boosts < 2; boosts++) for (int off = 0; off < 9; off++) for (int wait = 0; wait < 11; wait++) for (int up = -1; up < 2; up += 2) {
            testRed(help); put({0, 0, 900}, {1000, 0, 0}, 0, 0, 0); physics::placeBall({620, 45.f * off, 900 + 60.f * up}, {}); run(1);
            in[0] = CarInput(); in[0].boost = boosts; bool red = false;
            for (int i = 0; i < 130 && !red; i++) { in[0].jump = i == 2 + wait * 6; in[0].pitch = i >= wait * 6 && i <= 2 + wait * 6 ? -1 : 0; const V3 had = me.vel; run(1); red = ev.hit == HIT_RED && ev.lastTouch == 0; if (red && help) { back += dot(had - me.vel, norm(s.ballPos - me.pos)); none++; } }
            reds[help][boosts] += red; all += !help && !boosts; testRed(true);
        }
        CHECK(reds[1][0] > reds[0][0] * 1.3f && reds[1][1] > reds[0][1] * 1.7f, "red shots of %d: %d with a flip, %d without the pull; boosting too %d, and %d without. The car slows by %.0f", all, reds[1][0], reds[0][0], reds[1][1], reds[0][1], back / none);
        // No pull for a car that only falls past the ball, or that drives
        float drift = 0; for (int help = 0; help < 2; help++) { testRed(help); put({0, 0, 900}, {600, 0, 0}, 0, 0, 0); physics::placeBall({500, 220, 900}, {}); in[0] = CarInput(); run(60); drift = help ? fabsf(drift - me.pos.y) : me.pos.y; }
        CHECK(drift < .5f, "a car that neither boosts nor flips is not drawn (%.1f)", drift); testRed(true);
    }
    // Targets: all three make the other team burn its boost, which then takes six seconds to come back
    physics::newMatch(1, 1, body, .5f);
    int over = -1, got = 0;
    float gift = -1;
    for (int k = 0; k < TARGETS; k++) {
        const V3 at = targetPos(0, k);
        testSetCar(0, at + V3(0, -900, 0), {0, 1500, 0}, PI / 2, 0, 0); in[0] = CarInput();
        testSetCar(1, {3000, 3000, 17}, {}, PI / 2, 0, 0);
        physics::placeBall(at + V3(0, -700, 60), {});
        for (int i = 0; i < 90; i++) { const float had = s.cars[1].boost; run(1); got += ev.target >= 0; if (ev.overload >= 0) { over = ev.overload; CHECK(!(ev.padBig | ev.padSmall), "an overload does not sound like a boost pad"); run(1); gift = s.cars[1].boost - had; } }
    }
    CHECK(got == 3 && over == 1 && s.cars[1].overload && !me.overload, "three targets overload the other team (%d hit, team %d)", got, over);
    CHECK(gift > 45 && gift < 51, "and it gives them %.0f boost to burn", gift);
    testSetCar(1, {0, -5000, 17}, {}, PI / 2, 0, 0); in[1].throttle = -1; in[1].slide = true;
    run(60); const bool forced = s.cars[1].boosting && s.cars[1].vel.y > 300;
    int ticks = 0; while (s.cars[1].reboot <= 0 && ticks < 1200) { run(1); ticks++; }
    CHECK(forced && s.cars[1].boost == 0, "it burns all it has and cannot brake");
    int small = 0; while (physics::padBig(small) || fabsf(physics::padPos(small).x) > 500 || physics::padPos(small).y < 0) small++;
    const V3 pad = physics::padPos(small);
    testSetCar(1, {pad.x, pad.y - 200, 17}, {0, 900, 0}, PI / 2, 0, 0); in[1] = CarInput(); in[1].boost = true;
    bool used = false; ticks = 0;
    const float b0 = 100; float most = 0;
    while (s.cars[1].reboot > 0 && ticks < 900) { run(1); ticks++; used |= s.cars[1].boosting; most = fmaxf(most, s.cars[1].boost); }
    CHECK(!used && most < b0 + 1 && ticks > 590, "while it reboots (%.1f s so far) it neither uses boost nor picks any up", ticks / 120.f);
    run(5);
    CHECK(s.cars[1].boosting, "and then it works again");
    in[1] = CarInput(); physics::newMatch(1, 0, body, .5f);
}
// The goalkeeper: who it is, its boost, the ball that sticks to it and the ways that it lets go. And how a Boomer makes a car grow
void keeper() {
    using field::Y;
    using namespace arcade;
    uint8_t body[4] = {0, 0, 0, 0};
    const auto &me = s.cars[0], &mate = s.cars[1], &foe = s.cars[2];
    auto stage = [&](V3 a, V3 b, V3 ball, V3 speed) {
        physics::newMatch(2, 2, body, .5f);
        for (CarInput& i : in) i = CarInput();
        testSetCar(0, a, {}, PI / 2, 0, 0);
        testSetCar(1, b, {}, PI / 2, 0, 0);
        testSetCar(2, {-2500, 3000, 17}, {}, -PI / 2, 0, 0);
        testSetCar(3, {-2900, 3000, 17}, {}, -PI / 2, 0, 0);
        physics::placeBall(ball, speed);
        run(2);
    };
    stage({300, 300 - Y, 17}, {-300, 900 - Y, 17}, {0, 0, 600}, {});
    const bool back = me.keeper && !mate.keeper;
    testSetCar(0, {300, 0, 17}, {}, PI / 2, 0, 0); run(2);
    const bool next = !me.keeper && mate.keeper;
    testSetCar(2, {-300, 600 - Y, 17}, {}, PI / 2, 0, 0); run(2);
    CHECK(back && next && !foe.keeper, "the team's car that is farthest back in its own box keeps goal (%d %d %d)", back, next, foe.keeper);
    testSetCar(1, {0, 60 - Y, 1200}, {}, 0, PI / 2, 0); run(2);
    CHECK(mate.keeper, "also on the wall above the goal");
    // The box is what is painted: any part of the car over the line is in, all of it outside is out. Both ends, and up the wall
    int wrong = 0, spots = 0;
    for (int side : {0, 1}) for (float q : {-1.f, 1.f}) for (float d : {-90.f, -20.f, 20.f, 200.f}) {
        const float sg = side ? 1.f : -1.f; const int car = side * 2;
        auto at = [&](V3 p) { testSetCar(car, p, {}, 0, 0, 0); run(1); spots++; if (s.cars[car].keeper != (d > -55)) { wrong++; printf("%d %.0f %.0f %.0f %.0f\n", side, p.x, p.y, p.z, d); } };
        stage({3000, 0, 17}, {-3000, 0, 17}, {0, 0, 600}, {});
        at({q * 750, sg * (Y - KEEP_DEPTH - KEEP_POINT / 2 + d * 1.02f), 17});
        for (float off : {1300.f, 2100.f}) at({q * (KEEP_X + (KEEP_DEPTH - off) * KEEP_FLARE - d * 1.169f), sg * (Y - off), 17});
        at({0, sg * (Y - KEEP_DEPTH - KEEP_POINT + d * 1.02f), 17});
        at({q * 600, sg * (Y - 700), KEEP_Z - d});
    }
    CHECK(!wrong, "the box is where it is painted, at %d of %d places round its edges", spots - wrong, spots);
    // Two cars that drive about in it: whoever has the job keeps it until they leave, then it goes to the other at once
    stage({-400, 300 - Y, 17}, {400, 900 - Y, 17}, {0, 0, 600}, {});
    int late = 0, swaps = 0, two = 0, whose = -1;
    for (int i = 0; i < 3000; i++) {
        if (i > 1500 && i % 15 == 0)  // and thrown about
            for (int k = 0; k < 2; k++) testSetCar(k, {float(i * 37 % 3400) - 1700 + 300 * k, 100 - Y + float(i * (k ? 53 : 91) % int(KEEP_DEPTH * 2)), 17}, {}, PI / 2, 0, 0);
        in[0].throttle = i / 150 % 2 ? -1 : 1; in[1].throttle = i / 200 % 2 ? 1 : -1; physics::placeBall({0, 0, 600}, {}); run(1);
        const float a = me.pos.y, b = mate.pos.y; const bool ia = inBox(0, me.pos), ib = inBox(0, mate.pos);
        const int now = me.keeper ? 0 : mate.keeper ? 1 : -1, due = whose == 0 && ia ? 0 : whose == 1 && ib ? 1 : ia && ib ? (a < b ? 0 : 1) : ia ? 0 : ib ? 1 : -1;
        two += me.keeper && mate.keeper;
        late += now != due && fabsf(a - b) > 1;
        swaps += now != whose && now >= 0; whose = now;
    }
    CHECK(!late && !two && swaps >= 15, "the job stays with its holder until they leave the box, then goes to whoever is farthest back, at once (%d swaps, %d late, %d double)", swaps, late, two);
    // Boost never runs down in the box, and what it had is still there outside
    stage({0, 300 - Y, 17}, {0, 0, 17}, {2000, 2000, 600}, {});
    in[0].throttle = -1; in[0].boost = false; const float shown = me.boost;
    testSetCar(0, {0, 1000 - Y, 1200}, {}, PI / 2, PI / 2, 0); in[0].boost = true; run(20);
    const float inside = me.boost; const bool burns = me.boosting;
    testSetCar(0, {0, KEEP_DEPTH + 940 - Y, 17}, {}, PI / 2, 0, 0); in[0] = CarInput(); run(2);
    CHECK(shown == MAX_BOOST && inside == MAX_BOOST && burns && fabsf(me.boost - 100) < 2, "boost is endless in the box (%.0f, %.0f), and its own is kept (%.0f)", shown, inside, me.boost);
    // A shot into its hands
    stage({0, 60 - Y, 17}, {2000, 0, 17}, {0, 700 - Y, 100}, {0, -2500, 0});
    int caught = -1, dropped = -1, goals = 0; float held = 0, far = 0; bool behind = false;
    for (int i = 0; i < 900; i++) {
        in[0] = CarInput(); if (caught >= 0 && s.holder == 0) { in[0].throttle = me.pos.y > -Y - 420 ? -1 : 0; in[0].slide = false; }
        run(1);
        if (ev.caught >= 0) caught = ev.caught;
        if (s.holder == 0) { held += 1 / 120.f; far = fmaxf(far, len(s.ballPos - me.pos)); behind |= s.ballPos.y < -Y - 100; goals += ev.goalFor >= 0; }
        if (ev.dropped >= 0) { dropped = ev.dropped; break; }
    }
    CHECK(caught == 0 && dropped == 0 && fabsf(held - HOLD_TIME) < .05f, "a shot sticks to the goalkeeper and lets go by itself after %.2f s", held);
    CHECK(far < 330 && behind && !goals, "it stays within %.0f of the car, and over the line it is no goal (%d, %d)", far, behind, goals);
    // A flip flings it, whichever way that is
    float worst = 1, least = 1e9f; int flung = 0, again = 0;
    for (float yaw : {PI / 2, 0.f, PI * .75f})
        for (V3 stick : {V3(1, 0, 0), V3(0, 1, 0), V3(.7f, -.7f, 0), V3(-1, 0, 0)}) {
            stage({0, 700 - Y, 17}, {2000, 0, 17}, {0, 700 - Y, 230}, {0, 0, -100});
            testSetCar(0, {0, 700 - Y, 17}, {}, yaw, 0, 0); 
            for (int i = 0; i < 120 && s.holder != 0; i++) run(1);
            run(20);
            if (s.holder != 0) { printf("miss %.1f %.1f %.1f: %d %.2f\n", yaw, stick.x, stick.y, s.holder, me.pos.z); continue; }
            in[0].jump = true; run(6); in[0].jump = false; run(3);
            const V3 to = norm(flat(me.rot.f * stick.x + me.rot.r * stick.y));
            in[0].jump = true; in[0].pitch = -stick.x; in[0].yaw = stick.y;
            for (int i = 0; i < 8; i++) { run(1); if (ev.flung == 0) { flung++; break; } }
            in[0] = CarInput(); run(4);
            worst = fminf(worst, dot(norm(flat(s.ballVel)), to));
            least = fminf(least, len(s.ballVel));
            for (int i = 0; i < 60; i++) { run(1); again += s.holder >= 0; }
        }
    CHECK(flung == 12 && worst > .97f && least > 2300 && !again, "a flip flings it that way (%d of 12, off by at most %.0f degrees, at least %.0f uu/s)", flung, acosf(fminf(worst, 1)) * 57.3f, least);
    // With the ball it can fly out of the box and stays the goalkeeper, until a wheel touches down out there or the time is up
    for (bool land : {true, false}) {
        stage({0, 700 - Y, 17}, {2000, 0, 17}, {0, 700 - Y, 230}, {0, 0, -100});
        for (int i = 0; i < 120 && s.holder != 0; i++) run(1);
        testSetCar(0, {0, 900 - Y, 900}, {0, 1800, 900}, PI / 2, 0, 0); physics::placeBall({0, 1100 - Y, 950}, {0, 1800, 900});
        float out = 0, had = 0; bool lost = false, wheels = false;
        for (int i = 0; i < 800 && !lost; i++) {
            if (!land && i && i % 60 == 0) testSetCar(0, me.pos, {0, 600, 325}, PI / 2, 0, 0);
            run(1); lost = ev.dropped == 0;
            if (!inBox(0, me.pos) && !lost) { out += 1 / 120.f; had += me.keeper && s.holder == 0 && me.boost == MAX_BOOST ? 1 / 120.f : 0; }
            wheels = me.pos.z < 40;
        }
        CHECK(lost && out > 1 && fabsf(had - out) < .03f && wheels == land, "with the ball a goalkeeper flies on outside the box for %.1f s, until %s", out, land ? "it lands" : "the time is up");
    }
    {   // Spinning on its way up like a tornado does not swing the ball about, nor bring it in front of the camera
        stage({0, 700 - Y, 17}, {2000, 0, 17}, {0, 700 - Y, 230}, {0, 0, -100});
        for (int i = 0; i < 120 && s.holder != 0; i++) run(1);
        testSetCar(0, {0, 900 - Y, 300}, {0, 600, 900}, PI / 2, .8f, 0); physics::placeBall({0, 1100 - Y, 300}, {0, 600, 900});
        float jerk = 0, turn = 0, top = -999; V3 was; bool still = true;
        for (int i = 0; i < 200; i++) {
            in[0] = CarInput(); in[0].boost = true; in[0].roll = 1; in[0].yaw = .8f; in[0].pitch = .3f; run(1); still &= s.holder == 0;
            const V3 arm = s.ballPos - me.pos;
            if (i > 60) { jerk = fmaxf(jerk, len(arm - was) * TICK_HZ); top = fmaxf(top, arm.z); turn = fmaxf(turn, fabsf(me.rot.r.z)); }
            was = arm;
        }
        CHECK(still && turn > .9f && jerk < 450, "in a tornado spin the ball moves by at most %.0f uu/s beside the car, up to %.0f above it", jerk, top);
    }
    // Also out of the goal, without scoring on the way
    stage({0, 60 - Y, 17}, {2000, 0, 17}, {0, 700 - Y, 100}, {0, -2500, 0});
    in[0].throttle = -1; goals = 0; float deep = 0;
    for (int i = 0; i < 200 && me.pos.y > -Y - 380; i++) run(1);
    const bool had = s.holder == 0; in[0] = CarInput(); run(30);
    in[0].jump = true; run(6); in[0].jump = false; run(3); in[0].jump = true; in[0].pitch = -1;
    for (int i = 0; i < 160; i++) { run(1); deep = fminf(deep, s.ballPos.y); goals += ev.goalFor >= 0; if (i == 8) in[0] = CarInput(); }
    CHECK(had && deep < -Y - 100 && s.ballPos.y > -Y + 300 && !goals, "a flip gets it out of the goal without a goal (from %.0f behind the line)", -deep - Y);
    // Any touch does: a flip into the ball, and the wheels. Then the next flip throws it, also in the air, as it has two there
    int grabs = 0, kept = 0, thrown = 0; float forward = 9e9f;
    for (float height : {100.f, 160.f}) for (float dist : {400.f, 480.f, 560.f}) {
        const bool high = height > 100;
        stage({0, 700 - Y, 17}, {2000, 0, 17}, {0, 700 - Y + dist, height}, {0, high ? -200.f : -900.f, high ? 260.f : 0.f});
        testSetCar(0, {0, 700 - Y, 17}, {0, 500, 0}, PI / 2, 0, 0);
        in[0].jump = true; run(high ? 14 : 5); in[0].jump = false; run(3); in[0].jump = true; in[0].pitch = -1; run(3); in[0] = CarInput();
        bool got = s.holder == 0, early = false;
        for (int i = 0; i < 50; i++) { run(1); got |= ev.caught == 0; early |= ev.flung >= 0; }
        if (!got) printf("no grab %.0f %.0f: ball %.0f %.0f car %.0f %.0f\n", height, dist, s.ballPos.y + Y, s.ballPos.z, me.pos.y + Y, me.pos.z);
        grabs += got; kept += got && !early && s.holder == 0;
        if (s.holder != 0) continue;
        in[0].jump = true; in[0].pitch = -1;
        if (me.onGround) { in[0].pitch = 0; run(6); in[0].jump = false; run(3); in[0].jump = true; in[0].pitch = -1; }
        for (int i = 0; i < 8; i++) { run(1); if (ev.flung == 0) { thrown++; forward = fminf(forward, dot(norm(s.ballVel), me.rot.f)); break; } }
        in[0] = CarInput();
    }
    CHECK(grabs == 6 && kept == 6 && thrown == 6, "a flip into the ball grabs it and the next one throws it (%d, %d, %d of 6)", grabs, kept, thrown);
    auto flips = [&](V3 at) {
        stage(at, {2000, 0, 17}, {0, 0, 600}, {});
        testSetCar(0, at + V3(0, 0, 500), {0, 0, 900}, PI / 2, 0, 0); in[0].jump = false; run(5);
        int n = 0;
        for (int k = 0; k < 4; k++) { in[0].jump = true; in[0].pitch = -1; const float y0 = me.vel.y; run(2); n += me.vel.y - y0 > 300; in[0] = CarInput(); run(95); }
        return n;
    };
    const int inside2 = flips({0, 700 - Y, 17}), outside1 = flips({0, KEEP_DEPTH + 1440 - Y, 17});
    CHECK(inside2 == 2 && outside1 == 1, "a goalkeeper has two flips in the air (%d), others one (%d)", inside2, outside1);
    // Everyone else plays on as ever
    stage({0, KEEP_DEPTH + 440 - Y, 17}, {2000, 0, 17}, {0, KEEP_DEPTH + 440 - Y, 230}, {0, 0, -100});
    run(60); const bool out = s.holder < 0;
    testSetCar(2, {600, 500 - Y, 17}, {}, 0, 0, 0); physics::placeBall({600, 500 - Y, 230}, {0, 0, -100}); run(60);
    CHECK(out && s.holder < 0, "the ball sticks to nobody outside the box, nor to an opponent in it");
    // A Boomer
    physics::newMatch(1, 1, body, .5f); in[0] = in[1] = CarInput();
    auto width = [&] {  // how close another car's nose gets to its side
        testSetCar(0, {0, 2000, 17}, {}, PI / 2, 0, 0); testSetCar(1, {500, 2000, 17}, {}, PI, 0, 0); in[1].throttle = .3f;
        float x = 500; for (int i = 0; i < 200; i++) { run(1); x = fminf(x, s.cars[1].pos.x - me.pos.x); if (len(me.vel) > 20) break; }
        in[1] = CarInput(); return x;
    };
    physics::placeBall({2500, -2000, 100}, {});
    const float thin = width();
    testSetCar(0, boomerPos(0), {}, 0, 0, 0); run(40); const float size = me.size;
    const float wide = width(); testSetCar(1, {2000, 0, 17}, {}, 0, 0, 0); testSetCar(0, {0, 1000, 17}, {}, PI / 2, 0, 0); run(60);
    const float still = me.pos.z;
    testPower(0, false, false, 0, 0); run(60);
    CHECK(size == GROW && me.size == 1 && wide > thin + 10 && fabsf(still - 17) < 3, "a Boomer makes a car %.0f%% bigger, hitbox too (%.0f against %.0f), and it stays on its wheels (%.0f)", (size - 1) * 100, wide, thin, still);
    physics::newMatch(1, 0, body, .5f);
}
// Bots tell their team-mates where they go, and share one guess at each person
static void plans() {
    const uint8_t body[6] = {};
    physics::newMatch(3, 1, body, .5f);
    Snapshot s; TickEvents ev; CarInput in[MAX_CARS] = {};
    Bot b[MAX_CARS]; BallPath path;
    b[0].human = true;
    int left = 0, looks = 0, went = 0, still = 0;
    float bent = 0, straight = 0, told = 0, seen = 0; int n = 0;
    for (int drives = 1; drives >= 0; drives--) for (int k = 0; k < 6; k++) {
        const float x = -1500 + 600.f * k;
        testSetCar(0, {x, -2600, 17}, {0, drives ? 900.f : 0.f, 0}, PI / 2 + (drives ? .5f : 0), 0, 0);
        testSetCar(1, {x + 900, -2700, 17}, {0, 900, 0}, PI / 2, 0, 0); testSetCar(2, {-x, -4300, 17}, {}, PI / 2, 0, 0);
        testSetCar(3, {0, 4800, 17}, {}, -PI / 2, 0, 0);
        physics::placeBall({x, 300, 93}, {}); physics::read(s);
        for (int i = 0; i < MAX_CARS; i++) { b[i].dodge = b[i].air = b[i].dash = 0; path.going[i] = 0; in[i] = CarInput(); }
        V3 guess, line, plan, way;
        for (int t = 0; t < 110; t++) {
            if (t % 4 == 0) { predictBall(s, path); timeCars(s, path, 2); sharePlans(s, path, b); for (int i : {1, 2}) b[i].think(s, path, i, 2, b); }
            if (drives) {
                const V3 to = s.ballPos - s.cars[0].pos;
                in[0].throttle = 1; in[0].steer = clampf(atan2f(dot(to, s.cars[0].rot.r), dot(to, s.cars[0].rot.f)) * 3, -1, 1);
            }
            if (t == 40) { guess = path.where(s, b, 0, 0, .5f); line = s.cars[0].pos + s.cars[0].vel * .5f; plan = path.where(s, b, 0, 1, .5f); way = path.where(s, b, 1, 1, .5f); }
            if (t == 100 && drives) { bent += len(guess - s.cars[0].pos); straight += len(line - s.cars[0].pos); told += len(plan - s.cars[1].pos); seen += len(way - s.cars[1].pos); n++; }
            if (t > 40) { if (drives) { looks++; left += b[1].role != FIRST && b[2].role != FIRST; } else { still++; went += b[1].role == FIRST; } }
            for (int i : {1, 2}) { b[i].act(s, i); in[i] = b[i].out; }
            physics::tick(in, s, ev);
        }
    }
    CHECK(bent < straight, "the bots' guess at a person half a second ahead is off by %.0f, going straight on by %.0f", bent / n, straight / n);
    CHECK(told < seen, "a bot's own word is off by %.0f, what the other side sees of it by %.0f", told / n, seen / n);
    CHECK(left > looks * .9f && went > still * .9f, "all of them leave the ball to a person who goes for it (%d%% of the time) and take it from one who stands (%d%%)", left * 100 / looks, went * 100 / still);
}
// Goalkeeping, and who stays back where
static void defence() {
    using field::Y;
    const uint8_t body[6] = {};
    Snapshot s; TickEvents ev;
    int saved[2] = {}; const int N = 150;
    for (int l = 0; l < 2; l++) {
        uint32_t seed = 5; auto r = [&] { seed = seed * 1664525 + 1013904223; return (seed >> 16) / 65536.f; };
        for (int k = 0; k < N; k++) {
            physics::newMatch(1, 1, body, .5f); CarInput in[MAX_CARS] = {}; Bot b[MAX_CARS]; BallPath path; b[0].rng = 99 + k * 7;
            const V3 from(r() * 4400 - 2200, 2600 - Y + r() * 3200, 93 + r() * 500), to((r() * 2 - 1) * 700, -Y, 120 + r() * 600);
            const float T = len(to - from) / (1500 + r() * 2000);
            testSetCar(0, {from.x > 0 ? -800.f : 800.f, 400 - Y, 17}, {}, PI / 2, 0, 0); testSetCar(1, {0, 6000, 17}, {}, 0, 0, 0); testBoost(0, 60);
            for (int i = 0; i < 30; i++) { physics::placeBall(from, {}); physics::tick(in, s, ev); }
            physics::placeBall(from, (to - from) * (1 / T) + V3(0, 0, 325 * T)); physics::read(s);
            bool in0 = false;
            for (int t = 0; t < 360 && !in0; t++) {
                if (t % 4 == 0 || ev.lastTouch >= 0) { predictBall(s, path); timeCars(s, path, l * 3); sharePlans(s, path, b); b[0].think(s, path, 0, l * 3, b); }
                b[0].act(s, 0); in[0] = b[0].out; physics::tick(in, s, ev); in0 = ev.goalFor >= 0;
            }
            saved[l] += !in0;
        }
    }
    CHECK(saved[0] > N * .2f && saved[1] > N * .42f, "a goalkeeper on its own stops %d%% of hard shots on Rookie and %d%% on Legend", saved[0] * 100 / N, saved[1] * 100 / N);
    // Under sustained pressure the elected keeper holds the far post. Field defenders may rotate independently.
    {
        physics::newMatch(3, 1, body, .5f);
        Bot trio[MAX_CARS]; BallPath path;
        physics::placeBall({300, 400, 93}, {});
        physics::read(s);
        predictBall(s, path);
        timeCars(s, path, 4);
        for (int i=0;i<3;i++) trio[i].think(s,path,i,4,trio);
        sharePlans(s,path,trio);
        const int first = path.primary[0];
        Snapshot demo = s;
        if (first>=0) demo.cars[first].demoed=true;
        sharePlans(demo,path,trio);
        CHECK(first>=0 && first<3 && path.primary[0]>=0 && path.primary[0]!=first,
              "trios agree on a lead challenger and replace a demolished one");
    }
    int post = 0, up = 0, tries = 0, replaced = 0;
    for (int k = 0; k < 6; k++) {
        const float bx = (k & 1 ? 1 : -1) * (1100 + 300.f * (k / 2));
        physics::newMatch(3, 1, body, .5f); CarInput in[MAX_CARS] = {}; Bot b[MAX_CARS]; BallPath path;
        testSetCar(0, {bx, -1800, 17}, {0, -600, 0}, -PI / 2, 0, 0); testSetCar(1, {-bx, -5200, 17}, {}, PI / 2, 0, 0); testSetCar(2, {bx * .4f, -5800, 17}, {}, PI / 2, 0, 0); testSetCar(3, {0, 5000, 17}, {}, 0, 0, 0);
        b[0].role = FIRST; b[1].role = SECOND; b[2].role = THIRD;
        for (int i = 0; i < 6; i++) b[i].rng = 7 * k + i;
        bool there = false, moved = false; int elected=-1;
        for (int t = 0; t < 420; t++) {
            physics::placeBall({bx, -3000, 93}, {}); physics::read(s);  // it stays where it is
            if (t % 4 == 0) { predictBall(s, path); timeCars(s, path, 2); sharePlans(s, path, b); for (int i = 0; i < 3; i++) b[i].think(s, path, i, 2, b); }
            for (int i = 0; i < 3; i++) { b[i].act(s, i); in[i] = b[i].out; }
            physics::tick(in, s, ev);
            if(t>60 && path.anchor[0]>=0) {
                const int i=path.anchor[0];
                there |= b[i].aimAt.x * bx < 0 && s.cars[i].pos.x * bx < 0 && s.cars[i].pos.y < 1400 - Y;
                if(elected>=0 && i!=elected) moved=true;
                elected=i;
            }
        }
        tries++; post += there; up += moved;
        const int keeper=path.anchor[0];
        if(keeper>=0) {
            Snapshot demo=s;demo.cars[keeper].demoed=true;sharePlans(demo,path,b);
            replaced+=path.anchor[0]>=0&&path.anchor[0]!=keeper;
        }
    }
    CHECK(post == tries && up <= 1 && replaced==tries,
        "the dedicated keeper stays at the far post (%d of %d), retains its role (%d rotations), and a demo triggers replacement (%d of %d)", post, tries, up,replaced,tries);
    // A 5-car team keeps a keeper and spreads field support outside the protected area.
    {
        const uint8_t cars[10]={};
        physics::newMatch(5,5,cars,.5f);
        CarInput in[MAX_CARS]={};Bot b[MAX_CARS];BallPath p;
        testSetCar(0,{0,500,17},{0,700,0},PI/2,0,0);
        testSetCar(1,{-1700,-900,17},{},PI/2,0,0);
        testSetCar(2,{1700,-1300,17},{},PI/2,0,0);
        testSetCar(3,{0,-2200,17},{},PI/2,0,0);
        testSetCar(4,{0,600-Y,17},{},PI/2,0,0);
        for(int i=5;i<10;i++)testSetCar(i,{(i-7)*700.f,5000,17},{},-PI/2,0,0);
        int good=0,wide=0;
        for(int t=0;t<240;t++){
            physics::placeBall({0,-2000,93},{});physics::read(s);
            if(t%4==0){predictBall(s,p);timeCars(s,p,4);sharePlans(s,p,b);for(int i=0;i<5;i++)b[i].think(s,p,i,4,b);}
            for(int i=0;i<5;i++){b[i].act(s,i);in[i]=b[i].out;}
            physics::tick(in,s,ev);
            if(t>100 && p.anchor[0]>=0){
                int fieldInBox=0;float left=0,right=0;int k=p.anchor[0];
                for(int i=0;i<5;i++)if(i!=k){
                    fieldInBox+=arcade::inBox(0,s.cars[i].pos,0);
                    left=fminf(left,s.cars[i].pos.x);right=fmaxf(right,s.cars[i].pos.x);
                }
                good+=s.cars[k].keeper&&fieldInBox==0;
                wide+=right-left>2400;
            }
        }
        CHECK(good>100 && wide>80, "5v5 retains a keeper without crowding the box (%d ticks) and spreads across the field (%d ticks)",good,wide);
    }
    // Its own half fills the tank, and everyone can see that
    physics::newMatch(1, 1, body, .5f); CarInput in[MAX_CARS] = {};
    testSetCar(0, {1200, -3000, 17}, {}, 0, 0, 0); testSetCar(1, {1200, -2000, 17}, {}, 0, 0, 0); testBoost(0, 50); testBoost(1, 50); physics::placeBall({0, 0, 93}, {}); physics::tick(in, s, ev);
    const bool on = charging(s.cars[0]), theirs = charging(s.cars[1]); in[0].boost = true;
    for (int i = 0; i < 20; i++) physics::tick(in, s, ev);
    CHECK(on && !theirs && !charging(s.cars[0]), "a car shows that its half charges it, not in the other half or while it boosts");
}
int main() {
    physics::init();
    uint8_t b[1] = {0};
    physics::newMatch(1, 0, b, .5f);
    handling();
    mechanics();
    extras();
    marker();
    pinball();
    assists();
    keeper();
    plans();
    defence();
    printf("%d failed\n", fails);
    return fails != 0;
}
