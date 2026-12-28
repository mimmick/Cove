#include "game.h"
#include <algorithm>
#include <cstdio>

using lan::Wire;
static_assert(lan::SEATS == MAX_CARS && lan::LOCALS == MAX_PLAYERS);

// ---- What goes over the wire --------------------------------------------------
namespace {
constexpr float STEPS = 127;
void tidy(CarInput& c) { for (float* v : {&c.throttle, &c.steer, &c.pitch, &c.yaw, &c.roll}) *v = lrintf(clampf(*v, -1, 1) * STEPS) / STEPS; }  // as it comes out at the other end
void io(Wire& w, CarInput& c, bool* a = nullptr, bool* b = nullptr, bool* d = nullptr) {
    for (float* v : {&c.throttle, &c.steer, &c.pitch, &c.yaw, &c.roll}) { w.part<int8_t>(*v, STEPS); *v = clampf(*v, -1, 1); }
    bool* const all[] = {&c.jump, &c.boost, &c.slide, a, b, d};
    uint8_t is = 0;
    if (!w.in) for (int i = 0; i < 6; i++) is |= uint8_t((all[i] && *all[i]) << i);
    w(is);
    if (w.in) for (int i = 0; i < 6; i++) if (all[i]) *all[i] = is >> i & 1;
}
void io(Wire& w, Drive& d) { io(w, d.c, &d.ballCam, &d.touched, &d.skip); }
void io(Wire& w, LineUp& l) {
    w(l.n); w(l.arena);
    if (l.n < 1 || l.n > MAX_CARS / 2 || l.arena >= ARENAS) { w.ok = false; l = LineUp(); l.n = 1; return; }
    for (int i = 0; i < l.n * 2; i++) { w(l.body[i]); w(l.who[i]); w.text(l.bot[i]); if (l.body[i] >= NUM_BODIES || l.who[i] > MAX_CARS) { w.ok = false; l.body[i] = l.who[i] = 0; } }
}
void io(Wire& w, Standing& h, int cars) {
    w(h.match); w(h.frame); w(h.phase); w(h.round); w(h.score[0]); w(h.score[1]); w(h.phaseTime); w(h.clock); w(h.overtime); w(h.running); w(h.away);
    w.part<int16_t>(h.slack, 32);
    if (h.phase > P_REPLAY) w.ok = false;
    for (int i = 0; i < cars; i++) io(w, h.in[i]);
}
void io(Wire& w, Tally& t) {
    int16_t p = int16_t(t.points);
    w(p); t.points = p;
    w(t.goals); w(t.assists); w(t.saves); w(t.shots); w(t.demos); w(t.targets);
}
void ioSpot(Wire& w, V3& v) { w.part<int16_t>(v.x, 3); w.part<int16_t>(v.y, 3); w.part<int16_t>(v.z, 3); }
void ioWay(Wire& w, V3& v) { w.part<int8_t>(v.x, 127); w.part<int8_t>(v.y, 127); w.part<int8_t>(v.z, 127); if (w.in) v = norm(v); }

template <class F> void fields(TickEvents& e, F f) {
    for (int* i : {&e.goalFor, &e.pinch, &e.partner, &e.lastTouch, &e.danger, &e.caught, &e.flung, &e.dropped, &e.bumper, &e.target, &e.overload}) f(*i);
    f(e.ballHit); f(e.ballBounce);
    for (CarBits* b : {&e.demoed, &e.jumped, &e.padBig, &e.padSmall, &e.reset, &e.waved, &e.resetBall, &e.flipped, &e.broke, &e.walled, &e.bounced, &e.aura, &e.boomed, &e.boomer, &e.parried, &e.down, &e.up}) f(*b);
    f(e.hit);
}
bool some(int i) { return i >= 0; }
bool some(float v) { return v >= 1; }
bool some(CarBits b) { return b; }
bool some(HitKind h) { return h; }
uint32_t which(TickEvents& e) { uint32_t has = 0; int k = 0; fields(e, [&](auto& x) { has |= uint32_t(some(x)) << k++; }); return has; }
// Only what is there takes any room
void io(Wire& w, TickEvents& e, int cars) {
    uint32_t has = w.in ? 0 : which(e);
    w(has);
    int k = 0;
    auto one = [&](auto& x) {
        if (!(has >> k++ & 1)) return;
        using T = std::remove_reference_t<decltype(x)>;
        if constexpr (std::is_same_v<T, int>) { int8_t v = int8_t(x); w(v); x = v; }
        else if constexpr (std::is_same_v<T, float>) w.part<uint16_t>(x, 8);
        else if constexpr (std::is_same_v<T, HitKind>) { uint8_t v = x; w(v); x = v <= HIT_TEAM ? HitKind(v) : HIT_PLAIN; }
        else w(x);
    };
    fields(e, one);
    if (w.in) {  // nothing in here may point outside
        const CarBits all = CarBits((1 << cars) - 1);
        for (int* i : {&e.pinch, &e.partner, &e.lastTouch, &e.danger, &e.caught, &e.flung, &e.dropped}) if (*i >= cars || *i < -1) *i = -1;
        for (int* i : {&e.goalFor, &e.overload}) if (*i > 1 || *i < -1) *i = -1;
        if (e.bumper >= arcade::BUMPERS || e.bumper < -1) e.bumper = -1;
        if (e.target >= arcade::TARGETS || e.target < -1) e.target = -1;
        if (e.hit == HIT_TEAM && e.partner < 0) e.hit = HIT_PLAIN;
        for (CarBits* b : {&e.demoed, &e.jumped, &e.padBig, &e.padSmall, &e.reset, &e.waved, &e.resetBall, &e.flipped, &e.broke, &e.walled, &e.bounced, &e.aura, &e.boomed, &e.boomer, &e.parried, &e.down, &e.up}) *b &= all;
    }
    for (int i = 0; i < cars; i++) {
        if (e.reset >> i & 1) { ioSpot(w, e.resetAt[i]); ioWay(w, e.resetN[i]); }
        if (e.demoed >> i & 1) { w(e.demoBy[i]); if (e.demoBy[i] >= cars || e.demoBy[i] < -1) e.demoBy[i] = -1; }
        if (e.bounced >> i & 1) { ioSpot(w, e.sparkAt[i]); ioWay(w, e.sparkN[i]); }
    }
}
void io(Wire& w, Say& s, int cars) {
    uint8_t kind = s.kind, n = uint8_t(strnlen(s.text, LINES - 1));
    w(kind); w(s.by); w(s.on); w(s.n);
    if (kind >= Say::KINDS) { w.ok = false; return; }
    s.kind = Say::Kind(kind);
    if (kind == Say::GOAL) ioSpot(w, s.at);
    if (kind == Say::AWARD || kind == Say::FEED) {
        w(n);
        if (n >= LINES) { w.ok = false; return; }
        for (int i = 0; i < n; i++) { w(s.text[i]); if (w.in && (s.text[i] < 32 || s.text[i] > 126)) s.text[i] = '?'; }
        s.text[n] = 0;
    }
    if (w.in && kind == Say::CROWD && (s.by < SFX_CHEER || s.by > SFX_CLAP)) s.by = SFX_CLAP;
    if (w.in && kind != Say::CROWD && (s.by >= cars || s.by < -1)) s.by = -1;
    if (w.in && (s.on >= cars || s.on < -1)) s.on = -1;
}
void io(Wire& w, News& n, int cars) {
    io(w, n.e, cars);
    uint8_t k = uint8_t(n.says);
    w(k);
    if (k > News::SAYS) { w.ok = false; return; }
    n.says = k;
    for (int i = 0; i < k; i++) io(w, n.say[i], cars);
}
// Two ticks as one, when more has come in than there are ticks to show it
void merge(News& a, const News& b) {
    TickEvents& x = a.e;
    TickEvents y = b.e;
    for (int i = 0; i < MAX_CARS; i++) {
        if (y.reset >> i & 1) { x.resetAt[i] = y.resetAt[i]; x.resetN[i] = y.resetN[i]; }
        if (y.demoed >> i & 1) x.demoBy[i] = y.demoBy[i];
        if (y.bounced >> i & 1) { x.sparkAt[i] = y.sparkAt[i]; x.sparkN[i] = y.sparkN[i]; }
    }
    char* const from = reinterpret_cast<char*>(&y);
    fields(x, [&](auto& v) {
        using T = std::remove_reference_t<decltype(v)>;
        const T& o = *reinterpret_cast<const T*>(from + (reinterpret_cast<char*>(&v) - reinterpret_cast<char*>(&x)));
        if constexpr (std::is_same_v<T, CarBits>) v |= o;
        else if constexpr (std::is_same_v<T, float>) v = fmaxf(v, o);
        else if (some(o)) v = o;
    });
    for (int i = 0; i < b.says; i++) a.add(b.say[i]);
}
// The words of the host, kept for as long as the game runs, since the screen refers to them for a while
const char* keep(const char* s) {
    static char pool[96][LINES];
    static int n = 0;
    for (int i = 0; i < n; i++) if (!strcmp(pool[i], s)) return pool[i];
    if (n == 96) return "";
    snprintf(pool[n], LINES, "%s", s);
    return pool[n++];
}

V3 turned(const Basis& m, V3 v) { return m.f * v.x + m.r * v.y + m.u * v.z; }
Basis turned(const Basis& m, const Basis& b) { return {turned(m, b.f), turned(m, b.r), turned(m, b.u)}; }
Basis between(const Basis& to, const Basis& from) {  // what turns `from` into `to`
    return {to.f * from.f.x + to.r * from.r.x + to.u * from.u.x, to.f * from.f.y + to.r * from.r.y + to.u * from.u.y, to.f * from.f.z + to.r * from.r.z + to.u * from.u.z};
}
}  // namespace

// ---- Coming together ------------------------------------------------------------
void Game::netOpen() {
    net.s.setup('B', Online::VERSION);
    net.s.me = this;
    net.s.packet = [](void* me, int m, Wire& w) { static_cast<Game*>(me)->netPacket(m, w); };
    net.s.teamSize = MAX_CARS / 2;
    if (!net.s.look()) snprintf(net.word, sizeof net.word, "This device has no network right now.");
}
void Game::netEnter() {  // into the lobby, with whoever pressed the button
    for (int p = 0; p < MAX_PLAYERS; p++) { players[p] = Player(); input.assign(p, Input::NOBODY); }
    input.playing = 0;
    net.seen = 0;
    net.word[0] = 0;
    open(SC_LOBBY);
    netAdd(input.last);
}
void Game::netAdd(int32_t device) {
    const int p = joined();
    if (p == MAX_PLAYERS || net.s.room.seats >= MAX_CARS) return;
    players[p] = Player();
    players[p].in = true;
    players[p].team = 2;  // the host decides
    players[p].body = uint8_t((cfg.i(S_BODY) + p) % NUM_BODIES);
    input.assign(p, device);
    netPicks();
}
void Game::netRemove(int p) {  // the others move up
    for (; p + 1 < MAX_PLAYERS; p++) { players[p] = players[p + 1]; input.assign(p, input.dev[p + 1]); }
    players[p] = Player();
    input.assign(p, Input::NOBODY);
    netPicks();
}
// Tells the host, or everyone, what was picked here
void Game::netPicks() {
    lan::Session& s = net.s;
    const int n = joined();
    bool same = n == s.locals;
    s.locals = n;
    for (int p = 0; p < n; p++) {
        Player& k = players[p];
        const int seat = s.active() ? s.seatOf(s.mine, p) : -1;
        if (k.team > 1 && seat >= 0) k.team = s.room.seat[seat].is.team;
        const lan::Choice c = {k.body, k.team, k.ready, uint8_t(cfg.v[S_DODGE_DEADZONE] * 200)};
        same &= !memcmp(&c, &s.local[p], sizeof c);
        s.local[p] = c;
    }
    if (same) return;
    if (s.role == lan::HOST) s.sync(); else s.changed();
}
void Game::netLobby() {
    net.on = net.guest = net.synced = false;
    net.match = 0;
    net.pace = 1;
    numPlayers = 1;
    input.playing = 0;
    for (Player& p : players) { p.ready = false; p.away = false; }
    gfx::arena(cfg.i(S_ARENA));
    start(M_MENU);
    screen = SC_NONE;
    open(SC_MAIN); open(SC_LAN); open(SC_LOBBY);
    netPicks();
}
void Game::netEnd() {  // the host ends the match, and everyone is back in the lobby
    lan::Room& r = net.s.room;
    r.match = 0;
    for (lan::Seat& s : r.seat) { s.car = -1; s.is.ready = 0; }
    net.s.changed();
    netLobby();
}
void Game::netLeave(const char* word) {
    const bool was = net.on;
    net.s.leave();
    net.on = net.guest = net.synced = false;
    net.match = 0;
    net.pace = 1;
    snprintf(net.word, sizeof net.word, "%s", word ? word : "");
    if (was) { gfx::arena(cfg.i(S_ARENA)); start(M_MENU); }
    numPlayers = 1;
    input.playing = 0;
    screen = SC_NONE;
    open(SC_MAIN);
    if (word || !was) { open(SC_LAN); netOpen(); }
}

// ---- Starting ------------------------------------------------------------------------
void Game::netStart() {
    lan::Room& r = net.s.room;
    netPicks();
    LineUp l;
    const int n = std::max({cfg.i(S_TEAM_SIZE) + 1, net.s.inTeam(0), net.s.inTeam(1)});
    l.n = uint8_t(std::min(n, MAX_CARS / 2));
    l.arena = uint8_t(cfg.i(S_ARENA));
    for (int i = 0; i < MAX_CARS; i++) l.body[i] = uint8_t((i * 3 + 1) % NUM_BODIES);
    botNames(l.bot);
    int next[2] = {0, l.n};
    for (int i = 0; i < r.seats; i++) {
        lan::Seat& s = r.seat[i];
        s.car = int8_t(next[s.is.team & 1]++);
        s.is.ready = 0;
        l.body[s.car] = s.is.body % NUM_BODIES;
        l.who[s.car] = uint8_t(i + 1);
    }
    for (auto& m : net.remote) m = Online::Remote();
    static uint16_t count = 0;
    if (!++count) count = 1;
    r.match = count;
    net.line = l;
    netRules();
    netBegin();
}
void Game::netRules() {
    lan::Room& r = net.s.room;
    Wire w(r.rules, lan::RULES, false);
    io(w, net.line);
    r.rulesSize = uint8_t(w.size());
    net.s.changed();
}
// The match of the room starts here
void Game::netBegin() {
    lan::Session& s = net.s;
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
    net.on = true;
    net.guest = s.role == lan::GUEST;
    net.match = s.room.match;
    net.frame = net.logged = net.got = net.sentAt = net.steady = 0;
    net.round = net.phase = 0;
    net.away = 0;
    net.now = News();
    net.queue.clear();
    net.synced = net.fresh = net.goalIn = false;
    net.pace = 1;
    for (float& t : net.idle) t = 0;
    numPlayers = std::max(1, s.locals);
    for (int p = 0; p < numPlayers; p++) players[p].car = s.room.seat[std::max(0, s.seatOf(s.mine, p))].car;
    for (Player& p : players) p.ready = false;
    gfx::arena(net.line.arena);
    screen = SC_NONE;
    depth = 0;
    start(M_MATCH);
    if (!net.guest) for (int i = 0; i < s.room.seats; i++) if (s.room.seat[i].car >= 0) physics::dodgeDeadzone(s.room.seat[i].car, s.room.seat[i].is.extra / 200.f);
    if (net.guest) net.saved.resize(physics::momentSize() * Online::KEPT);
    netPicks();
}
// Names, for the player who has just come or gone as well
void Game::netWho(const LineUp& l) {
    for (int i = 0; i < cur.numCars; i++) {
        if (l.who[i] == who[i]) continue;
        char t[40];
        snprintf(t, sizeof t, "PLAYER %d %s", l.who[i] ? l.who[i] : who[i], l.who[i] ? "JOINED" : "LEFT");
        notice(t);
        who[i] = l.who[i];
        naming(i, l.bot[i]);
    }
}
// Host, during a match: who left makes way for a bot, and who comes takes one's place
void Game::netSeats() {
    lan::Room& r = net.s.room;
    LineUp l = net.line;
    for (int i = 0; i < cur.numCars; i++) {
        bool there = false;
        for (int k = 0; k < r.seats; k++) there |= r.seat[k].car == i;
        if (!there) l.who[i] = 0;
    }
    for (int k = 0; k < r.seats; k++) {
        if (r.seat[k].car >= 0 || r.seat[k].local) continue;
        const int m = r.seat[k].machine;  // all who sit at one screen, or none of them
        int seats = 0, bots = 0;
        while (k + seats < r.seats && r.seat[k + seats].machine == m) seats++;
        for (int i = 0; i < cur.numCars; i++) bots += !l.who[i];
        if (seats > bots) continue;
        for (int j = k; j < k + seats; j++) {
            lan::Seat& s = r.seat[j];
            for (int side : {s.is.team & 1, 1 - (s.is.team & 1)})
                for (int i = 0; i < cur.numCars && s.car < 0; i++) if (cur.cars[i].team == side && !l.who[i]) s.car = int8_t(i);
            uint8_t no = 1;
            while (std::find(l.who, l.who + MAX_CARS, no) != l.who + MAX_CARS) no++;
            l.who[s.car] = no;
            s.is.team = cur.cars[s.car].team;
            net.idle[s.car] = 0;
            physics::dodgeDeadzone(s.car, s.is.extra / 200.f);
        }
        net.remote[m] = Online::Remote();
        net.remote[m].newest = net.frame;
        net.remote[m].ack = net.logged;
    }
    if (!memcmp(l.who, net.line.who, sizeof l.who)) return;
    for (int i = 0; i < cur.numCars; i++) if (l.who[i] != net.line.who[i]) { net.away &= ~(1 << i); swapDriver(i, l.who[i]); }
    netWho(l);
    net.line = l;
    netRules();
}

// ---- On every frame ------------------------------------------------------------------
void Game::netUpdate(int64_t now) {
    lan::Session& s = net.s;
    if (s.role == lan::OFF) return;
    s.update(now, net.on);
    if (screen == SC_CODE && s.role == lan::JOINING) { depth = std::max(0, depth - 1); screen = SC_LAN; netEnter(); }  // there is a way to the host
    if (s.role == lan::OFF) {
        static const char* const WHY[] = {"", "The host has closed the lobby.", "The connection was lost.", "That lobby is full.", "The other device needs the same version of Boostline.", "No answer. Is it still open there?"};
        audio::play(SFX_WARN);
        netLeave(WHY[s.why]);
        return;
    }
    if (s.role == lan::HOST && net.on) netSeats();
    if (s.role == lan::GUEST && s.room.serial != net.seen) {
        net.seen = s.room.serial;
        if (!s.room.match) { if (net.on) netLobby(); }
        else {
            bool seated = s.locals > 0;
            for (int p = 0; p < s.locals; p++) { const int i = s.seatOf(s.mine, p); seated &= i >= 0 && s.room.seat[i].car >= 0; }
            LineUp l;
            Wire w(s.room.rules, s.room.rulesSize, true);
            io(w, l);
            for (int i = 0; i < s.room.seats; i++) seated &= s.room.seat[i].car < l.n * 2;
            if (w.ok && seated && (!net.on || net.match != s.room.match)) { net.line = l; netBegin(); }
            else if (w.ok && net.on && net.match == s.room.match && l.n == net.line.n) { netWho(l); net.line = l; }
        }
    }
    if (net.on && net.guest && net.fresh) netCorrect();
}

void Game::netPacket(int m, Wire& w) {
    if (!net.on) return;
    if (!net.guest) {  // the buttons of a guest
        Online::Remote& r = net.remote[m];
        uint16_t match;
        uint32_t newest, ack;
        uint8_t n, seats;
        w(match); w(newest); w(ack); w(n); w(seats);
        if (!w.ok || match != net.match || n > Online::AGAIN || seats > lan::LOCALS || newest - net.frame + 1000 > 2000) return;
        if (int32_t(ack - r.ack) > 0 && int32_t(ack - net.logged) <= 0) r.ack = ack;
        for (int k = 0; k < n; k++) {
            Drive d[lan::LOCALS];
            for (int p = 0; p < seats; p++) io(w, d[p]);
            const uint32_t f = newest - uint32_t(k);
            auto& slot = r.got[f % Online::KEPT];
            if (!w.ok || slot.f == f || int32_t(f - net.frame) > Online::KEPT / 2) continue;
            slot.f = f;
            for (int p = 0; p < lan::LOCALS; p++) slot.d[p] = d[p];
        }
        if (int32_t(newest - r.newest) > 0) r.newest = newest;
        return;
    }
    Standing h;
    io(w, h, cur.numCars);
    if (!w.ok || h.match != net.match || (net.synced && int32_t(h.frame - net.heard.frame) <= 0)) return;
    uint8_t tallies;
    uint16_t size;
    w(tallies);
    if (tallies) for (int i = 0; i < cur.numCars; i++) io(w, tally[i]);
    w(size);
    if (!w.ok || size > sizeof net.world) return;
    w.bytes(net.world, size);
    uint32_t first;
    uint8_t n;
    w(first); w(n);
    if (!w.ok) return;
    net.worldSize = size;
    net.heard = h;
    net.fresh = true;
    for (uint32_t k = first; k != first + n; k++) {
        News one;
        io(w, one, cur.numCars);
        if (!w.ok) return;
        if (int32_t(k - net.got) <= 0) continue;
        net.got = k;
        if (net.synced) net.queue.push_back(one);
    }
}

// How things stand, and what is new, to every guest
void Game::netSend() {
    if (!net.on || !net.s.active()) return;
    if (net.guest) {
        if (!net.synced || net.frame == net.sentAt) return;
        net.sentAt = net.frame;
        Wire w = net.s.body();
        uint8_t n = uint8_t(std::min<uint32_t>(net.frame, Online::AGAIN)), seats = uint8_t(numPlayers);
        w(net.match); w(net.frame); w(net.got); w(n); w(seats);
        for (int k = 0; k < n; k++) for (int p = 0; p < seats; p++) io(w, net.own[(net.frame - uint32_t(k)) % Online::KEPT][p]);
        net.s.ship(w);
        return;
    }
    if (net.frame - net.sentAt < 2) return;
    const bool table = net.frame / 16 != net.sentAt / 16 || phase == P_OVER;
    net.sentAt = net.frame;
    Standing h;
    h.match = net.match;
    h.frame = net.frame;
    h.phase = phase;
    h.round = net.round;
    for (int t = 0; t < 2; t++) h.score[t] = uint8_t(std::min(score[t], 255));
    h.phaseTime = phaseTime;
    h.clock = clock;
    h.overtime = overtime;
    h.running = clockRunning;
    for (int i = 0; i < cur.numCars; i++) { h.in[i] = in[i]; if (who[i] && !human(i)) h.away |= CarBits(1 << i); }
    for (int m = 1; m < lan::MACHINES; m++) {
        if (!net.s.here(m)) continue;
        Online::Remote& r = net.remote[m];
        h.slack = r.slack;
        Wire w = net.s.body();
        io(w, h, cur.numCars);
        uint8_t tallies = table;
        w(tallies);
        if (table) for (int i = 0; i < cur.numCars; i++) io(w, tally[i]);
        uint8_t* const at = w.p;
        uint16_t size = 0;
        w(size);
        if (phase != P_REPLAY && phase != P_OVER) physics::wire(w);
        size = uint16_t(w.p - at - 2);
        { Wire back(at, 2, false); back(size); }
        // Everything that this guest has not confirmed yet, or as much of it as there is room for
        uint32_t first = std::max<int64_t>(r.ack, int64_t(net.logged) - Online::KEPT) + 1;
        uint8_t n = 0;
        w(first);
        uint8_t* const count = w.p;
        w(n);
        while (first + n <= net.logged && w.ok && n < 60) {
            uint8_t* const before = w.p;
            io(w, net.log[(first + n) % Online::KEPT], cur.numCars);
            if (!w.ok) { w.p = before; w.ok = true; break; }
            n++;
        }
        *count = n;
        net.s.ship(w, m);
    }
}

// ---- On every tick -------------------------------------------------------------------
// False while a guest has to wait, because it hears nothing
bool Game::netTick() {
    if (net.guest && (!net.synced || int32_t(net.frame - net.heard.frame) >= Online::FAR)) return false;
    net.frame++;
    if (net.guest) return true;
    for (int i = 0; i < net.s.room.seats; i++) {
        const lan::Seat& s = net.s.room.seat[i];
        if (!s.machine || s.car < 0) continue;
        Online::Remote& r = net.remote[s.machine];
        const auto& slot = r.got[net.frame % Online::KEPT];
        if (slot.f == net.frame) r.last[s.local] = slot.d[s.local]; else net.late++;  // one that is missing is taken to be like the one before
        if (!s.local) {
            const float early = float(int32_t(r.newest - net.frame));
            // What counts is the worst of late, since anything that comes after its tick is lost
            r.slack = fabsf(early - r.slack) > Online::FAR ? early : early < r.slack ? lerpf(r.slack, early, .5f) : lerpf(r.slack, early, .008f);
        }
        const Drive& d = r.last[s.local];
        const CarBits bit = CarBits(1 << s.car);
        if (d.touched) net.idle[s.car] = 0; else if (phase == P_LIVE) net.idle[s.car] += TICK_DT;
        const bool gone = net.idle[s.car] >= IDLE || int32_t(net.frame - r.newest) > TICK_HZ;
        if (gone == bool(net.away & bit)) continue;
        net.away ^= bit;
        swapDriver(s.car, !gone);
    }
    return true;
}
const Drive& Game::netDrive(int car) const {
    static const Drive none;
    const lan::Room& r = net.s.room;
    for (int i = 0; i < r.seats; i++) if (r.seat[i].car == car && r.seat[i].machine) return net.remote[r.seat[i].machine].last[r.seat[i].local];
    return none;
}
void Game::netLog() {  // host: what this tick brought
    net.now.e = ev;
    if (!which(net.now.e) && !net.now.says) return;
    net.log[++net.logged % Online::KEPT] = net.now;
    net.now = News();
}
void Game::netSay(Say::Kind kind, int by, int on, int n, const char* text, V3 at) {
    if (!net.on || net.guest) return;
    Say s;
    s.kind = kind;
    s.by = int8_t(by);
    s.on = int8_t(on);
    s.n = int16_t(clampf(float(n), -32000, 32000));
    s.at = at;
    snprintf(s.text, sizeof s.text, "%s", text);
    net.now.add(s);
}

// ---- A guest -------------------------------------------------------------------------
// What the players here press on this tick
void Game::netOwn() {
    for (int p = 0; p < numPlayers; p++) {
        Player& k = players[p];
        Drive& d = net.own[net.frame % Online::KEPT][p];
        d = Drive();
        if (screen == SC_NONE && (phase == P_LIVE || phase == P_GOAL)) playerInput(k, d.c);
        tidy(d.c);
        d.ballCam = k.ballCam;
        d.touched = k.pad->touched() || autopilot;
        d.skip = k.skip;
    }
}
void Game::netInputs(uint32_t f) {
    for (int i = 0; i < cur.numCars; i++) {
        const int p = seat(i);
        in[i] = p >= 0 && !(net.away >> i & 1) ? net.own[f % Online::KEPT][p].c : net.heard.in[i];
    }
}
void Game::netKeep(uint32_t f) {
    physics::save(net.saved.data() + physics::momentSize() * (f % Online::KEPT));
    net.savedAt[f % Online::KEPT] = f;
}
// One tick of physics, ahead of the host
void Game::netPredict() {
    TickEvents mine;
    netInputs(net.frame);
    physics::tick(in, net.raw, mine);
    netKeep(net.frame);
    cur = net.raw;
    constexpr float EASE = .09f;  // of what is left on each tick: most of it is gone after a sixth of a second
    auto ease = [&](Online::Glide& g, V3& p, Basis& r) {
        g.p = g.p * (1 - EASE);
        g.r = lerp(g.r, Basis(), EASE);
        p += g.p;
        r = turned(g.r, r);
    };
    for (int i = 0; i < cur.numCars; i++) ease(net.glide[i], cur.cars[i].pos, cur.cars[i].rot);
    ease(net.glide[MAX_CARS], cur.ballPos, cur.ballRot);
    physics::layWalls(cur);
    // What the host says has happened since
    News n;
    if (!net.queue.empty()) {
        const size_t take = net.queue.size() > 3 ? net.queue.size() : 1;
        n = net.queue[0];
        for (size_t i = 1; i < take; i++) merge(n, net.queue[i]);
        net.queue.erase(net.queue.begin(), net.queue.begin() + long(take));
    }
    ev = n.e;
    for (int p = 0; p < numPlayers; p++) {  // these two are heard as they are pressed
        const CarBits bit = CarBits(1 << players[p].car);
        ev.jumped = CarBits((ev.jumped & ~bit) | (mine.jumped & bit));
        ev.flipped = CarBits((ev.flipped & ~bit) | (mine.flipped & bit));
    }
    for (int i = 0; i < cur.numCars; i++) if (ev.broke >> i & 1) physics::breakWall(i);
    for (int i = 0; i < n.says; i++) if (n.say[i].kind == Say::GOAL) { scorer = n.say[i].by; helper = n.say[i].on; goalSpeed = n.say[i].n; goalAt = n.say[i].at; }
    net.now = n;
}
void Game::netTold() {  // the rest of it, once the tick has been shown
    net.telling = true;
    for (int i = 0; i < net.now.says; i++) {
        const Say& s = net.now.say[i];
        if (s.kind == Say::AWARD) award(s.by, s.n, keep(s.text));
        else if (s.kind == Say::FEED) feedAdd(s.by, s.on, keep(s.text));
        else if (s.kind == Say::CROWD) crowd(Sfx(s.by), s.n * .01f, 0);
    }
    net.telling = false;
    net.now = News();
}
void Game::netWorld() {  // takes over what the host sent
    Wire w(net.world, net.worldSize, true);
    if (net.worldSize) physics::wire(w);
}
// Something new has come from the host: back to that tick, and forward again
void Game::netCorrect() {
    const Standing& h = net.heard;
    net.fresh = false;
    const uint32_t T = h.frame;
    if (!net.synced || int32_t(net.frame - T) < 0 || int32_t(net.frame - T) >= Online::KEPT) {
        if (net.synced) net.jumps++;
        net.frame = T + 6;
        net.steady = net.frame + TICK_HZ;
        for (uint32_t& f : net.savedAt) f = 0;
    } else if (int32_t(net.frame - net.steady) > 0) {
        // Two ticks early at the host is safe on most networks. Time runs a little faster or slower here until that is so
        const float off = h.slack - 2;
        net.pace = fabsf(off) < .4f ? 1 : 1 + clampf(off * .006f, -.03f, .03f);
        if (fabsf(off) > Online::FAR * .8f) {
            const int by = int(off);
            net.frame -= uint32_t(std::min(by, int(net.frame - T)));
            net.steady = net.frame + TICK_HZ;
            net.pace = 1;
            net.jumps++;
        }
    }
    net.away = h.away;
    for (int p = 0; p < numPlayers; p++) players[p].away = net.away >> players[p].car & 1;
    const bool first = !net.synced;
    net.synced = true;
    const float since = float(int32_t(net.frame - T)) * TICK_DT;  // from there to now
    if (first || h.round != net.round) {
        for (const News& n : net.queue) { net.now = n; netTold(); }
        net.queue.clear();
        if (h.overtime && !overtime && !first) { audio::play(SFX_WHISTLE); audio::play(SFX_CHEER, .6f); snprintf(banner, sizeof banner, "OVERTIME"); bannerTime = 3; }
        for (Particle& p : parts) p.life = 0;
        net.goalIn = false;
        net.round = h.round;
        physics::clearWalls();
        kickoff();  // which takes over the host's
        for (Online::Glide& g : net.glide) g = Online::Glide();
        net.raw = cur;
        netKeep(T);
        phase = Phase(h.phase == P_REPLAY || h.phase == P_OVER ? P_GOAL : h.phase);
        phaseTime = h.phaseTime + since;
        if (phase == P_COUNTDOWN && phaseTime >= 3) { phase = P_LIVE; phaseTime -= 3; }
        net.phase = phase;
    }
    for (int t = 0; t < 2; t++) if (first || phase != P_LIVE) score[t] = h.score[t];  // a goal is shown when the news of it comes
    overtime = h.overtime;
    clockRunning = h.running;
    if (const float c = h.clock + (h.running && h.phase == P_LIVE ? overtime ? since : -since : 0); first || fabsf(c - clock) > .05f) clock = fmaxf(c, 0);
    const bool turn = h.phase != net.phase;
    net.phase = h.phase;
    if (h.phase == P_COUNTDOWN && phase == P_COUNTDOWN) { if (fabsf(h.phaseTime + since - phaseTime) > .02f) phaseTime = h.phaseTime + since; return; }
    if (turn && h.phase == P_GOAL && phase == P_LIVE) { replay.close(cur); net.goalIn = true; }
    if (turn && h.phase == P_REPLAY) { if (phase == P_LIVE) phase = P_GOAL; replayStart(); return; }
    if (h.phase == P_OVER) { if (phase != P_OVER) netOver(); return; }
    if (h.phase == P_REPLAY || phase == P_REPLAY || phase == P_COUNTDOWN) return;

    // The physics
    const uint32_t P = net.frame, live = h.phase == P_COUNTDOWN ? T + uint32_t(lrintf((3 - h.phaseTime) * TICK_HZ)) : T;  // nothing moves until after that tick
    const Snapshot was = net.raw;
    if (net.savedAt[T % Online::KEPT] == T) physics::load(net.saved.data() + physics::momentSize() * (T % Online::KEPT));
    netWorld();
    netKeep(T);
    TickEvents unused;
    bool ran = false;
    for (uint32_t f = T + 1; int32_t(P - f) >= 0; f++) {
        if (int32_t(f - live) > 0) { netInputs(f); physics::tick(in, net.raw, unused); net.again++; ran = true; }
        netKeep(f);
    }
    if (!ran) physics::read(net.raw);
    // Whatever that moved starts from where it was seen
    auto glide = [](Online::Glide& g, V3 p, const Basis& r, V3 now, const Basis& way) {
        g.p += p - now;
        g.r = turned(g.r, between(r, way));
        if (len(g.p) > 300) g.p = {};
        if (g.r.f.x + g.r.r.y + g.r.u.z < 1) g.r = Basis(); else g.r = lerp(g.r, g.r, 0);
    };
    for (int i = 0; i < cur.numCars; i++) {
        const CarView &a = was.cars[i], &b = net.raw.cars[i];
        if (a.demoed != b.demoed) net.glide[i] = Online::Glide(); else glide(net.glide[i], a.pos, a.rot, b.pos, b.rot);
    }
    glide(net.glide[MAX_CARS], was.ballPos, was.ballRot, net.raw.ballPos, net.raw.ballRot);
    net.off = len(was.cars[players[0].car].pos - net.raw.cars[players[0].car].pos);
}
void Game::netOver() {
    for (const News& n : net.queue) { net.now = n; netTold(); }
    net.queue.clear();
    if (phase == P_LIVE) { audio::play(SFX_WHISTLE); audio::play(SFX_CHEER, 1); }
    for (int t = 0; t < 2; t++) score[t] = net.heard.score[t];
    if (phase == P_REPLAY) { physics::read(cur); prev = cur; }
    phase = P_OVER;
    open(SC_RESULT);
}
