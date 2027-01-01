#include "game.h"
#include "arena_mesh.h"
#include "audio.h"
#include <algorithm>
#include <cstdio>

static constexpr int64_t SEC = 1000000000;
static constexpr float CELEBRATION = 5.7f, BRIEF = 4;  // seconds after a goal without gravity, and with a replay to come
static constexpr int MAX_CATCH_UP = 24;  // 200 ms: below 5 fps the game slows down instead of freezing

void Game::init(const char* dir, int64_t now) {
    cfg.load(dir);
    gfx::arena(cfg.i(S_ARENA));  // before anything is built
    physics::prepare();
    applyVolumes();
    start(M_MENU);
    open(SC_MAIN);
    resync(now);
}
void Game::resync(int64_t now) {
    tickTime = lastFrame = now;
}

// Every bot gets a different one each match
static const char* const BOT_NAMES[] = {
    "NOVA", "PIXEL", "TURBO", "COMET", "VOLT", "NITRO", "ECHO", "BLITZ", "RAZOR", "ORBIT", "GLITCH", "VECTOR",
    "JINX", "LASER", "QUASAR", "RIPTIDE", "SABLE", "TEMPO", "VANDAL", "WRAITH", "ZENITH", "APEX", "BYTE", "CIPHER",
    "DYNAMO", "EMBER", "FLUX", "GIZMO", "HALO", "INDIGO", "KARMA", "LUMEN", "MIRAGE", "NEBULA", "OZONE", "PRISM",
    "ROGUE", "STATIC", "TALON", "ULTRA"};
static constexpr int NUM_NAMES = int(sizeof BOT_NAMES / sizeof *BOT_NAMES);

void Game::botNames(char (*to)[12]) {
    uint64_t used = 0;
    for (int i = 0; i < MAX_CARS; i++) {
        int k;
        do k = int((rnd() + 1) * .5f * NUM_NAMES) % NUM_NAMES; while (used >> k & 1);
        used |= 1ull << k;
        snprintf(to[i], sizeof to[i], "%s", BOT_NAMES[k]);
    }
}
void Game::naming(int i, const char* bot) {
    if (who[i]) snprintf(names[i], sizeof names[i], "PLAYER %d", who[i]); else snprintf(names[i], sizeof names[i], "%s", bot);
}

void Game::start(Mode m) {
    mode = m;
    if (m == M_MENU) return;  // nothing to simulate
    physics::init();          // built on another thread since the game opened
    int n = m == M_FREE ? 1 : cfg.i(S_TEAM_SIZE) + 1, count[2] = {};
    uint8_t bodies[MAX_CARS];
    char bot[MAX_CARS][12];
    if (net.on) {  // the host has seen to all of this
        n = net.line.n;
        memcpy(bodies, net.line.body, sizeof bodies);
        memcpy(bot, net.line.bot, sizeof bot);
        memcpy(who, net.line.who, sizeof who);
    } else {
        for (int p = 0; p < numPlayers; p++) count[players[p].team]++;
        n = std::max({n, count[0], count[1]});  // bots fill whatever is left
        for (int i = 0; i < MAX_CARS; i++) bodies[i] = uint8_t((i * 3 + 1) % NUM_BODIES);
        if (numPlayers == 1) { players[0] = Player(); players[0].body = uint8_t(cfg.i(S_BODY)); }
        for (uint8_t& w : who) w = 0;
    }
    int next[2] = {0, n}, driven = 0;  // the blue cars come first
    for (int p = 0; p < numPlayers; p++) {
        Player& k = players[p];
        if (!net.on) { k.car = next[k.team]++; who[k.car] = uint8_t(p + 1); } else k.team = k.car >= n;
        k.idle = 0;
        k.away = k.skip = false;
        for (Player::Award& a : k.awards) a.t = 0;
        k.pad = numPlayers > 1 ? &input.player[p] : &input;
        k.ballCam = true;
        k.blend = k.shake = k.lookYaw = k.lookPitch = 0;
        bodies[k.car] = k.body;
        driven |= 1 << k.car;
    }
    input.playing = numPlayers > 1 ? numPlayers : 0;
    layout();
    physics::newMatch(n, m == M_FREE ? 0 : n, bodies, cfg.v[S_DODGE_DEADZONE], driven);
    physics::replica(net.guest);
    physics::setUnlimitedBoost(m == M_FREE && cfg.on(S_FREE_BOOST));
    for (int i = 0; i < MAX_CARS; i++) { bots[i] = Bot(); bots[i].human = human(i); bots[i].rng = 1234567u * (i + 1) + rng; in[i] = CarInput(); }
    rng ^= uint32_t(tickTime / 1000) | 1;  // so that matches differ
    if (!rng) rng = 7;
    if (!net.on) botNames(bot);
    for (int i = 0; i < MAX_CARS; i++) naming(i, bot[i]);
    for (Particle& p : parts) p.life = 0;
    shot = 0;
    goals = 0;
    score[0] = score[1] = 0;
    for (Tally& t : tally) t = Tally();
    clock = cfg.v[S_MATCH_MIN] * 60;
    overtime = false;
    ev = TickEvents();
    bannerTime = noteTime = 0;
    for (Feed& f : feed) f.t = 0;
    kickoff();
    prev = cur;
}

// However many play, the views together fill the whole screen
void Game::layout() {
    const bool side = cfg.i(S_SPLIT) == 1;
    const int n = numPlayers;
    for (int p = 0; p < n; p++) {
        Player& k = players[p];
        k.x = k.y = 0; k.w = 1280; k.h = 720;
        // Two share the screen in halves. With three, the first keeps a half and the others share the second.
        const bool half = n == 2 || (n == 3 && p == 0);
        const int row = n == 4 ? p / 2 : side && n == 3 ? p - 1 : p > 0, col = n == 4 ? p % 2 : side ? p > 0 : p - 1;
        if (n > 1) {
            if (!half || !side) { k.h = 360; k.y = half ? p * 360.f : row * 360.f; }
            if (!half || side) { k.w = 640; k.x = half ? p * 640.f : col * 640.f; }
        }
        const float big = n == 1 ? 1 : half ? 1.35f : 1.55f;  // how much smaller its interface is
        k.W = k.w * big; k.H = k.h * big;
        k.cam.aspect = k.w / k.h;
    }
}

void Game::kickoff() {
    if (phase == P_GOAL && mode == M_MATCH) audio::play(SFX_LAND);
    physics::kickoff();
    if (net.guest) netWorld(); else net.round++;
    physics::read(cur);
    prev = cur;
    phase = mode == M_MATCH ? P_COUNTDOWN : P_LIVE;
    phaseTime = 0;
    clockRunning = false;
    for (Bot& b : bots) { b.opener = -1; b.ruse = R_NONE; b.dash = b.recover = 0; }
    for (Bot& b : bots) b.dodge = b.reverse = b.stuck = b.air = b.flip = b.hop = b.kick = b.again = 0;
    for (Player& p : players) {
        const V3 f = cur.cars[p.car].rot.f;
        p.jumpBlocked = true;
        p.yaw = atan2f(f.y, f.x);
        p.pitch = p.run = p.fast = p.steep = 0;
    }
    for (int t = 0; t < 2; t++) touch[t] = passer[t] = assist[t] = -1;
    for (auto* t : {saveTime, shotTime, clearTime, centreTime, hitTime}) for (int i = 0; i < MAX_CARS; i++) t[i] = -999999;
    aerial = distant = backwards = 0;
    replay.clear(cur.numCars);
    resets = offBall = offRoof = stunt = 0;
    hueTo = pinched = 0;
    mark = Mark();
    hot = Flash();
    for (Flash& f : flash) f = Flash();
    for (float& b : bumped) b = 0;
    goalT = 9;
    alarm[0] = alarm[1] = 0;
    for (Player& p : players) p.cheerTime = 0;
    for (Sway& w : sway) w = Sway();
    for (Pulse& p : pulses) p.t = Pulse::LIFE;
    for (Trail& t : trails) memset(t.on, 0, sizeof t.on);
}

int Game::update(int64_t now) {
    int n = 0;
    netUpdate(now);
    const int64_t step = int64_t(float(SEC / TICK_HZ) * net.pace);
    // Ticks run as soon as the time they cover begins, with every input known so far. The picture can
    // then show the present moment inside the newest tick, instead of trailing it by a whole tick.
    while (tickTime < now) {
        tickTime += step;
        InputEvent e;
        while (input.popBefore(tickTime, e)) {
            const bool trigger = input.joinPress(e);
            const bool fresh = (e.code & AXIS_FLAG) || !input.down(e.dev, e.code);
            input.setSolo(screen == SC_NONE && numPlayers == 1);
            input.apply(e);
            if (trigger && (screen == SC_JOIN || screen == SC_LOBBY)) {
                InputEvent confirm = e;
                confirm.code = key::BTN_A;
                joinKey(confirm);
                continue;
            }
            if (!(e.code & AXIS_FLAG) && fresh && numPlayers > 1 && input.claim(e)) { audio::play(SFX_PAD_BIG); for (Player& p : players) p.jumpBlocked = true; if (!input.anyLost()) gone = false; continue; }
            if (!(e.code & AXIS_FLAG) && e.value > 0 && fresh) menuKey(e);
        }
        tick();
        if (++n == MAX_CATCH_UP) { tickTime = now; break; }
    }
    netSend();
    alpha = clampf(1 - float(tickTime - now) / step, 0, 1);
    frameDt = clampf(float(now - lastFrame) / SEC, 0, .1f);
    lastFrame = now;
    return n;
}

// Which team the players are on, or -1 if they are on both
int Game::side(bool everyone) const {
    int team = -1;
    if (everyone) {
        for (int i = 0; i < cur.numCars; i++) if (who[i]) { if (team >= 0 && cur.cars[i].team != team) return -1; team = cur.cars[i].team; }
        return team;
    }
    for (int p = 0; p < numPlayers; p++) {
        if (p && players[p].team != team) return -1;
        team = players[p].team;
    }
    return team;
}
// The chosen level, moved a little by how the player has been doing: opponents keep up with somebody who wins and ease off
// for somebody who loses. With all the players on one team, its bots are a little better than the others, though not by a whole level
float Game::botLevel(int team) const {
    const int us = side(true);
    if (us < 0) return cfg.v[S_BOT_SKILL];
    const float form = cfg.v[S_FORM], theirs = cfg.v[S_BOT_SKILL] + .6f * form;
    return team != us || allAway() ? theirs : fmaxf(theirs, cfg.v[S_BOT_SKILL]) + MATES;
}
void Game::adapt(int winner, float by) {
    if (mode != M_MATCH || net.guest || side(true) < 0 || autopilot || allAway()) return;
    settingsDirty = true;
    cfg.v[S_FORM] = clampf(cfg.v[S_FORM] + (winner == side(true) ? by : -by), -1, 1);
}

// Whoever sits in for a player is as good as the bots they play against
float Game::levelOf(int car) const { const int team = cur.cars[car].team; return botLevel(!who[car] || autopilot || side(true) < 0 ? team : 1 - team); }
void Game::swapDriver(int car, bool human) {
    const uint32_t dice = bots[car].rng;
    bots[car] = Bot();
    bots[car].rng = dice;
    bots[car].human = human;
    in[car] = CarInput();
}
void Game::idlers() {
    for (int p = 0; p < numPlayers; p++) {
        Player& k = players[p];
        const bool here = k.pad->touched() || mode != M_MATCH || autopilot;
        if (here) k.idle = 0; else if (phase == P_LIVE) k.idle += TICK_DT;  // not while there is nothing to do
        const bool away = k.idle >= IDLE;
        if (away == k.away) continue;
        k.away = away;
        swapDriver(k.car, !away);
    }
}
void Game::playerInput(Player& p, CarInput& c) {
    const Pad& input = *p.pad;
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
    if (input.kind == REMOTE && cfg.on(S_REMOTE_ASSIST)) {
        // Most TV remotes report one key at a time, so the car drives itself forward
        c.boost |= c.throttle > .5f && cur.cars[p.car].onGround;
        if (c.throttle >= 0) c.throttle = 1;
    }
    if (p.jumpBlocked) { if (c.jump) c.jump = false; else p.jumpBlocked = false; }
}

void Game::tick() {
    tickCount++;
    if (tickCount % 60 == 0) devices();
    input.setSolo(screen == SC_NONE && numPlayers == 1);
    menuTick();
    if (tickCount % 12 == 0) {  // full stands in a match, hushed while it is paused, and tense at the end
        const bool match = mode == M_MATCH;
        const float late = overtime ? 1 : clock < 30 ? 1 - clock / 45 : 0;
        audio::playMusic(!match || cfg.on(S_MATCH_MUSIC));
        audio::scene(!match ? 0 : screen == SC_NONE || phase == P_OVER ? 1 : .35f, match && phase != P_OVER ? late : 0, match && phase == P_GOAL);
    }
    if ((screen != SC_NONE && !net.on) || (net.on && !netTick())) { audio::quiet(); return; }  // a match with others goes on behind the menus
    phaseTime += TICK_DT;
    if (bannerTime > 0) bannerTime -= TICK_DT;
    if (noteTime > 0) noteTime -= TICK_DT;
    for (Feed& f : feed) if (f.t > 0) f.t -= TICK_DT;

    if (screen == SC_NONE) {
        static bool resetDown = false;
        for (int p = 0; p < numPlayers; p++) {
            Player& k = players[p];
            const bool b = k.pad->held(A_BALLCAM);
            if (b && !k.camDown) { k.ballCam = !k.ballCam; k.blend = 1; }
            k.camDown = b;
        }
        const bool r = input.held(A_RESET);
        if (r && !resetDown && mode == M_FREE) drill(4);
        if (drillWait >= 0) { if (mode == M_FREE) drill(drillWait); drillWait = -1; }
        if (mode == M_MATCH && numPlayers == 1 && !net.on && !hinted && input.second > tickTime - SEC / 2) { hinted = true; notice("2 PLAYERS?  USE SPLIT SCREEN"); }
        resetDown = r;
    }

    prev = cur;
    if (net.guest) netOwn();
    if (phase == P_COUNTDOWN) {
        const float before = phaseTime - TICK_DT;
        const bool go = phaseTime > 3 - TICK_DT / 2;  // after the same number of ticks on every device
        if (go || int(before) != int(phaseTime) || before <= 0) audio::play(go ? SFX_COUNT_GO : SFX_COUNT_LOW);
        if (go) { phase = P_LIVE; phaseTime = 0; crowd(SFX_CLAP, .7f, 0); }
        audio::engine(0, 0, false, true);
        engines();
        return;
    }
    if (phase == P_OVER) { audio::quiet(); return; }
    if (phase == P_REPLAY) { replayTick(); return; }

    if (net.guest) netPredict(); else {
        idlers();
        int people = 0;
        for (int i = 0; i < cur.numCars; i++) {
            if (!human(i)) continue;
            people++;
            const int p = driver(i);
            if (p < 0) in[i] = netDrive(i).c; else if (screen == SC_NONE) playerInput(players[p], in[i]); else in[i] = CarInput();
        }
        // They look again right after a touch, and otherwise thirty times a second
        if ((tickCount % 4 == 0 || (ev.lastTouch >= 0 && ev.ballHit > 100)) && cur.numCars > people) {
            predictBall(cur, path);
            timeCars(cur, path, cfg.v[S_BOT_SKILL]);
            sharePlans(cur, path, bots);
            for (int i = 0; i < cur.numCars; i++) if (!human(i)) bots[i].think(cur, path, i, levelOf(i), bots);
        }
        for (int i = 0; i < cur.numCars; i++) if (!human(i)) { bots[i].act(cur, i); in[i] = bots[i].out; }
        if (phase == P_GOAL && mode != M_FREE) hideBall();

        physics::tick(in, cur, ev);
        if (ev.lastTouch >= 0 && !human(ev.lastTouch)) bots[ev.lastTouch].finish(cur, ev, levelOf(ev.lastTouch));
        for (int i = 0; i < cur.numCars; i++) if (ev.reset >> i & 1 && !human(i)) bots[i].fresh(cur, i);
    }
    if (phase == P_LIVE && mode == M_MATCH) {
        CarBits ballCams = 0xffff;
        for (int p = 0; p < numPlayers; p++) if (!players[p].ballCam) ballCams &= ~(1 << players[p].car);
        if (net.on && !net.guest) for (int i = 0; i < cur.numCars; i++) if (seat(i) < 0 && human(i) && !netDrive(i).ballCam) ballCams &= ~(1 << i);
        if (!net.goalIn) replay.add(cur, ev, ballCams);  // a guest has seen the ball go in before it hears that it counts
        if (ev.goalFor >= 0 && !net.guest) replay.close(cur);
    }
    events(ev);
    if (net.guest) netTold(); else if (net.on) netLog();
    springs();
    for (int i = 0; i < cur.numCars; i++)
        wheelSpin[i] = fmodf(wheelSpin[i] + dot(cur.cars[i].vel, cur.cars[i].rot.f) * TICK_DT / 15, 2 * float(M_PI));

    if (phase == P_GOAL) {
        if (net.guest) return;
        if (mode == M_FREE) {  // drive on: only the ball goes back
            if (phaseTime > 1.4f) { physics::placeBall({0, 0, 300}, {}); phase = P_LIVE; phaseTime = 9; }
        } else if (phaseTime > (cfg.on(S_REPLAYS) ? BRIEF : CELEBRATION)) {
            if (mode == M_MATCH && cfg.on(S_REPLAYS)) replayStart(); else afterGoal();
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
    if (!net.guest && !overtime && clock <= 0 && cur.ballPos.z < 100) {
        audio::play(SFX_WHISTLE);
        audio::play(SFX_CHEER, score[0] == score[1] ? .6f : 1);
        if (score[0] == score[1]) {
            overtime = true;
            snprintf(banner, sizeof banner, "OVERTIME");
            bannerTime = 3;
            kickoff();
        } else {
            phase = P_OVER;
            adapt(score[1] > score[0], .15f);
            open(SC_RESULT);
        }
    }
}

// The body squats when it speeds up, dives when it brakes, leans out of a turn, dips on landing and
// hangs a little higher over its wheels in the air. A damped spring for each, a few units of travel.
void Game::springs() {
    for (int i = 0; i < cur.numCars; i++) {
        const CarView &c = cur.cars[i], &was = prev.cars[i];
        Sway& w = sway[i];
        const V3 push = c.vel - was.vel;
        float lift = 1.8f, pitch = 0, roll = 0, lean = 0;
        if (c.onGround && !c.demoed) {
            lift = 0;
            pitch = .034f * clampf(dot(push, c.rot.f) * TICK_HZ / 2600, -1, 1);
            roll = .042f * clampf(dot(push, c.rot.r) * TICK_HZ / 3600, -1, 1);
            lean = clampf(dot(push, c.rot.r) * TICK_HZ / 5000, -.6f, .6f);  // a cycle goes the other way, and further
            const float hit = dot(push, c.rot.u);  // the floor pushing back, spread over a few ticks
            if (hit > 5) w.vLift = fmaxf(w.vLift - hit * .2f, -90);
        }
        auto spring = [](float& x, float& v, float to) {
            constexpr float K = 20;  // radians a second
            v += ((to - x) * K * K - v * .9f * K) * TICK_DT;
            x += v * TICK_DT;
        };
        spring(w.lift, w.vLift, lift);
        spring(w.pitch, w.vPitch, pitch);
        spring(w.roll, w.vRoll, roll);
        w.lean += (lean - w.lean) * .06f;
    }
}

void Game::afterGoal() {
    if (net.guest) return;  // the host knows
    if (mode == M_MATCH && (overtime || clock <= 0) && score[0] != score[1]) { phase = P_OVER; adapt(score[1] > score[0], .15f); open(SC_RESULT); }
    else kickoff();
}
void Game::leaveTrails() {
    if (++trailTick % Trail::TICKS) return;
    for (int i = 0; i < cur.numCars; i++) {
        const CarView& c = cur.cars[i];
        Trail& t = trails[i];
        t.p[t.head] = c.pos - c.rot.f * 34 - c.rot.u * 6;
        t.side[t.head] = c.rot.r * Trail::wide(c.body);
        t.up[t.head] = c.rot.u;
        t.on[t.head] = c.demoed ? 0 : uint8_t((c.supersonic ? 1 : 0) | (c.boosting ? 2 : 0));
        t.head = (t.head + 1) % Trail::N;
    }
}
void Game::exhaust(int i) {
    const CarView& c = cur.cars[i];
    if (!c.boosting || tickCount % 3) return;
    emit(c.pos - c.rot.f * 96 + c.rot.u * 7, c.vel * .7f - c.rot.f * 350 + V3(rnd(), rnd(), rnd()) * 260, 7, .3f, tickCount % 2 ? rgba(C_WHITE) : rgba(NEON[c.team]));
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
// The stands react, but not to everything: `wait` seconds must have passed since the last time
void Game::crowd(Sfx what, float gain, float wait) {
    if (mode != M_MATCH || tickCount - crowdTime < wait * TICK_HZ) return;
    crowdTime = tickCount;
    crowdGain = gain;
    audio::play(what, gain);
}
// The ball is out of sight after a goal, so it stays in the upper corner furthest from the floating cars
void Game::hideBall() {
    V3 best;
    float far = -1;
    for (int k = 0; k < 4; k++) {
        const V3 at((k & 1 ? 1 : -1) * (field::X - 1250), (k & 2 ? 1 : -1) * (field::Y - 1244), 1700);
        float near = 1e9f;
        for (int i = 0; i < cur.numCars; i++) if (!cur.cars[i].demoed) near = fminf(near, len(cur.cars[i].pos - at));
        if (near > far) { far = near; best = at; }
    }
    physics::placeBall(best, {});
}
void Game::notice(const char* text) {
    snprintf(note, sizeof note, "%s", text);
    noteTime = 3;
    audio::play(SFX_WARN);
}
void Game::feedAdd(int by, int on, const char* what) {
    if (net.guest && !net.telling) return;
    netSay(Say::FEED, by, on, 0, what);
    for (int i = 3; i > 0; i--) feed[i] = feed[i - 1];
    auto team = [&](int i) { return uint8_t(i >= 0 ? cur.cars[i].team : 0); };
    feed[0] = {int8_t(by), int8_t(on), team(by), team(on), what, 5};
}

// Free play: sends the ball somewhere useful, from the D-pad of a gamepad or keys 1 to 4
void Game::drill(const InputEvent& e) {
    using namespace key;
    constexpr uint16_t DIGIT_1 = 8;
    int k = -1;
    if (input.kindOf(e.dev) == GAMEPAD && e.code >= DPAD_UP && e.code <= DPAD_RIGHT) k = e.code - DPAD_UP;
    else if (e.code >= DIGIT_1 && e.code < DIGIT_1 + 4) k = e.code - DIGIT_1;
    if (k < 0 || !input.drives(e.dev)) return;
    if (e.code >= DPAD_UP) input.apply({e.t, e.code, e.gamepad, 0, e.dev});  // the same keys steer on a TV remote
    drill(k);
}
void Game::drill(int k) {
    if (phase != P_LIVE || cur.cars[0].demoed) return;
    const CarView& c = cur.cars[0];
    V3 f = flat(c.rot.f);
    f = len(f) > .1f ? norm(f) : V3(0, 1, 0);
    if (k == 4) { physics::placeBall(V3(c.pos.x * .6f, clampf(c.pos.y + 1500, 1144 - field::Y, field::Y - 1144), 400), {rnd() * 300, rnd() * 300, 500}); return; }
    const V3 run = flat(c.vel);
    auto inside = [](V3 p) { const V3 q = keepInside({p.x, clampf(p.y, 544 - field::Y, field::Y - 544), 1000}, 400); return V3(q.x, q.y, p.z); };
    if (k == 0) physics::placeBall(inside(c.pos + f * 700 + V3(0, 0, 260)), run + f * 250 + V3(0, 0, 1250));      // up for an aerial
    else if (k == 1) physics::placeBall(inside(c.pos + f * 10 + V3(0, 0, 175)), c.vel);                           // onto the roof
    else if (k == 2) {                                                                                             // a pass across the far goal
        const float side = c.pos.x > 0 ? -1 : 1;
        physics::placeBall({side * (field::X - 1000), field::Y - 2944 + rnd() * 500, 200}, {-side * (1000 + rnd() * 250), 250 + rnd() * 200, 650 + rnd() * 150});
    } else {                                                                                                       // a shot to save
        const V3 from(rnd() * 1900, 5544 - field::Y + rnd() * 900, 200), to(rnd() * 620, -field::Y, 350 + rnd() * 250);
        const float t = 2.1f + rnd() * .3f;
        physics::placeBall(from, V3((to.x - from.x) / t, (to.y - from.y) / t, (to.z - from.z) / t + 325 * t));
    }
    audio::play(SFX_PAD);
}

// Keeps score of passes and saves. Runs on every tick that a car touches the ball.
void Game::touched(int by, bool caught) {
    const int team = cur.cars[by].team, other = 1 - team;
    if (net.guest) { touch[team] = by; passTime[team] = tickCount; return; }  // only the host judges
    BallPath was, now;
    predictBall(prev, was);
    predictBall(cur, now);
    // A save turns away a ball that was on course for the car's own goal
    if (mode == M_MATCH && phase == P_LIVE && was.goal == team && was.goalTime < 2.5f && (now.goal != team || caught) && tickCount - saveTime[by] > 3 * TICK_HZ) {
        const bool epic = was.goalTime < .4f;
        saved(by, epic);
        feedAdd(by, -1, epic ? "EPIC SAVE" : "SAVE");
        const float loud = .45f + .85f * clampf(len(prev.ballVel) / 3500, 0, 1);  // the faster the shot it stopped, the louder
        crowd(SFX_CLAP, loud, 0);
        netSay(Say::CROWD, SFX_CLAP, -1, int(loud * 100));
        saveTime[by] = tickCount;
    }
    if (mode == M_MATCH && phase == P_LIVE) judge(by, was, now);
    if (passer[team] >= 0 && passer[team] != by) { assist[team] = passer[team]; assistTime[team] = passTime[team]; }
    passer[team] = by;
    passTime[team] = tickCount;
    if (now.goal != team) passer[other] = assist[other] = -1;  // a touch that does not stop the shot leaves the pass standing
    touch[team] = by;
}

float Game::loud(V3 p) const {  // for whoever is nearest
    float near = 1e9f;
    for (int i = 0; i < numPlayers; i++) near = fminf(near, len(p - players[i].cam.pos));
    return 1 / (1 + near / 1800);
}
// How something sounds from where it is to whoever is nearest: how loud, how far to the right and how muffled. What is behind is duller
audio::Place Game::ear(V3 p) const {
    const Camera* cam = phase == P_REPLAY ? &eyes.cam : &players[0].cam;
    if (phase != P_REPLAY)
        for (int i = 1; i < numPlayers; i++) if (len(p - players[i].cam.pos) < len(p - cam->pos)) cam = &players[i].cam;
    const V3 d = p - cam->pos;
    const float far = len(d), k = 1 / (far + 250), behind = fmaxf(0, -dot(d, cam->rot.f) * k);
    return {(1 - .2f * behind) / (1 + far / 2600), dot(d, cam->rot.r) * k * .9f, clampf(.65f * behind + far / 16000, 0, .85f)};
}
void Game::hear(Sfx s, V3 p, float gain) const {
    const audio::Place e = ear(p);
    audio::play(s, gain, e.pan, e.dull);
}
// The engines of everyone who is not at the screen
void Game::engines() const {
    audio::Far all[MAX_CARS];
    for (int i = 0; i < cur.numCars; i++) {
        const CarView& c = cur.cars[i];
        if (c.demoed || (phase == P_REPLAY ? i == eyes.car : seat(i) >= 0)) continue;
        const audio::Place e = ear(c.pos);
        const Camera& cam = phase == P_REPLAY ? eyes.cam : players[0].cam;
        const float nears = dot(c.vel, norm(cam.pos - c.pos));  // its pitch drops as it goes by
        all[i] = {clampf(len(c.vel) / 2300, 0, 1), 1 + clampf(nears / 16000, -.15f, .15f), c.boosting ? 1.f : 0.f, 1.15f * e.gain * e.gain, e.pan, e.dull};
    }
    audio::others(all);
}
void Game::events(const TickEvents& e) {
    float speed = 0, throttle = 0;
    bool boosting = false, alive = false;
    for (int p = 0; p < numPlayers; p++) {  // one engine sound for everyone at the screen: the hardest at work
        const CarView& c = cur.cars[players[p].car];
        speed = fmaxf(speed, len(c.vel) / 2300);
        throttle = fmaxf(throttle, fabsf(in[players[p].car].throttle));
        boosting |= c.boosting;
        alive |= !c.demoed;
    }
    audio::engine(clampf(speed, 0, 1), throttle, boosting, alive);
    engines();
    auto jolt = [&](int car, float k) { for (int p = 0; p < numPlayers; p++) if (car < 0 || players[p].car == car) players[p].shake = fmaxf(players[p].shake, k); };
    auto isPlayer = [&](int car) { for (int p = 0; p < numPlayers; p++) if (players[p].car == car) return true; return false; };
    if (e.ballHit > 60) {
        hear(SFX_HIT, cur.ballPos, clampf(e.ballHit / 1500, .25f, 1) * loud(cur.ballPos) * 1.4f);
        for (int i = 0; i < int(clampf(e.ballHit / 200, 2, 10)); i++)
            emit(cur.ballPos + norm(players[e.lastTouch >= 0 && driver(e.lastTouch) > 0 ? driver(e.lastTouch) : 0].cam.pos - cur.ballPos) * 80, V3(rnd(), rnd(), rnd()) * 700, 16, .3f, rgba(C_WHITE));
        if (e.lastTouch >= 0 && e.ballHit > 900) jolt(e.lastTouch, .5f);
    }
    if (e.ballHit > 1300) {  // hit hard, and roughly towards a goal: the harder and the straighter, the louder
        const V3 b = cur.ballPos, w = cur.ballVel;
        const float to = w.y > 0 ? field::Y : -field::Y, t = fabsf(w.y) > 1 ? (to - b.y) / w.y : 9;
        const float wide = fabsf(b.x + w.x * t) - field::GOAL_X;
        if (len(w) > 1700 && t < 5 && wide < 900) crowd(SFX_OOH, clampf(e.ballHit / 2600, .55f, 1) * (wide < 100 ? 1 : .75f), 1.2f);
    }
    {  // off the woodwork, or just past it
        const V3 b = cur.ballPos;
        if (e.ballBounce > 350 && phase == P_LIVE && fabsf(b.y) > field::Y - 160 && fabsf(b.x) < field::GOAL_X + 480 && b.z < field::GOAL_Z + 420 && prev.ballVel.y * b.y > 0)
            crowd(SFX_OOH, 1, 1.5f);
    }
    if (e.ballHit > 0) clockRunning = true;
    offBall |= e.reset;
    for (int i = 0; i < cur.numCars; i++) {
        const CarView& c = cur.cars[i];
        if (c.demoed) { offBall &= ~(1 << i); offRoof &= ~(1 << i); continue; }
        if (!c.onGround || len(c.pos - cur.ballPos) < 180) continue;  // on the ball itself is not a landing
        offBall &= ~(1 << i);
        if (c.pos.z > field::H - 100 && c.rot.u.z < -.8f) offRoof |= 1 << i; else offRoof &= ~(1 << i);
    }
    if (e.lastTouch >= 0) {
        const int bit = 1 << e.lastTouch;
        stunt = CarBits((stunt & ~bit) | ((offBall | offRoof) & bit));
        touched(e.lastTouch, e.caught == e.lastTouch);
    }
    if (e.caught >= 0 && e.caught != e.lastTouch) touched(e.caught, true);
    if (e.lastTouch >= 0) hueTo = cur.cars[e.lastTouch].team ? 1 : -1;
    const float heat = BallTail::heat(cur.ballVel);
    if (tickCount % BallTail::TICKS == 0) {
        tail.p[tail.head] = cur.ballPos;
        tail.fast[tail.head] = heat;
        tail.head = (tail.head + 1) % BallTail::N;
        if (heat > 0 && rnd() * .5f + .5f < .35f + heat * .65f) {  // embers stream off it and hang in the air
            const V3 out = V3(rnd(), rnd(), rnd());
            emit(cur.ballPos - norm(cur.ballVel) * 70 + out * 55, cur.ballVel * .12f + out * (160 + 240 * heat), 9 + 9 * heat, .35f + .4f * heat, rnd() > .2f ? rgba(C_WHITE) : rgba(hot.t > .15f ? hot.color : hueTo ? NEON[hueTo > 0] : 0xb9a8ff));
        }
    }
    if (tickCount % 3 == 0 && phase == P_LIVE && len(cur.ballVel) > 700)  // wisps shaken off by a fast ball
        emit(cur.ballPos + V3(rnd(), rnd(), rnd()) * 60, cur.ballVel * .35f + V3(rnd(), rnd(), rnd()) * 90, 9, .55f, tickCount % 2 ? rgba(C_WHITE) : rgba(hot.t > .15f ? hot.color : hueTo ? NEON[hueTo > 0] : 0xb9a8ff));
    if (e.lastTouch == 0) shot = len(cur.ballVel);
    for (int i = 0; i < cur.numCars; i++) if (e.reset >> i & 1) hear(SFX_RESET, cur.cars[i].pos, isPlayer(i) ? 1 : ear(cur.cars[i].pos).gain);
    resets |= e.reset;
    for (int i = 0; i < cur.numCars; i++) {  // until it is used, or the car lands on the arena
        const CarView& c = cur.cars[i];
        if (!c.canFlip || c.demoed || (c.onGround && !(e.reset >> i & 1) && fabsf(c.rot.u.z) > .9f && c.pos.z < 60)) resets &= ~(1 << i);
    }
    leaveTrails();
    if (e.pinch >= 0) {
        hot = flash[e.pinch] = {1, C_PINCH};
        pinched = 1;
        hear(SFX_PINCH, cur.ballPos, fmaxf(loud(cur.ballPos), isPlayer(e.pinch) ? .8f : .2f));
        const V3 n = norm(cur.ballVel), a = norm(cross(n, fabsf(n.z) < .8f ? V3(0, 0, 1) : V3(1, 0, 0)));
        burst(cur.ballPos, cur.ballVel * .25f, a, cross(n, a), 16, 700, 12, .4f, rgba(C_PINCH));
        ripple({}, n, C_PINCH, true);
        if (isPlayer(e.pinch)) jolt(e.pinch, .6f);
        if (phase == P_LIVE) crowd(SFX_CHEER, isPlayer(e.pinch) ? .6f : .42f, 0);  // loud, though a flip reset beats it
    }
    if (e.ballBounce > 0) hear(SFX_BOUNCE, cur.ballPos, clampf(e.ballBounce / 1500, .1f, 1) * loud(cur.ballPos) * 1.3f);
    for (int i = 0; i < cur.numCars; i++) {
        const CarView& c = cur.cars[i];
        if (c.demoed && !(e.demoed >> i & 1)) continue;
        const bool ours = isPlayer(i);
        const float g = ours ? 1 : ear(c.pos).gain;
        auto sound = [&](Sfx s, float gain) { if (ours) audio::play(s, gain); else hear(s, c.pos, gain); };  // one's own come from the middle
        if (e.jumped >> i & 1) sound(SFX_JUMP, g);
        if (e.flipped >> i & 1) sound(SFX_FLIP, g);
        if (e.broke >> i & 1) {  // sparks all along the light wall that somebody has broken
            const LightWall& w = physics::wall(i);
            const float high = LightWall::high(c.body), row = LightWall::row(c.body);
            V3 at = c.pos;
            float near = 1e9f;
            for (uint64_t some = w.broken & ((1ull << LightWall::N) - 2); some;) {
                const int k = w.at(LightWall::next(some));
                emit(w.p[k] + w.r[k] * (rnd() > 0 ? row : -row) + w.up[k] * (high * rnd()), w.up[k] * (90 + 130 * fabsf(rnd())) + V3(rnd(), rnd(), rnd()) * 130, 6, .5f + .5f * fabsf(rnd()), some & 1 ? C_WHITE | 0xff000000 : rgba(NEON[c.team]));
                for (int n = 0; n < cur.numCars; n++) if ((e.walled | e.bounced) >> n & 1 && len(w.p[k] - cur.cars[n].pos) < near) { near = len(w.p[k] - cur.cars[n].pos); at = w.p[k]; }
            }
            hear(SFX_SHATTER, at, ear(at).gain);
        }
        if (e.bounced >> i & 1) {  // sparks fly where it meets the light
            sound(SFX_HIT, g * .8f);
            const V3 n = e.sparkN[i], way = cur.cars[i].vel * .6f;
            for (int k = 0; k < 12; k++) emit(e.sparkAt[i], way + n * (150 + 250 * fabsf(rnd())) + V3(rnd(), rnd(), rnd() + .6f) * 260, 9, .4f, k & 1 ? C_WHITE | 0xff000000 : rgba(NEON[cur.cars[i].team]));
        }
        if (e.padBig >> i & 1) sound(SFX_PAD_BIG, ours ? 1 : g * 1.2f);
        if (e.padSmall >> i & 1) sound(SFX_PAD, ours ? 1 : g * 1.5f);
        if (e.demoed >> i & 1) {
            sound(SFX_DEMO, g * 1.5f);
            for (int k = 0; k < 26; k++)
                emit(prev.cars[i].pos, V3(rnd() * 900, rnd() * 900, 300 + rnd() * 700), 34, .8f, k & 1 ? rgba(C_YELLOW) : rgba(C_ORANGE));
            jolt(i, 1);
            const int by = e.demoBy[i];
            if (mode == M_MATCH && by >= 0 && cur.cars[by].team != c.team && ++tally[by].demos == 7) award(by, points::SEVENTH, "EXTERMINATION");
            if (mode == M_MATCH) feedAdd(by, i, e.walled >> i & 1 ? "DEREZ" : by >= 0 && e.boomed >> by & 1 ? "BOOMER" : "DEMO");
            crowd(SFX_GASP, 1, 1);
        }
        if (e.waved >> i & 1) {
            sound(SFX_SLICE, g);
            if (phase == P_LIVE) crowd(SFX_CLAP, isPlayer(i) ? .7f : .45f, 1.5f);
            for (int k = 0; k < 7; k++)  // specks that hang in the air behind it, barely there
                emit(c.pos - c.rot.f * (30 + 45 * fabsf(rnd())) + c.rot.r * (rnd() * 55) - c.rot.u * 8, c.vel * .82f + c.rot.u * (70 + 50 * fabsf(rnd())) + c.rot.r * (rnd() * 40), 2.2f, .9f, rgba(k & 1 ? NEON[c.team] : 0xffffff, 150));
        }
        if (e.reset >> i & 1 && phase == P_LIVE) crowd(SFX_CHEER, isPlayer(i) ? .8f : .55f, .3f);
        if (e.reset >> i & 1) {  // a wave from the very spot where the wheels met the ball
            const V3 n = e.resetN[i], a = norm(cross(n, fabsf(n.z) < .8f ? V3(0, 0, 1) : V3(1, 0, 0)));
            const bool ball = e.resetBall >> i & 1;
            ripple(ball ? e.resetAt[i] - cur.ballPos : e.resetAt[i], n, C_RESET, ball);
            burst(e.resetAt[i], (ball ? cur.ballVel : c.vel) * .9f + n * 160, a, cross(n, a), 14, 520, 13, .45f, rgba(C_RESET));
        }
        if (c.supersonic && !prev.cars[i].supersonic) {  // breaking through: a ring round the tail
            burst(c.pos - c.rot.f * 60, c.vel * .6f, c.rot.r, c.rot.u, 18, 650, 13, .35f, rgba(NEON[c.team]));
            sound(SFX_SONIC, ours ? 1 : g * .8f);
        }
        exhaust(i);
    }
    special(e);
    if (e.goalFor >= 0 && phase == P_LIVE) {
        lastGoal = e.goalFor;
        score[e.goalFor]++;
        goalT = 0;
        adapt(e.goalFor, touch[e.goalFor] >= 0 && driver(touch[e.goalFor]) >= 0 ? .1f : .07f);  // more for their own
        phase = P_GOAL;
        phaseTime = 0;
        clockRunning = false;
        audio::play(SFX_GOAL);
        {  // mostly how fast it went in, and more when it came straight off a flip reset or the ceiling
            const int by = touch[e.goalFor];
            const bool special = by >= 0 && tickCount - passTime[e.goalFor] < 4 * TICK_HZ && ((stunt | offBall) >> by & 1);
            const float fast = clampf(fmaxf(len(prev.ballVel), len(cur.ballVel)) / 3500, 0, 1);
            crowd(SFX_CHEER, (.5f + .6f * (net.guest ? clampf(goalSpeed / 3500, 0, 1) : fast)) * (special ? 1.4f : 1) * (numPlayers > 1 || e.goalFor == cur.cars[players[0].car].team ? 1 : .65f), 0);
        }
        uint32_t t = e.goalFor ? C_ORANGE : C_BLUE;
        if (!net.guest) goalAt = cur.ballPos;
        for (int k = 0; k < 110; k++)
            emit(goalAt, V3(rnd() * 1700, rnd() * 1700, 300 + rnd() * 1300), 48, 1.3f, k % 3 ? rgba(t) : rgba(C_WHITE));
        if (!net.guest) { physics::blast(cur.ballPos); physics::placeBall({0, 0, 1700}, {0, 0, 0}); }
        if (mode != M_FREE) {
            if (!net.guest) physics::gravity(false);
            audio::play(SFX_FLOAT);
            waveT = 0;
            waveAt = goalAt;
        }
        goals++;
        cur.ballPos = {0, 0, 1700};
        jolt(-1, 1);
        if (mode == M_MATCH) {
            snprintf(banner, sizeof banner, "%s SCORES!", e.goalFor ? "ORANGE" : "BLUE");
            bannerTime = 4.5f;
            // As in Rocket League, the goal goes to the scoring team's last touch
            if (net.guest) return;
            const int by = touch[e.goalFor], own = touch[1 - e.goalFor];
            helper = assist[e.goalFor];
            if (by < 0 || helper == by || tickCount - assistTime[e.goalFor] >= 8 * TICK_HZ) helper = -1;
            scorer = by;
            goalSpeed = fmaxf(len(prev.ballVel), len(cur.ballVel));
            netSay(Say::GOAL, scorer, helper, int(goalSpeed), "", goalAt);
            scored(e.goalFor);
            if (helper >= 0) feedAdd(helper, -1, "ASSIST");
            if (by >= 0) feedAdd(by, -1, "GOAL"); else feedAdd(own, -1, "OWN GOAL");
        }
    }
}

void Game::ripple(V3 at, V3 n, uint32_t color, bool ball) {
    pulses[pulseNext] = {at, n, 0, ball, color};
    pulseNext = (pulseNext + 1) % MAX_PULSES;
}
// Coloured shots, bumpers, the crossbar, Boomers, and targets with what they set off
void Game::special(const TickEvents& e) {
    using namespace arcade;
    auto playerOf = [&](int car) { for (int p = 0; p < numPlayers; p++) if (players[p].car == car) return p; return -1; };
    auto near = [&](int car) { return playerOf(car) >= 0 ? 1 : ear(cur.cars[car].pos).gain; };
    auto sound = [&](int car, Sfx s, float gain) { if (playerOf(car) >= 0) audio::play(s, gain); else hear(s, cur.cars[car].pos, gain); };
    auto cheer = [&](int car, const char* what, uint32_t color) { if (const int p = playerOf(car); p >= 0) { players[p].cheer = what; players[p].cheerColor = color; players[p].cheerTime = 1.3f; } };
    auto ring = [&](V3 at, V3 carry, V3 n, int count, float speed, uint32_t color, float size = 13) {
        const V3 a = norm(cross(n, fabsf(n.z) < .8f ? V3(0, 0, 1) : V3(1, 0, 0)));
        burst(at, carry, a, cross(n, a), count, speed, size, .45f, rgba(color));
    };
    const V3 b = cur.ballPos;
    if (const int by = e.lastTouch; by >= 0) {
        const CarView& c = cur.cars[by];
        const CarBits bit = 1 << by;
        const bool boom = e.boomed & bit, aura = e.aura & bit;
        if (e.hit || boom || aura) {
            const uint32_t color = boom ? C_BOOMER : e.hit ? C_HIT[e.hit] : C_RESET;
            hot = flash[by] = {1, color};
            if (e.hit == HIT_TEAM) {
                hot = {1, color};
                flash[e.partner] = {1, color};
                hear(SFX_PINCH, b, fmaxf(near(by), near(e.partner)));
                hear(SFX_GOLD, b, fmaxf(near(by), near(e.partner)));
                for (int i : {by, e.partner}) {
                    cheer(i, "TEAM PINCH", color);
                    award(i, points::SQUEEZE, "TEAM PINCH");
                    for (Player& p : players) if (p.car == i) p.shake = fmaxf(p.shake, .6f);
                }
                ring(cur.cars[e.partner].pos, cur.cars[e.partner].vel * .9f, {0, 0, 1}, 12, 430, color, 7);
                ring(b, cur.ballVel * .25f, norm(cur.ballVel), 20, 1100, color);
                if (phase == P_LIVE) crowd(SFX_CHEER, .7f, 0);
            } else if (e.hit) hear(Sfx(SFX_RED + e.hit - 1), b, near(by));
            if (aura) sound(by, SFX_AURA, near(by));
            const V3 n = norm(b - c.pos);
            ripple(n * -91, -n, color, true);
            ring(b, cur.ballVel * .3f, n, 14, boom ? 1300 : 750, color);
            ring(c.pos, c.vel * .9f, {0, 0, 1}, 12, 430, color, 7);  // and off the car
            if (boom) {
                hear(SFX_BOOM, b, fmaxf(near(by), .5f));
                ring(b, cur.ballVel * .15f, n, 18, 700, C_WHITE);
                for (Player& p : players) p.shake = fmaxf(p.shake, .8f * loud(b));
                crowd(SFX_CHEER, .8f, 0);
            } else if (e.hit == HIT_GOLD) crowd(SFX_CLAP, .7f, 1);
        }
    }
    if (hot.t > .3f && tickCount % 2 == 0 && phase == P_LIVE)  // the colour streams off the ball, and off the car that hit it
        emit(b - norm(cur.ballVel) * 60 + V3(rnd(), rnd(), rnd()) * 45, cur.ballVel * .2f + V3(rnd(), rnd(), rnd()) * 120, 13 * hot.t, .5f, rgba(hot.color));
    for (int i = 0; i < cur.numCars; i++) {
        const CarView &c = cur.cars[i], &was = prev.cars[i];
        if (c.demoed) continue;
        const V3 behind = c.pos - c.rot.f * (50 * fabsf(rnd())) + c.rot.r * (rnd() * 40) + c.rot.u * (rnd() * 14);
        if (flash[i].t > .3f && tickCount % 4 == 0) emit(behind, c.vel * .5f + c.rot.u * 80, 7, .4f, rgba(flash[i].color));
        if (c.aura && tickCount % 6 == 0) emit(behind, c.vel * .92f + V3(rnd() * 40, rnd() * 40, 90), 5, .5f, rgba(C_RESET));
        if (c.overload && tickCount % 3 == 0) emit(behind, c.vel * .55f + V3(rnd(), rnd(), rnd()) * 300, 9, .35f, rgba(tickCount % 2 ? C_FAULT : C_YELLOW));
        if (c.reboot > 0 && tickCount % 9 == 0) emit(behind, c.vel * .8f + V3(rnd() * 90, rnd() * 90, 170), 10, .7f, rgba(tickCount % 2 ? 0x6f6a92 : 0x3a3658, 190));
        // The Boomer beeps faster and faster before it goes
        if (c.boomer > 0 && c.boomer < BOOMER_WARN && int(c.boomer * 5) != int(was.boomer * 5)) sound(i, SFX_TICK, near(i) * (1.2f - c.boomer * .2f));
        if (was.boomer > 0 && c.boomer <= 0 && !(e.boomed >> i & 1)) sound(i, SFX_FIZZLE, near(i));
        if (e.boomer >> i & 1) {
            sound(i, SFX_BOOMER, near(i));
            flash[i] = {1, C_BOOMER};
            cheer(i, "BOOMER!", C_BOOMER);
            ring(c.pos, c.vel, {0, 0, 1}, 20, 700, C_BOOMER);
            if (mode == M_MATCH) feedAdd(i, -1, "BOOMER");
        }
        if (e.down >> i & 1) { sound(i, SFX_DOWN, near(i)); cheer(i, "REBOOTING", C_FAULT); }
        if (e.up >> i & 1) { sound(i, SFX_UP, near(i)); cheer(i, "BOOST ONLINE", NEON[c.team]); flash[i] = {1, NEON[c.team]}; ring(c.pos, c.vel, {0, 0, 1}, 14, 500, NEON[c.team]); }
    }
    if (e.bumper >= 0) {
        const V3 at = bumperPos(e.bumper), n = bumperNormal(e.bumper);
        const uint32_t color = e.bumper < WALL_BUMPERS ? C_BUMPER : C_LIFT;
        bumped[e.bumper] = 1;
        hear(SFX_BUMPER, b, fmaxf(.45f, loud(b)) * 1.3f);
        ripple(at + n * (bumperRise(e.bumper) + 6), n, color, false);
        ring(b, cur.ballVel * .2f, n, 18, 900, color);
        if (e.bumper >= WALL_BUMPERS) hear(SFX_LIFT, b, fmaxf(.45f, loud(b)));
        crowd(SFX_OOH, .8f, 1);
    }
    if (e.ballBounce > 130 && e.bumper < 0) {  // off the frame of a goal, which rings by how hard it was hit
        const V3 bar(clampf(b.x, -field::GOAL_X, field::GOAL_X), copysignf(field::Y, b.y), field::GOAL_Z);
        const V3 post(copysignf(field::GOAL_X, b.x), bar.y, fminf(b.z, field::GOAL_Z));
        if (fminf(len(b - bar), len(b - post)) < BALL_R + 48) {
            hear(SFX_CLANG, b, clampf(e.ballBounce / 1400, .3f, 1.2f) * fmaxf(.5f, loud(b) * 1.3f));
            ring(len(b - bar) < len(b - post) ? bar : post, {}, {0, b.y > 0 ? -1.f : 1.f, 0}, 10, 500, NEON[b.y > 0]);
        }
    }
    for (int i = 0; i < cur.numCars; i++)  // who has just become the goalkeeper
        if (cur.cars[i].keeper && !prev.cars[i].keeper && phase == P_LIVE) {
            if (playerOf(i) >= 0) audio::play(SFX_CATCH, .5f);
            ring(cur.cars[i].pos, cur.cars[i].vel, {0, 0, 1}, 18, 520, C_KEEP);
        }
    for (int i : {e.caught, e.flung, e.dropped}) if (i >= 0 && playerOf(i) >= 0) players[playerOf(i)].blend = 1;  // the view turns gently
    if (e.caught >= 0) {
        hear(SFX_CATCH, b, fmaxf(.5f, loud(b)));
        flash[e.caught] = {1, C_KEEP};
        ring(b, {}, norm(b - cur.cars[e.caught].pos), 26, 750, C_KEEP, 14);
        burst(b, {}, {1, 0, 0}, {0, 0, 1}, 14, 420, 15, .5f, rgba(C_KEEP));
    }
    if (e.flung >= 0) {
        hear(SFX_FLING, b, fmaxf(.6f, loud(b)));
        const V3 n = norm(cur.ballVel);
        for (int k = 0; k < 2; k++) ring(b, cur.ballVel * (.15f + .2f * k), n, 22, 700 + 300 * k, k ? C_WHITE : C_KEEP, 15);
        burst(b, cur.ballVel * .3f, {1, 0, 0}, {0, 0, 1}, 16, 600, 16, .5f, rgba(C_KEEP));
    }
    if (e.dropped >= 0) hear(SFX_FIZZLE, b, fmaxf(.4f, loud(b)));
    if (e.danger >= 0) {
        audio::play(SFX_DANGER, 1);
        for (int k = 0; k < 2; k++) ring(b, cur.ballVel * .4f, norm(cur.ballVel + V3(0, 0, k * 900)), 24, 1100 + 500 * k, k ? C_YELLOW : C_MARK, 18);
        if (mode == M_MATCH) feedAdd(e.danger, -1, "DANGER BALL");
    }
    if (cur.danger > 0) {
        if (int(cur.danger * 3) != int(prev.danger * 3)) hear(SFX_TICK, b, fmaxf(.35f, loud(b)));  // it can be heard coming
        for (int k = 0; k < 2; k++) emit(b + V3(rnd(), rnd(), rnd()) * 80, cur.ballVel * .1f + V3(rnd(), rnd(), rnd() + .4f) * 330, 17, .6f, rgba(k ? C_MARK : rnd() > 0 ? C_YELLOW : C_WHITE));
    }
    for (int i = 0; i < cur.numCars; i++)
        if (e.parried >> i & 1) {
            hear(SFX_PARRY, b, fmaxf(.5f, near(i)));
            const V3 n = norm(b - cur.cars[i].pos);
            flash[i] = hot = {1, C_WHITE};
            ripple(n * -91, -n, C_WHITE, true);
            ring(b - n * 91, {}, n, 26, 1300, C_WHITE, 15);
            ring(cur.cars[i].pos, cur.cars[i].vel, {0, 0, 1}, 16, 700, NEON[cur.cars[i].team]);
            for (Player& p : players) p.shake = fmaxf(p.shake, .7f * loud(b));
            crowd(SFX_CHEER, .9f, 0);
            if (mode == M_MATCH) { feedAdd(i, -1, "PARRY"); award(i, points::PARRY, "PARRY"); }
        }
    // A pinched ball shows where it will land, until it does or somebody gets there first. A dangerous one shows every landing
    if (e.pinch >= 0 || e.danger >= 0 || (cur.danger > 0 && (e.lastTouch >= 0 || e.bumper >= 0 || e.ballBounce > 0 || !markTime))) { mark = Mark(); markTime = tickCount; }
    const bool fresh = markTime && tickCount - markTime < 12;  // it may still be touching the car
    if (markTime && (markTime == tickCount || (mark.left > 0 && tickCount % 6 == 0) || fresh)) {
        float t;
        if (physics::nextBounce(mark.at, mark.n, t)) { mark.whole = fmaxf(mark.whole * (mark.left > 0), t); mark.left = t; } else mark = Mark();
    } else mark.left = fmaxf(0, mark.left - TICK_DT);
    if (markTime && !fresh && (e.lastTouch >= 0 || e.bumper >= 0 || e.ballBounce > 0 || mark.left <= 0 || phase != P_LIVE)) { mark = Mark(); markTime = 0; }
    if (e.target >= 0) {
        const int by = e.lastTouch >= 0 ? e.lastTouch : touch[0] < 0 ? touch[1] : touch[1] < 0 || passTime[0] > passTime[1] ? touch[0] : touch[1];
        const int team = by >= 0 ? cur.cars[by].team : 0;
        const int got = e.overload >= 0 ? TARGETS : __builtin_popcount(cur.targets[team]);
        audio::play(Sfx(SFX_TARGET1 + got - 1), 1);
        const V3 at = targetPos(team, e.target);
        ring(at, {}, norm(cur.ballVel + V3(0, 1, 0)), 20, 800, NEON[team]);
        ripple(at, norm(cur.ballVel + V3(0, 1, 0)), NEON[team], false);
        if (by >= 0) {
            static const char* const WORD[3] = {"TARGET 1 / 3", "TARGET 2 / 3", "ALL TARGETS!"};
            cheer(by, WORD[got - 1], C_TARGET);
            if (mode == M_MATCH) { tally[by].targets++; award(by, points::TARGET, "TARGET"); if (e.overload >= 0) award(by, points::ALL_TARGETS, "ALL TARGETS"); }
            flash[by] = {1, C_TARGET};
            ring(cur.cars[by].pos, cur.cars[by].vel, {0, 0, 1}, 14, 450, C_TARGET);
        }
        if (e.overload >= 0) {
            audio::play(SFX_OVERLOAD);
            crowd(SFX_CHEER, 1, 0);
            for (int i = 0; i < cur.numCars; i++) {
                const bool hurt = cur.cars[i].team == e.overload;
                flash[i] = {1, hurt ? C_FAULT : C_TARGET};
                if (hurt) cheer(i, "OVERLOAD!", C_FAULT);
            }
            if (mode == M_MATCH) { snprintf(note, sizeof note, "%s OVERLOADED!", e.overload ? "ORANGE" : "BLUE"); noteTime = 3; }
            if (mode == M_MATCH && by >= 0) feedAdd(by, -1, "OVERLOAD");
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

// Works like Rocket League's camera. Its published behaviour: with stiffness 0 the
// camera falls back 115 uu and tilts up 2 degrees by top speed (none of it with
// stiffness 1), and the view widens by up to 5 degrees with speed and 5 more
// when supersonic. A swivel speed of 1 turns 90 degrees in 1.3 seconds. Only the
// floor stops it: it passes through walls, the ceiling and goals, which turn to glass.
//
// It steers by a heading and a tilt, not by a direction, because a direction that points straight
// up has no heading. The steeper the target, the more slowly the heading follows, so a ball
// overhead or a climb up a wall cannot spin the view.
void Game::camera(Player& p, const Snapshot& s, float dt) {
    const float D = float(M_PI) / 180;
    const CarView& c = s.cars[p.car];
    const Pad& input = *p.pad;
    Camera& cam = p.cam;
    float &yawTo = p.yaw, &pitchTo = p.pitch;
    const float loose = 1 - cfg.v[S_CAM_STIFF];
    const bool ball = p.ballCam && phase != P_GOAL && s.holder != p.car;  // with the ball in hand it looks where the throw will go
    const V3 heading(cosf(yawTo), sinf(yawTo), 0);
    V3 dir;
    if (ball) {
        dir = norm(s.ballPos - (c.pos + V3(0, 0, cfg.v[S_CAM_HEIGHT])));
    } else if (c.onGround) {
        dir = norm(c.rot.f - c.rot.u * (.12f * c.rot.f.z));  // lean off the wall so "up" stays away from it
    } else {
        // In the air it looks where the car is going, whatever the car is doing round its own axes.
        // Going backwards, as after a back flip, it stays as it is until the wheels are down.
        const float ahead = dot(c.vel, heading), over = len(flat(c.vel));
        const V3 way = over > 300 && ahead > over * .2f ? flat(c.vel) * (1 / over) : heading;
        dir = norm(way + V3(0, 0, c.vel.z / (fmaxf(ahead, 0) + 700)));
    }
    const bool rear = input.held(A_REAR) && screen == SC_NONE;
    if (rear) dir = {-dir.x, -dir.y, dir.z * .3f};
    const float level = len(flat(dir)), toPitch = asinf(clampf(dir.z, -1, 1));
    float turn = level > .02f ? atan2f(dir.y, dir.x) - yawTo : 0;
    turn -= 2 * float(M_PI) * floorf(turn / (2 * float(M_PI)) + .5f);
    if (rear != p.rear) { p.rear = rear; yawTo += turn; pitchTo = toPitch; turn = 0; }

    // Ball camera stays locked on. Car camera trails the car by an amount set by stiffness.
    float rate = ball ? 24 : 6 / (loose + .06f) * (c.onGround ? 1 : .6f);
    if (p.blend > 0) { p.blend = fmaxf(0, p.blend - dt * 2 * cfg.v[S_CAM_TRANSITION]); rate = lerpf(rate, 5 * cfg.v[S_CAM_TRANSITION], p.blend); }
    const float sure = clampf((level - .1f) / .5f, 0, 1);
    p.steep = fmaxf(p.steep - dt * .9f, 1 - sure);
    const float most = lerpf(14, 3.2f, fminf(1, p.steep * 1.6f)) * dt;
    yawTo += clampf(turn * (1 - expf(-dt * rate * sure)), -most, most);
    yawTo = fmodf(yawTo, 2 * float(M_PI));
    pitchTo += clampf((toPitch - pitchTo) * (1 - expf(-dt * rate)), -6 * dt, 6 * dt);
    const V3 camDir(cosf(yawTo) * cosf(pitchTo), sinf(yawTo) * cosf(pitchTo), sinf(pitchTo));

    const float ease = 1 - expf(-dt * 5);
    p.run += (clampf(dot(c.vel, camDir) / 2300, -1, 1) - p.run) * ease;  // driving at the camera closes the gap
    p.fast += (len(c.vel) / 2300 + (c.supersonic ? 1 : 0) - p.fast) * ease;
    const float dist = cfg.v[S_CAM_DIST] + loose * 114.7f * p.run;
    const float tilt = (cfg.v[S_CAM_ANGLE] + loose * 2 * fmaxf(p.run, 0)) * D;
    // A wide view sees further to the sides and a tall one further up, so neither looks through a slit
    cam.fov = 2 * atanf(tanf((cfg.v[S_FOV] + 5 * p.fast) * D / 2) * sqrtf(cam.aspect * 9 / 16)) / D;

    // Right stick swivels around the car at a steady speed and springs back
    float step = 69.2f * D * cfg.v[S_CAM_SWIVEL] * dt;
    float lx = input.action(A_LOOK_R) - input.action(A_LOOK_L), ly = input.action(A_LOOK_U) - input.action(A_LOOK_D);
    if (screen != SC_NONE) lx = ly = 0;
    p.lookYaw += clampf(lx * 150 * D - p.lookYaw, -step, step);
    p.lookPitch += clampf(ly * 40 * D - p.lookPitch, -step, step);

    float yaw = yawTo + p.lookYaw, pitch = pitchTo + p.lookPitch;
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
        float half = atanf(tanf(cam.fov * D / 2) / cam.aspect);
        V3 toCar = c.pos - cam.pos, toBall = s.ballPos - cam.pos;
        // Heights above the horizon as this view sees them: a ball that has passed overhead is still up, not behind
        float carUp = atan2f(toCar.z, len(flat(toCar))), ballUp = atan2f(toBall.z, fmaxf(dot(toBall, flatBack), 1));
        look = fmaxf(fminf(look, carUp + half * .84f), fminf(look, ballUp - half * .78f));
    }
    look = clampf(look, -1.45f, 1.45f);
    if (p.shake > 0) {
        if (cfg.on(S_CAM_SHAKE)) {
            float a = p.shake * p.shake * .02f;
            yaw += a * sinf(time * 71);
            look += a * sinf(time * 83);
        }
        p.shake = fmaxf(0, p.shake - dt * 2.2f);
    }
    cam.rot = lookAlong({cosf(yaw) * cosf(look), sinf(yaw) * cosf(look), sinf(look)});
}

// Names above the cars, in the colour of their team. Your own shows during the countdown.
void Game::nameplates(const Snapshot& s, const Player& p) {
    const Camera& cam = p.cam;
    const float k = p.W / 2 / tanf(cam.fov * float(M_PI) / 360);
    int order[MAX_CARS];
    float far[MAX_CARS];
    for (int i = 0; i < s.numCars; i++) {  // the nearest goes on top
        order[i] = i;
        far[i] = dot(s.cars[i].pos - cam.pos, cam.rot.f);
        for (int j = i; j > 0 && far[order[j]] > far[order[j - 1]]; j--) { const int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
    }
    for (int n = 0; n < s.numCars; n++) {
        const int i = order[n];
        const CarView& c = s.cars[i];
        if (c.demoed || (i == p.car && phase != P_COUNTDOWN)) continue;
        const V3 d = c.pos + V3(0, 0, i != p.car ? 72 : 44) - cam.pos;
        const float z = dot(d, cam.rot.f);
        if (z < 120) continue;
        const float x = p.W / 2 + dot(d, cam.rot.r) * k / z, y = p.H / 2 - dot(d, cam.rot.u) * k / z;
        if (x < -80 || x > p.W + 80 || y < 0 || y > p.H + 40) continue;
        const float size = clampf(20000 / z, 17, 30), w = gfx::textWidth(size, names[i]) + size * .8f, h = size * 1.2f, top = y - h - size * .45f;
        const int a = int(255 * clampf((z - 120) / 120, 0, 1));
        gfx::rect(x - w / 2, top, w, h, rgba(C_INK, a * 190 / 255), -size * .22f);
        gfx::rect(x - w / 2 - size * .2f, top + h, w, size * .12f, rgba(NEON[c.team], a), 0);
        gfx::text(x - size * .1f, top + size * .08f, size, rgba(who[i] && !autopilot ? PLAYER_COLOR[who[i] - 1] : C_WHITE, a), names[i], 1);
        if (i != p.car && c.team == s.cars[p.car].team) {  // how much boost a team-mate has: a small bar, and the number
            const float bx = x + w / 2 + size * .15f, bw = size * 2.1f, full = clampf(c.boost / MAX_BOOST, 0, 1);
            const uint32_t col = charging(c) ? C_CHARGE : c.boost > 33 ? C_YELLOW : 0xff5a3c;
            char n[8];
            snprintf(n, sizeof n, "%d", int(c.boost));
            gfx::rect(bx, top, bw, h, rgba(C_INK, a * 190 / 255), -size * .22f);
            gfx::text(bx + bw / 2 - size * .12f, top + size * .06f, size * .8f, rgba(col, a), n, 1);
            gfx::rect(bx - size * .16f, top + h - size * .22f, bw, size * .22f, rgba(C_INK, a), -size * .04f);
            gfx::rect(bx - size * .16f, top + h - size * .22f, bw * full, size * .22f, rgba(col, a), -size * .04f);
        }
    }
}

void Game::hud(const Snapshot& s, const Player& p) {
    char t[80];
    const CarView& me = s.cars[p.car];
    const Camera& cam = p.cam;
    const float W = p.W, H = p.H, midX = W / 2, midY = H / 2;
    if (mood > .02f) {
        gfx::vignette(0x3a0f8c, int(210 * mood * (1 - .8f * flare.much)));
        if (waveT < .45f) gfx::rect(0, 0, W, H, rgba(0xc9a8ff, int(150 * (1 - waveT / .45f))));
        for (int i = 0; i < 9 && waveT < 1.3f; i++) {  // torn lines, as if the picture lost its signal
            const float y = fmodf(i * 97.f + 720 - waveT * (260 + 60 * (i % 4)), 720) * H / 720, x = midX + midX * .97f * sinf(i * 2.7f + floorf(waveT * 18));
            gfx::rect(x - 160, y, 320, 2 + i % 3 * 2.f, rgba(i & 1 ? 0x55e6ff : 0xff4fa8, int(170 * (1 - waveT / 1.3f))));
        }
    }
    if (cfg.on(S_NAMEPLATES) && phase != P_OVER) nameplates(s, p);
    if (me.supersonic && screen == SC_NONE) {  // streaks at the edges of the view
        for (int i = 0; i < 16; i++) {
            float a = 2 * float(M_PI) * (i + .5f * sinf(i * 7.3f)) / 16, k = fmodf(time * 2.6f + i * .37f, 1), r0 = 470 + 260 * k, r1 = r0 + 110 + 90 * k;
            V3 d(cosf(a) * W / 1280, sinf(a) * .72f * H / 720, 0), n(-sinf(a) * .72f, cosf(a), 0), o(midX, midY * .97f, 0);
            const V3 q[4] = {o + d * r0, o + d * r0, o + d * r1 + n * 2.6f, o + d * r1 - n * 2.6f};
            gfx::quad(q, rgba(NEON[me.team], int(150 * k * (1 - k) * 4 * .8f)));
        }
    }
    // Boost, in the bottom right: ten arrows from the right, each a tenth of the tank, the first two red. The number is above them
    const float ax = W - 52, ay = H - 70, step = 31, aw = step - 5, notch = step * .4f, tall = 26;
    float b = me.boost / MAX_BOOST;
    const bool blink = fmodf(time * 6, 1) < .5f, off = me.reboot > 0, fills = !off && charging(me);
    if (off) b = 1 - me.reboot / arcade::REBOOT;  // they show how far the reboot has come
    auto arrow = [&](int i, float from, float to, uint32_t c) {
        const float x1 = ax - i * step - aw * from, x0 = ax - i * step - aw * to, y1 = ay + tall / 2;
        const V3 up[4] = {{x0, ay, 0}, {x1, ay, 0}, {x0 - notch, y1, 0}, {x1 - notch, y1, 0}}, down[4] = {{x0 - notch, y1, 0}, {x1 - notch, y1, 0}, {x0, ay + tall, 0}, {x1, ay + tall, 0}};
        gfx::quad(up, c);
        gfx::quad(down, c);
    };
    const int next = int(b * 10 + .999f), runs = next + int(fmodf(time * .9f, 1) * (10.99f - next));
    for (int i = 0; i < 10; i++) {
        const float full = clampf(b * 10 - i, 0, 1);
        const uint32_t c = off ? rgba(0x8f8ab8) : me.overload ? rgba(blink ? C_FAULT : C_YELLOW) : fills ? rgba(C_CHARGE) : i < 2 ? rgba(0xff3b5c) : rgba(C_YELLOW);
        if (full < 1) arrow(i, full, 1, fills && i == runs ? rgba(C_CHARGE, 120) : rgba(C_INK, 215));  // a light that runs through the empty ones, over and over
        if (full > .02f) arrow(i, 0, full, c);
    }
    const uint32_t ink = rgba(C_INK, 200);
    if (off) snprintf(t, sizeof t, "%.1f", me.reboot); else snprintf(t, sizeof t, "%d", int(me.boost + .5f));
    const char* const word = off ? "REBOOT" : me.overload ? "OVERLOAD" : me.keeper ? "KEEPER" : fills ? "CHARGING" : "BOOST";
    const uint32_t tone = me.overload || off ? rgba(C_FAULT, blink ? 255 : 150) : rgba(me.keeper ? C_KEEP : fills ? C_CHARGE : C_YELLOW);
    float nx = ax + 2;
    auto label = [&](float size, uint32_t c, const char* what) {  // from the right to the left, all on one line
        const float y = ay - 6 - size * .92f;
        gfx::text(nx + 2, y + 2, size, ink, what, 2);
        gfx::text(nx, y, size, c, what, 2);
        nx -= gfx::textWidth(size, what) + 9;
    };
    label(44, rgba(off ? 0xc9c4ec : C_WHITE), t);
    label(22, tone, word);
    if (me.supersonic) label(22, rgba(C_WHITE), "SUPERSONIC");
    auto chip = [&](float x, float y, uint32_t c, const char* what) {
        gfx::rect(x, y, 134, 32, rgba(C_INK, 215), -8);
        gfx::text(x + 63, y + 3, 24, c, what, 1);
    };
    chip(midX - 63, 12, p.ballCam ? rgba(C_YELLOW) : rgba(0xa9a5cc), p.ballCam ? "BALL CAM" : "CAR CAM");
    if (!me.demoed) {  // what the car can still do in the air
        const bool gift = resets >> p.car & 1;
        const uint32_t c = gift ? rgba(C_RESET) : rgba(NEON[me.team]);
        const float x = midX - 63, y = H - 44;
        chip(x, y, me.canFlip ? c : rgba(0x7f7ba6), gift ? "FLIP RESET" : me.canFlip ? "FLIP READY" : "FLIP USED");
        if (me.canFlip && !me.onGround) gfx::rect(x - 8, y + 29, 134 * me.flipLeft, 4, c, -1);
    }

    const float left = me.boomer;
    if (left > 0 && (left > arcade::BOOMER_WARN || fmodf(left * 5, 1) > .4f)) {
        snprintf(t, sizeof t, "BOOMER  %.0f", ceilf(left));
        const float x = ax - 126, y = ay - 88;
        chip(x, y, rgba(C_BOOMER), t);
        gfx::rect(x - 8, y + 29, 134 * left / arcade::BOOMER_TIME, 4, rgba(C_BOOMER), -1);
    }
    if (s.holder == p.car) {  // the ball sticks to this car
        gfx::rect(midX - 150, H - 236, 300, 32, rgba(C_INK, 215), -8);
        gfx::rect(midX - 150, H - 206, 300 * s.hold / arcade::HOLD_TIME, 5, rgba(C_KEEP), -1);
        gfx::text(midX - 4, H - 235, 24, rgba(0xd9a6ff), "FLIP TO THROW IT", 1);
    }
    if (p.away && screen == SC_NONE && phase != P_OVER) {
        const char* const what = "BOT DRIVING - PRESS ANYTHING TO TAKE OVER";
        const float w = gfx::textWidth(24, what) + 40;
        gfx::rect(midX - w / 2, H * .72f, w, 34, rgba(C_INK, 225), -8);
        gfx::text(midX - 4, H * .72f + 4, 24, rgba(C_YELLOW), what, 1);
    }
    if (p.cheerTime > 0 && p.cheer) {  // pops up, then drifts away
        const float in = clampf((1.3f - p.cheerTime) * 9, 0, 1), size = 46 + 16 * (1 - in), y = H * .27f - 26 * (1 - fminf(1, p.cheerTime * 2.5f));
        const int a = int(255 * fminf(1, p.cheerTime * 2.5f));
        gfx::text(midX + 3, y + 3, size, rgba(C_INK, a), p.cheer, 1);
        gfx::text(midX, y, size, rgba(p.cheerColor, a), p.cheer, 1);
    }
    if (mode == M_MATCH) {  // what they have earned, in the top left, under the score where that is in this view
        const bool under = p.x + p.y == 0;  // the score keeps its size when the views get smaller
        const float x = under ? 52 * p.W / p.w : 52, y = under ? 108 * p.H / p.h : 24;
        snprintf(t, sizeof t, "%d PTS", tally[p.car].points);
        chip(x, y, rgba(C_WHITE), t);
        for (int i = 0; i < 3; i++) {
            const Player::Award& a = p.awards[i];
            if (a.t <= 0) continue;
            const int fade = int(255 * fminf(1, a.t * 3));
            const float at = y + 38 + i * 36.f - 14 * clampf((a.t - 2.1f) * 5, 0, 1);
            snprintf(t, sizeof t, "+%d  %s", a.points, a.what);
            gfx::rect(x, at, gfx::textWidth(26, t) + 24, 32, rgba(C_INK, fade * 200 / 255), -8);
            gfx::text(x + 9, at + 2, 26, rgba(C_YELLOW, fade), t);
        }
    }
    if (me.demoed) gfx::text(midX, H * .58f, 40, rgba(C_WHITE), "DEMOLISHED", 1);
    if (numPlayers > 1) {  // whose view this is
        const int n = std::max(0, who[p.car] - 1);
        gfx::rect(52, H - 80, 58, 36, rgba(C_INK, 215), -8);
        gfx::rect(44, H - 44, 58, 4, rgba(PLAYER_COLOR[n]), -1);
        snprintf(t, sizeof t, "P%d", n + 1);
        gfx::text(77, H - 78, 30, rgba(PLAYER_COLOR[n]), t, 1);
    }
}

void Game::board() {
    char t[80];
    if (mode == M_MATCH) {
        // The score and the time, in the top left
        const float x = 52, y = 36;
        gfx::rect(x, y, 286, 66, rgba(C_INK, 225));
        for (int k = 0; k < 2; k++) {
            const float at = x + k * 226;
            gfx::rect(at, y, 60, 48, rgba(k ? C_ORANGE : C_BLUE));
            snprintf(t, sizeof t, "%d", score[k]);
            gfx::text(at + 29, y + 1, 46, rgba(C_WHITE), t, 1);
            for (int i = 0; i < arcade::TARGETS; i++) gfx::rect(at + 6 + i * 17.f, y + 54, 13, 7, cur.targets[k] >> i & 1 ? rgba(C_TARGET) : rgba(0x4a4580));  // the targets each team has hit
        }
        const int sec = overtime ? int(clock) : int(ceilf(clock));
        snprintf(t, sizeof t, "%s%d:%02d", overtime ? "+" : "", sec / 60, sec % 60);
        gfx::text(x + 141, y + 8, 48, rgba(!overtime && clock <= 30 ? C_YELLOW : C_WHITE), t, 1);
    } else {
        gfx::rect(52, 36, 190, 40, rgba(C_INK), -10);
        gfx::text(66, 40, 30, rgba(C_YELLOW), "FREE PLAY");
        gfx::rect(44, 80, 190, 62, rgba(C_INK, 215), -10);
        snprintf(t, sizeof t, "GOALS  %d", goals);
        gfx::text(58, 83, 24, rgba(C_WHITE), t);
        snprintf(t, sizeof t, "LAST HIT  %.0f KM/H", shot * .036f);
        gfx::text(54, 111, 22, rgba(NEON[0]), t);
        if (phase == P_LIVE && phaseTime < 8) {
            const int a = int(255 * fminf(1, (8 - phaseTime) * 2));
            static const char* const HINT[3][2] = {{"UP  boost     OK  jump     DOWN  reverse", "BACK  pauses, and has the ball drills"},
                                                   {"D-PAD:  UP  lob     DOWN  on the roof     LEFT  pass     RIGHT  shot to save", "SELECT  brings the ball back"},
                                                   {"1  lob     2  on the roof     3  pass     4  shot to save", "R  brings the ball back"}};
            const int keys = input.kind;
            for (int i = 0; i < 2; i++) {
                const float w = gfx::textWidth(24, HINT[keys][i]) + 44;
                gfx::rect(640 - w / 2, 560 + i * 38.f, w, 33, rgba(C_INK, a * 210 / 255), -8);
                gfx::text(636, 563 + i * 38.f, 24, rgba(i ? 0xc9c4ec : C_WHITE, a), HINT[keys][i], 1);
            }
        }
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
    // Who did what, on the left and below the middle, newest at the top
    for (int i = 0; i < 4; i++) {
        const Feed& f = feed[i];
        if (f.t <= 0) continue;
        const float in = 1 - clampf((f.t - 4.85f) / .15f, 0, 1), y = 440 + i * 32;
        const int a = int(255 * fminf(1, f.t * 3));
        const float pill = gfx::textWidth(18, f.what) + 18;
        const float w = pill + (f.by >= 0 ? gfx::textWidth(21, names[f.by]) + 10 : 0) + (f.on >= 0 ? gfx::textWidth(21, names[f.on]) + 10 : 0);
        float x = 66 - 60 * (1 - in);
        gfx::rect(x - 12, y, w + 22, 28, rgba(C_INK, a * 210 / 255), -6);
        auto name = [&](int who, int team) { x += gfx::text(x, y + 3, 21, rgba(NEON[team], a), names[who]) + 10; };
        if (f.by >= 0) name(f.by, f.byTeam);
        gfx::rect(x, y + 3, pill, 22, f.on >= 0 ? rgba(0xff4d6d, a) : rgba(C_YELLOW, a), -5);
        gfx::text(x + pill / 2 - 3, y + 4, 18, rgba(f.on >= 0 ? C_WHITE : C_INK, a), f.what, 1);
        x += pill + 10;
        if (f.on >= 0) name(f.on, f.onTeam);
    }
    const float mid = numPlayers > 1 ? 360 : 250;  // on the seam between the views, clear of every car
    if (phase == P_COUNTDOWN) {
        snprintf(t, sizeof t, "%d", 3 - int(phaseTime));
        float k = phaseTime - int(phaseTime), z = 190 - 60 * fminf(1, k * 4);
        gfx::text(640 + 5, mid - z / 2 + 5, z, rgba(C_INK), t, 1);
        gfx::text(640, mid - z / 2, z, rgba(C_YELLOW), t, 1);
    } else if (phase == P_LIVE && phaseTime < .7f && mode == M_MATCH) {
        gfx::text(645, mid - 55, 130, rgba(C_INK), "GO!", 1);
        gfx::text(640, mid - 60, 130, rgba(C_WHITE), "GO!", 1);
    }
    if (bannerTime > 0) {
        uint32_t c = phase == P_GOAL ? (lastGoal ? C_ORANGE : C_BLUE) : C_INK;
        gfx::rect(300, 150, 700, 100, rgba(c), -30);
        gfx::text(636, 155, 84, rgba(C_WHITE), banner, 1);
    }
}

static float displayAspect = 16.f / 9;
void Game::render(int w, int h) {
    if (w <= 0 || h <= 0) return;
    displayAspect = float(w) / h;
    time += frameDt;
    gfx::begin(w, h, 0x1d1846);
    if (!menuCovers()) world();
    if (screen == SC_MAIN) {  // the sun over the edge of the abyss, drifting
        Camera c;
        c.aspect = displayAspect;
        c.fov = 84;
        const float yaw = float(M_PI) / 2 + .13f + .05f * sinf(time * .11f), up = .148f;
        c.rot = lookAlong({cosf(yaw) * cosf(up), sinf(yaw) * cosf(up), sinf(up)});
        gfx::sky(c);
    }
    if (screen != SC_NONE) menuDraw();
    if (cfg.on(S_SHOW_FPS)) {
        char t[80];
        snprintf(t, sizeof t, "%.0f FPS   %d TICKS/S   TICK %.2f MS", stats.fps, stats.ticks, stats.simMs);
        gfx::text(1228, 8, 20, rgba(C_WHITE), t, 2);
    }
    gfx::end();
    const int body = cfg.i(S_BODY);
    if (screen == SC_JOIN)
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (players[i].in) gfx::preview(players[i].body, players[i].team, 2.5f + time * .7f, 52 + i * 300.f, 256, 276, 150, players[i].ready);
    if (screen == SC_LOBBY && net.s.active()) {
        int column[2] = {};
        for (int i = 0; i < net.s.room.seats; i++) {
            const lan::Choice& c = net.s.room.seat[i].is;
            const int team = c.team & 1;
            gfx::preview(std::min<int>(c.body, NUM_BODIES - 1), team, 2.5f + time * .7f, 67 + column[team]++ * 236.f, 165 + team * 236.f, 216, 104, c.ready);
        }
    }
    if (screen == SC_MAIN) gfx::preview(body, 0, 2.5f + time * .5f, 8, 204, 470, 312);
    if (screen == SC_PLAY || screen == SC_FREE)  // the chosen car turns, the others wait at an angle
        for (int k = 0, i = firstPlate(); k < PLATES; k++, i++) gfx::preview(i, 0, i == body ? 2.5f + time * .8f : 2.5f, 67 + k * 192.f, 484, 186, 128, i == body);
}

// The lights of the arena answer: all of them when a goal goes in, in a wave that starts there, and those of one half while the team
// that lives in it is overloaded. Nothing blinks faster than twice a second
void Game::react() {
    goalT += frameDt;
    flare = Flare();
    if (goalT < GOAL_LIGHTS) {
        const float end = lastGoal ? -1.f : 1.f, front = field::Y * 1.3f - goalT * 9000;  // the goal of the team that let it in
        flare.color = NEON[lastGoal];
        flare.power = 1.9f + .9f * cosf(goalT * 9);
        flare.much = .9f * clampf((GOAL_LIGHTS - goalT) / 1.4f, 0, 1);
        flare.slope = end / 1800;
        flare.from = -front / 1800;
        return;
    }
    bool hot[2] = {}, dark[2] = {};
    for (int i = 0; i < cur.numCars; i++) { hot[cur.cars[i].team] |= cur.cars[i].overload; dark[cur.cars[i].team] |= cur.cars[i].reboot > 0; }
    for (int t = 0; t < 2; t++) {
        const float to = hot[t] ? 1 : dark[t] ? .6f : 0;
        alarm[t] += (to - alarm[t]) * fminf(1, frameDt * (to > alarm[t] ? 9 : 2.5f));
        if (alarm[t] < .01f) continue;
        flare.color = hot[t] ? C_FAULT : 0x6d6a9a;               // on fire, then short of power
        flare.power = hot[t] ? 1.15f + .65f * sinf(time * 11) : .35f;
        flare.slope = alarm[1 - t] > .01f ? 0 : (t ? 1 : -1) / 260.f;
        flare.from = flare.slope ? 0 : 1;                        // both of them: everywhere
        flare.much = .85f * alarm[t];
    }
}
void Game::world() {
    const bool frozen = screen != SC_NONE && (!net.on || phase == P_OVER);
    Scene sc;
    sc.s = blend(prev, cur, frozen ? 1 : alpha);
    if (!frozen)
        for (Pulse& p : pulses) p.t += frameDt;
    if (!frozen) {
        const bool floating = phase == P_GOAL && mode == M_MATCH;
        waveT += frameDt;
        react();
        hot.t = fmaxf(0, hot.t - frameDt * .6f);
        pinched = fmaxf(0, pinched - frameDt * .7f);
        for (Flash& f : flash) f.t = fmaxf(0, f.t - frameDt * 1.1f);
        for (float& b : bumped) b = fmaxf(0, b - frameDt * 1.6f);
        for (Player& p : players) { p.cheerTime = fmaxf(0, p.cheerTime - frameDt); for (Player::Award& a : p.awards) a.t = fmaxf(0, a.t - frameDt); }
        hue += (hueTo - hue) * fminf(1, frameDt * 9);
        mood += ((floating ? 1 : 0) - mood) * fminf(1, frameDt * (floating ? 5 : 3));
        if (floating && waveT < .8f) mood = sinf(waveT * 47) + sinf(waveT * 31) > -.2f + waveT ? .25f : 1;  // the lights flicker out
        if (floating && (dust += frameDt * numPlayers) > .05f) {  // and dust lifts off the floor
            dust = 0;
            const Camera& cam = players[dustFor++ % numPlayers].cam;
            emit(cam.pos + cam.rot.f * (500 + 500 * rnd()) + cam.rot.r * (rnd() * 700) + V3(0, 0, rnd() * 260 - 60), V3(rnd() * 30, rnd() * 30, 130 + 60 * rnd()), 5, 2.6f, rgba(0xd9c8ff, 200));
        }
    }
    if (!frozen)
        for (Particle& p : parts)
            if (p.life > 0) {
                p.life -= frameDt;
                p.p += p.v * frameDt;
                p.v = p.v * (1 - 1.5f * frameDt);
                if (p.p.z < 6) p.p.z = 6;
            }
    sc.trails = trails;
    sc.pulses = pulses;
    sc.flash = flash;
    sc.bumped = bumped;
    sc.tail = &tail;
    sc.pinched = pinched;
    sc.mark = mark;
    sc.charged = resets;
    sc.flare = flare;
    sc.parts = parts;
    sc.numParts = MAX_PARTICLES;
    sc.time = time;
    sc.mood = mood;
    sc.waveT = waveT;
    sc.waveAt = waveAt;
    {  // the ball takes the colour of the team that touched it last
        auto part = [&](int s) { const uint32_t n = 0xb9a8ff, t = NEON[hue > 0]; return uint32_t(lerpf(float(n >> s & 255), float(t >> s & 255), fabsf(hue))); };
        // and glows in that of a special shot for a moment
        auto warm = [&](int s) { return uint32_t(lerpf(float(part(s)), float(hot.color >> s & 255), fminf(1, hot.t * 1.6f) * .95f)) << s; };
        sc.keepers = true;
        sc.ballHue = cur.holder >= 0 ? C_KEEP : cur.danger > 0 ? C_MARK : warm(0) | warm(8) | warm(16);
    }
    sc.ballHidden = phase == P_GOAL;
    memcpy(sc.wheelSpin, wheelSpin, sizeof wheelSpin);
    sc.sway = sway;
    if (phase == P_REPLAY) {  // one view for everybody
        replayCamera(sc.s, frozen ? 0 : frameDt);
        gfx::area(0, 0, 1280, 720, 1280, 720);
        sc.cam = eyes.cam;
        sc.cam.aspect = displayAspect;
        sc.car = eyes.car;
        sc.ballHidden = replayRest > 0;
        gfx::scene(sc);
        replayView();
        return;
    }
    for (int i = 0; i < numPlayers; i++) {
        Player& p = players[i];
        p.cam.aspect = displayAspect * (p.w / 1280.f) / (p.h / 720.f);
        camera(p, sc.s, frozen ? 0 : frameDt);
        gfx::area(p.x, p.y, p.w, p.h, p.W, p.H);
        sc.cam = p.cam;
        sc.car = p.car;
        {  // whether the ball is out of this view
            const V3 d = sc.s.ballPos - p.cam.pos;
            const float z = dot(d, p.cam.rot.f), wide = tanf(p.cam.fov * float(M_PI) / 360) * .95f;
            const bool lost = phase == P_LIVE && cur.holder != p.car && !cur.cars[p.car].demoed && (z < 0 || fabsf(dot(d, p.cam.rot.r)) > z * wide || fabsf(dot(d, p.cam.rot.u)) > z * wide / p.cam.aspect);
            if (!frozen) p.seek = clampf(p.seek + (lost ? 6 : -6) * frameDt, 0, 1);
            sc.seek = p.seek;
        }
        gfx::scene(sc);
        if (screen != SC_RESULT) hud(sc.s, p);
    }
    gfx::area(0, 0, 1280, 720, 1280, 720);
    if (numPlayers > 1) {  // where the views meet
        const bool side = cfg.i(S_SPLIT) == 1;
        auto seam = [](float x, float y, float w, float h) {
            gfx::rect(x - 3, y - 3, w + 6, h + 6, rgba(C_INK));
            gfx::rect(x - .5f, y - .5f, w + 1, h + 1, rgba(0x8d7cff));
        };
        if (numPlayers == 4 || !side) seam(0, 360, 1280, 0); else if (numPlayers == 3) seam(640, 360, 640, 0);
        if (numPlayers == 4 || side) seam(640, 0, 0, 720); else if (numPlayers == 3) seam(640, 360, 0, 360);
    }
    if (screen != SC_RESULT) board();
}

void Game::devices() {
    const int went = input.check(screen != SC_NONE);
    if (screen == SC_LOBBY) {
        for (int p = MAX_PLAYERS - 1; p >= 0; p--) if (went >> p & 1 && players[p].in) { netRemove(p); audio::play(SFX_BACK); }
        if (!joined()) netLeave();
        return;
    }
    if (screen == SC_JOIN) {
        for (int p = 0; p < MAX_PLAYERS; p++) if (went >> p & 1) { players[p] = Player(); input.assign(p, Input::NOBODY); audio::play(SFX_BACK); }
        return;
    }
    if (!input.anyLost() && numPlayers > 1) gone = false;
    if (mode == M_MENU || !(numPlayers > 1 ? went & 15 : went & 16)) return;
    gone = true;
    if (screen == SC_NONE && phase != P_OVER) { open(SC_PAUSE); audio::play(SFX_WARN); }
}

void Game::pause(bool gone) {
    input.releaseAll();
    if (gone && net.s.active()) netLeave("You left, because the game was no longer on the screen.");  // nobody could reach it there
    if (mode != M_MENU && screen == SC_NONE && !net.on) open(SC_PAUSE);
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
}
