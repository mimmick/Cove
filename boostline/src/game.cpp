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
    start(M_DEMO);
    open(SC_MAIN);
    resync(now);
}
void Game::resync(int64_t now) {
    tickTime = lastFrame = now;
}

void Game::start(Mode m) {
    mode = m;
    int n = m == M_FREE ? 1 : m == M_DEMO ? 2 : cfg.i(S_TEAM_SIZE) + 1;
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
    bannerTime = 0;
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
    bool paused = mode != M_DEMO && screen != SC_NONE;
    if (paused) { audio::engine(0, 0, false, false); return; }
    phaseTime += TICK_DT;
    if (bannerTime > 0) bannerTime -= TICK_DT;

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

    int firstBot = mode == M_DEMO || autopilot ? 0 : 1;
    if (!firstBot) {} else playerInput(in[0]);
    if (tickCount % 4 == 0 && cur.numCars > firstBot) {
        predictBall(cur, path);
        for (int i = firstBot; i < cur.numCars; i++) bots[i].think(cur, path, i, mode == M_DEMO ? 2 : cfg.i(S_BOT_SKILL));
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
    if (clockRunning && !overtime) clock = fmaxf(clock - TICK_DT, 0);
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

void Game::events(const TickEvents& e) {
    const CarView& me = cur.cars[0];
    auto loud = [&](V3 p) { return 1 / (1 + len(p - cam.pos) / 1800); };
    const float q = mode == M_DEMO ? 0.f : 1.f;  // the menu backdrop is silent
    audio::engine(clampf(len(me.vel) / 2300, 0, 1), fabsf(in[0].throttle), me.boosting, mode != M_DEMO && !me.demoed);
    if (e.ballHit > 60) {
        audio::play(SFX_HIT, q * clampf(e.ballHit / 1500, .25f, 1) * loud(cur.ballPos) * 1.4f);
        for (int i = 0; i < int(clampf(e.ballHit / 200, 2, 10)); i++)
            emit(cur.ballPos + norm(cam.pos - cur.ballPos) * 80, V3(rnd(), rnd(), rnd()) * 700, 16, .3f, rgba(C_WHITE));
        if (e.lastTouch == 0 && e.ballHit > 900) shake = fmaxf(shake, .5f);
    }
    if (e.ballHit > 0) clockRunning = true;
    if (e.ballBounce > 0) audio::play(SFX_BOUNCE, q * clampf(e.ballBounce / 1500, .1f, 1) * loud(cur.ballPos) * 1.3f);
    for (int i = 0; i < cur.numCars; i++) {
        const CarView& c = cur.cars[i];
        if (c.demoed && !(e.demoed >> i & 1)) continue;
        float g = q * (i ? loud(c.pos) * .8f : 1);
        if (e.jumped >> i & 1) audio::play(SFX_JUMP, g);
        if (e.padBig >> i & 1) audio::play(SFX_PAD_BIG, g);
        if (e.padSmall >> i & 1) audio::play(SFX_PAD, g);
        if (e.demoed >> i & 1) {
            audio::play(SFX_DEMO, g * 1.5f);
            for (int k = 0; k < 26; k++)
                emit(prev.cars[i].pos, V3(rnd() * 900, rnd() * 900, 300 + rnd() * 700), 34, .8f, k & 1 ? rgba(C_YELLOW) : rgba(C_ORANGE));
            if (i == 0) shake = 1;
        }
        if (c.boosting && tickCount % 2 == 0) {
            V3 p = c.pos - c.rot.f * 96 + c.rot.u * 7;
            uint32_t col = tickCount % 4 == 0 ? rgba(C_YELLOW) : c.team ? rgba(0xff5a1f) : rgba(0x35c8ff);
            emit(p + V3(rnd(), rnd(), rnd()) * 5, c.vel * .75f - c.rot.f * 500, 15, .24f, col);
        } else if (c.supersonic && tickCount % 6 == 0) {
            emit(c.pos - c.rot.f * 40 + c.rot.r * (rnd() > 0 ? 38 : -38), c.vel * .2f, 6, .35f, rgba(C_WHITE, 200));
        }
    }
    if (e.goalFor >= 0 && phase == P_LIVE) {
        lastGoal = e.goalFor;
        score[e.goalFor]++;
        phase = P_GOAL;
        phaseTime = 0;
        clockRunning = false;
        audio::play(SFX_GOAL, q);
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

void Game::camera(const Snapshot& s, float dt) {
    const float D = float(M_PI) / 180;
    if (mode == M_DEMO) {
        float a = time * .07f;
        cam.pos = keepInside({cosf(a) * 3300, sinf(a) * 4300, 900}, 60);
        V3 want = s.ballPos * .55f + V3(0, 0, 50) - cam.pos;
        camDir = norm(lerp(camDir, norm(want), 1 - expf(-dt * 2)));
        cam.rot = lookAlong(camDir);
        cam.fov = 80;
        return;
    }
    const CarView& c = s.cars[0];
    const float stiff = cfg.v[S_CAM_STIFF], dist = cfg.v[S_CAM_DIST] + (1 - stiff) * len(c.vel) * .035f;
    V3 focus = c.pos + V3(0, 0, cfg.v[S_CAM_HEIGHT]);
    bool ball = ballCam && phase != P_GOAL;
    V3 dir;
    if (ball) {
        dir = s.ballPos - focus;
    } else {
        dir = !c.onGround && len(c.vel) > 400 ? c.vel : c.rot.f;
        if (len(flat(dir)) < .25f * len(dir)) dir = flat(camDir) * .5f + dir * .5f;
        dir = norm(dir);
        dir.z *= .7f;
    }
    dir = norm(dir);
    bool rear = input.held(A_REAR) && screen == SC_NONE;
    if (rear) dir = {-dir.x, -dir.y, dir.z * .3f};
    if (rear != rearDown) { rearDown = rear; camDir = norm(dir); }
    float rate = (ball ? 11 : 5) + 16 * stiff;
    if (camBlend > 0) { camBlend = fmaxf(0, camBlend - dt * 2 * cfg.v[S_CAM_TRANSITION]); rate = lerpf(rate, 5 * cfg.v[S_CAM_TRANSITION], camBlend); }
    if (dot(camDir, dir) < -.98f) camDir = norm(camDir + V3(-dir.y, dir.x, 0) * .2f);  // turn round rather than flip over
    camDir = norm(lerp(camDir, dir, 1 - expf(-dt * rate)));

    // Right stick swivels around the car and springs back
    float k = 1 - expf(-dt * cfg.v[S_CAM_SWIVEL] * 2.5f);
    float lx = input.action(A_LOOK_R) - input.action(A_LOOK_L), ly = input.action(A_LOOK_U) - input.action(A_LOOK_D);
    if (screen != SC_NONE) lx = ly = 0;
    lookYaw += (lx * 150 * D - lookYaw) * k;
    lookPitch += (ly * 40 * D - lookPitch) * k;

    float yaw = atan2f(camDir.y, camDir.x) + lookYaw, pitch = asinf(clampf(camDir.z, -1, 1)) + lookPitch;
    float orbit = clampf(pitch * .75f, -.5f, 1.2f);  // the camera drops as the target climbs
    V3 back(cosf(yaw) * cosf(orbit), sinf(yaw) * cosf(orbit), sinf(orbit));
    V3 pos = keepInside(focus - back * dist, 28);
    float look = clampf(pitch * .92f + cfg.v[S_CAM_ANGLE] * D, -1.45f, 1.45f);
    if (shake > 0) {
        if (cfg.on(S_CAM_SHAKE)) {
            float a = shake * shake * .02f;
            yaw += a * sinf(time * 71);
            look += a * sinf(time * 83);
        }
        shake = fmaxf(0, shake - dt * 2.2f);
    }
    cam.pos = pos;
    cam.rot = lookAlong({cosf(yaw) * cosf(look), sinf(yaw) * cosf(look), sinf(look)});
    cam.fov = cfg.v[S_FOV];
}

void Game::hud(const Snapshot& s) {
    char t[48];
    const CarView& me = s.cars[0];
    if (mode == M_MATCH) {
        // Scoreboard
        gfx::rect(470, 34, 110, 56, rgba(C_BLUE), -14);
        gfx::rect(700, 34, 110, 56, rgba(C_ORANGE), -14);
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
    float a = mode != M_DEMO && screen != SC_NONE ? 1 : alpha;
    Scene sc;
    sc.s = blend(prev, cur, a);
    bool frozen = mode != M_DEMO && screen != SC_NONE;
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
    sc.parts = parts;
    sc.numParts = MAX_PARTICLES;
    sc.time = time;
    sc.ballHidden = phase == P_GOAL;
    memcpy(sc.wheelSpin, wheelSpin, sizeof wheelSpin);

    gfx::begin(w, h);
    gfx::scene(sc);
    if (mode != M_DEMO && screen != SC_RESULT) hud(sc.s);
    if (screen != SC_NONE) menuDraw();
    if (cfg.on(S_SHOW_FPS)) {
        char t[80];
        snprintf(t, sizeof t, "%.0f FPS   %d TICKS/S   TICK %.2f MS", stats.fps, stats.ticks, stats.simMs);
        gfx::text(1228, 8, 20, rgba(C_WHITE), t, 2);
    }
    gfx::end();
    if (screen == SC_PLAY)  // the chosen car turns, the others wait at an angle
        for (int i = 0; i < 3; i++) {
            bool on = i == cfg.i(S_BODY);
            gfx::preview(i, 0, on ? 2.5f + time * .8f : 2.5f, 190 + i * 304.f, 472, 292, 164, on);
        }
}

void Game::pause() {
    input.releaseAll();
    if (mode != M_DEMO && screen == SC_NONE) open(SC_PAUSE);
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
}
