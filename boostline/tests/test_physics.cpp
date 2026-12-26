// Headless checks for the generated arena and the physics wrapper.
#include "../src/physics.h"
#include "../src/arena_mesh.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
static int fails = 0;
#define CHECK(c, ...) do { bool ok = (c); if (!ok) fails++; printf(ok ? "ok    " : "FAIL  "); printf(__VA_ARGS__); puts(""); } while (0)
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    int shots = argc > 1 ? atoi(argv[1]) : 400;
    auto t0 = std::chrono::steady_clock::now();
    physics::init();
    auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };
    ArenaMesh m; buildArena(m);
    printf("init %.1f ms, %zu triangles\n", ms(), m.tris.size());
    uint8_t bodies[6] = {0, 1, 2, 0, 1, 2};
    Snapshot s; TickEvents ev; CarInput in[6] = {};

    physics::newMatch(1, 0, bodies, 0.5f);
    physics::placeBall({2000, 0, 1500}, {0, 0, -1});
    for (int i = 0; i < 120 * 12; i++) physics::tick(in, s, ev);
    CHECK(fabsf(s.ballPos.z - 93.15f) < 1.5f, "ball settles on the floor at z=%.2f", s.ballPos.z);

    // Car: straight-line speed without and with boost
    physics::kickoff(); physics::placeBall({0, 0, 1900}, {0, 0, 0});
    float v = 0;
    in[0].throttle = 1;
    for (int i = 0; i < 300; i++) physics::tick(in, s, ev), v = fmaxf(v, len(s.cars[0].vel));
    CHECK(v > 1390 && v <= 1412, "throttle only reaches %.0f uu/s", v);

    // Drive up a side wall: the car must stay on its wheels through the ramp
    int air = 0; float top = 0, up = 1;
    physics::setUnlimitedBoost(true); in[0].boost = true;
    for (int k = 0; k < 20; k++) {
        physics::newMatch(1, 0, bodies, 0.5f);
        in[0].steer = 0;
        for (int i = 0; i < 120 * 6; i++) {
            if (s.cars[0].pos.z < 40) in[0].steer = clampf(s.cars[0].rot.f.y * -3 * (s.cars[0].rot.f.x > 0 ? 1 : -1), -1, 1); else in[0].steer = 0;
            physics::tick(in, s, ev);
            top = fmaxf(top, s.cars[0].pos.z);
            if (s.cars[0].pos.z > 300 && s.cars[0].pos.z < 900) { up = fminf(up, fabsf(s.cars[0].rot.u.z)); if (!s.cars[0].onGround) air++; }
        }
    }
    CHECK(top > 1500 && up < 0.05f, "car climbs the wall to z=%.0f, flat against it (up.z %.3f)", top, up);
    in[0] = CarInput(); physics::setUnlimitedBoost(false);

    // Fire the ball everywhere: it must never leave the arena, and shots on goal must count
    srand(1);
    int out = 0, goals = 0, wrong = 0; float maxGain = 0;
    for (int k = 0; k < shots; k++) {
        auto r = [] { return rand() / float(RAND_MAX) * 2 - 1; };
        physics::placeBall({r() * 3000, r() * 3500, 300 + 700 * fabsf(r())}, V3(r(), r(), r()) * 5900);
        for (int i = 0; i < 480; i++) {
            float before = len(s.ballVel);
            physics::tick(in, s, ev);
            if (i && ev.ballHit == 0 && ev.bumper < 0) maxGain = fmaxf(maxGain, len(s.ballVel) - before);  // the parked car may add speed
            V3 p = s.ballPos, q = keepInside(p, 80);
            if (ev.goalFor >= 0) { goals++; if (ev.goalFor != (p.y > 0 ? 0 : 1) || fabsf(p.x) > field::GOAL_X || p.z > field::GOAL_Z) wrong++; break; }
            if (len(p - q) > 60) { out++; printf("      out at %.0f %.0f %.0f\n", p.x, p.y, p.z); break; }
        }
    }
    CHECK(out == 0, "%d random shots stay inside (%d escaped)", shots, out);
    CHECK(goals * 100 >= shots && wrong == 0, "%d goals, all through the mouth for the right team", goals);
    CHECK(maxGain < 60, "no phantom kicks from the walls (largest speed gain %.1f uu/s)", maxGain);

    physics::newMatch(3, 3, bodies, 0.5f);
    for (auto& c : in) { c.throttle = 1; c.boost = true; c.steer = 0.2f; }
    t0 = std::chrono::steady_clock::now();
    const int N = 1000;
    for (int i = 0; i < N; i++) physics::tick(in, s, ev);
    printf("3v3: %.1f us per tick, %.0f ticks/s\n", ms() * 1000 / N, N / ms() * 1000);
    return fails != 0;
}
