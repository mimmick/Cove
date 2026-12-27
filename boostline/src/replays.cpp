// Goal replays, seen through the eyes of the cars that mattered. The physics rest meanwhile: everything comes from the recording,
// and light walls, trails and flames are made again from it.
#include "game.h"
#include <cstdio>

constexpr float BEFORE = 2.4f, PASS_BEFORE = 1.6f, PASS_AFTER = .55f;  // seconds of play shown round a touch
constexpr float LONG = 3.3f;
constexpr float LAST = 1.5f, SLOW = .6f;  // the last man back: the final seconds again, slower
constexpr float REST = .55f;              // to see the explosion

void Game::replayStart() {
    const float end = replay.length();
    numClips = 0;
    if (end < .5f) { afterGoal(); return; }
    const int hero = scorer >= 0 ? scorer : touch[1 - lastGoal];
    float from = fmaxf(0, end - BEFORE);
    if (hero >= 0) {
        const float shot = replay.lastTouch(hero, end), pass = helper >= 0 && shot >= 0 ? replay.lastTouch(helper, shot) : -1;
        if (shot >= 0) from = fmaxf(0, shot - BEFORE);
        if (pass >= 0) {
            const float to = fminf(pass + PASS_AFTER, end - .4f), start = fmaxf(0, pass - PASS_BEFORE);
            if (to > start + .3f) { clips[numClips++] = {start, to, 1, int8_t(helper), "ASSIST"}; from = fmaxf(to, shot - PASS_BEFORE); }
        }
        if (from > end - .4f) from = fmaxf(0, end - .8f);
        const char* what = scorer >= 0 ? "GOAL" : "OWN GOAL";
        if (shot >= 0 && end - shot > LONG) {  // a ball that takes its time: only how it set off and how it went in
            clips[numClips++] = {from, shot + LONG - 2, 1, int8_t(hero), what};
            from = end - 1.6f;
        }
        clips[numClips++] = {from, end, 1, int8_t(hero), what};
    }
    // Whoever was nearest to stopping it, or keeping goal
    Snapshot s = cur;
    replay.at(end - .3f, s);
    int last = -1;
    float near = 2600;
    for (int i = 0; i < s.numCars; i++) {
        const CarView& c = s.cars[i];
        if (c.team == lastGoal || c.demoed || i == hero) continue;
        const float d = len(c.pos - s.ballPos) - (c.keeper ? 1500 : 0);
        if (d < near) { near = d; last = i; }
    }
    if (last >= 0) clips[numClips++] = {fmaxf(0, end - LAST), end, SLOW, int8_t(last), s.cars[last].keeper ? "GOALKEEPER" : "LAST DEFENDER"};
    if (!numClips) { afterGoal(); return; }
    phase = P_REPLAY;
    phaseTime = bannerTime = 0;
    skip = false;
    mark = Mark();
    markTime = 0;
    pinched = 0;
    waveT = 9;
    resets = 0;
    for (Sway& w : sway) w = Sway();
    replayCut(0);
}

// Goes to the start of a clip. What the cars left behind in the seconds before it is laid out first
void Game::replayCut(int k) {
    clip = k;
    const Clip& c = clips[k];
    replayRest = 0;
    for (Particle& p : parts) p.life = 0;
    for (Pulse& p : pulses) p.t = Pulse::LIFE;
    for (Trail& t : trails) memset(t.on, 0, sizeof t.on);
    for (Flash& f : flash) f = Flash();
    for (float& f : tail.fast) f = 0;
    hot = Flash();
    physics::clearWalls();
    const float lead = fminf(c.from, 4);
    for (replayAt = c.from - lead; replayAt < c.from; replayAt += TICK_DT) {
        replay.at(replayAt, cur);
        physics::layWalls(cur);
        if (c.from - replayAt < 1) { tickCount++; leaveTrails(); }
    }
    replayAt = c.from;
    replay.at(replayAt, cur);
    prev = cur;
    replayFrame = int(replayAt / Replay::DT);
    eyes = Player();
    eyes.car = c.car;
    eyes.cam.fov = 100;
    const CarView& car = cur.cars[c.car];
    gaze = car.rot.f;
    headUp = car.rot.u;
}

void Game::replayTick() {
    if (skip) { replayEnd(); return; }
    const Clip& c = clips[clip];
    const CarView& me = cur.cars[eyes.car];
    audio::engine(clampf(len(me.vel) / 2300, 0, 1), 1, me.boosting && !replayRest, !me.demoed && !replayRest);
    prev = cur;
    if (replayRest > 0) {
        if ((replayRest -= TICK_DT) > 0) return;
        if (clip + 1 < numClips) replayCut(clip + 1); else replayEnd();
        return;
    }
    auto loudness = [&](V3 p) { return 1 / (1 + len(p - eyes.cam.pos) / 1800); };
    replayAt += TICK_DT * c.speed;
    if (replayAt >= c.to) {
        if (c.to < replay.length() - .01f) { replayCut(clip + 1); return; }  // there is always another one after such a clip
        replayRest = REST;
        const V3 at = cur.ballPos;
        for (int k = 0; k < 90; k++) emit(at, V3(rnd() * 1700, rnd() * 1700, 300 + rnd() * 1300), 48, 1.3f, k % 3 ? rgba(lastGoal ? C_ORANGE : C_BLUE) : rgba(C_WHITE));
        audio::play(SFX_GOAL, .7f);
        return;
    }
    replay.at(replayAt, cur);
    physics::layWalls(cur);
    leaveTrails();
    if (tickCount % BallTail::TICKS == 0) {
        tail.p[tail.head] = cur.ballPos;
        tail.fast[tail.head] = BallTail::heat(cur.ballVel);
        tail.head = (tail.head + 1) % BallTail::N;
    }
    for (int i = 0; i < cur.numCars; i++) {
        if (!cur.cars[i].demoed && i != eyes.car) exhaust(i);
        wheelSpin[i] = fmodf(wheelSpin[i] + dot(cur.cars[i].vel, cur.cars[i].rot.f) * TICK_DT * c.speed / 15, 2 * float(M_PI));
    }
    while (replayFrame < int(replayAt / Replay::DT)) {  // what happened since the frame before
        const Replay::Frame& f = replay.frame(++replayFrame);
        if (f.by >= 0 && f.force > 3) {
            const V3 n = norm(cur.ballPos - cur.cars[f.by].pos);
            const uint32_t color = f.hit ? C_HIT[f.hit] : C_WHITE;
            hueTo = cur.cars[f.by].team ? 1 : -1;
            audio::play(SFX_HIT, clampf(f.force / 75.f, .25f, 1) * loudness(cur.ballPos) * 1.4f);
            if (f.hit) { hot = flash[f.by] = {1, color}; ripple(n * -91, -n, color, true); }
            for (int k = 0; k < 8; k++) emit(cur.ballPos - n * 80, V3(rnd(), rnd(), rnd()) * 600, 14, .3f, rgba(color));
        }
        if (f.bumper >= 0) { bumped[f.bumper] = 1; audio::play(SFX_BUMPER, loudness(cur.ballPos)); }
        for (int i = 0; i < cur.numCars; i++)
            if (f.demoed >> i & 1) {
                audio::play(SFX_DEMO, loudness(cur.cars[i].pos));
                for (int k = 0; k < 20; k++) emit(cur.cars[i].pos, V3(rnd() * 900, rnd() * 900, 300 + rnd() * 700), 34, .8f, k & 1 ? rgba(C_YELLOW) : rgba(C_ORANGE));
            }
    }
}

void Game::replayEnd() {
    for (Particle& p : parts) p.life = 0;
    physics::clearWalls();
    physics::read(cur);
    prev = cur;
    for (Player& p : players) p.jumpBlocked = true;
    skip = false;
    afterGoal();
}

// The driver looks where the car goes, and turns their head as far as it takes to keep the ball in view. A flip does not swing
// the picture round: the head stays behind while the car turns under it.
void Game::look(Player& p, const Snapshot& s, float dt) {
    const CarView& c = s.cars[p.car];
    const V3 seat = c.pos + c.rot.u * 26 + c.rot.f * 14;
    if (!c.demoed) p.cam.pos = seat;
    const V3 to = norm(s.ballPos - p.cam.pos);
    const float ease = 1 - expf(-dt * 7);
    V3 nose = c.onGround || dot(c.rot.f, gaze) > .3f ? c.rot.f : gaze;
    gaze = norm(gaze + (nose - gaze) * ease);
    constexpr float KEEP = .93f, SIDE = .368f;  // the ball is never more than 22 degrees from the middle
    V3 want = gaze;
    const float on = dot(gaze, to);
    if (on < KEEP) {
        const V3 away = gaze - to * on;
        want = to * KEEP + (len(away) > .01f ? norm(away) : c.rot.u) * SIDE;
    }
    if (!dt || p.steep == 0) { headUp = c.rot.u; p.steep = 1; p.cam.rot.f = want; }  // the first look after a cut
    V3 f = norm(p.cam.rot.f + (want - p.cam.rot.f) * (1 - expf(-dt * 14)));
    headUp = norm(headUp + (c.rot.u - headUp) * ease + V3(0, 0, .001f));
    V3 up = V3(0, 0, 1) + headUp * .7f;  // leans with the car, though never upside down
    V3 r = cross(up, f);
    if (len(r) < .15f) r = r + p.cam.rot.r * .3f;  // straight up or down: as it was
    p.cam.rot.f = f;
    p.cam.rot.r = norm(r - f * dot(r, f));
    p.cam.rot.u = cross(f, p.cam.rot.r);
    p.cam.fov = 100;
}

void Game::replayView() {
    const Clip& c = clips[clip];
    const uint32_t team = cur.cars[c.car].team ? C_ORANGE : C_BLUE;
    if (cfg.on(S_NAMEPLATES)) nameplates(cur, eyes);
    gfx::rect(0, 0, 1280, 46, rgba(C_INK), 0);
    gfx::rect(0, 640, 1280, 80, rgba(C_INK), 0);
    gfx::rect(52, 22, 250, 50, rgba(C_YELLOW), -14);
    gfx::text(170, 24, 40, rgba(C_INK), "GOAL REPLAY", 1);
    char t[48];
    const float w = gfx::textWidth(38, names[c.car]) + 48;
    gfx::rect(52, 622, w, 50, rgba(team), -14);
    gfx::text(52 + w / 2 - 7, 625, 38, rgba(C_WHITE), names[c.car], 1);
    if (c.car == scorer) snprintf(t, sizeof t, "%s   %.0f KM/H", c.what, goalSpeed * .036f); else snprintf(t, sizeof t, "%s", c.what);
    gfx::text(66 + w, 648, 30, rgba(C_YELLOW), t);
    if (phaseTime > .3f) gfx::text(1228, 650, 28, rgba(0xc9c4ec), input.kind == KEYBOARD ? "PRESS ANY KEY TO SKIP" : "PRESS ANY BUTTON TO SKIP", 2);
}
