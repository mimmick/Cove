#include "game.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>

static constexpr int64_t SEC = 1000000000;
int64_t Game::step() const { return int64_t(float(SEC / TICK_RATE) * net.pace); }
constexpr float IN_STEP = .85f;  // how much of the newest tick a picture should show, see update()
static int maxCatchUp() { return int(.2f / realDt); }  // 200 ms: below 5 fps the game slows down instead of freezing
static constexpr float PI = float(M_PI), D = PI / 180, INTRO = 6;  // seconds of flying round the track before the countdown

void Game::init(const char* dir, int64_t now) {
    cfg.load(dir);
    records.load(dir);
    tricks::prepare();
    applyVolumes();
    trackId = cfg.i(S_TRACK);
    load(trackId, false);  // something to look at behind the menu, and most likely the next race
    open(SC_MAIN);
    resync(now);
}
void Game::resync(int64_t now) { tickTime = lastFrame = now; }

int Game::frameLimit() const {
    const int n = FPS_LIMITS[cfg.i(S_FPS_LIMIT)];
    // Three or four views at a steady 30 look better than at a rate that jumps about
    return !PC && mode != M_MENU && numPlayers > 2 && !n ? 30 : n;
}

// Loading ----------------------------------------------------------------------
void Game::load(int id, bool mirrored) {
    if (worker.joinable()) worker.join();
    busy = true;
    done = false;
    loadedId = id;
    loadedMirror = mirrored;
    loadTime = 0;
    race.cars = 0;
    worker = std::thread([this, id, mirrored] {
        if (outline[0].w == 0) outlines();
        race.load(id, mirrored);
        gfx::buildTrack(race.track);
        done = true;
    });
}
void Game::loaded() {  // on the rendering thread, once the worker is finished
    worker.join();
    done = busy = false;
    gfx::useTrack();
    const Outline& o = outline[loadedId];
    V3 lo = race.track.sample[0].pos, hi = lo;
    for (const Sample& k : race.track.sample) { lo = {fminf(lo.x, k.pos.x), fminf(lo.y, k.pos.y), 0}; hi = {fmaxf(hi.x, k.pos.x), fmaxf(hi.y, k.pos.y), 0}; }
    mapK = o.w / fmaxf(hi.x - lo.x, 1);
    mapX = lo.x;
    mapY = loadedMirror ? -hi.y : lo.y;
    if (waiting) { waiting = false; line(); }
}
void Game::outlines() {
    for (int id = 0; id < NUM_TRACKS; id++) {
        Track t;
        t.build(id, false);
        Outline& o = outline[id];
        V3 lo = t.sample[0].pos, hi = lo;
        for (const Sample& k : t.sample) { lo = {fminf(lo.x, k.pos.x), fminf(lo.y, k.pos.y), 0}; hi = {fmaxf(hi.x, k.pos.x), fmaxf(hi.y, k.pos.y), 0}; }
        const float s = 1 / fmaxf(hi.x - lo.x, hi.y - lo.y);
        V3 at[OUTLINE + 1];
        for (int i = 0; i <= OUTLINE; i++) at[i] = flat(t.at(t.length * i / OUTLINE).pos - lo) * s;
        for (int i = 0, to; i < OUTLINE; i = to) {  // only as many of them as it takes to look the same
            o.x[o.n] = at[i].x;
            o.y[o.n++] = at[i].y;
            for (to = i + 1; to < OUTLINE; to++) {
                const V3 d = norm(at[to + 1] - at[i]);
                bool same = true;
                for (int m = i + 1; m <= to; m++) { const V3 e = at[m] - at[i]; same &= fabsf(e.x * d.y - e.y * d.x) < .002f; }
                if (!same) break;
            }
        }
        o.h = (hi.y - lo.y) * s;
        o.w = (hi.x - lo.x) * s;  // last: it says that the rest is there
    }
}

// A race -----------------------------------------------------------------------
static const char* const BOT_NAMES[] = {
    "NOVA", "PIXEL", "TURBO", "COMET", "VOLT", "NITRO", "ECHO", "BLITZ", "RAZOR", "ORBIT", "GLITCH", "VECTOR",
    "JINX", "LASER", "QUASAR", "RIPTIDE", "SABLE", "TEMPO", "VANDAL", "ONYX", "ZENITH", "APEX", "BYTE", "CIPHER",
    "DYNAMO", "EMBER", "FLUX", "GIZMO", "STRIDER", "INDIGO", "KARMA", "LUMEN", "MIRAGE", "NEBULA", "OZONE", "PRISM",
    "ROGUE", "STATIC", "TALON", "ULTRA"};
static_assert(sizeof BOT_NAMES / sizeof *BOT_NAMES == NUM_NAMES);
void Game::naming(int i) {
    if (!who[i]) snprintf(names[i], sizeof names[i], "%s", BOT_NAMES[bot[i]]);
    else if (net.on || numPlayers > 1) snprintf(names[i], sizeof names[i], "PLAYER %d", who[i]);
    else snprintf(names[i], sizeof names[i], "YOU");
}

void Game::start(Mode m, int id) {
    const bool next = m == M_CUP && mode == M_CUP && leg > 0;  // the same rivals through a whole cup
    mode = m;
    trackId = id;
    mirror = net.guest ? net.line.mirror : cfg.on(S_MIRROR);
    if (numPlayers == 1 && !net.on) { players[0].body = uint8_t(cfg.i(S_BODY)); players[0].colour = uint8_t(cfg.i(S_COLOUR)); }
    rng ^= uint32_t(tickTime / 1000) | 1;  // so that races differ
    if (!rng) rng = 7;
    if (!net.on) for (int i = 0; i < MAX_CARS; i++) { who[i] = uint8_t(i < numPlayers ? i + 1 : 0); if (i < numPlayers) { bodies[i] = players[i].body; colours[i] = players[i].colour; } }
    if (!next && !net.guest) {  // a guest has it all from the host
        memset(points, 0, sizeof points);
        uint64_t used = 0;
        uint32_t colour = 0, body = 0;
        for (int i = 0; i < MAX_CARS; i++) if (who[i]) { colour |= 1 << colours[i]; body |= 1 << bodies[i]; }
        auto pick = [&](int n, uint32_t& taken) {
            if (__builtin_popcount(taken) >= n) taken = 0;
            int k;
            do k = int((rnd() + 1) * .5f * n) % n; while (taken >> k & 1);
            taken |= 1 << k;
            return uint8_t(k);
        };
        for (int i = 0; i < MAX_CARS; i++) {
            if (!who[i]) { bodies[i] = pick(NUM_BODIES, body); colours[i] = pick(NUM_COLOURS, colour); }
            int k;
            do k = int((rnd() + 1) * .5f * NUM_NAMES) % NUM_NAMES; while (used >> k & 1);
            used |= 1ull << k;
            bot[i] = uint8_t(k);
            naming(i);
        }
    }
    input.playing = numPlayers > 1 ? numPlayers : 0;
    phase = P_LOADING;
    if (loadedId == id && loadedMirror == mirror && gfx::hasTrack() && !busy) line();
    else {
        waiting = true;
        if (!busy || loadedId != id || loadedMirror != mirror) load(id, mirror);
    }
}

void Game::line() {
    const int n = mode == M_TRIAL ? 1 : MAX_CARS;
    uint8_t slots[MAX_CARS];
    bool human[MAX_CARS] = {};
    // Players start at the back, except that whoever leads the cup starts further up
    int by[MAX_CARS];
    for (int i = 0; i < n; i++) by[i] = i;
    std::stable_sort(by, by + n, [&](int a, int b) {
        const bool ha = who[a], hb = who[b];
        return leg && mode == M_CUP ? points[a] != points[b] ? points[a] > points[b] : ha < hb : ha < hb;
    });
    for (int i = 0; i < n; i++) slots[by[i]] = uint8_t(i);
    for (int i = 0; i < n; i++) human[i] = who[i];
    const int cls = net.guest ? net.line.cls : cfg.i(S_CLASS), skill = net.guest ? net.line.skill : cfg.i(S_BOT_SKILL);
    race.level = cfg.v[S_LEVEL + cfg.i(S_BOT_SKILL)];
    race.start(n, bodies, slots, human, cls, skill, mode == M_TRIAL, rng, mode == M_CUP && leg > 0);
    race.clock = -3.6f - INTRO;
    race.copy(cur);
    prev = cur;
    layout();
    for (int p = 0; p < numPlayers; p++) {
        Player& k = players[p];
        if (!net.on) k.car = p;
        k.pad = numPlayers > 1 ? &input.player[p] : &input.solo;
        k.fresh = true;
        k.blocked = true;
        k.steer = k.build = k.heldFor = k.driftFor = k.latch = k.aimFor = k.shake = k.rear = k.orbit = k.noteTime = k.flash = k.warned = 0;
        k.way = 0;
        k.auto_ = false;
        k.tip = TIP_NONE;
        k.tipTime = k.tipWait = 0;
        for (uint8_t& n : k.tipSeen) n = 0;
        k.place = float(slots[k.car]);
        k.away = false;
    }
    for (Particle& p : parts) p.life = 0;
    for (Shock& s : shocks) s.t = 9;
    for (Trail& t : trails) memset(t.on, 0, sizeof t.on);
    for (Sway& w : sway) w = Sway();
    for (KartInput& c : in) c = KartInput();
    newRace = newLap = false;
    phase = P_INTRO;
    overTime = 0;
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

// One tick, with everything that was pressed before it ends
void Game::next() {
    tickTime += step();
    InputEvent e;
    while (input.popBefore(tickTime, e)) {
        const bool trigger = input.joinPress(e);
        const bool fresh = !(e.code & AXIS_FLAG) && e.value > 0 && !input.down(e);
        input.menu = screen != SC_NONE;
        const bool taken = input.apply(e);
        if (trigger && (screen == SC_JOIN || screen == SC_LOBBY)) {
            InputEvent confirm = e;
            confirm.code = key::BTN_A;
            joinKey(confirm);
            continue;
        }
        if (taken) audio::play(SFX_JOIN); else if (fresh) menuKey(e);
    }
    if (input.lost) {  // a controller went away in the middle of a race
        input.lost = false;
        if (mode != M_MENU && screen == SC_NONE && phase != P_LOADING && phase != P_OVER) open(SC_PAUSE);
    }
    tick();
}

int Game::ahead(int64_t now) {
    int n = 0;
    if (!busy) for (; tickTime + step() <= now && n < maxCatchUp(); n++) next();
    return n;
}

int Game::update(int64_t now) {
    if (busy && done) { loaded(); resync(now); }
    netUpdate(now);
    int n = 0;
    // Ticks run as soon as the time they cover begins, with every input known so far. The picture can
    // then show the present moment inside the newest tick, instead of trailing it by a whole tick.
    while (tickTime < now) {
        next();
        if (++n == maxCatchUp()) { tickTime = now; break; }
    }
    netSend();
    alpha = clampf(1 - float(tickTime - now) / step(), 0, 1);
    frameDt = clampf(float(now - lastFrame) / SEC, 0, .1f);
    // Where the screen shows a picture for every tick, or for every second one, the two fall into step: each tick then ends just
    // after its picture is begun, so that this picture shows nearly all of what the buttons did in it. It gets there by going
    // 1% faster or slower for a moment
    const float each = frameDt * TICK_RATE;
    if (inStep && n && fabsf(each - roundf(each)) < .12f && each < 4.5f) tickTime -= int64_t(clampf(IN_STEP - alpha, -.01f, .01f) * step());
    lastFrame = now;
    return n;
}

constexpr float STEER_BUILDS = .55f;  // seconds until a direction that is held steers as sharply as it can

// Turns what is held down into driving. A TV remote has only keys, and many send one at a time, so
// with one the car accelerates by itself, holds its lane when nothing is pressed, and starts a drift when
// a direction stays down through a bend. Boost keeps going for a moment, to leave the thumb free to steer.
void Game::control(int p, KartInput& c) {
    Player& me = players[p];
    const Pad& pad = *me.pad;
    const Kart& k = cur.kart[me.car];
    c = KartInput();
    if (autopilot) {
        if ((tickCount + p) % THINK == 0) race.bots[me.car].think(race, me.car);
        race.bots[me.car].act(race, me.car, c);
        return;
    }
    if (me.blocked) {  // what is held since the menu or the flight does nothing on the grid, but at GO the car leaves with everyone else
        const bool uses = pad.held(A_ITEM) || pad.held(A_BOOST);
        if (race.clock < 0 && (uses || pad.held(A_GAS))) return;
        me.blocked = uses;
    }
    auto wants = [&](Setting s) { return cfg.i(s) == 2 || (cfg.i(s) == 1 && (PC || pad.onRemote)); };
    const bool help = wants(S_HELP);
    const float gas = pad.action(A_GAS);
    float brake = pad.action(A_BRAKE);
    bool drift = pad.held(A_DRIFT);
    const bool by_itself = wants(S_AUTO_GAS);
    // One button can do both: it drifts with the accelerator down, and brakes and reverses without
    if (brake > .02f && pad.action(A_DRIFT) > .02f) {
        if (gas > .1f || !k.onGround || (by_itself && len(k.vel) > 500)) brake = 0; else drift = false;
    }
    c.throttle = gas - brake;
    if (by_itself && brake < .1f) c.throttle = race.running || pad.held(A_BOOST) || pad.held(A_ITEM) ? 1 : gas;  // on the grid the thumb gives gas
    const float stick = clampf((pad.action(A_STEER_R) - pad.action(A_STEER_L)) * cfg.v[S_STEER_SENS], -1, 1);
    c.pitch = clampf(pad.action(A_UP) - pad.action(A_DOWN), -1, 1);
    if (!pad.onPad) {  // Up is also what drives or boosts here, so it only tips the nose when it is pressed in the air
        const bool up = pad.action(A_DOWN) > .5f;
        if (k.onGround || !up) me.upHeld = up && k.onGround;
        if (me.upHeld && c.pitch < 0) c.pitch = 0;
    }
    c.hop = drift;
    c.boost = !me.blocked && pad.held(A_BOOST);
    c.item = !me.blocked && pad.held(A_ITEM);
    // Where an item goes. The direction holds for a moment, so that letting go of the stick a little before the press, or
    // pressing one key after another on a remote, still counts. Only a stick throws ahead: Up is the accelerator or
    // the boost on everything else
    const float slant = fabsf(stick);
    if (pad.held(A_REAR) || (c.pitch > .45f && c.pitch > slant * .6f)) { me.aim = -1; me.aimFor = pad.onRemote ? .4f : .18f; }
    else if (pad.onPad && c.pitch < -.6f && -c.pitch > slant) { me.aim = 1; me.aimFor = .12f; }
    else me.aimFor -= realDt;
    c.aim = me.aimFor > 0 ? me.aim : 0;
    // The wheel answers at once with half of what is asked for, and gives the rest the longer it is held. Let go or
    // turned the other way, it starts over. A drift builds up in its own way, and gets the stick as it is
    if (k.drift || c.hop) { me.steer = stick; me.build = .5f; }
    else {
        const bool same = stick * me.steer > 0 && fabsf(stick) > .1f;
        me.build = clampf(me.build + (same ? realDt / STEER_BUILDS : -realDt / .1f), 0, 1);
        const float soft = stick * lerpf(.55f, 1, fabsf(stick));  // gentle around the middle, all of it at the end
        me.steer += clampf(soft * (.5f + .5f * smooth(me.build)) - me.steer, -TICK_DT * 28, TICK_DT * 28);
    }
    c.steer = me.steer;
    // On the ground, and not drifting or starting to. All of it is there at walking pace, to turn round with
    if (k.onGround && !k.drift && !c.hop) c.steer *= calm(len(k.vel));

    const int way = stick > .5f ? 1 : stick < -.5f ? -1 : 0;
    me.heldFor = way && way == me.way ? me.heldFor + realDt : 0;
    me.way = way;
    if (!help) { me.auto_ = false; return; }
    if (c.boost) me.latch = .7f;
    else if (me.latch > 0) { me.latch -= realDt; c.boost = true; }
    if (!race.running || k.gone > 0 || k.ride > 0 || k.spin > 0) { me.auto_ = false; return; }

    const Track& t = race.track;
    const float speed = len(k.vel), reach = 340 + speed * .3f;
    const Sample road = t.road(k.at, reach);
    const bool open = road.flags & (TF_OPEN_L | TF_OPEN_R);
    const float room = road.half - (open ? 300 : 130);
    const V3 up = k.rot.u, go = speed > 300 ? k.vel : k.rot.f, f = norm(go - up * dot(go, up)), side = cross(up, f);
    // How sharply to turn, as 1 / radius, to pass through a place on the road ahead
    auto bendTo = [&](float lat) { const V3 d = t.surface(road, clampf(lat, -room, room)) - k.pos; return 2 * dot(d, side) / fmaxf(dot(d, d), 1); };
    float bend = 0;
    for (float d : {200.f, 500.f, 800.f, 1100.f}) bend += t.road(k.at, d).bend * .25f;
    const V3 on = t.road(k.at).f;
    if (dot(k.rot.f, on) < .2f) {  // turned round: it finds its own way back
        me.auto_ = false;
        if (k.onGround && c.throttle > 0) { c.steer = dot(cross(k.rot.f, on), up) >= 0 ? 1.f : -1.f; c.hop = c.boost = false; }
        return;
    }

    // Drifting. It ends when the direction is let go for a moment, or the road straightens
    const bool gap = road.flags & TF_GAP || t.road(k.at, 500).flags & TF_GAP;
    if (!me.auto_ && !c.hop && way && me.heldFor > .16f && bend * way > 1 / 4600.f && speed > 850 && k.onGround && !k.rough && !gap) { me.auto_ = true; me.driftFor = 0; }
    if (me.auto_) {
        me.driftFor = way == (k.drift ? k.drift : way) && way ? 0 : me.driftFor + realDt;
        if (me.driftFor > .22f || gap || (k.drift && bend * k.drift < 1 / 9000.f) || k.rough) me.auto_ = false;
        else {
            c.hop = true;
            if (k.drift) {
                const float need = bendTo(k.at.lat * .4f + k.drift * room * (way ? .4f : 0)) * k.drift;
                c.steer = driftStick(need) * k.drift;
            } else c.steer = float(way);
        }
        return;
    }
    if (c.hop) return;  // drifting by hand
    if (!way && k.onGround && fabsf(stick) < .15f) c.steer = clampf(bendTo(clampf(k.at.lat, -room, room)) * 1560, -.6f, .6f);
    // Tricks off a lip come by themselves
    if (pad.onRemote && !k.onGround && k.air > .05f && k.air < .12f && k.trick <= 0) c.hop = true;
    if (pad.onRemote && k.trick > 0 && way && way != k.askSide) c.hop = true;  // and another direction asks for another one
}

void Game::tick() {
    tickCount++;
    menuTick();
    if (tickCount % 2 == 0) sound();
    const bool racing = mode != M_MENU && phase != P_LOADING && !busy;
    if (!racing || (screen != SC_NONE && screen != SC_RESULT && !net.on) || (net.on && !netTick())) return;  // a race with others goes on behind the menus
    for (int p = 0; p < numPlayers; p++) {
        Player& k = players[p];
        if (k.noteTime > 0) k.noteTime -= realDt;
        advise(k);
    }
    // Pressing a button skips the flight round the track
    if (net.on && !net.guest && phase == P_INTRO && race.clock < -4 && !net.waiting)
        for (int i = 0; i < race.cars; i++) if (const KartInput& c = netDrive(i).c; c.item) { race.clock = -3.6f; for (int p = 0; p < numPlayers; p++) players[p].blocked = true; }
    if (phase == P_INTRO && race.clock < -4 && screen == SC_NONE && !net.guest && !net.waiting)
        for (int p = 0; p < numPlayers; p++) {
            const bool any = players[p].pad->held(A_ITEM) || players[p].pad->held(A_GAS) || players[p].pad->held(A_BOOST);
            if (any && !players[p].blocked) { race.clock = -3.6f; players[p].blocked = true; }
            if (!any) players[p].blocked = false;
        }
    const float before = race.clock;
    prev = cur;
    if (net.guest) { netOwn(); netPredict(); }
    else {
        if (net.on) for (int i = 0; i < race.cars; i++) if (who[i] && driver(i) < 0) in[i] = race.clock >= -3.6f ? netDrive(i).c : KartInput();
        if (phase != P_INTRO || race.clock >= -3.6f) for (int p = 0; p < numPlayers; p++) if (screen == SC_NONE || !net.on) control(p, in[players[p].car]); else in[players[p].car] = KartInput();
        ev = RaceEvents();
        if (!net.waiting) race.tick(in, ev);
        race.copy(cur);
        if (net.on) netLog();
    }
    if (race.clock < 0)
        for (int p = 0; p < numPlayers; p++) {  // it can be heard and felt when the engine is where it should be
            const float now = race.revs[players[p].car];
            auto past = [&](float at) { return now >= at && now - realDt < at; };
            if (past(Race::REV_SOME)) audio::play(SFX_TIER, .5f);
            if (past(Race::REV_BEST)) { audio::play(SFX_GOT, .9f); players[p].flash = .5f; players[p].flashColor = REV[2]; }
            if (past(Race::REV_MOST)) audio::play(SFX_WARN);
            if (now > Race::REV_SOME) players[p].shake = fmaxf(players[p].shake, now >= Race::REV_BEST ? .3f : .16f);
        }
    if (race.clock < 0 && race.clock >= -3 && floorf(before) != floorf(race.clock)) audio::play(SFX_COUNT_LOW);
    if (net.guest ? phase == P_INTRO && race.clock >= 0 : before < 0 && race.clock >= 0) { audio::play(SFX_COUNT_GO); phase = P_RACE; }
    events(ev);
    effects();
    springs();
    if (phase == P_RACE && !net.guest && race.humansDone()) {
        overTime += realDt;
        if (overTime > 3.4f) over();
    } else if (phase == P_OVER) overTime += realDt;
}

// Everyone at the screen is done: places, points and records are settled
void Game::over() {
    if (net.guest) overTime = 3.4f; else race.finish();
    phase = P_OVER;
    for (int p = 0; p < race.cars; p++) {
        const int i = race.order[p];
        gained[i] = mode == M_CUP ? POINTS[p] : 0;
        points[i] += gained[i];
    }
    if (mode != M_TRIAL && !autopilot && !net.on) {
        cfg.v[S_LEVEL + race.skill] = race.learn();
        cfg.save();
    }
    const int cls = race.speedClass, m = mirror;
    if (mode == M_TRIAL && !autopilot) {
        const Racer& r = race.racer[0];
        float &best = records.race[trackId][cls][m], &lap = records.lap[trackId][cls][m];
        newRace = best <= 0 || r.time < best;
        newLap = r.best > 0 && (lap <= 0 || r.best < lap);
        if (newRace) best = r.time;
        if (newLap) lap = r.best;
        if (newRace || newLap) records.save();
    }
    if (mode == M_CUP && leg == 3 && !autopilot && !net.on) {
        int best = MAX_CARS;
        for (int p = 0; p < numPlayers; p++) {
            int place = 1;
            for (int i = 0; i < race.cars; i++) if (points[i] > points[p] || (points[i] == points[p] && race.racer[i].place < race.racer[p].place)) place++;
            best = std::min(best, place);
        }
        uint8_t& r = records.cup[cup][cls][m];
        if (!r || best < r) { r = uint8_t(best); records.save(); }
    }
    open(SC_RESULT);
}

// Effects ----------------------------------------------------------------------
void Game::springs() {
    for (int i = 0; i < race.cars; i++) {
        const Kart &c = cur.kart[i], &was = prev.kart[i];
        Sway& w = sway[i];
        const V3 push = c.vel - was.vel;
        float lift = 1.8f, pitch = 0, roll = 0;
        if (c.onGround && c.gone <= 0) {
            lift = 0;
            pitch = .034f * clampf(dot(push, c.rot.f) * TICK_HZ / 2600, -1, 1);
            roll = .042f * clampf(dot(push, c.rot.r) * TICK_HZ / 3600, -1, 1);
            const float hit = dot(push, c.rot.u);  // the road pushing back, spread over a few ticks
            if (hit > 5) w.vLift = fmaxf(w.vLift - hit * .2f, -90);
        }
        auto spring = [](float& x, float& v, float to) {
            constexpr float K = 20;  // radians a second
            v += ((to - x) * K * K - v * .9f * K) * realDt;
            x += v * realDt;
        };
        spring(w.lift, w.vLift, lift);
        spring(w.pitch, w.vPitch, pitch);
        spring(w.roll, w.vRoll, roll);
        const bool hover = c.hover || c.ride > 0;
        w.hover += ((hover ? 1 : 0) - w.hover) * (hover ? .2f : .28f);
        if (w.hover < .003f) w.hover = 0;
        // Cycles lean into a bend, by how hard it pulls
        const V3 u = c.rot.u, side = cross(u, c.rot.f);
        const float pull = c.onGround ? dot(push, side) * TICK_HZ / 2600 : in[i].steer * .3f;
        w.lean += (-clampf(pull * .5f, -.7f, .7f) - c.drift * .12f - w.lean) * .14f;
        w.air.step(c, in[i].steer, in[i].pitch, trickRng);
        w.flair = fmaxf(0, w.flair - realDt / .8f);
        w.ignite = fmaxf(0, w.ignite - realDt / .6f);
        // How far a drift has got: from 0 to 3, and what it was goes out quickly afterwards
        w.charge = fmaxf(0, w.charge - realDt / .35f);
        const float held = c.driftTime / tempo;
        w.built = !c.drift ? fmaxf(0, w.built - realDt * 9) : held < DRIFT_PAYS ? held / DRIFT_PAYS : held < DRIFT_MORE ? 1 + (held - DRIFT_PAYS) / (DRIFT_MORE - DRIFT_PAYS) : 2 + clampf((held - DRIFT_MORE) / (DRIFT_FULL - DRIFT_MORE), 0, 1);
        // What it holds is let out behind it, and swings out of a bend
        w.tow += ((race.racer[i].item ? 1.f : 0.f) - w.tow) * (race.racer[i].item ? .16f : 1);
        w.trail += (clampf(-pull * 46 - c.drift * 30, -60, 60) - w.trail) * .14f;
        // The newest place moves along with the car until it is time for the next
        const bool drawn = c.trick > 0 && c.stunt;
        if (drawn || w.tips) {
            if (tickCount % Sway::TICKS == 0) { w.head = (w.head + 1) % Sway::N; w.tips = drawn ? std::min(w.tips + 1, int(Sway::N)) : w.tips - 1; }
            const Basis b = w.posed(c.rot, 0);
            for (int e = 0; e < 2; e++) w.tip[w.head][e] = c.pos + b.r * (e ? 58.f : -58.f) - b.f * 30;
        }
    }
}

void Game::emit(V3 p, V3 v, float size, float life, uint32_t c) {
    // Voxels are few and see-through, so that they never hide a car: about one in twelve of what is asked for
    if ((partDue += .087f) < 1) return;
    partDue -= 1;
    spark(p, v, size, life, (c & 0xffffff) | uint32_t((c >> 24) * .42f) << 24, {});
}
void Game::spark(V3 p, V3 v, float size, float life, uint32_t c, V3 dash) {
    parts[partNext] = {p, v, size, life, life, c, dash};
    partNext = (partNext + 1) % MAX_PARTICLES;
}
void Game::burst(V3 centre, V3 carry, V3 a, V3 b, int n, float speed, float size, float life, uint32_t c) {
    for (int i = 0; i < n; i++) {
        const float t = 2 * PI * i / n;
        const V3 d = a * cosf(t) + b * sinf(t);
        emit(centre + d * 40, carry + d * speed, size, life, c);
    }
}
void Game::shock(V3 at, V3 n, float size, uint32_t color) {
    shocks[shockNext] = {at, n, 0, size, color, false, false, {}};
    shockNext = (shockNext + 1) % MAX_SHOCKS;
}
float Game::loud(V3 p) const {  // for whoever is nearest
    float near = 1e9f;
    for (int i = 0; i < numPlayers; i++) near = fminf(near, len(p - players[i].cam.pos));
    return near > 7000 ? 0 : 1 / (1 + near / 1500);
}
void Game::tell(int car, uint32_t color, const char* fmt, ...) {
    const int p = driver(car);
    if (p < 0) return;
    va_list a;
    va_start(a, fmt);
    vsnprintf(players[p].note, sizeof players[p].note, fmt, a);
    va_end(a);
    players[p].noteColor = color;
    players[p].noteTime = 2;
}

// What each car leaves behind as it drives
void Game::effects() {
    if (tickCount % Trail::TICKS == 0)
        for (int i = 0; i < race.cars; i++) {
            const Kart& c = cur.kart[i];
            Trail& t = trails[i];
            t.p[t.head] = c.pos - c.rot.f * 34 - c.rot.u * 12;
            t.side[t.head] = c.rot.r * (slim(c.body) ? 9.f : 33.f);
            t.up[t.head] = c.rot.u;
            t.on[t.head] = c.gone > 0 ? 0 : uint8_t((c.supersonic && race.clock >= Race::NO_WALLS ? 1 : 0) | (c.boosting && race.clock >= Race::NO_WALLS ? 2 : 0) | (c.drift && c.onGround ? 4 : 0));
            t.tier[t.head] = c.tier;
            t.head = (t.head + 1) % Trail::N;
        }
    for (int i = 0; i < race.cars; i++) {
        const Kart& c = cur.kart[i];
        if (c.gone > 0 || ((tickCount + i) & 1)) continue;
        bool near = false;
        for (int p = 0; p < numPlayers; p++) near |= players[p].car == i || len(c.pos - players[p].cam.pos) < 2600;
        if (!near) continue;
        const uint32_t neon = COLOURS[colours[i]].neon;
        if (c.drift && c.onGround) {  // sparks from both rear wheels, brighter as the drift builds
            const float s = tickCount & 2 ? 1.f : -1.f;
            const V3 p = c.pos - c.rot.f * 38 + c.rot.r * (s * 32) - c.rot.u * 14;
            emit(p, c.vel * .55f + c.rot.u * (120 + 110 * rnd()) + c.rot.r * (-c.drift * 190 + 130 * rnd()) , 6 + 2.f * c.tier, .32f, rgba(rnd() > .4f ? C_WHITE : TIER[c.tier]));
        } else if (c.boosting) emit(c.pos - c.rot.f * 84, c.vel * .7f - c.rot.f * 300 + V3(rnd(), rnd(), rnd()) * 220, 7, .28f, tickCount & 2 ? rgba(C_WHITE) : rgba(neon));
        if (c.rough && len(c.vel) > 300) emit(c.pos - c.rot.f * 30 + c.rot.r * (rnd() * 34) - c.rot.u * 14, c.vel * .3f + c.rot.u * 200 + V3(rnd(), rnd(), rnd()) * 140, 9, .4f, rgba(tickCount & 2 ? 0xffa83d : 0x6a3a14, 200));
        if (c.charging) emit(c.pos + c.rot.r * (rnd() * 60) + c.rot.f * (rnd() * 60) - c.rot.u * 16, c.vel * .85f + c.rot.u * 330, 8, .35f, rgba(rnd() > .3f ? C_WHITE : 0x7dffb2));
        if (c.hover) emit(c.pos + c.rot.r * (rnd() * 44) - c.rot.u * 22, c.vel * .8f - c.rot.u * 240, 6, .3f, rgba(neon));
    }
}

void Game::events(const RaceEvents& e) {
    auto isPlayer = [&](int car) { return driver(car) >= 0; };
    auto jolt = [&](int car, float k) { const int p = driver(car); if (p >= 0) players[p].shake = fmaxf(players[p].shake, k); };
    auto lit = [&](int car, uint32_t color, float k) { const int p = driver(car); if (p >= 0) { players[p].flash = k; players[p].flashColor = color; } };
    for (int i = 0; i < race.cars; i++) {
        const Kart& c = cur.kart[i];
        const uint16_t bit = uint16_t(1 << i);
        const bool mine = isPlayer(i);
        const float g = mine ? 1 : loud(c.pos) * .7f;
        const uint32_t neon = COLOURS[colours[i]].neon;
        if (e.hopped & bit) audio::play(SFX_HOP, g * .8f);
        if (e.landed & bit) { audio::play(SFX_LAND, g); burst(c.pos - c.rot.u * 14, c.vel * .7f, c.rot.f, c.rot.r, 10, 260, 8, .3f, rgba(C_WHITE, 170)); }
        if (e.scraped & bit && e.hard[i] > 260) {
            audio::play(SFX_HIT, g * clampf(e.hard[i] / 1300, .15f, .9f));
            for (int n = 0; n < 6; n++) emit(c.pos + c.rot.f * 40, c.vel * .4f + V3(rnd(), rnd(), rnd()) * 380, 8, .3f, rgba(n & 1 ? C_WHITE : C_YELLOW));
            jolt(i, clampf(e.hard[i] / 1600, 0, .6f));
        }
        if (e.bumped & bit) { audio::play(SFX_BUMP, g * .8f); jolt(i, .25f); }
        if (e.tierUp & bit) {  // the next colour goes over the whole car at once
            if (mine) audio::play(SFX_TIER, .5f + .2f * c.tier);
            sway[i].charge = 1;
            burst(c.pos - c.rot.f * 40 - c.rot.u * 8, c.vel * .85f, c.rot.r, c.rot.u, 10, 300, 9, .3f, rgba(TIER[c.tier]));
        }
        if (e.kicked & bit) { audio::play(SFX_KICK, g); burst(c.pos - c.rot.f * 50, c.vel * .7f, c.rot.r, c.rot.u, 12, 420, 9, .3f, rgba(TIER[prev.kart[i].tier])); shock(c.pos - c.rot.f * 60, c.rot.f, 70.f + 35 * prev.kart[i].tier, TIER[prev.kart[i].tier]); }
        if (mine && c.at.cut >= 0 && prev.kart[i].at.cut < 0) { if (!race.track.cuts[c.at.cut].route) { tell(i, 0x5dff6a, "BACKDOOR FOUND"); lit(i, 0x5dff6a, .4f); } audio::play(SFX_UPLINK, .7f); }
        if (e.dashed & bit) { audio::play(SFX_DASH, g); lit(i, C_YELLOW, .25f); }
        if (e.charged & bit) { audio::play(SFX_CHARGE, g * .9f); lit(i, 0x7dffb2, .25f); }
        if (e.coiled & bit) { audio::play(SFX_COIL, g); lit(i, neon, .3f); jolt(i, .2f); }
        if (c.data < prev.kart[i].data)  // knocked loose
            for (int n = 0; n < 12; n++) emit(c.pos, c.vel * .3f + V3(rnd(), rnd(), rnd()) * 460 + c.rot.u * 420, 13, .8f, rgba(n % 3 ? C_YELLOW : C_WHITE));
        if (e.tricks & bit) {  // each one in a jump is the next note of a chord
            if (mine) audio::play(Sfx(SFX_NOTE1 + std::clamp(c.casts - 1, 0, 2))); else audio::play(SFX_TRICK, g * .4f);
            burst(c.pos, c.vel * .9f, c.rot.r, c.rot.u, 12, 380, 9, .4f, rgba(neon)); }
        if (mine && e.tricked & bit) {
            if (c.casts >= MAX_CASTS) audio::play(SFX_CHORD);
            shock(c.pos, c.rot.u, 130.f + 40 * c.stunt, TIER[c.stunt]);
            for (int n = 0; n < 10 + 5 * c.stunt; n++) emit(c.pos, c.vel * .92f + V3(rnd(), rnd(), rnd()) * 420 + c.rot.u * 260, 11, .55f, rgba(n % 3 ? TIER[c.stunt] : C_WHITE));
        }
        if (e.tricked & bit) sway[i].flair = 1;  // it shows on the car itself
        if (e.flung & bit) { audio::play(SFX_DASH, g * .8f); burst(c.pos - c.rot.u * 16, c.vel * .8f, c.rot.f, c.rot.r, 12, 330, 10, .4f, rgba(0x5cffe0)); }
        if (e.sonic & bit) {  // breaking through: a ring round the tail, a small one right in front of the eyes and none in a jump
            burst(c.pos - c.rot.f * 60, c.vel * (mine ? .9f : .6f), c.rot.r, c.rot.u, mine ? 8 : 18, mine ? 380 : 650, mine ? 7 : 13, .35f, rgba(neon));
            if (!mine || c.onGround) shock(c.pos - c.rot.f * 60, c.rot.f, mine ? 110 : 190, neon);
            audio::play(SFX_SONIC, g * .8f);
        }
        if (c.hover && !prev.kart[i].hover && c.air > .16f) { audio::play(SFX_HOVER, g * .8f); shock(c.pos - c.rot.u * 20, c.rot.u, mine ? 110 : 180, neon); }
        if (e.spun & bit) { audio::play(SFX_SPIN, g); jolt(i, .8f); }
        if (e.fell & bit) { audio::play(SFX_FALL, g); burst(c.pos, {}, {1, 0, 0}, {0, 1, 0}, 14, 520, 14, .6f, rgba(neon)); }
        if (e.back & bit) { audio::play(SFX_RETURN, g); shock(c.pos, c.rot.u, 380, neon); if (mine) players[driver(i)].fresh = true; }
    }
    for (int n = 0; n < e.n; n++) {
        const Fx& f = e.fx[n];
        const bool mine = f.car >= 0 && isPlayer(f.car), his = f.by >= 0 && isPlayer(f.by);
        const float g = mine ? 1 : loud(f.at) * .8f;
        const uint32_t color = ITEMS[f.item].color;
        const Kart* c = f.car >= 0 ? &cur.kart[f.car] : nullptr;
        const V3 up = c ? c->rot.u : V3(0, 0, 1);
        switch (f.kind) {
        case FX_BOX:
            audio::play(SFX_BOX, g);
            for (int k = 0; k < 26; k++) emit(f.at + V3(rnd(), rnd(), rnd()) * 50, c->vel * .6f + V3(rnd(), rnd(), rnd()) * 620, 14, .6f, rgba(k % 4 ? COLOURS[apart(k)].neon : C_WHITE));  // it bursts into its voxels
            break;
        case FX_GOT: if (mine) { audio::play(SFX_GOT); players[driver(f.car)].slot = 1; } break;
        case FX_USE: {
            static const Sfx S[IT_COUNT] = {SFX_MOVE, SFX_DISC, SFX_SEEKER, SFX_GLITCH, SFX_WALL, SFX_SHIELD, SFX_SURGE, SFX_EMP, SFX_PURGE, SFX_CLOCK, SFX_UPLINK};
            audio::play(S[f.item], f.item == IT_EMP || f.item == IT_PURGE ? fmaxf(g, .5f) : g);
            shock(f.at, up, 240, color);
            if (f.item == IT_UPLINK || f.item == IT_CLOCK) lit(f.car, color, .5f);
            break;
        }
        case FX_HIT:
            audio::play(SFX_HIT, g);
            for (int k = 0; k < 16; k++) emit(f.at, c->vel * .3f + V3(rnd() * 480, rnd() * 480, rnd() * 480) + up * 260, 13, .55f, rgba(k & 1 ? C_WHITE : COLOURS[colours[f.car]].neon));
            shock(f.at, up, 300, f.item ? color : 0xff4f5e);
            lit(f.car, 0xff3a4a, .6f);
            if (mine && f.by <= -2) {  // a hazard: say which
                static const char* const N[] = {"CITY TRAFFIC", "PROCESS KILLED", "LOGIC BOMB", "BLOCKED BY FIREWALL", "WORM INFECTION", "CORRUPTED", "FATAL ERROR", "IT WAS A TROJAN", "SWEPT ASIDE", "", "", "", "", "", "HAMMERED", "WIPED OUT", "BAD ROLL", "BOUNCED"};
                static_assert(sizeof N / sizeof *N == NUM_HAZARDS);
                tell(f.car, 0xff6a78, "%s", N[(-2 - f.by) % NUM_HAZARDS]);
            }
            if (mine && f.by >= 0 && f.by != f.car) tell(f.car, 0xff6a78, "%s HIT YOU", names[f.by]);
            if (his && f.by != f.car) { tell(f.by, C_YELLOW, "YOU HIT %s", names[f.car]); audio::play(SFX_TIER, .7f); }
            break;
        case FX_HONK:  // a rival has something to say to this player
            if (!his || !cfg.on(S_HORNS)) break;
            audio::play(f.item == IT_NONE ? SFX_HONK : SFX_HONK_MAD, .8f);
            for (float side : {-1.f, 1.f}) for (int k = 0; k < 4; k++) emit(c->pos + c->rot.r * (side * 30) + c->rot.f * (k & 1 ? 70.f : -74.f), c->vel + V3(rnd(), rnd(), rnd()) * 60, 15, .35f, rgba(k & 1 ? C_WHITE : 0xffc14d));
            shock(c->pos, up, 190, 0xffc14d);
            if (f.item == IT_NONE) tell(f.by, 0xffc14d, "%s GOT PAST YOU", names[f.car]);  // whoever hit whom is said already
            break;
        case FX_BLOCK:
            audio::play(SFX_BLOCK, g);
            shock(f.at, up, 280, ITEMS[IT_SHIELD].color);
            if (mine) tell(f.car, ITEMS[IT_SHIELD].color, "BLOCKED");
            break;
        case FX_BLAST:
            audio::play(SFX_BLAST, fmaxf(g, .3f));
            shock(f.at, up, 1100, color); shock(f.at, norm(up + V3(.6f, .2f, 0)), 800, C_WHITE);
            for (int k = 0; k < 40; k++) emit(f.at, V3(rnd() * 1100, rnd() * 1100, rnd() * 1100), 26, .9f, rgba(k & 1 ? C_WHITE : color));
            for (int p = 0; p < numPlayers; p++) if (len(cur.kart[players[p].car].pos - f.at) < 2500) players[p].shake = 1;
            break;
        case FX_EMP:
            shock(f.at, up, 3200, color); shock(f.at, up, 1700, C_WHITE);
            for (int p = 0; p < numPlayers; p++) if (players[p].car != f.car && cur.kart[players[p].car].slow > 0) { lit(players[p].car, color, 1); tell(players[p].car, color, "%s LAUNCHED A DDOS", names[f.car]); }
            break;
        case FX_BOUNCE: audio::play(SFX_BOUNCE, loud(f.at)); burst(f.at, {}, {1, 0, 0}, {0, 0, 1}, 6, 260, 7, .3f, rgba(color)); break;
        case FX_CUT: burst(f.at, {}, {1, 0, 0}, {0, 1, 0}, 12, 420, 10, .45f, rgba(color)); audio::play(SFX_BOX, loud(f.at) * .6f); break;
        case FX_DATA:
            if (!mine) break;
            audio::play(SFX_DATA);
            players[driver(f.car)].chip = 1;  // and it stands out on the counter
            for (int k = 0; k < 7; k++) emit(f.at, c->vel * .8f + V3(rnd(), rnd(), rnd()) * 300 + up * 120, 8, .35f, rgba(k & 1 ? C_WHITE : C_YELLOW));
            if (c->data == FULL_DATA && prev.kart[f.car].data < FULL_DATA) tell(f.car, C_YELLOW, "MODULES FULL");
            break;
        case FX_CLASH: {  // blade on blade: a flash where they meet, and a spray of sparks
            audio::play(SFX_CLASH, g);
            if (g <= 0) break;
            const bool hard = f.item == IT_WALL;
            const uint32_t glow = COLOURS[colours[f.by]].neon;
            shock(f.at, up, hard ? 1.5f : 1, glow);
            Shock& flash = shocks[(shockNext + MAX_SHOCKS - 1) % MAX_SHOCKS];
            flash.clash = true;
            flash.v = c->vel * .93f;  // it is seen from a car that moves as fast
            const V3 away = norm(c->pos - f.at), back = norm(c->vel) * -1;
            for (int k = 0; k < (hard ? 11 : 7); k++) {
                const V3 d = away * (120 + 260 * fabsf(rnd())) + back * (260 * rnd() + 60) + up * (170 + 300 * rnd()) + V3(rnd(), rnd(), rnd()) * 240;
                spark(f.at, c->vel * .93f + d, 3.2f, .28f + .2f * fabsf(rnd()), rgba(k % 3 == 0 ? C_WHITE : k % 3 == 1 ? 0xffd890 : glow), d * .055f);
            }
            jolt(f.car, hard ? .5f : .16f);
            break;
        }
        case FX_SCRAPE:  // along the side of a machine
            audio::play(SFX_HIT, g * .35f);
            for (int k = 0; k < 9; k++) emit(f.at, c->vel * .8f + V3(rnd(), rnd(), rnd()) * 300 + up * 120, 6, .3f, rgba(k & 1 ? C_WHITE : 0xffa83d));
            jolt(f.car, .15f);
            break;
        case FX_POPUP: audio::play(SFX_SELECT, loud(f.at) * .9f); break;
        case FX_VIRUS:
            audio::play(SFX_GLITCH, g);
            if (mine) { tell(f.car, 0x5dff6a, "SYSTEM CORRUPTED"); lit(f.car, 0x5dff6a, .5f); }
            break;
        case FX_TROJAN:
            audio::play(SFX_BOX, g);
            for (int k = 0; k < 26; k++) emit(f.at + V3(rnd(), rnd(), rnd()) * 50, V3(rnd(), rnd(), rnd()) * 700, 15, .7f, rgba(k % 4 ? 0xff2030 : 0x2a0a14));
            break;
        case FX_TOSS:  // a machine of the traffic goes up
            audio::play(SFX_BLAST, g * .8f); audio::play(SFX_HOVER, g);
            shock(f.at, up, 700, 0x55e6ff);
            for (int k = 0; k < 24; k++) emit(f.at, c->vel * .5f + V3(rnd(), rnd(), rnd()) * 620 + up * 420, 17, .7f, rgba(k % 3 == 0 ? C_WHITE : k % 3 == 1 ? 0x55e6ff : 0xffa83d));
            jolt(f.car, .45f);
            break;
        case FX_SHIFT:  // the track changes for everybody
            audio::play(SFX_CHARGE, .8f);
            for (int p = 0; p < numPlayers; p++) if (!race.racer[players[p].car].done) { players[p].flash = fmaxf(players[p].flash, .35f); players[p].flashColor = THEMES[race.track.id].accent; }
            break;
        case FX_LAP: if (mine) audio::play(SFX_LAP); break;
        case FX_LAST: if (mine) audio::play(SFX_FINAL); break;
        case FX_FINISH:
            if (mine) { audio::play(race.racer[f.car].place < 3 || race.trial ? SFX_WIN : SFX_LOSE); lit(f.car, C_WHITE, .5f); shock(f.at, up, 700, C_YELLOW); }
            break;
        case FX_DRAFT: {  // out of the slipstream: a sonic boom of voxels, and no words
            audio::play(SFX_DRAFT, g);
            if (mine) audio::play(SFX_SONIC, .6f);
            if (g <= 0) break;
            shock(c->pos + c->rot.f * 40, c->rot.f, mine ? 260 : 340, COLOURS[colours[f.car]].neon);
            Shock& boom = shocks[(shockNext + MAX_SHOCKS - 1) % MAX_SHOCKS];
            boom.boom = true;
            boom.v = c->vel * .82f;  // the car leaves it behind little by little
            break;
        }
        case FX_START: {
            const bool perfect = f.item != IT_NONE;
            const uint32_t rgb = REV[perfect ? 2 : 1];
            audio::play(SFX_START, g);
            sway[f.car].ignite = 1;
            const V3 tail = f.at - c->rot.f * 60;
            shock(tail, c->rot.f, !mine ? 70 : perfect ? 230 : 130, rgb);
            if (perfect && mine) {  // a second ring that runs ahead, a boom, and a chord
                shock(f.at, up, 260, REV_GOLD);
                audio::play(SFX_SONIC, g * .9f);
                audio::play(SFX_CHORD);
            }
            if (mine) { lit(f.car, rgb, perfect ? .75f : .4f); jolt(f.car, perfect ? .9f : .4f); tell(f.car, rgb, perfect ? "PERFECT START" : "GOOD START"); }
            break;
        }
        case FX_STALL:
            audio::play(SFX_SPIN, g);
            if (mine) tell(f.car, 0xff6a78, "TOO EARLY");
            for (int k = 0; k < 24; k++) emit(f.at - c->rot.f * 40 + c->rot.r * (rnd() * 34), c->rot.f * (-160 - 160 * fabsf(rnd())) + up * (60 + 90 * rnd()) + c->rot.r * (90 * rnd()), 15, .9f, rgba(k & 1 ? 0x8a86b8 : 0xc8c4e8));
            break;
        case FX_SLAM: audio::play(SFX_SLAM, loud(f.at) * 1.2f); for (int p = 0; p < numPlayers; p++) if (len(players[p].cam.pos - f.at) < 1500) players[p].shake = fmaxf(players[p].shake, .35f); break;
        }
    }
    for (int p = 0; p < numPlayers; p++) {  // ticks of the box, and a warning that quickens
        Player& k = players[p];
        const Racer& r = race.racer[k.car];
        if (r.roll > 0 && tickCount % 3 == 0) audio::play(SFX_TICK);
        if (r.warn > 0 && (k.warned -= realDt) <= 0) { audio::play(SFX_WARN); k.warned = .34f - .24f * r.warn; }
    }
}

void Game::sound() {
    audio::Engine e;
    const bool live = mode != M_MENU && phase != P_LOADING && screen == SC_NONE && race.cars;
    if (live)
        for (int p = 0; p < numPlayers; p++) {  // one engine for everyone at the screen: the hardest at work
            const Kart& c = cur.kart[players[p].car];
            if (c.gone > 0) continue;
            e.active = race.clock > -3.6f;
            e.speed = fmaxf(e.speed, race.running ? clampf(len(c.vel) / 2300, 0, 1) : .45f * clampf(race.revs[players[p].car] / Race::REV_BEST, 0, 1.2f));  // on the grid it climbs as it revs
            e.throttle = fmaxf(e.throttle, race.running ? fabsf(in[players[p].car].throttle) : in[players[p].car].throttle > .3f ? 1 : .3f);
            e.boost = fmaxf(e.boost, c.boosting ? 1 : 0);
            e.hover = fmaxf(e.hover, sway[players[p].car].hover);
            if (c.drift && c.onGround) { e.drift = 1; e.tier = std::max(e.tier, int(c.tier)); }
        }
    audio::engine(e);
    audio::Score m;  // the menus have a song, every track has its own, and one plays under the results
    if (mode == M_MENU || phase == P_LOADING) { audio::score(m); return; }
    int lap = 0;
    for (int p = 0; p < numPlayers; p++) {
        const Racer& r = race.racer[players[p].car];
        lap = std::max(lap, r.done ? 0 : int(r.lap));
        if (r.place == 1 && race.cars > 1) m.front = 1;
    }
    m.song = phase == P_OVER ? 1 : 2 + trackId;
    m.racing = race.running && phase == P_RACE ? 1 : .12f;
    m.urgent = lap == LAPS ? 1 : 0;
    m.heat = fmaxf(e.boost, e.drift * .33f * float(e.tier));
    m.muffled = screen != SC_NONE ? .8f : 0;
    audio::score(m);
}

// Cameras ----------------------------------------------------------------------
static Snapshot blend(const Snapshot& a, const Snapshot& b, float t, int cars) {
    Snapshot o = b;
    auto mix = [&](V3 p, V3 q) { return len(q - p) > 400 ? q : lerp(p, q, t); };  // do not smear teleports
    for (int i = 0; i < cars; i++) {
        const Kart &p = a.kart[i], &q = b.kart[i];
        Kart& k = o.kart[i];
        k.pos = mix(p.pos, q.pos);
        k.rot = lerp(p.rot, q.rot, t);
        for (int w = 0; w < 4; w++) k.wheel[w] = lerpf(p.wheel[w], q.wheel[w], t);
        k.steer = lerpf(p.steer, q.steer, t);
        if (fabsf(q.roll - p.roll) < 1) k.roll = lerpf(p.roll, q.roll, t);
        k.spun = q.spun > p.spun ? lerpf(p.spun, q.spun, t) : q.spun;
    }
    for (int i = 0; i < MAX_SHOTS; i++) o.shot[i] = mix(a.shot[i], b.shot[i]);
    o.clock = lerpf(a.clock, b.clock, t);
    return o;
}
static Basis along(V3 f, V3 up) {  // looks along f exactly, with up as near as can be
    Basis b;
    b.f = norm(f);
    b.r = norm(cross(up, b.f));
    b.u = cross(b.f, b.r);
    return b;
}

// Behind the car, on the road's own terms: up is away from the surface in a loop, and it looks where the
// car is going rather than where its nose points, so a drift shows the side of the car.
void Game::camera(Player& p, const Snapshot& s, float dt) {
    const Kart& c = s.kart[p.car];
    const Pad& pad = *p.pad;
    Camera& cam = p.cam;
    const Track& t = race.track;
    if (phase == P_INTRO && race.clock < -3.6f) { flight(cam, clampf((s.clock + 3.6f + INTRO) / INTRO, 0, 1)); cam.fov = 78; p.fresh = true; return; }
    if (c.gone > 0 && !p.fresh) {  // it stays where the car was lost, and looks after it
        cam.rot = lerp(cam.rot, along(c.pos - cam.pos, p.up), 1 - expf(-dt * 3));
        return;
    }
    const Sample road = t.road(c.at);
    const V3 up = c.mag ? road.u : norm(-c.down + road.u * .35f);
    const float speed = len(c.vel), ahead = dot(c.vel, c.rot.f);
    V3 dir = c.rot.f;
    if (speed > 250 && ahead > 0) dir = norm(c.vel) * .72f + c.rot.f * .28f;
    if (c.spin > 0) dir = speed > 250 ? c.vel : p.dir;
    if (c.onGround) dir = dir - up * dot(dir, up) + road.f * (dot(road.f, up) * .5f) ; else dir = dir - up * (dot(norm(dir), up) * .65f);
    dir = norm(dir);
    const auto ease = [&](float k) { return p.fresh ? 1.f : 1 - expf(-dt * tempo * k); };
    p.up = norm(p.up + (up - p.up) * ease(c.mag ? 11 : 6));
    p.dir = norm(p.dir + (dir - p.dir) * ease(c.drift ? 6 : 9));
    p.far += (clampf(speed / 2300, 0, 1.1f) + (c.boosting ? .35f : 0) - p.far) * ease(4);
    p.aloft += ((c.air > .1f || c.hover ? 1 : 0) - p.aloft) * ease(c.onGround ? 3 : 8);
    p.wide += ((c.supersonic ? 1 - .4f * p.aloft : c.boosting ? .6f : 0) - p.wide) * ease(5);
    const bool done = race.racer[p.car].done && phase != P_INTRO;
    p.orbit = done ? p.orbit + dt * .55f : 0;
    p.rear = pad.held(A_REAR) && screen == SC_NONE && !done ? 1 : 0;
    p.fresh = false;

    V3 f = norm(p.dir - p.up * dot(p.dir, p.up));
    const float tilt = dot(p.dir, p.up);
    if (p.rear > 0) f = -f;
    if (done) f = turn(f, p.up, PI * smooth(p.orbit * .5f) + p.orbit * .35f);
    const float dist = cfg.v[S_CAM_DIST] * (1 + .10f * p.far) * (done ? .9f : 1), high = cfg.v[S_CAM_HEIGHT] * (done ? .7f : 1);
    const float k = p.rear > 0 || done ? 0 : tilt;
    V3 pos = c.pos - f * (dist * sqrtf(1 - k * k * .6f)) + p.up * (high - dist * k * .75f);
    // Never through the road, or below its edge, and over the top of a wall that it would end up in
    const Track::Place at = t.locate(pos, c.at);
    const Sample under = t.road(at);
    if (!(under.flags & TF_GAP) && fabsf(at.lat) < under.half + 400 && at.up > -400) {
        float floor = Track::height(under, clampf(at.lat, -under.half, under.half)) + 55;
        const float now = dot(pos - under.pos, under.u);
        auto over = [&](float top, float inside) { floor = fmaxf(floor, lerpf(floor, top + 35, smooth(clampf(1 + inside / 90, 0, 1)))); };
        const bool left = at.lat < 0;
        if (at.cut < 0 && !(under.flags & (left ? TF_OPEN_L | TF_DOOR_L : TF_OPEN_R | TF_DOOR_R)))
            over(Track::height(under, left ? -under.half : under.half) + Track::WALL, fabsf(at.lat) - under.half - (left ? under.outL : under.outR));
        if (now < floor) pos += under.u * (floor - now);
    }
    V3 look = c.pos + f * 420 + p.up * (30 - 75 * clampf(cam.aspect * 9 / 16 - 1, 0, 1) + 400 * k * .8f);  // lower in a wide view, to keep the car in it
    if (done) look = c.pos + p.up * 20;
    cam.pos = pos;
    V3 to = norm(look - pos);
    if (p.shake > 0) {
        if (cfg.on(S_CAM_SHAKE)) {
            const float a = p.shake * p.shake * .022f;
            to = turn(turn(to, p.up, a * sinf(time * 71)), norm(cross(p.up, to)), a * sinf(time * 83));
        }
        p.shake = fmaxf(0, p.shake - dt * 2.2f);
    }
    cam.rot = along(to, p.up);
    // A wide view sees further to the sides and a tall one further up, so neither looks through a slit
    cam.fov = 2 * atanf(tanf((cfg.v[S_FOV] + 9 * p.wide + 4 * p.far) * D / 2) * sqrtf(cam.aspect * 9 / 16)) / D;
}

// Three passes over the track. t goes from 0 to 1
void Game::flight(Camera& cam, float t) const {
    const Track& tr = race.track;
    static const float FROM[3] = {.02f, .37f, .70f}, SIDE[3] = {-.7f, .75f, -.75f}, HIGH[3] = {260, 620, 430};
    const float x = clampf(t, 0, .9999f) * 3;
    const int leg = int(x);
    const float k = x - leg;
    const Sample a = tr.at(tr.length * (FROM[leg] + .045f * k)), b = tr.at(tr.length * (FROM[leg] + .045f * k) + 1900);
    cam.pos = tr.surface(a, a.half * SIDE[leg] * lerpf(.4f, 1, k)) + a.u * lerpf(HIGH[leg], HIGH[leg] * .75f, k);  // between the walls, so that nothing beside the road gets in the way
    const V3 up = norm(a.u + b.u + V3(0, 0, .6f));
    cam.rot = along(b.pos + b.u * 60 - cam.pos, up);
}

static float displayAspect = 16.f / 9;
void Game::render(int w, int h) {
    if (w <= 0 || h <= 0) return;
    displayAspect = float(w) / h;
    time += frameDt;
    loadTime += frameDt;
    gfx::begin(w, h, 0x0a0a1e);
    const bool loading = mode != M_MENU && (phase == P_LOADING || busy);
    // A lost screen takes the model of the track with it
    if (!busy && !gfx::hasTrack() && loadedId >= 0) {
        if (worker.joinable()) worker.join();
        busy = true; done = false;
        worker = std::thread([this] { gfx::buildTrack(race.track); done = true; });
    }
    if (screen == SC_MAIN && !busy && gfx::hasTrack()) {
        Scene sc{};
        Camera cam;
        flight(cam, fmodf(time / 27, 1));
        cam.aspect = displayAspect;
        cam.fov = 80;
        sc.race = &race;
        sc.s = cur;
        sc.s.clock = time;
        sc.cam = cam;
        sc.car = -1;
        sc.aloft = 0;
        sc.colour = colours;
        sc.trails = trails; sc.parts = parts; sc.numParts = 0; sc.shocks = shocks; sc.sway = sway;
        sc.time = time;
        sc.showCars = false;
        gfx::scene(sc);
    }
    if (loading) {
        const TrackInfo& t = TRACKS[trackId];
        const float a = clampf(loadTime * 4, 0, 1);
        gfx::rect(0, 300, 1280, 130, rgba(0x15144a));
        gfx::rect(0, 300, 1280, 4, rgba(THEMES[trackId].left)); gfx::rect(0, 426, 1280, 4, rgba(THEMES[trackId].right));
        gfx::text(90 + 40 * (1 - a), 318, 74, rgba(C_WHITE, int(255 * a)), t.name);
        gfx::text(92, 392, 24, rgba(0xa9a5cc), t.about);
        if (outline[trackId].w > 0) map(1080, 365, 210, nullptr, trackId, mirror, 4);
        for (int i = 0; i < 8; i++) gfx::rect(92 + i * 34.f, 470, 26, 8, rgba(THEMES[trackId].accent, int(70 + 185 * fmaxf(0, sinf(time * 5 - i * .5f)))), -4);
    } else if (mode != M_MENU && !menuCovers() && screen != SC_MAIN) world();
    if (screen != SC_NONE && !(loading && screen == SC_RESULT)) menuDraw();
    if (cfg.on(S_SHOW_FPS)) {
        char t[96];
        snprintf(t, sizeof t, "%.0f FPS   %d TICKS/S   TICK %.2f MS   INPUT %.0f MS", stats.fps, stats.ticks, stats.simMs, stats.lagMs);
        gfx::text(1228, 8, 20, rgba(C_WHITE), t, 2);
    }
    gfx::end();
    previews();
    gfx::done();
}

void Game::world() {
    const bool frozen = screen != SC_NONE && screen != SC_RESULT && !net.on;
    Scene sc{};
    sc.race = &race;
    sc.s = blend(prev, cur, frozen ? 1 : alpha, race.cars);
    if (!frozen) {
        for (Shock& s : shocks) { s.t += frameDt; s.at += s.v * (frameDt * tempo); }
        for (Particle& p : parts)
            if (p.life > 0) {
                p.life -= frameDt;
                p.p += p.v * (frameDt * tempo);
                p.v = p.v * (1 - 1.5f * frameDt);
                if (p.dash.x != 0) p.v.z -= 900 * frameDt;  // sparks fall
            }
    }
    sc.colour = colours;
    sc.trails = trails;
    sc.parts = parts;
    sc.numParts = MAX_PARTICLES;
    sc.shocks = shocks;
    sc.sway = sway;
    sc.time = time;
    sc.views = numPlayers;
    sc.crt = cfg.on(S_TUBE);
    const bool intro = phase == P_INTRO && race.clock < -3.6f;
    for (int i = 0; i < (intro ? 1 : numPlayers); i++) {
        Player& p = players[i];
        const float aspect = p.cam.aspect;
        p.cam.aspect = intro ? displayAspect : displayAspect * (p.w / 1280.f) / (p.h / 720.f);
        camera(p, sc.s, frozen ? 0 : frameDt);
        if (intro) gfx::area(0, 0, 1280, 720, 1280, 720); else gfx::area(p.x, p.y, p.w, p.h, p.W, p.H);
        sc.cam = p.cam;
        sc.car = p.car;
        sc.aloft = p.aloft;
        gfx::scene(sc);
        if (sc.crt) gfx::corners(105);
        p.cam.aspect = aspect;
        if (!frozen) {
            p.flash = fmaxf(0, p.flash - frameDt * 1.6f);
            p.slot *= expf(-frameDt * 7);
            p.chip *= expf(-frameDt * 8);
            p.place += (race.racer[p.car].place - p.place) * (1 - expf(-frameDt * 10));
        }
        if (screen != SC_RESULT && !intro) hud(sc.s, p);
    }
    gfx::area(0, 0, 1280, 720, 1280, 720);
    if (numPlayers > 1 && !intro) {  // where the views meet
        const bool side = cfg.i(S_SPLIT) == 1;
        auto seam = [](float x, float y, float w, float h) {
            gfx::rect(x - 3, y - 3, w + 6, h + 6, rgba(C_INK));
            gfx::rect(x - .5f, y - .5f, w + 1, h + 1, rgba(0x8d7cff));
        };
        if (numPlayers == 4 || !side) seam(0, 360, 1280, 0); else if (numPlayers == 3) seam(640, 360, 640, 0);
        if (numPlayers == 4 || side) seam(640, 0, 0, 720); else if (numPlayers == 3) seam(640, 360, 0, 360);
    }
    if (screen != SC_RESULT && (!net.on || screen == SC_NONE)) board(sc.s);
}

void Game::pause(bool gone) {
    input.releaseAll();
    if (gone && net.s.active()) netLeave("You left, because the game was no longer on the screen.");  // nobody could reach it there
    if (mode != M_MENU && screen == SC_NONE && phase != P_LOADING && !net.on) open(SC_PAUSE);
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
}
