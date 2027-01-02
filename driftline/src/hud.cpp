// What is drawn over a race: place, lap, item, boost, map, names and warnings.
#include "hud.h"
#include "game.h"
#include <algorithm>
#include <cstdio>

static constexpr float PI = float(M_PI);
static constexpr uint32_t DIM = 0xa9a5cc;
static constexpr float MAP_ROOM = 76;  // what the shared map takes from each quarter of the screen
const char* const PLACE_END[MAX_CARS] = {"st", "nd", "rd", "th", "th", "th", "th", "th", "th", "th", "th", "th", "th", "th", "th", "th"};
static constexpr uint32_t PLACE_COLOR[MAX_CARS] = {0xffd21f, 0xd6e6ff, 0xffa268, 0xffffff, 0xffffff, 0xffffff, 0xffffff, 0xffffff, 0xc8c4e8, 0xc8c4e8, 0xc8c4e8, 0xc8c4e8, 0xa9a5cc, 0xa9a5cc, 0xa9a5cc, 0xa9a5cc};

void timeText(float s, char* out, int n) {
    if (s <= 0) { snprintf(out, n, "-:--.---"); return; }
    const int ms = int(s * 1000 + .5f);
    snprintf(out, n, "%d:%02d.%03d", ms / 60000, ms / 1000 % 60, ms % 1000);
}

void itemIcon(ItemKind k, float x, float y, float s, int a, float time) {
    using namespace gfx;
    const float u = s / 100, TAU = 2 * PI;
    const uint32_t c = rgba(ITEMS[k].color, a), w = rgba(C_WHITE, a), ink = rgba(C_INK, a);
    auto bar = [&](float x0, float y0, float x1, float y1, float t, uint32_t col) { line(x + x0 * u, y + y0 * u, x + x1 * u, y + y1 * u, t * u, col); };
    auto ring = [&](float cx, float cy, float r0, float r1, uint32_t col, float from = 0, float to = 6.2832f) { arc(x + cx * u, y + cy * u, r0 * u, r1 * u, from, to, col); };
    auto tri = [&](float ax, float ay, float bx, float by, float cx, float cy, uint32_t col) { const V3 q[4] = {{x + ax * u, y + ay * u, 0}, {x + bx * u, y + by * u, 0}, {x + cx * u, y + cy * u, 0}, {x + cx * u, y + cy * u, 0}}; quad(q, col); };
    switch (k) {
    case IT_DISC: ring(0, 0, 22, 38, c); ring(0, 0, 28, 32, w); ring(0, 0, 0, 9, w); break;
    case IT_SEEKER: tri(26, -26, -22, 0, 2, 22, c); tri(26, -26, -22, 0, -6, 6, w); bar(-10, 10, -26, 26, 8, w); for (int i = 0; i < 4; i++) ring(0, 0, 36, 42, c, TAU * i / 4 + .3f + time, TAU * i / 4 + 1.2f + time); break;
    case IT_GLITCH:  // a bug
        for (float e : {-1.f, 1.f}) { for (int i = 0; i < 3; i++) { bar(e * 16, -8 + i * 14.f, e * 34, -16 + i * 18.f, 5, w); bar(e * 34, -16 + i * 18.f, e * 38, -6 + i * 18.f, 5, w); } bar(e * 6, -26, e * 16, -40, 4, c); }
        rect(x - 13 * u, y - 30 * u, 26 * u, 14 * u, w); rect(x - 20 * u, y - 14 * u, 18 * u, 48 * u, c); rect(x + 2 * u, y - 14 * u, 18 * u, 48 * u, c);
        rect(x - 9 * u, y - 26 * u, 6 * u, 6 * u, ink); rect(x + 3 * u, y - 26 * u, 6 * u, 6 * u, ink); rect(x - 14 * u, y + 2 * u, 7 * u, 7 * u, w); rect(x + 8 * u, y + 14 * u, 7 * u, 7 * u, w);
        break;
    case IT_WALL: { const V3 q[4] = {{x - 38 * u, y - 6 * u, 0}, {x + 38 * u, y - 34 * u, 0}, {x - 38 * u, y + 34 * u, 0}, {x + 38 * u, y + 14 * u, 0}}; quad(q, rgba(ITEMS[k].color, a * 150 / 255)); bar(-38, -6, 38, -34, 7, w); bar(-38, 34, 38, 14, 4, c); bar(-38, -6, -38, 34, 4, c); break; }
    case IT_SHIELD: for (int i = 0; i < 6; i++) { const float p = TAU * i / 6 + PI / 6, q = p + TAU / 6; bar(cosf(p) * 36, sinf(p) * 36, cosf(q) * 36, sinf(q) * 36, 8, c); bar(cosf(p) * 24, sinf(p) * 24, cosf(q) * 24, sinf(q) * 24, 3, w); } ring(0, -4, 6, 10, w, PI, TAU); rect(x - 11 * u, y - 4 * u, 22 * u, 17 * u, w); break;
    case IT_SURGE: { tri(12, -42, -26, 8, 4, 6, c); tri(-8, 42, 26, -8, -4, -6, c); tri(8, -30, -14, 4, 2, 2, w); break; }
    case IT_EMP:  // everything at once, all aimed at one server
        for (int i = 0; i < 6; i++) { const float p = TAU * i / 6 + .5f, q = 30 + 8 * sinf(time * 7 + i * 2); bar(cosf(p) * 44, sinf(p) * 44, cosf(p) * (q - 8), sinf(p) * (q - 8), 6, i & 1 ? w : c); }
        for (int i = 0; i < 3; i++) { rect(x - 17 * u, y + (i * 13.f - 19) * u, 34 * u, 11 * u, c); rect(x + 8 * u, y + (i * 13.f - 16) * u, 5 * u, 5 * u, w); }
        break;
    case IT_PURGE:  // a skull in a ring that turns
        for (int i = 0; i < 3; i++) { const float p = TAU * i / 3 + time * 2; ring(0, 0, 36, 43, c, p, p + 1.5f); }
        ring(0, -5, 0, 23, w); rect(x - 13 * u, y + 10 * u, 26 * u, 16 * u, w);
        ring(-9, -5, 0, 7, ink); ring(9, -5, 0, 7, ink); for (float e : {-5.f, 3.f}) rect(x + e * u, y + 17 * u, 3 * u, 9 * u, ink);
        break;
    case IT_CLOCK: for (int i = 0; i < 6; i++) ring(0, 0, 27, 39, rgba(COLOURS[(i + int(time * 8)) % 6 * 5 / 2].neon, a), TAU * i / 6, TAU * (i + 1) / 6 + .02f); ring(0, 0, 0, 24, ink); bar(0, 2, 0, -18, 5, w); bar(0, 0, 13, 6, 5, w); break;
    case IT_UPLINK: for (int i = 0; i < 3; i++) { const float d = 24.f * i - 14; bar(-26, d + 6, 0, d - 18, 9, i ? c : w); bar(26, d + 6, 0, d - 18, 9, i ? c : w); } break;
    default: break;
    }
}

// A button: a disc for those of a gamepad and a remote, a cap for a shoulder button or a key
float keyCap(float x, float y, float h, uint16_t c, uint8_t make, int a) {
    using namespace gfx;
    using namespace key;
    const bool ps = make == MAKE_PLAYSTATION;
    const float u = h / 30, cx = x + h / 2, cy = y + h / 2;
    const uint32_t white = rgba(C_WHITE, a), ink = rgba(C_INK, a);
    auto disc = [&](uint32_t rim) { if (a) { arc(cx, cy, 0, h / 2, 0, 2 * PI, rgba(rim, a)); arc(cx, cy, 0, h / 2 - 2.4f * u, 0, 2 * PI, ink); } };
    auto arrow = [&](float dx, float dy, float at, float big = 1) {  // a triangle that points away from the middle
        const V3 o(cx + dx * at * u, cy + dy * at * u, 0), d(dx * 6 * u * big, dy * 6 * u * big, 0), n(-dy * 5.5f * u * big, dx * 5.5f * u * big, 0), q[4] = {o + n, o + d, o - n, o + d};
        if (a) quad(q, white);
    };
    if (c >= BTN_A && c <= BTN_Y && c != 98) {
        const int i = c == BTN_A ? 0 : c == BTN_B ? 1 : c == BTN_X ? 2 : 3;
        static constexpr uint32_t COL[2][4] = {{0x6dd64b, 0xff5247, 0x4aa8ff, 0xffd21f}, {0x7fb2ff, 0xff6a78, 0xff8fd0, 0x5fe0b8}};
        const uint32_t col = COL[ps][i];
        disc(col);
        if (!a) return h;
        if (!ps) { static const char* const S[] = {"A", "B", "X", "Y"}; text(cx, cy - 12.5f * u, 23 * u, rgba(col, a), S[i], 1); return h; }
        const float r = 6.5f * u, w = 2.6f * u;
        auto l = [&](float x0, float y0, float x1, float y1) { line(cx + x0 * r, cy + y0 * r, cx + x1 * r, cy + y1 * r, w, rgba(col, a)); };
        if (i == 0) { l(-1, -1, 1, 1); l(-1, 1, 1, -1); }
        else if (i == 1) arc(cx, cy, r - w / 2, r + w / 2, 0, 2 * PI, rgba(col, a));
        else if (i == 2) { l(-1, -1, 1, -1); l(1, -1, 1, 1); l(1, 1, -1, 1); l(-1, 1, -1, -1); }
        else { l(0, -1.15f, 1.1f, .8f); l(1.1f, .8f, -1.1f, .8f); l(-1.1f, .8f, 0, -1.15f); }
        return h;
    }
    if (c >= DPAD_UP && c <= DPAD_RIGHT) {
        disc(0xb8b4dc);
        arrow(c == DPAD_LEFT ? -1.f : c == DPAD_RIGHT ? 1.f : 0, c == DPAD_UP ? -1.f : c == DPAD_DOWN ? 1.f : 0, -3.5f, 1.45f);
        return h;
    }
    const int axis = c & AXIS_FLAG ? c >> 1 & 7 : -1;
    if (axis >= 0 && axis < AX_LT) {  // a stick, and which way
        disc(0xb8b4dc);
        const float s = c & 1 ? -1.f : 1.f, dx = axis & 1 ? 0 : s, dy = axis & 1 ? s : 0;
        if (a) text(cx - dx * 4 * u, cy - dy * 4.5f * u - 9 * u, 16 * u, white, axis < AX_RX ? "L" : "R", 1);
        arrow(dx, dy, dy ? 6.5f : 6);
        return h;
    }
    char t[24];
    const char* s = t;
    switch (c) {
    case BTN_L1: s = ps ? "L1" : "LB"; break;
    case BTN_R1: s = ps ? "R1" : "RB"; break;
    case BTN_L2: s = ps ? "L2" : "LT"; break;
    case BTN_R2: s = ps ? "R2" : "RT"; break;
    case BTN_L3: s = ps ? "L3" : "LS"; break;
    case BTN_R3: s = ps ? "R3" : "RS"; break;
    case BTN_START: s = ps ? "OPTIONS" : "START"; break;
    case BTN_SELECT: s = ps ? "SHARE" : "VIEW"; break;
    case ESCAPE: s = "Esc"; break;
    case BACK: s = "Back"; break;
    default: if (axis == AX_LT) s = ps ? "L2" : "LT"; else if (axis == AX_RT) s = ps ? "R2" : "RT"; else bindName(c, t, sizeof t);
    }
    const float size = 21 * u, w = fmaxf(h, textWidth(size, s) + 14 * u);
    if (a) { rect(x, y, w, h, rgba(0xb8b4dc, a)); rect(x + 2.4f * u, y + 2.4f * u, w - 4.8f * u, h - 4.8f * u, ink); text(x + w / 2, cy - 11.5f * u, size, white, s, 1); }
    return w;
}
float keyCaps(float x, float y, float h, const uint16_t* c, int n, uint8_t make, int a) {
    float w = 0;
    for (int i = 0; i < n; i++) w += (i ? h * .14f : 0) + keyCap(x + w + (i ? h * .14f : 0), y, h, c[i], make, a);
    return w;
}

namespace {
struct Prompt { uint16_t c[6]; int n = 0; const char* label = ""; };
constexpr int MAX_PROMPTS = 8;
// Rows of buttons with what they do, centred on x, the last one at the bottom
void prompts(const Prompt* p, int n, float x, float bottom, float h, float room, uint8_t make, int a) {
    using namespace gfx;
    if (a <= 0) return;
    const float size = h * .8f, gap = h * .75f;
    float width[MAX_PROMPTS], total = 0;
    for (int i = 0; i < n; i++) { width[i] = keyCaps(0, 0, h, p[i].c, p[i].n, make, 0) + h * .3f + textWidth(size, p[i].label); total += width[i] + (i ? gap : 0); }
    const float want = total / std::max(1, int(ceilf(total / room))), limit = fminf(fmaxf(want * 1.12f, want + 20), fmaxf(room, want));  // rows of about the same length
    int row[MAX_PROMPTS], rows = 0;
    float wide[MAX_PROMPTS] = {};
    for (int i = 0; i < n; i++) {
        if (!i || wide[rows - 1] + gap + width[i] > limit) wide[rows++] = width[i]; else wide[rows - 1] += gap + width[i];
        row[i] = rows - 1;
    }
    float at = 0;
    for (int i = 0; i < n; i++) {
        const int r = row[i];
        const float y = bottom - (rows - r) * (h + 11) + 6;
        if (!i || row[i - 1] != r) { at = x - wide[r] / 2; rect(at - 14, y - 4, wide[r] + 28, h + 8, rgba(C_INK, a * 175 / 255), -5); }
        const float k = keyCaps(at, y, h, p[i].c, p[i].n, make, a) + h * .3f;
        text(at + k, y + h / 2 - size * .54f, size, rgba(C_WHITE, a), p[i].label);
        at += width[i] + gap;
    }
}
}  // namespace

// Which tip would help right now
void Game::advise(Player& p) {
    const Kart& k = cur.kart[p.car];
    p.tipTime = fmaxf(0, p.tipTime - realDt);
    p.tipWait = fmaxf(0, p.tipWait - realDt);
    if (cfg.i(S_HINTS) != 1 || !race.running || race.racer[p.car].done || k.gone > 0 || k.spin > 0 || k.ride > 0) { p.tipTime = 0; return; }
    const Track& t = race.track;
    const float speed = len(k.vel);
    Tip now = TIP_NONE;
    const bool pushing = p.pad->held(A_GAS) || cfg.i(S_AUTO_GAS) == 2 || (cfg.i(S_AUTO_GAS) == 1 && (PC || p.pad->onRemote));
    p.stuck = speed < 200 && race.clock > 3 && pushing ? p.stuck + realDt : 0;
    if (race.racer[p.car].wrongWay || p.stuck > 1) now = TIP_REVERSE;
    else if (race.clock < 9) return;  // every button is on show then
    else if (k.at.cut < 0) {
        if (!p.pad->onRemote && k.trick <= 0 && speed > 700) {  // a remote does tricks by itself
            for (const Feature& f : t.features) if ((f.kind == FT_RAMP || f.kind == FT_KICK) && f.way < 0) { const float d = Race::distance(t, k.at.s, f.s + f.len); if (d > 0 && d < speed * 1.3f && fabsf(k.at.lat - f.lat) < f.w + 40) now = TIP_TRICK; }
            if (t.at(k.at.s + speed * .6f).flags & TF_GAP) now = TIP_TRICK;
        }
        if (!now && !k.onGround && k.air > .25f && !k.hover && k.boost > 15) now = TIP_HOVER;
        if (!now && k.onGround && !k.drift && speed > 900 && fabsf(t.at(k.at.s + 500).bend) > 1 / 3000.f && !(k.mag)) now = TIP_DRIFT;
        if (!now && k.onGround && !k.boosting && k.boost > 92 && fabsf(t.at(k.at.s + 700).bend) < 1 / 9000.f) now = TIP_BOOST;
    }
    if (now && now == p.tip && p.tipTime > 0) { p.tipTime = fmaxf(p.tipTime, .35f); return; }
    if (now && p.tipTime <= 0 && (p.tipWait <= 0 || now == TIP_REVERSE) && (p.tipSeen[now] < 3 || now == TIP_REVERSE)) { p.tip = now; p.tipTime = 1.6f; p.tipWait = 4; p.tipSeen[now]++; }
}

void Game::tips(const Player& p) {
    const int mode = cfg.i(S_HINTS);
    if (!mode || screen != SC_NONE) return;
    const Pad& pad = *p.pad;
    const bool one = numPlayers == 1;
    const float h = one ? 26 : p.h < 700 && p.w < 700 ? 22 : 24, bottom = p.H - (one ? 26 : 12);
    // On a shared screen they fit between the modules and the speed, and beside the map
    const float side = !one && p.h < 700 && p.w < 700 ? MAP_ROOM : 0, l = 338 + (p.x > 0 ? side : 0);
    const float right = numPlayers == 2 && p.h < 700 && p.y == 0 ? 1100 : p.W - 206 - (p.x > 0 ? 0 : side), x = one ? 640 : (l + right) / 2, room = one ? 640 : right - l - 30;
    Prompt q[MAX_PROMPTS];
    int n = 0;
    auto add = [&](std::initializer_list<Action> as, const char* label) {
        Prompt& k = q[n];
        for (Action a : as) k.n += pad.binds(a, k.c + k.n);
        k.label = label;
        if (k.n) n++;
    };
    const Racer& r = race.racer[p.car];
    if (r.item && !r.done) {  // beside the item. Those that are thrown can go backwards
        const float LEFT = (one ? 48 : 30) + (p.x > 0 && !one && p.h < 700 && p.w < 700 ? MAP_ROOM : 0), y = (one ? 48 : 30) + (one ? 58 : 42);
        add({A_ITEM}, r.item == IT_GLITCH ? "Drop" : r.item == IT_DISC || r.item == IT_SEEKER || r.item == IT_PURGE ? "Throw" : "Use");
        if (r.item == IT_DISC || r.item == IT_SEEKER) add({A_UP, A_ITEM}, "Behind");
        if (r.item == IT_GLITCH && pad.onPad) add({A_DOWN, A_ITEM}, "Ahead");
        float at = LEFT + 184;
        for (int i = 0; i < n; i++) { at += keyCaps(at, y, h, q[i].c, q[i].n, pad.make, 255) + 7; at += gfx::text(at, y + 2, h * .8f, rgba(C_WHITE), q[i].label) + 18; }
        n = 0;
        for (Prompt& k : q) k = Prompt();
    }
    uint16_t a[6], b[6];
    const int nb = pad.binds(A_BRAKE, b);
    const bool shared = pad.binds(A_DRIFT, a) == nb && nb && !memcmp(a, b, nb * 2), auto_ = cfg.i(S_AUTO_GAS) == 2 || (cfg.i(S_AUTO_GAS) == 1 && (PC || pad.onRemote));
    const bool all = !r.done && race.clock > -3.4f && (mode == 2 || race.clock < 9);
    if (all && r.warn < .02f && p.tipTime <= 0) {
        if (!auto_) add({A_GAS}, "Accelerate");
        if (pad.onRemote) { add({A_STEER_L, A_STEER_R}, "Steer, hold in a bend to drift"); add({A_BRAKE}, "Brake"); }
        else if (shared) add({A_DRIFT}, "Drift, or reverse");
        else { add({A_DRIFT}, "Drift"); add({A_BRAKE}, "Brake"); }
        add({A_BOOST}, "Boost"); add({A_ITEM}, "Item"); add({A_REAR}, "Look back");
        prompts(q, n, x, bottom, h, room, pad.make, int(255 * clampf(mode == 2 ? 1 : (9 - race.clock) * 2, 0, 1)));
        return;
    }
    if (p.tipTime <= 0 || r.warn > .02f) return;
    switch (p.tip) {
    case TIP_TRICK: add({A_DRIFT}, "Trick"); break;
    case TIP_HOVER: add({A_BOOST}, "Hover"); break;
    case TIP_DRIFT: if (pad.onRemote) add({A_STEER_L, A_STEER_R}, "Hold to drift"); else add({A_DRIFT}, "Hold and steer to drift"); break;
    case TIP_BOOST: add({A_BOOST}, "Boost"); break;
    case TIP_REVERSE: add({A_BRAKE}, shared && !auto_ ? "Reverse: let go of the accelerator" : "Reverse"); break;
    default: break;
    }
    prompts(q, n, x, bottom, h + 6, room, pad.make, int(255 * clampf(p.tipTime * 4, 0, 1)));
}

void Game::wayOnMap(const Cut& c, V3* at) const {
    const Track& t = race.track;
    constexpr float LEAD = 1300;  // it turns off a little earlier than it does, so that it does not leave at a right angle
    for (int i = 0; i < WAY; i++) at[i] = onMap(i == 0 ? t.at(c.from - LEAD).pos : i == WAY - 1 ? t.at(c.to + LEAD).pos : c.sample[c.in + (c.out - c.in) * (i - 1) / (WAY - 3)].pos);
}

// A map: the current track with the cars on it, or any track on its own
void Game::map(float x, float y, float size, const Snapshot* s, int id, bool mirrored, float wide) {
    const Outline& o = outline[id];
    const float ox = x - o.w * size / 2, oy = y - o.h * size / 2;
    auto P = [&](float a, float b) { return V3(ox + a * size, oy + (mirrored ? o.h - b : b) * size, 0); };
    if (o.w <= 0) return;  // still being drawn up
    // Bands whose pieces share their ends: laid over one another they would show as darker spots
    auto band = [](const V3* at, int n, bool round, float w, uint32_t col) {
        V3 was[2];
        for (int i = 0; i < n + round; i++) {
            const int k = i % n, on = round ? (k + 1) % n : std::min(k + 1, n - 1), back = round ? (k + n - 1) % n : std::max(k - 1, 0);
            const V3 a = norm(at[on] - at[k]), b = norm(at[k] - at[back]), d = norm(on == k ? b : back == k ? a : a + b);
            const V3 side = V3(-d.y, d.x, 0) * (w / fmaxf(dot(d, on == k ? b : a), .6f)), now[2] = {at[k] + side, at[k] - side};
            if (i) { const V3 q[4] = {was[0], now[0], was[1], now[1]}; gfx::quad(q, col); }
            was[0] = now[0]; was[1] = now[1];
        }
    };
    V3 at[OUTLINE];
    for (int i = 0; i < o.n; i++) at[i] = P(o.x[i], o.y[i]);
    // The other ways leave the road and come back to it, and lie under it there. One that is shut is only a shadow
    const int ways = s ? std::min(int(race.track.cuts.size()), 4) : 0;
    V3 way[4][WAY];
    for (int c = 0; c < ways; c++) {
        wayOnMap(race.track.cuts[c], way[c]);
        for (V3& p : way[c]) p = P(p.x, p.y);
        band(way[c], WAY, false, wide * .4f + 2, rgba(C_INK, 120));
    }
    band(at, o.n, true, wide * .5f + 2.5f, rgba(C_INK, 120));
    for (int c = 0; c < ways; c++) {
        const Cut& q = race.track.cuts[c];
        band(way[c], WAY, false, wide * (q.route ? .4f : .28f), !q.open(s->phase) ? rgba(0xff5a6a, 90) : q.route ? rgba(THEMES[id].accent) : rgba(0x5dff6a, 220));
    }
    band(at, o.n, true, wide * .5f, rgba(0xc4c9ea));
    const V3 a = P(o.x[0], o.y[0]);
    gfx::rect(a.x - 3, a.y - 8, 6, 16, rgba(C_YELLOW));
    if (!s) return;
    for (int n = race.cars - 1; n >= 0; n--) {  // the leader on top, and players above everyone
        const int i = race.order[n];
        const Kart& k = s->kart[i];
        const V3 m = onMap(k.pos), p = P(m.x, m.y);
        const int d = number(i);
        gfx::arc(p.x, p.y, 0, d >= 0 ? 10 : 7, 0, 2 * PI, rgba(d >= 0 ? C_WHITE : race.isRival(i) ? 0xffc14d : C_INK));
        gfx::arc(p.x, p.y, 0, d >= 0 ? 7 : 5, 0, 2 * PI, rgba(d >= 0 && (numPlayers > 1 || net.on) ? PLAYER_COLOR[d] : COLOURS[colours[i]].neon));
    }
}

void Game::nameplates(const Snapshot& s, const Player& p) {
    if (race.clock < 0) return;  // on the grid they would stand in one another's way
    // The nearest first, and none on top of another
    int by[MAX_CARS], shown = 0;
    float dist[MAX_CARS];
    struct Plate { float x, y, w, h; } plate[MAX_CARS];
    for (int i = 0; i < race.cars; i++) by[i] = i, dist[i] = len(s.kart[i].pos - p.cam.pos);
    std::sort(by, by + race.cars, [&](int a, int b) { return dist[a] < dist[b]; });
    for (int j = 0; j < race.cars; j++) {
        const int i = by[j];
        if (i == p.car || s.kart[i].gone > 0) continue;
        const V3 d = s.kart[i].pos - p.cam.pos;
        const float z = dot(d, p.cam.rot.f);
        if (z < 260 || z > 2600) continue;
        float x, y;
        if (!gfx::project(p.cam, s.kart[i].pos + p.cam.rot.u * 85, x, y) || x < 0 || x > p.W || y < 60) continue;
        if (numPlayers == 1 && ((x < 270 && y > 180) || (x > 980 && y < 445))) continue;  // not over the order or the map
        const float size = clampf(17000 / z, 15, 24), w = gfx::textWidth(size, names[i]) + size * .7f;
        bool free = true;
        for (int k = 0; k < shown; k++) free &= fabsf(plate[k].x - x) > (plate[k].w + w) / 2 || fabsf(plate[k].y - y) > (plate[k].h + size) * .65f;
        if (!free) continue;
        plate[shown++] = {x, y, w, size};
        const int a = int(255 * clampf((2600 - z) / 600, 0, 1)), d2 = number(i);
        gfx::rect(x - w / 2, y - size * 1.3f, w, size * 1.2f, rgba(C_INK, a * 170 / 255), -4);
        gfx::rect(x - w / 2 - 4, y - size * .14f, w, 3, rgba(COLOURS[colours[i]].neon, a), 0);
        if (race.isRival(i)) {  // a mark above whoever races you for real
            const float m = y - size * 1.75f, b = size * .32f;
            const V3 q[4] = {{x - b, m, 0}, {x, m - b, 0}, {x, m + b, 0}, {x + b, m, 0}};
            gfx::quad(q, rgba(0xffc14d, a));
        }
        gfx::text(x - 2, y - size * 1.24f, size, rgba(d2 >= 0 ? PLAYER_COLOR[d2] : C_WHITE, a), names[i], 1);
    }
}

void Game::hud(const Snapshot& s, Player& p) {
    using namespace gfx;
    char t[80];
    const Kart& me = s.kart[p.car];
    const Racer& r = race.racer[p.car];
    const float W = p.W, H = p.H, midX = W / 2, midY = H / 2, EDGE = numPlayers == 1 ? 48 : 30;
    // In quarters, what lies next to the shared map makes room for it
    const float quarter = p.h < 700 && p.w < 700 ? MAP_ROOM : 0, LEFT = EDGE + (p.x > 0 ? quarter : 0), RIGHT = W - EDGE - (p.x > 0 ? 0 : quarter);
    const uint32_t neon = COLOURS[colours[p.car]].neon, white = rgba(C_WHITE), ink = rgba(C_INK);
    if (p.flash > 0) vignette(p.flashColor, int(170 * clampf(p.flash, 0, 1)));
    if (me.slow > 0) {  // flooded: the picture drops lines
        vignette(0x5a2aa8, int(150 * clampf(me.slow, 0, 1)));
        for (int i = 0; i < 5; i++) { const float y = fmodf(i * .37f + int(time * 10) * .173f, 1) * H; rect(0, y, W, 5 + 5 * (i & 1), rgba(i & 1 ? 0xb79bff : 0x140a24, 90)); }
        text(midX, H - EDGE - 176, 28, rgba(0xb79bff, int(time * 4) & 1 ? 255 : 130), "CONNECTION LOST", 1);
    }
    if (me.virus > 0) {  // infected: blocks of the picture come loose at its edges
        const float k = clampf(me.virus, 0, 1);
        const int f = int(time * 12);
        vignette(0x1a8a3a, int(140 * k));
        for (int i = 0; i < 22; i++) {
            const float a = fmodf(i * .618f + f * .271f, 1), b = fmodf(i * .381f + f * .137f, 1), w = 18 + 70 * fmodf(i * .73f + f * .19f, 1);
            const float px = i & 1 ? a * W : (i & 2 ? W - w - a * 90 : a * 90), py = i & 1 ? (i & 2 ? H - 14 - b * 50 : b * 50) : b * H;
            rect(px, py, w, 9 + 7 * (i % 3), rgba(i % 3 == 0 ? 0xff4fa8 : i % 3 == 1 ? 0x5dff6a : 0x0a1a10, int(200 * k)));
        }
    }
    if (cfg.on(S_NAMEPLATES) && !r.done) nameplates(s, p);
    // Holding something that hunts: a bracket round the car that it would go for
    if (!r.done && r.place > 0 && (r.item == IT_SEEKER || r.item == IT_PURGE)) {
        const int at = race.order[r.item == IT_PURGE ? 0 : r.place - 1];
        const float away = len(s.kart[at].pos - me.pos);
        float x, y;
        if (at != p.car && s.kart[at].gone <= 0 && away < 6000 && dot(s.kart[at].pos - p.cam.pos, p.cam.rot.f) > 100 && project(p.cam, s.kart[at].pos + p.cam.rot.u * 15, x, y) && x > 40 && x < W - 40 && y > 40 && y < H - 40) {
            const float z = clampf(90000 / fmaxf(away, 300), 26, 130) * (1 + .06f * sinf(time * 9)), l = z * .4f;
            const uint32_t c = rgba(ITEMS[r.item].color);
            for (float a : {-1.f, 1.f}) for (float b : {-1.f, 1.f}) { gfx::line(x + a * z, y + b * z, x + a * (z - l), y + b * z, 5, c); gfx::line(x + a * z, y + b * z, x + a * z, y + b * (z - l), 5, c); }
            snprintf(t, sizeof t, "%d M", int(away / 50));
            text(x, y + z + 6, 20, c, t, 1);
        }
    }
    const float rush = (p.wide - .6f) / .4f * (1 - p.aloft);
    if (me.supersonic && rush > .02f && screen == SC_NONE) {  // faint streaks at the very edges of the view, none in the air
        for (int i = 0; i < 4; i++) {
            const float a = 2 * PI * (i + .5f + .2f * sinf(i * 7.3f)) / 4, k = fmodf(time * 2.6f + i * .37f, 1), r0 = 590 + 200 * k, r1 = r0 + 80 + 70 * k;
            const V3 d(cosf(a) * W / 1280, sinf(a) * .72f * H / 720, 0), n(-sinf(a) * .72f, cosf(a), 0), o(midX, midY * .97f, 0);
            const V3 q[4] = {o + d * r0, o + d * r0, o + d * r1 + n * 1.8f, o + d * r1 - n * 1.8f};
            quad(q, rgba(neon, int(60 * k * (1 - k) * 4 * rush)));
        }
    }
    if (me.gone > 0) {  // off the track: the picture closes and opens again
        const float k = clampf(1 - fabsf(me.gone - .35f) / .3f, 0, 1);
        if (me.gone < .35f || k > 0) rect(0, 0, W, H, rgba(0x05060f, int(255 * (me.gone < .35f ? 1 : k))));
    }
    if (r.done) {
        const int place = r.place;
        rect(-20, midY - 90, W + 40, 150, rgba(C_INK, 170));
        rect(-20, midY - 90, W + 40, 4, rgba(neon)); rect(-20, midY + 56, W + 40, 4, rgba(neon));
        if (race.trial) snprintf(t, sizeof t, "FINISH"); else snprintf(t, sizeof t, "%d%s PLACE", place + 1, PLACE_END[place]);
        text(midX, midY - 84, 92, rgba(PLACE_COLOR[race.trial ? 0 : place]), t, 1);
        timeText(r.time, t, sizeof t);
        text(midX, midY + 14, 34, white, t, 1);
        return;
    }

    // Item, top left
    {
        const float x = LEFT + 50, y = EDGE + 50, pop = 1 + .35f * p.slot;
        rect(x - 52, y - 50, 104, 100, rgba(C_INK, 190), -8);
        // The big slot holds the one that goes next, the small one beside it the one after
        const ItemKind reel = r.roll > 0 ? ItemKind(1 + int(r.roll * 13) % (IT_COUNT - 1)) : IT_NONE;
        const bool rolling = r.item == IT_NONE && reel;
        const ItemKind shown = rolling ? reel : r.item, next = rolling ? IT_NONE : reel ? reel : r.spare;
        const uint32_t edge = shown ? rgba(ITEMS[shown].color, rolling ? 120 : 255) : rgba(0x5a54a0), edge2 = next ? rgba(ITEMS[next].color, reel ? 120 : 230) : rgba(0x5a54a0, 170);
        const float u = x + 88, w = y + 16;
        rect(u - 34, w - 32, 68, 64, rgba(C_INK, 170), -5);
        rect(u - 34, w - 35, 68, 3, edge2); rect(u - 39, w + 32, 68, 3, edge2);
        // One reel for each slot that is still turning: icons ride past on a drum, brightest in the middle
        auto drum = [&](float cx, float cy, float size) {
            const float at = r.roll * 11, part = at - floorf(at);
            for (int k = -1; k <= 1; k++) {
                const float a = (k + part - .5f) * 1.15f;
                itemIcon(ItemKind(1 + (int(floorf(at)) - k + 3 * IT_COUNT) % (IT_COUNT - 1)), cx, cy + sinf(a) * size * .62f, size * cosf(a) * .86f, int(210 * cosf(a) * cosf(a)), time);
            }
        };
        const float beat = sinf(time * 4.2f), land = p.slot;
        if (next && !reel) itemIcon(next, u - 2, w + 1.5f * sinf(time * 3 + 1), 52 * (1 + .3f * land), 220, time); else if (reel && !rolling) drum(u - 2, w, 52);
        if (r.spares > 1 && !reel) { snprintf(t, sizeof t, "x%d", r.spares); text(u + 28, w + 6, 22, white, t, 2); }
        rect(x - 52, y - 54, 104, 4, edge); rect(x - 60, y + 50, 104, 4, edge);
        if (rolling) drum(x - 4, y, 84);
        else if (shown) {
            // Light runs round the slot. A new item comes in from the small one, big, with a flash and a ring
            for (int k = 0; k < 3; k++) { const float a = time * 2.4f + k * 2 * PI / 3; arc(x - 4, y, 45, 48.5f, a, a + .8f, rgba(ITEMS[shown].color, 200)); }
            arc(x - 4, y, 0, 40 + 3 * beat, 0, 2 * PI, rgba(ITEMS[shown].color, 34 + int(14 * beat)));
            if (land > .03f) { arc(x - 4, y, 46 + 70 * (1 - land), 52 + 70 * (1 - land), 0, 2 * PI, rgba(C_WHITE, int(230 * land))); rect(x - 52, y - 50, 104, 100, rgba(C_WHITE, int(150 * land * land)), -8); }
            itemIcon(shown, x - 4 + 92 * land * land, y + 3 * beat + 16 * land * land, 84 * (pop + .03f * beat), 255, time);
        }
        if (r.count > 1) { snprintf(t, sizeof t, "x%d", r.count); text(x + 40, y + 14, 32, white, t, 2); }
        if (shown && !rolling && numPlayers == 1) {
            snprintf(t, sizeof t, r.count > 2 ? "Triple %s" : "%s", ITEMS[shown].name);
            text(x + 134, y - 48, 28, rgba(ITEMS[shown].color), t);
            if (race.clock < 60 || p.slot > .02f) text(x + 134, y - 18, 20, rgba(DIM), ITEMS[shown].about);
        }
        float left = 0, full = 1;  // how long what is running still lasts
        if (me.charge > 0) left = me.charge, full = 7.5f; else if (me.ride > 0) left = me.ride, full = UPLINK_TIME; else if (r.walling > 0) left = r.walling, full = 3.2f; else if (r.shield > 0) left = r.shield, full = 12;
        if (left > 0) { rect(x - 56, y + 62, 104, 8, rgba(C_INK, 190), 0); rect(x - 56, y + 62, 104 * clampf(left / full, 0, 1), 8, rgba(r.shield > 0 && me.charge <= 0 && me.ride <= 0 ? 0x9dff2e : C_YELLOW), 0); }
    }
    // Lap and time, top right
    {
        const float x = RIGHT;
        rect(x - 178, EDGE - 4, 178, 76, rgba(C_INK, 190), -8);
        text(x - 164, EDGE, 24, rgba(DIM), "LAP");
        snprintf(t, sizeof t, "%d/%d", std::max(1, int(r.lap)), LAPS);
        text(x - 14, EDGE - 6, 42, r.lap == LAPS ? rgba(C_YELLOW) : white, t, 2);
        if (race.clock > .001f) timeText(race.clock, t, sizeof t); else snprintf(t, sizeof t, "0:00.000");
        text(x - 18, EDGE + 38, 28, white, t, 2);
        if (race.trial) {
            const float best = records.race[trackId][race.speedClass][mirror];
            timeText(best, t, sizeof t);
            text(x - 14, EDGE + 78, 22, rgba(DIM), t, 2); text(x - 118, EDGE + 78, 22, rgba(DIM), "BEST", 2);
            if (r.last > 0 && race.clock - r.lapStart < 4) { timeText(r.last, t, sizeof t); text(midX, EDGE + 60, 40, rgba(r.last <= r.best ? C_YELLOW : C_WHITE), t, 1); }
        }
    }
    // Place, bottom left
    if (!race.trial) {
        const int place = r.place;
        const float big = 128 * (1 + .25f * fminf(1, fabsf(p.place - place)));
        snprintf(t, sizeof t, "%d", place + 1);
        const float w = textWidth(big, t);
        text(LEFT + 4, H - EDGE - big + 12, big, ink, t); text(LEFT, H - EDGE - big + 6, big, rgba(PLACE_COLOR[place]), t);
        text(LEFT + w + 9, H - EDGE - 94, 46, ink, PLACE_END[place]); text(LEFT + w + 6, H - EDGE - 97, 46, rgba(PLACE_COLOR[place]), PLACE_END[place]);
    }
    // Data modules, beside the place: a cell for each and how many are full
    {
        const float x = LEFT + (race.trial ? 26 : r.place > 8 ? 236 : 178), y = H - EDGE - 40, k = 1 + .4f * p.chip;
        rect(x - 26, y - 22, 150, 52, rgba(C_INK, 190), -8);
        // A little circuit board: a rim, a processor with an arrow on it, and a row of contacts
        rect(x - 20 * k, y - 15 * k, 40 * k, 26 * k, rgba(C_YELLOW)); rect(x - 17 * k, y - 12 * k, 34 * k, 23 * k, rgba(0x0e7a4a));
        for (int i = 0; i < 5; i++) rect(x + (-15 + i * 6.6f) * k, y + 11 * k, 4 * k, 5 * k, rgba(C_YELLOW));
        for (float e : {-1.f, 1.f}) for (float d : {-5.f, 3.f}) gfx::line(x + e * 7 * k, y + d * k, x + e * 15 * k, y + d * k, 2, rgba(0x7dffb2));
        rect(x - 9 * k, y - 9 * k, 18 * k, 17 * k, rgba(0x120f2a));
        for (float e : {-1.f, 1.f}) gfx::line(x + e * 6 * k, y + 3 * k, x, y - 4 * k, 3, white);
        snprintf(t, sizeof t, "%d", me.data);
        text(x + 38, y - 20, 34, rgba(me.data == FULL_DATA ? C_YELLOW : C_WHITE), t, 1);
        if (me.data == FULL_DATA) text(x + 58, y - 12, 22, rgba(C_YELLOW), "MAX");
        for (int i = 0; i < FULL_DATA; i++) rect(x - 20 + i * 8.4f, y + 20, 6.6f, 6, i < me.data ? rgba(C_YELLOW) : rgba(0x5a54a0, 150), -1);
    }
    // Boost, bottom right: the meter round the speed. A drift shows inside it
    {
        const float cx = RIGHT - 88, cy = H - EDGE - 80, a0 = 2.2f, a1 = a0 + 5.0f, b = me.boost / MAX_BOOST;
        arc(cx, cy, 0, 58, 0, 2 * PI, rgba(C_INK, 130));
        arc(cx, cy, 58, 84, a0, a1, rgba(C_INK, 215));
        arc(cx, cy, 86, 89, a0, a1, rgba(neon));
        const uint32_t fill = me.free > 0 || me.charge > 0 ? C_WHITE : b > .15f ? C_YELLOW : 0xff5a3c;
        if (b > .005f) arc(cx, cy, 62, 80, a0, lerpf(a0, a1, b), rgba(fill));
        if (!race.running && race.revs[p.car] > 0) {  // on the grid: how the engine revs, in the colours of the start turbo
            const float v = race.revs[p.car];
            arc(cx, cy, 48, 56, a0, a1, rgba(C_WHITE, 60));
            arc(cx, cy, 48, 56, a0, lerpf(a0, a1, clampf(v / Race::REV_MOST, .01f, 1)), rgba(REV[Race::revved(v)]));
        }
        if (me.drift) {
            static const float AT[4] = {0, DRIFT_PAYS * tempo, DRIFT_MORE * tempo, DRIFT_FULL * tempo};
            const int k = me.tier;
            const float f = k == 3 ? 1 : (me.driftTime - AT[k]) / (AT[k + 1] - AT[k]);
            arc(cx, cy, 48, 56, a0, a1, rgba(TIER[k], 90));
            arc(cx, cy, 48, 56, a0, lerpf(a0, a1, clampf(f, .01f, 1)), rgba(TIER[k == 3 ? int(time * 14) % 3 + 1 : k + 1]));
        }
        snprintf(t, sizeof t, "%d", int(len(me.vel) * tempo * .2f + .5f));  // in the city's own km/h
        text(cx - 2, cy - 30, 50, white, t, 1);
        text(cx - 2, cy + 18, 18, rgba(DIM), "KM/H", 1);
        text(cx - 2, cy + 60, 20, rgba(me.hover ? neon : me.dry ? 0xff5a3c : C_YELLOW), me.hover ? "HOVER" : me.dry ? "EMPTY" : "BOOST", 1);
    }
    // The order, down the left side, and the map
    if (numPlayers == 1) {
        map(W - EDGE - 115, midY - 30, 228, &s, trackId, mirror, 4);
        if (!race.trial)
            // Eight rows at most: from the front, or the first three and those around this car
            for (int row = 0, from = clampf(r.place - 2, 3, race.cars - 5); row < std::min(8, race.cars); row++) {
                const bool split = r.place > 5 && race.cars > 8;
                const int n = split && row > 2 ? from + row - 3 : row, i = race.order[n];
                const float y = 196 + row * 36.f + (split && row > 2 ? 10 : 0);
                const bool own = i == p.car;
                rect(EDGE, y, own ? 184 : 168, 32, own ? rgba(C_YELLOW, 235) : rgba(C_INK, 160), -6);
                rect(EDGE, y, 5, 32, rgba(COLOURS[colours[i]].neon), -6);
                snprintf(t, sizeof t, "%d", n + 1);
                text(EDGE + 24, y + 4, 24, own ? ink : rgba(DIM), t, 1);
                text(EDGE + 42, y + 4, 24, own ? ink : number(i) >= 0 ? rgba(PLAYER_COLOR[number(i)]) : white, names[i]);
                if (race.racer[i].item && !own) itemIcon(race.racer[i].item, EDGE + 188, y + 16, 28, 230, time);
            }
    }
    // Something is on its way
    if (r.warn > .02f) {
        ItemKind what = IT_SEEKER;
        float near = 1e9f;
        for (const Shot& q : race.shots) if (q.kind && q.kind != IT_GLITCH && (q.target == p.car || (q.target < 0 && q.owner != p.car)) && len(q.pos - me.pos) < near) { what = q.kind; near = len(q.pos - me.pos); }
        const float k = .5f + .5f * sinf(time * (12 + 20 * r.warn));
        const float y = H - EDGE - 60;
        rect(midX - 56, y - 50, 112, 100, rgba(0xff2a3c, int(110 + 120 * k)), -8);
        rect(midX - 50, y - 44, 100, 88, rgba(C_INK, 220), -7);
        itemIcon(what, midX - 3, y, 74, 255, time);
        if (near < 1e8f) { snprintf(t, sizeof t, "%s  %d M", ITEMS[what].name, int(near / 50)); text(midX, y - 82, 24, rgba(0xff6a78), t, 1); }
    }
    if (r.wrongWay && me.gone <= 0) {
        const float k = 6 * sinf(time * 9);
        rect(midX - 170 - k, midY - 130, 340 + 2 * k, 66, rgba(0xff2a3c), -14);
        text(midX - 6, midY - 126, 52, white, "WRONG WAY", 1);
    } else if (r.lap > 1 && race.clock - r.lapStart < 2.6f) {
        const float in = clampf((race.clock - r.lapStart) * 6, 0, 1), out = clampf((2.6f - race.clock + r.lapStart) * 5, 0, 1), y = midY - 150;
        const bool last = r.lap == LAPS;
        if (last) snprintf(t, sizeof t, "FINAL LAP"); else snprintf(t, sizeof t, "LAP %d", r.lap);
        const float w = textWidth(74, t) + 80;
        rect(midX - w / 2 * in, y, w * in, 82, last ? rgba(C_YELLOW, int(240 * out)) : rgba(C_INK, int(210 * out)), -18);
        if (in > .8f) text(midX - 6, y + 2, 74, rgba(last ? C_INK : C_WHITE, int(255 * out)), t, 1);
    } else if (p.noteTime > 0) {
        const float in = clampf((2 - p.noteTime) * 8, 0, 1), y = midY - (race.clock < 1.6f ? 70 : 134);  // below the word at the start
        const int a = int(255 * clampf(p.noteTime * 3, 0, 1));
        const float w = textWidth(34, p.note) + 50;
        rect(midX - w / 2 * in, y, w * in, 46, rgba(C_INK, a * 205 / 255), -12);
        rect(midX - w / 2 * in - 8, y + 46, w * in, 4, rgba(p.noteColor, a), -1);
        if (in > .8f) text(midX - 5, y + 4, 34, rgba(p.noteColor, a), p.note, 1);
    }
    tips(p);
    if (numPlayers > 1) {  // whose view this is
        const int n = std::max(0, number(p.car));
        snprintf(t, sizeof t, "P%d", n + 1);
        text(LEFT + 116, EDGE - 6, 34, rgba(PLAYER_COLOR[n]), t);
    }
    if (p.away) {
        rect(midX - 190, H - EDGE - 150, 380, 40, rgba(C_INK, 215), -10);
        text(midX - 4, H - EDGE - 147, 28, rgba(C_YELLOW), "A bot drives. Press anything", 1);
    }
}

void Game::board(const Snapshot& s) {
    using namespace gfx;
    char t[80];
    if (phase == P_INTRO && race.clock < -3.6f) {  // the name of the place, while the camera flies round it
        const float in = clampf((race.clock + 3.6f + 6) * 4, 0, 1), x = 90 - 60 * (1 - in);
        const TrackInfo& k = TRACKS[trackId];
        const Theme& th = THEMES[trackId];
        rect(0, 508, 1280, 130, rgba(C_INK, 205));
        rect(0, 508, 1280 * in, 4, rgba(th.left)); rect(1280 * (1 - in), 634, 1280 * in, 4, rgba(th.right));
        text(x, 516, 80, rgba(C_WHITE), k.name);
        if (mode == M_CUP) snprintf(t, sizeof t, "%s   RACE %d OF 4%s", CUPS[cup], leg + 1, mirror ? "   MIRRORED" : "");
        else snprintf(t, sizeof t, "%s%s", mode == M_TRIAL ? "TIME TRIAL" : "SINGLE RACE", mirror ? "   MIRRORED" : "");
        text(x + 2, 596, 28, rgba(C_YELLOW), t);
        if (net.waiting) { snprintf(t, sizeof t, "Waiting for the others%.*s", int(time * 3) % 4, "..."); text(1230, 596, 26, rgba(C_WHITE), t, 2); return; }
        text(1230, 596, 24, rgba(DIM), "skips", 2);
        const uint16_t c = input.onRemote ? key::DPAD_CENTER : input.onPad ? key::BTN_A : key::W;
        keyCap(1176 - keyCap(0, 0, 28, c, input.make, 0), 595, 28, c, input.make);
        return;
    }
    const float mid = numPlayers > 1 ? 360 : 260;  // on the seam between the views, clear of every car
    if (race.clock < 0) {  // three lights, then go
        const float c = race.clock + 3;
        for (int i = 0; i < 3; i++) {
            const bool on = c > i;
            const float x = 640 + (i - 1) * 104.f, k = on ? clampf((c - i) * 5, 0, 1) : 0, r = 34 + 12 * (1 - k) * (on ? 1 : 0);
            arc(x, mid - 70, 0, 44, 0, 2 * PI, rgba(C_INK, 215));
            arc(x, mid - 70, 36, 40, 0, 2 * PI, rgba(0x5a54a0));
            if (on) { arc(x, mid - 70, 0, r + 6, 0, 2 * PI, rgba(i == 2 ? 0xffd21f : 0xff3a4a, 90)); arc(x, mid - 70, 0, r - 4, 0, 2 * PI, rgba(i == 2 ? 0xffd21f : 0xff3a4a)); }
        }
        if (numPlayers == 1 && c > -.4f) {
            uint16_t k[6];
            const bool auto_ = cfg.i(S_AUTO_GAS) == 2 || (cfg.i(S_AUTO_GAS) == 1 && (PC || input.solo.onRemote));
            const int n = input.solo.binds(auto_ ? A_BOOST : A_GAS, k);
            const float v = race.revs[players[0].car];
            static const char* const SAY[4] = {"Hold from the second light", "Good, keep holding", "Perfect, keep holding", "Too much, let go"};
            const int at = Race::revved(v);
            const char* const HOW = SAY[at];
            const float w = keyCaps(0, 0, 28, k, n, input.solo.make, 0) + 8, all = w + gfx::textWidth(26, HOW);
            keyCaps(640 - all / 2, mid - 14, 28, k, n, input.solo.make);
            text(640 - all / 2 + w, mid - 14, 26, rgba(at ? REV[at] : C_WHITE), HOW);
        }
    } else if (race.clock < .9f) {
        const float k = 1 + .5f * fmaxf(0, 1 - race.clock * 6);
        const int a = int(255 * clampf((.9f - race.clock) * 4, 0, 1));
        text(645, mid - 130 * k * .5f - 55, 130 * k, rgba(C_INK, a), "GO!", 1);
        text(640, mid - 130 * k * .5f - 60, 130 * k, rgba(0x7dffb2, a), "GO!", 1);
    }
    if (numPlayers > 1 && race.clock > 1) {  // one small map for everyone, where the views meet
        const bool side = cfg.i(S_SPLIT) == 1;
        const float size = numPlayers == 2 ? 168 : 125, x = numPlayers == 2 && !side ? 930 : 640, y = numPlayers == 3 && !side ? 430 : numPlayers == 2 && side ? 400 : 360;
        arc(x, y, 0, size * .62f, 0, 2 * PI, rgba(C_INK, 105));
        map(x, y, size, &s, trackId, mirror, 3);
    }
}
