#include "game.h"
#include "arena_mesh.h"
#include "audio.h"
#include <cstdio>

static constexpr int64_t SEC = 1000000000;
static constexpr int MAX_CATCH_UP = 24;  // 200 ms: below 5 fps the game slows down instead of freezing

void Game::init(const char* dir, int64_t now) {
    cfg.load(dir);
    physics::init();
    audio::volumes(cfg.v[S_VOL_MASTER] / 100, cfg.v[S_VOL_ENGINE] / 100, cfg.v[S_VOL_SFX] / 100);
    start(M_MENU);
    open(SC_MAIN);
    resync(now);
}
void Game::resync(int64_t now) {
    tickTime = lastFrame = now;
}

void Game::start(Mode m) {
    mode = m;
    if (m == M_MENU) return;  // nothing to simulate
    int n = m == M_FREE ? 1 : cfg.i(S_TEAM_SIZE) + 1;
    uint8_t bodies[MAX_CARS];
    for (int i = 0; i < MAX_CARS; i++) bodies[i] = uint8_t((i * 2 + 1) % 3);
    bodies[0] = uint8_t(cfg.i(S_BODY));
    physics::newMatch(n, m == M_FREE ? 0 : n, bodies, cfg.v[S_DODGE_DEADZONE]);
    physics::setUnlimitedBoost(m == M_FREE);
    for (int i = 0; i < MAX_CARS; i++) { bots[i] = Bot(); bots[i].rng = 1234567u * (i + 1) + rng; in[i] = CarInput(); }
    for (Particle& p : parts) p.life = 0;
    score[0] = score[1] = 0;
    clock = cfg.v[S_MATCH_MIN] * 60;
    overtime = false;
    ballCam = true;
    ev = TickEvents();
    bannerTime = noteTime = resetTime = 0;
    for (Feed& f : feed) f.t = 0;
    kickoff();
    prev = cur;
}

void Game::kickoff() {
    physics::kickoff();
    physics::read(cur);
    prev = cur;
    phase = mode == M_MATCH ? P_COUNTDOWN : P_LIVE;
    phaseTime = 0;
    clockRunning = false;
    jumpBlocked = true;
    for (Bot& b : bots) b.dodge = b.reverse = b.stuck = 0;
    camDir = cur.cars[0].rot.f;
    camRun = camFast = 0;
    touch[0] = touch[1] = -1;
    ballReset = false;
    for (Trail& t : trails) memset(t.on, 0, sizeof t.on);
}

int Game::update(int64_t now) {
    int n = 0;
    // The tick that ends at time T sees every input that happened before T
    while (tickTime + SEC / TICK_HZ <= now) {
        tickTime += SEC / TICK_HZ;
        InputEvent e;
        while (input.popBefore(tickTime, e)) {
            bool fresh = (e.code & AXIS_FLAG) || !input.keyDown(e.code);
            input.apply(e);
            if (!(e.code & AXIS_FLAG) && e.value > 0 && fresh) menuKey(e);
        }
        tick();
        if (++n == MAX_CATCH_UP) { tickTime = now; break; }
    }
    alpha = clampf(float(now - tickTime) / (SEC / TICK_HZ), 0, 1);
    frameDt = clampf(float(now - lastFrame) / SEC, 0, .1f);
    lastFrame = now;
    return n;
}

void Game::playerInput(CarInput& c) {
    c = CarInput();
    const float ss = cfg.v[S_STEER_SENS], as = cfg.v[S_AIR_SENS];
    float steer = input.action(A_STEER_R) - input.action(A_STEER_L);
    float yaw = input.action(A_YAW_R) - input.action(A_YAW_L);
    float pitch = input.action(A_PITCH_UP) - input.action(A_PITCH_DOWN);
    c.throttle = input.action(A_THROTTLE) - input.action(A_REVERSE);
    c.steer = clampf(steer * ss, -1, 1);
    c.pitch = clampf(pitch * as, -1, 1);
    yaw = clampf(yaw * as, -1, 1);
    if (input.held(A_AIRROLL)) c.roll = yaw; else c.yaw = yaw;
    c.roll = clampf(c.roll + (input.held(A_ROLL_R) ? 1 : 0) - (input.held(A_ROLL_L) ? 1 : 0), -1, 1);
    c.boost = input.held(A_BOOST);
    c.slide = input.held(A_SLIDE);
    c.jump = input.held(A_JUMP);
    if (input.onRemote && cfg.on(S_REMOTE_ASSIST)) {
        // Most TV remotes report one key at a time, so the car drives itself forward
        c.boost |= c.throttle > .5f && cur.cars[0].onGround;
        if (c.throttle >= 0) c.throttle = 1;
    }
    if (jumpBlocked) { if (c.jump) c.jump = false; else jumpBlocked = false; }
}

void Game::tick() {
    tickCount++;
    menuTick();
    if (screen != SC_NONE) { audio::engine(0, 0, false, false); return; }
    phaseTime += TICK_DT;
    if (bannerTime > 0) bannerTime -= TICK_DT;
    if (noteTime > 0) noteTime -= TICK_DT;
    if (resetTime > 0) resetTime -= TICK_DT;
    for (Feed& f : feed) if (f.t > 0) f.t -= TICK_DT;

    if (screen == SC_NONE) {
        static bool camDown = false, resetDown = false;
        bool b = input.held(A_BALLCAM), r = input.held(A_RESET);
        if (b && !camDown) { ballCam = !ballCam; camBlend = 1; }
        if (r && !resetDown && mode == M_FREE) {
            const CarView& c = cur.cars[0];
            physics::placeBall(V3(c.pos.x * .6f, clampf(c.pos.y + 1500, -4000, 4000), 400), {rnd() * 300, rnd() * 300, 500});
        }
        camDown = b;
        resetDown = r;
    }

    prev = cur;
    if (phase == P_COUNTDOWN) {
        float before = phaseTime - TICK_DT;
        if (int(before) != int(phaseTime) || before <= 0) audio::play(phaseTime >= 3 ? SFX_COUNT_GO : SFX_COUNT_LOW);
        if (phaseTime >= 3) { phase = P_LIVE; phaseTime = 0; }
        audio::engine(0, 0, false, true);
        return;
    }
    if (phase == P_OVER) { audio::engine(0, 0, false, false); return; }

    int firstBot = autopilot ? 0 : 1;
    if (!firstBot) {} else playerInput(in[0]);
    if (tickCount % 4 == 0 && cur.numCars > firstBot) {
        predictBall(cur, path);
        for (int i = firstBot; i < cur.numCars; i++) bots[i].think(cur, path, i, cfg.i(S_BOT_SKILL));
    }
    for (int i = firstBot; i < cur.numCars; i++) { bots[i].act(cur, i); in[i] = bots[i].out; }
    if (phase == P_GOAL) in[0].jump &= !jumpBlocked;

    physics::tick(in, cur, ev);
    events(ev);
    for (int i = 0; i < cur.numCars; i++)
        wheelSpin[i] = fmodf(wheelSpin[i] + dot(cur.cars[i].vel, cur.cars[i].rot.f) * TICK_DT / 15, 2 * float(M_PI));

    if (phase == P_GOAL) {
        if (phaseTime > 2.8f) {
            if (mode == M_MATCH && (overtime || clock <= 0) && score[0] != score[1]) { phase = P_OVER; open(SC_RESULT); }
            else kickoff();
        }
        return;
    }
    if (mode != M_MATCH) return;
    if (clockRunning && !overtime) {
        const float was = clock;
        clock = fmaxf(clock - TICK_DT, 0);
        auto passed = [&](float s) { return was > s && clock <= s; };
        if (passed(60)) notice("1 MINUTE REMAINING");
        if (passed(30)) notice("30 SECONDS REMAINING");
        for (int s = 10; s > 0; s--) if (passed(float(s))) audio::play(s > 3 ? SFX_COUNT_LOW : SFX_COUNT_GO, 1.2f);
    }
    if (clockRunning && overtime) clock += TICK_DT;
    if (!overtime && clock <= 0 && cur.ballPos.z < 100) {
        audio::play(SFX_WHISTLE);
        if (score[0] == score[1]) {
            overtime = true;
            snprintf(banner, sizeof banner, "OVERTIME");
            bannerTime = 3;
            kickoff();
        } else {
            phase = P_OVER;
            open(SC_RESULT);
        }
    }
}

void Game::emit(V3 p, V3 v, float size, float life, uint32_t c) {
    parts[partNext] = {p, v, size, life, life, c};
    partNext = (partNext + 1) % MAX_PARTICLES;
}

void Game::burst(V3 centre, V3 carry, V3 a, V3 b, int n, float speed, float size, float life, uint32_t c) {
    for (int i = 0; i < n; i++) {
        float t = 2 * float(M_PI) * i / n;
        V3 d = a * cosf(t) + b * sinf(t);
        emit(centre + d * 40, carry + d * speed, size, life, c);
    }
}
void Game::notice(const char* text) {
    snprintf(note, sizeof note, "%s", text);
    noteTime = 3;
    audio::play(SFX_WARN);
}
void Game::feedAdd(int by, int on, const char* what) {
    for (int i = 3; i > 0; i--) feed[i] = feed[i - 1];
    auto team = [&](int i) { return uint8_t(i >= 0 ? cur.cars[i].team : 0); };
    feed[0] = {int8_t(by), int8_t(on), team(by), team(on), what, 5};
}

void Game::events(const TickEvents& e) {
    const CarView& me = cur.cars[0];
    auto loud = [&](V3 p) { return 1 / (1 + len(p - cam.pos) / 1800); };
    audio::engine(clampf(len(me.vel) / 2300, 0, 1), fabsf(in[0].throttle), me.boosting, !me.demoed);
    if (e.ballHit > 60) {
        audio::play(SFX_HIT, clampf(e.ballHit / 1500, .25f, 1) * loud(cur.ballPos) * 1.4f);
        for (int i = 0; i < int(clampf(e.ballHit / 200, 2, 10)); i++)
            emit(cur.ballPos + norm(cam.pos - cur.ballPos) * 80, V3(rnd(), rnd(), rnd()) * 700, 16, .3f, rgba(C_WHITE));
        if (e.lastTouch == 0 && e.ballHit > 900) shake = fmaxf(shake, .5f);
    }
    if (e.ballHit > 0) clockRunning = true;
    if (e.lastTouch >= 0) touch[cur.cars[e.lastTouch].team] = e.lastTouch;
    if (e.reset & 1) { resetTime = 1.3f; ballReset = true; audio::play(SFX_RESET); }
    if (ballReset && (!me.canFlip || me.demoed || (me.onGround && !(e.reset & 1) && fabsf(me.rot.u.z) > .9f && me.pos.z < 60))) ballReset = false;
    if (tickCount % 3 == 0)
        for (int i = 0; i < cur.numCars; i++) {
            const CarView& c = cur.cars[i];
            Trail& t = trails[i];
            t.p[t.head] = c.pos - c.rot.f * 34 - c.rot.u * 6;
            t.side[t.head] = c.rot.r * 36;
            t.on[t.head] = c.demoed ? 0 : uint8_t((c.supersonic ? 1 : 0) | (c.boosting ? 2 : 0));
            t.head = (t.head + 1) % Trail::N;
        }
    if (e.ballBounce > 0) audio::play(SFX_BOUNCE, clampf(e.ballBounce / 1500, .1f, 1) * loud(cur.ballPos) * 1.3f);
    for (int i = 0; i < cur.numCars; i++) {
        const CarView& c = cur.cars[i];
        if (c.demoed && !(e.demoed >> i & 1)) continue;
        float g = i ? loud(c.pos) * .8f : 1;
        if (e.jumped >> i & 1) audio::play(SFX_JUMP, g);
        if (e.padBig >> i & 1) audio::play(SFX_PAD_BIG, g);
        if (e.padSmall >> i & 1) audio::play(SFX_PAD, g);
        if (e.demoed >> i & 1) {
            audio::play(SFX_DEMO, g * 1.5f);
            for (int k = 0; k < 26; k++)
                emit(prev.cars[i].pos, V3(rnd() * 900, rnd() * 900, 300 + rnd() * 700), 34, .8f, k & 1 ? rgba(C_YELLOW) : rgba(C_ORANGE));
            if (i == 0) shake = 1;
            if (mode == M_MATCH) feedAdd(e.demoBy[i], i, "DEMO");
        }
        if (e.reset >> i & 1) burst(c.pos - c.rot.u * 20, c.vel * .8f, c.rot.f, c.rot.r, 16, 420, 15, .4f, rgba(0x9dffb0));
        if (c.supersonic && !prev.cars[i].supersonic) {  // breaking through: a ring round the tail
            burst(c.pos - c.rot.f * 60, c.vel * .6f, c.rot.r, c.rot.u, 18, 650, 13, .35f, rgba(NEON[c.team]));
            if (i == 0) audio::play(SFX_SONIC);
        }
        if (c.boosting && tickCount % 2 == 0) {
            V3 p = c.pos - c.rot.f * 96 + c.rot.u * 7;
            uint32_t col = tickCount % 4 == 0 ? rgba(C_YELLOW) : c.team ? rgba(0xff5a1f) : rgba(0x35c8ff);
            emit(p + V3(rnd(), rnd(), rnd()) * 5, c.vel * .75f - c.rot.f * 500, 15, .24f, col);
        }
    }
    if (e.goalFor >= 0 && phase == P_LIVE) {
        lastGoal = e.goalFor;
        score[e.goalFor]++;
        phase = P_GOAL;
        phaseTime = 0;
        clockRunning = false;
        audio::play(SFX_GOAL);
        uint32_t t = e.goalFor ? C_ORANGE : C_BLUE;
        for (int k = 0; k < 110; k++)
            emit(cur.ballPos, V3(rnd() * 1700, rnd() * 1700, 300 + rnd() * 1300), 48, 1.3f, k % 3 ? rgba(t) : rgba(C_WHITE));
        physics::blast(cur.ballPos);
        physics::placeBall({0, 0, 1700}, {0, 0, 0});
        cur.ballPos = {0, 0, 1700};
        shake = 1;
        if (mode == M_MATCH) {
            snprintf(banner, sizeof banner, "%s SCORES!", e.goalFor ? "ORANGE" : "BLUE");
            bannerTime = 2.6f;
            // As in Rocket League, the goal goes to the scoring team's last touch
            const int by = touch[e.goalFor], own = touch[1 - e.goalFor];
            if (by >= 0) feedAdd(by, -1, "GOAL"); else feedAdd(own, -1, "OWN GOAL");
        }
    }
}

static Snapshot blend(const Snapshot& a, const Snapshot& b, float t) {
    Snapshot o = b;
    auto mix = [&](V3 p, V3 q) { return len(q - p) > 400 ? q : lerp(p, q, t); };  // do not smear teleports
    o.ballPos = mix(a.ballPos, b.ballPos);
    o.ballRot = lerp(a.ballRot, b.ballRot, t);
    for (int i = 0; i < b.numCars; i++) {
        o.cars[i].pos = mix(a.cars[i].pos, b.cars[i].pos);
        o.cars[i].rot = lerp(a.cars[i].rot, b.cars[i].rot, t);
        for (int w = 0; w < 4; w++) o.cars[i].wheel[w] = lerpf(a.cars[i].wheel[w], b.cars[i].wheel[w], t);
    }
    return o;
}

static Basis lookAlong(V3 f) {
    Basis b;
    b.f = norm(f);
    b.r = norm(cross(V3(0, 0, 1), b.f));
    b.u = cross(b.f, b.r);
    return b;
}

// Works like Rocket League's camera. Its published behaviour: with stiffness 0 the
// camera falls back 115 uu and tilts up 2 degrees by top speed (none of it with
// stiffness 1), and the view widens by up to 5 degrees with speed and 5 more
// when supersonic. A swivel speed of 1 turns 90 degrees in 1.3 seconds. Only the
// floor stops it: it passes through walls, the ceiling and goals, which turn to glass.
void Game::camera(const Snapshot& s, float dt) {
    const float D = float(M_PI) / 180;
    const CarView& c = s.cars[0];
    const float loose = 1 - cfg.v[S_CAM_STIFF];
    const bool ball = ballCam && phase != P_GOAL;
    V3 dir;
    if (ball) {
        dir = s.ballPos - (c.pos + V3(0, 0, cfg.v[S_CAM_HEIGHT]));
    } else {
        if (!c.onGround && len(c.vel) > 400) {
            dir = norm(c.vel);
            if (len(flat(dir)) < .25f) dir = norm(flat(camDir)) * .25f + dir;  // straight up or down: keep facing the same way
        } else dir = c.rot.f - c.rot.u * (.12f * c.rot.f.z);  // lean off the wall so "up" stays away from it
    }
    dir = norm(dir);
    bool rear = input.held(A_REAR) && screen == SC_NONE;
    if (rear) dir = {-dir.x, -dir.y, dir.z * .3f};
    if (rear != rearDown) { rearDown = rear; camDir = norm(dir); }

    // Ball camera stays locked on. Car camera trails the car by an amount set by stiffness.
    float rate = ball ? 24 : 6 / (loose + .06f) * (c.onGround ? 1 : .6f);
    if (camBlend > 0) { camBlend = fmaxf(0, camBlend - dt * 2 * cfg.v[S_CAM_TRANSITION]); rate = lerpf(rate, 5 * cfg.v[S_CAM_TRANSITION], camBlend); }
    if (dot(camDir, dir) < -.98f) camDir = norm(camDir + V3(-dir.y, dir.x, 0) * .2f);  // turn round rather than flip over
    camDir = norm(lerp(camDir, dir, 1 - expf(-dt * rate)));

    const float ease = 1 - expf(-dt * 5);
    camRun += (clampf(dot(c.vel, camDir) / 2300, -1, 1) - camRun) * ease;  // driving at the camera closes the gap
    camFast += (len(c.vel) / 2300 + (c.supersonic ? 1 : 0) - camFast) * ease;
    const float dist = cfg.v[S_CAM_DIST] + loose * 114.7f * camRun;
    const float tilt = (cfg.v[S_CAM_ANGLE] + loose * 2 * fmaxf(camRun, 0)) * D;
    cam.fov = cfg.v[S_FOV] + 5 * camFast;

    // Right stick swivels around the car at a steady speed and springs back
    float step = 69.2f * D * cfg.v[S_CAM_SWIVEL] * dt;
    float lx = input.action(A_LOOK_R) - input.action(A_LOOK_L), ly = input.action(A_LOOK_U) - input.action(A_LOOK_D);
    if (screen != SC_NONE) lx = ly = 0;
    lookYaw += clampf(lx * 150 * D - lookYaw, -step, step);
    lookPitch += clampf(ly * 40 * D - lookPitch, -step, step);

    float yaw = atan2f(camDir.y, camDir.x) + lookYaw, pitch = asinf(clampf(camDir.z, -1, 1)) + lookPitch;
    // In ball camera it drops as the ball climbs. In car camera it stays straight behind,
    // and the height setting is measured along the camera's own up, so it also works on walls.
    float orbit = ball ? clampf(pitch * .85f, -.7f, 1.25f) : clampf(pitch, -1.45f, 1.45f), lift = ball ? 0 : orbit;
    const V3 focus = c.pos + V3(-cosf(yaw) * sinf(lift), -sinf(yaw) * sinf(lift), cosf(lift)) * cfg.v[S_CAM_HEIGHT];
    V3 flatBack(cosf(yaw), sinf(yaw), 0), pos = focus - flatBack * (cosf(orbit) * dist) - V3(0, 0, sinf(orbit) * dist);
    const float FLOOR = 28;
    if (pos.z < FLOOR) {  // slides back along the floor instead of closing in on the car
        float drop = fmaxf(focus.z - FLOOR, 0), reach = dist * .92f;
        pos = focus - flatBack * sqrtf(fmaxf(reach * reach - drop * drop, dist * dist * .2f));
        pos.z = FLOOR;
    }
    cam.pos = pos;

    float look = pitch + tilt;
    if (ball && !rear) {  // with the ball high up, keep the car at the bottom of the view and the ball at the top
        float half = atanf(tanf(cam.fov * D / 2) * 9 / 16);
        V3 toCar = c.pos - cam.pos, toBall = s.ballPos - cam.pos;
        float carUp = atan2f(toCar.z, len(flat(toCar))), ballUp = atan2f(toBall.z, len(flat(toBall)));
        look = fmaxf(fminf(look, carUp + half * .84f), fminf(look, ballUp - half * .78f));
    }
    look = clampf(look, -1.45f, 1.45f);
    if (shake > 0) {
        if (cfg.on(S_CAM_SHAKE)) {
            float a = shake * shake * .02f;
            yaw += a * sinf(time * 71);
            look += a * sinf(time * 83);
        }
        shake = fmaxf(0, shake - dt * 2.2f);
    }
    cam.rot = lookAlong({cosf(yaw) * cosf(look), sinf(yaw) * cosf(look), sinf(look)});
}

void Game::hud(const Snapshot& s) {
    char t[48];
    const CarView& me = s.cars[0];
    if (me.supersonic && screen == SC_NONE) {  // streaks at the edges of the view
        for (int i = 0; i < 16; i++) {
            float a = 2 * float(M_PI) * (i + .5f * sinf(i * 7.3f)) / 16, k = fmodf(time * 2.6f + i * .37f, 1), r0 = 470 + 260 * k, r1 = r0 + 110 + 90 * k;
            V3 d(cosf(a), sinf(a) * .72f, 0), n(-d.y, d.x, 0), o(640, 350, 0);
            const V3 q[4] = {o + d * r0, o + d * r0, o + d * r1 + n * 2.6f, o + d * r1 - n * 2.6f};
            gfx::quad(q, rgba(NEON[me.team], int(150 * k * (1 - k) * 4 * .8f)));
        }
    }
    if (mode == M_MATCH) {
        // Scoreboard
        gfx::rect(470, 34, 110, 56, rgba(C_BLUE), -14);
        gfx::rect(700, 34, 110, 56, rgba(C_ORANGE), -14);
        gfx::rect(470 - 14, 90, 110, 4, rgba(NEON[0]), -1);
        gfx::rect(700 - 14, 90, 110, 4, rgba(NEON[1]), -1);
        gfx::rect(580, 28, 120, 68, rgba(C_INK), -17);
        snprintf(t, sizeof t, "%d", score[0]);
        gfx::text(518, 37, 48, rgba(C_WHITE), t, 1);
        snprintf(t, sizeof t, "%d", score[1]);
        gfx::text(748, 37, 48, rgba(C_WHITE), t, 1);
        int sec = overtime ? int(clock) : int(ceilf(clock));
        snprintf(t, sizeof t, "%s%d:%02d", overtime ? "+" : "", sec / 60, sec % 60);
        gfx::text(631, 41, 42, rgba(!overtime && clock <= 30 ? C_YELLOW : C_WHITE), t, 1);
    } else {
        gfx::rect(52, 36, 190, 40, rgba(C_INK), -10);
        gfx::text(66, 40, 30, rgba(C_YELLOW), "FREE PLAY");
    }
    // Boost gauge
    const float cx = 1148, cy = 592, a0 = 2.2f, a1 = a0 + 5.0f;
    float b = me.boost / 100;
    gfx::arc(cx, cy, 58, 84, a0, a1, rgba(C_INK, 215));
    gfx::arc(cx, cy, 86, 89, a0, a1, rgba(NEON[me.team]));
    if (b > .005f) gfx::arc(cx, cy, 62, 80, a0, lerpf(a0, a1, b), b > .33f ? rgba(C_YELLOW) : rgba(0xff5a3c));
    snprintf(t, sizeof t, "%d", int(me.boost + .5f));
    gfx::text(cx - 2, cy - 30, 54, rgba(C_WHITE), t, 1);
    gfx::text(cx - 2, cy + 26, 20, rgba(C_YELLOW), "BOOST", 1);
    if (me.supersonic) gfx::text(cx - 2, cy + 58, 22, rgba(C_WHITE), "SUPERSONIC", 1);
    gfx::rect(52, 640, 134, 32, rgba(C_INK, 215), -8);
    gfx::text(116, 643, 24, ballCam ? rgba(C_YELLOW) : rgba(0xa9a5cc), ballCam ? "BALL CAM" : "CAR CAM", 1);

    // Arrow towards the ball when it is out of view
    if (!ballCam && phase == P_LIVE) {
        V3 d = s.ballPos - cam.pos;
        float z = dot(d, cam.rot.f), x = dot(d, cam.rot.r);
        if (z < 0 || fabsf(x) > z * tanf(cam.fov * float(M_PI) / 360) * .95f) {
            float e = x > 0 ? 1206 : 74;
            for (int i = 0; i < 2; i++) {
                float o = (x > 0 ? 1 : -1) * i * 18.f;
                gfx::rect(e + o - 6, 340, 12, 22, rgba(C_YELLOW), x > 0 ? -12.f : 12.f);
                gfx::rect(e + o - 6 + (x > 0 ? -12 : 12), 362, 12, 22, rgba(C_YELLOW), x > 0 ? 12.f : -12.f);
            }
        }
    }
    // What the car can still do in the air
    if (!me.onGround && !me.demoed && phase != P_COUNTDOWN) {
        const uint32_t c = ballReset ? rgba(0x9dffb0) : rgba(NEON[me.team]);
        gfx::rect(556, 662, 168, 30, rgba(C_INK, 215), -8);
        if (me.canFlip) gfx::rect(556, 688, 168 * me.flipLeft, 4, c, -1);
        gfx::text(636, 663, 23, me.canFlip ? c : rgba(0x7f7ba6), ballReset ? "FLIP RESET" : me.canFlip ? "FLIP READY" : "FLIP USED", 1);
    }
    if (resetTime > 0) {
        float in = fminf(1, (1.3f - resetTime) * 9), z = 74 - 18 * in;
        int a = int(255 * fminf(1, resetTime * 4));
        gfx::text(643, 545 - z / 2 + 3, z, rgba(C_INK, a), "FLIP RESET!", 1);
        gfx::text(640, 545 - z / 2, z, rgba(0x9dffb0, a), "FLIP RESET!", 1);
    }
    if (mode == M_MATCH && !overtime && clock <= 10 && clock > 0 && phase == P_LIVE) {  // the last ten seconds
        const int n = int(ceilf(clock));
        const float k = n - clock, z = 150 - 40 * fminf(1, k * 5);
        const int a = int(255 * (1 - .55f * k));
        snprintf(t, sizeof t, "%d", n);
        gfx::text(645, 190 - z / 2 + 5, z, rgba(C_INK, a), t, 1);
        gfx::text(640, 190 - z / 2, z, n > 3 ? rgba(C_WHITE, a) : rgba(C_YELLOW, a), t, 1);
    }
    if (noteTime > 0) {
        const float in = fminf(1, (3 - noteTime) * 8), w = 420 * in * fminf(1, noteTime * 8);
        gfx::rect(640 - w / 2, 114, w, 46, rgba(C_INK, 225), -12);
        gfx::rect(640 - w / 2 - 12, 158, w, 4, rgba(C_YELLOW), -1);
        if (w > 400) gfx::text(634, 118, 34, rgba(C_YELLOW), note, 1);
    }
    // Who did what, newest at the top
    static const char* const NAMES[MAX_CARS] = {"YOU", "VOLT", "PIXEL", "COMET", "TURBO", "NITRO"};
    for (int i = 0; i < 4; i++) {
        const Feed& f = feed[i];
        if (f.t <= 0) continue;
        const float in = 1 - clampf((f.t - 4.85f) / .15f, 0, 1), y = 44 + i * 40;
        const int a = int(255 * fminf(1, f.t * 3));
        float x = 1236 + 60 * (1 - in);
        auto name = [&](int who, int team) {
            x -= gfx::textWidth(26, NAMES[who]);
            gfx::text(x, y + 3, 26, rgba(NEON[team], a), NAMES[who]);
        };
        const float pill = gfx::textWidth(22, f.what) + 22;
        const float w = pill + (f.by >= 0 ? gfx::textWidth(26, NAMES[f.by]) + 12 : 0) + (f.on >= 0 ? gfx::textWidth(26, NAMES[f.on]) + 12 : 0);
        gfx::rect(x - w - 14, y, w + 28, 34, rgba(C_INK, a * 210 / 255), -8);
        if (f.on >= 0) { name(f.on, f.onTeam); x -= 12; }
        gfx::rect(x - pill, y + 4, pill, 26, f.on >= 0 ? rgba(0xff4d6d, a) : rgba(C_YELLOW, a), -5);
        gfx::text(x - pill / 2 - 3, y + 5, 22, rgba(f.on >= 0 ? C_WHITE : C_INK, a), f.what, 1);
        x -= pill + 12;
        if (f.by >= 0) name(f.by, f.byTeam);
    }
    if (me.demoed) gfx::text(640, 420, 40, rgba(C_WHITE), "DEMOLISHED", 1);
    if (phase == P_COUNTDOWN) {
        snprintf(t, sizeof t, "%d", 3 - int(phaseTime));
        float k = phaseTime - int(phaseTime), z = 190 - 60 * fminf(1, k * 4);
        gfx::text(640 + 5, 250 - z / 2 + 5, z, rgba(C_INK), t, 1);
        gfx::text(640, 250 - z / 2, z, rgba(C_YELLOW), t, 1);
    } else if (phase == P_LIVE && phaseTime < .7f && mode == M_MATCH) {
        gfx::text(645, 195, 130, rgba(C_INK), "GO!", 1);
        gfx::text(640, 190, 130, rgba(C_WHITE), "GO!", 1);
    }
    if (bannerTime > 0) {
        uint32_t c = phase == P_GOAL ? (lastGoal ? C_ORANGE : C_BLUE) : C_INK;
        gfx::rect(300, 150, 700, 100, rgba(c), -30);
        gfx::text(636, 155, 84, rgba(C_WHITE), banner, 1);
    }
}

void Game::render(int w, int h) {
    time += frameDt;
    gfx::begin(w, h, 0x1d1846);
    if (!menuCovers()) world();
    if (screen != SC_NONE) menuDraw();
    if (cfg.on(S_SHOW_FPS)) {
        char t[80];
        snprintf(t, sizeof t, "%.0f FPS   %d TICKS/S   TICK %.2f MS", stats.fps, stats.ticks, stats.simMs);
        gfx::text(1228, 8, 20, rgba(C_WHITE), t, 2);
    }
    gfx::end();
    const int body = cfg.i(S_BODY);
    if (screen == SC_MAIN) gfx::preview(body, 0, 2.5f + time * .5f, 470, 130, 760, 460);
    if (screen == SC_PLAY)  // the chosen car turns, the others wait at an angle
        for (int i = 0; i < 3; i++) gfx::preview(i, 0, i == body ? 2.5f + time * .8f : 2.5f, 190 + i * 304.f, 472, 292, 164, i == body);
}

void Game::world() {
    const bool frozen = screen != SC_NONE;
    Scene sc;
    sc.s = blend(prev, cur, frozen ? 1 : alpha);
    camera(sc.s, frozen ? 0 : frameDt);
    if (!frozen)
        for (Particle& p : parts)
            if (p.life > 0) {
                p.life -= frameDt;
                p.p += p.v * frameDt;
                p.v = p.v * (1 - 1.5f * frameDt);
                if (p.p.z < 6) p.p.z = 6;
            }
    sc.cam = cam;
    sc.trails = trails;
    sc.parts = parts;
    sc.numParts = MAX_PARTICLES;
    sc.time = time;
    sc.ballHidden = phase == P_GOAL;
    memcpy(sc.wheelSpin, wheelSpin, sizeof wheelSpin);
    gfx::scene(sc);
    if (screen != SC_RESULT) hud(sc.s);
}

void Game::pause() {
    input.releaseAll();
    if (mode != M_MENU && screen == SC_NONE) open(SC_PAUSE);
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
}
