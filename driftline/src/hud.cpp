// What is drawn over a race: place, lap, item, boost, map, names and warnings.
#include "hud.h"
#include "game.h"
#include <algorithm>
#include <cstdio>

static constexpr float PI = float(M_PI);
static constexpr uint32_t DIM = 0xa9a5cc;
const char* const PLACE_END[MAX_CARS] = {"st", "nd", "rd", "th", "th", "th", "th", "th"};
static constexpr uint32_t PLACE_COLOR[MAX_CARS] = {0xffd21f, 0xd6e6ff, 0xffa268, 0xffffff, 0xffffff, 0xffffff, 0xc8c4e8, 0xc8c4e8};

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
    case IT_SURGE: case IT_SURGE3: { tri(12, -42, -26, 8, 4, 6, c); tri(-8, 42, 26, -8, -4, -6, c); tri(8, -30, -14, 4, 2, 2, w); break; }
    case IT_EMP:  // everything at once, all aimed at one server
        for (int i = 0; i < 6; i++) { const float p = TAU * i / 6 + .5f, q = 30 + 8 * sinf(time * 7 + i * 2); bar(cosf(p) * 44, sinf(p) * 44, cosf(p) * (q - 8), sinf(p) * (q - 8), 6, i & 1 ? w : c); }
        for (int i = 0; i < 3; i++) { rect(x - 17 * u, y + (i * 13.f - 19) * u, 34 * u, 11 * u, c); rect(x + 8 * u, y + (i * 13.f - 16) * u, 5 * u, 5 * u, w); }
        break;
    case IT_PURGE:  // a skull in a ring that turns
        for (int i = 0; i < 3; i++) { const float p = TAU * i / 3 + time * 2; ring(0, 0, 36, 43, c, p, p + 1.5f); }
        ring(0, -5, 0, 23, w); rect(x - 13 * u, y + 10 * u, 26 * u, 16 * u, w);
        ring(-9, -5, 0, 7, ink); ring(9, -5, 0, 7, ink); for (float e : {-5.f, 3.f}) rect(x + e * u, y + 17 * u, 3 * u, 9 * u, ink);
        break;
    case IT_CLOCK: for (int i = 0; i < 6; i++) ring(0, 0, 27, 39, rgba(COLOURS[(i + int(time * 8)) % 6].neon, a), TAU * i / 6, TAU * (i + 1) / 6 + .02f); ring(0, 0, 0, 24, ink); bar(0, 2, 0, -18, 5, w); bar(0, 0, 13, 6, 5, w); break;
    case IT_UPLINK: for (int i = 0; i < 3; i++) { const float d = 24.f * i - 14; bar(-26, d + 6, 0, d - 18, 9, i ? c : w); bar(26, d + 6, 0, d - 18, 9, i ? c : w); } break;
    default: break;
    }
}

// A map: the current track with the cars on it, or any track on its own
void Game::map(float x, float y, float size, const Snapshot* s, int id, bool mirrored, float wide) {
    const Outline& o = outline[id];
    const float ox = x - o.w * size / 2, oy = y - o.h * size / 2;
    auto P = [&](float a, float b) { return V3(ox + a * size, oy + (mirrored ? o.h - b : b) * size, 0); };
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < OUTLINE; i++) {
            const int j = (i + 1) % OUTLINE;
            const V3 a = P(o.x[i], o.y[i]), b = P(o.x[j], o.y[j]);
            gfx::line(a.x, a.y, b.x, b.y, pass ? wide : wide + 5, pass ? rgba(0xe6eaff, 230) : rgba(C_INK, 190));
        }
    const V3 a = P(o.x[0], o.y[0]);
    gfx::rect(a.x - 3, a.y - 8, 6, 16, rgba(C_YELLOW));
    if (!s) return;
    for (int n = race.cars - 1; n >= 0; n--) {  // the leader on top, and players above everyone
        const int i = race.order[n];
        const Kart& k = s->kart[i];
        const V3 p = P((k.pos.x - mapX) * mapK, ((mirrored ? -k.pos.y : k.pos.y) - mapY) * mapK);
        const int d = driver(i);
        gfx::arc(p.x, p.y, 0, d >= 0 ? 10 : 7, 0, 2 * PI, rgba(d >= 0 ? C_WHITE : C_INK));
        gfx::arc(p.x, p.y, 0, d >= 0 ? 7 : 5, 0, 2 * PI, rgba(d >= 0 && numPlayers > 1 ? PLAYER_COLOR[d] : COLOURS[colours[i]].neon));
    }
}

void Game::nameplates(const Snapshot& s, const Player& p) {
    for (int i = race.cars - 1; i >= 0; i--) {
        if (i == p.car || s.kart[i].gone > 0) continue;
        const V3 d = s.kart[i].pos - p.cam.pos;
        const float z = dot(d, p.cam.rot.f);
        if (z < 260 || z > 2600) continue;
        float x, y;
        if (!gfx::project(p.cam, s.kart[i].pos + p.cam.rot.u * 85, x, y) || x < 0 || x > p.W || y < 60) continue;
        if (numPlayers == 1 && ((x < 270 && y > 180) || (x > 1020 && y < 420))) continue;  // not over the order or the map
        const float size = clampf(17000 / z, 15, 24), w = gfx::textWidth(size, names[i]) + size * .7f;
        const int a = int(255 * clampf((2600 - z) / 600, 0, 1)), d2 = driver(i);
        gfx::rect(x - w / 2, y - size * 1.3f, w, size * 1.2f, rgba(C_INK, a * 170 / 255), -4);
        gfx::rect(x - w / 2 - 4, y - size * .14f, w, 3, rgba(COLOURS[colours[i]].neon, a), 0);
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
    const float quarter = p.h < 700 && p.w < 700 ? 62.f : 0, LEFT = EDGE + (p.x > 0 ? quarter : 0), RIGHT = W - EDGE - (p.x > 0 ? 0 : quarter);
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
    if (r.roll <= 0 && !r.done && r.place > 0 && (r.item == IT_SEEKER || r.item == IT_PURGE)) {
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
    if (me.supersonic && screen == SC_NONE) {  // streaks at the edges of the view
        for (int i = 0; i < 16; i++) {
            const float a = 2 * PI * (i + .5f * sinf(i * 7.3f)) / 16, k = fmodf(time * 2.6f + i * .37f, 1), r0 = 470 + 260 * k, r1 = r0 + 110 + 90 * k;
            const V3 d(cosf(a) * W / 1280, sinf(a) * .72f * H / 720, 0), n(-sinf(a) * .72f, cosf(a), 0), o(midX, midY * .97f, 0);
            const V3 q[4] = {o + d * r0, o + d * r0, o + d * r1 + n * 2.6f, o + d * r1 - n * 2.6f};
            quad(q, rgba(neon, int(150 * k * (1 - k) * 4 * .8f)));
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
        const ItemKind shown = r.roll > 0 ? ItemKind(1 + int(r.roll * 13) % (IT_COUNT - 1)) : r.item;
        const uint32_t edge = shown ? rgba(ITEMS[shown].color, r.roll > 0 ? 120 : 255) : rgba(0x5a54a0);
        rect(x - 52, y - 54, 104, 4, edge); rect(x - 60, y + 50, 104, 4, edge);
        if (shown) itemIcon(shown, x - 4, y, 84 * pop, r.roll > 0 ? 150 : 255, time);
        if (r.count > 1) { snprintf(t, sizeof t, "x%d", r.count); text(x + 40, y + 14, 32, white, t, 2); }
        if (shown && r.roll <= 0 && numPlayers == 1) {
            text(x + 66, y - 48, 28, rgba(ITEMS[shown].color), ITEMS[shown].name);
            if (race.clock < 60 || p.slot > .02f) text(x + 66, y - 18, 20, rgba(DIM), ITEMS[shown].about);
        }
        float left = 0, full = 1;  // how long what is running still lasts
        if (me.charge > 0) left = me.charge, full = 7.5f; else if (me.ride > 0) left = me.ride, full = 5; else if (r.walling > 0) left = r.walling, full = 3.2f; else if (r.shield > 0) left = r.shield, full = 12;
        if (left > 0) { rect(x - 56, y + 62, 104, 8, rgba(C_INK, 190), 0); rect(x - 56, y + 62, 104 * clampf(left / full, 0, 1), 8, rgba(r.shield > 0 && me.charge <= 0 && me.ride <= 0 ? 0x7dffb2 : C_YELLOW), 0); }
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
        const float x = LEFT + (race.trial ? 26 : 178), y = H - EDGE - 40, k = 1 + .4f * p.chip;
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
        if (me.drift) {
            static const float AT[4] = {0, .85f, 1.7f, 2.9f};
            const int k = me.tier;
            const float f = k == 3 ? 1 : (me.driftTime - AT[k]) / (AT[k + 1] - AT[k]);
            arc(cx, cy, 48, 56, a0, a1, rgba(TIER[k], 90));
            arc(cx, cy, 48, 56, a0, lerpf(a0, a1, clampf(f, .01f, 1)), rgba(TIER[k == 3 ? int(time * 14) % 3 + 1 : k + 1]));
        }
        snprintf(t, sizeof t, "%d", int(len(me.vel) * .2f + .5f));  // in the city's own km/h
        text(cx - 2, cy - 30, 50, white, t, 1);
        text(cx - 2, cy + 18, 18, rgba(DIM), "KM/H", 1);
        text(cx - 2, cy + 60, 20, rgba(me.hover ? neon : C_YELLOW), me.hover ? "HOVER" : "BOOST", 1);
    }
    // The order, down the left side, and the map
    if (numPlayers == 1) {
        map(W - EDGE - 96, midY - 40, 190, &s, trackId, mirror, 4);
        if (!race.trial)
            for (int n = 0; n < race.cars; n++) {
                const int i = race.order[n];
                const float y = 196 + n * 36.f;
                const bool own = i == p.car;
                rect(EDGE, y, own ? 184 : 168, 32, own ? rgba(C_YELLOW, 235) : rgba(C_INK, 160), -6);
                rect(EDGE, y, 5, 32, rgba(COLOURS[colours[i]].neon), -6);
                snprintf(t, sizeof t, "%d", n + 1);
                text(EDGE + 24, y + 4, 24, own ? ink : rgba(DIM), t, 1);
                text(EDGE + 42, y + 4, 24, own ? ink : white, names[i]);
                if (race.racer[i].item && !own && race.racer[i].roll <= 0) itemIcon(race.racer[i].item, EDGE + 188, y + 16, 28, 230, time);
            }
    }
    // Something is on its way
    if (r.warn > .02f) {
        ItemKind what = IT_SEEKER;
        float near = 1e9f;
        for (const Shot& q : race.shots) if (q.kind && q.target == p.car && (q.kind == IT_PURGE || q.kind == IT_SEEKER) && len(q.pos - me.pos) < near) { what = q.kind; near = len(q.pos - me.pos); }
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
        const float in = clampf((2 - p.noteTime) * 8, 0, 1), y = midY - 134;
        const int a = int(255 * clampf(p.noteTime * 3, 0, 1));
        const float w = textWidth(34, p.note) + 50;
        rect(midX - w / 2 * in, y, w * in, 46, rgba(C_INK, a * 205 / 255), -12);
        rect(midX - w / 2 * in - 8, y + 46, w * in, 4, rgba(p.noteColor, a), -1);
        if (in > .8f) text(midX - 5, y + 4, 34, rgba(p.noteColor, a), p.note, 1);
    }
    if (numPlayers > 1) {  // whose view this is
        snprintf(t, sizeof t, "P%d", int(&p - players) + 1);
        text(LEFT + 116, EDGE - 6, 34, rgba(PLAYER_COLOR[&p - players]), t);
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
        text(1230, 596, 24, rgba(DIM), input.onRemote ? "OK  skips" : "A  skips", 2);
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
        if (numPlayers == 1 && c > -.4f) text(640, mid - 14, 26, rgba(C_WHITE), "Press Boost just before GO", 1);
    } else if (race.clock < .9f) {
        const float k = 1 + .5f * fmaxf(0, 1 - race.clock * 6);
        const int a = int(255 * clampf((.9f - race.clock) * 4, 0, 1));
        text(645, mid - 130 * k * .5f - 55, 130 * k, rgba(C_INK, a), "GO!", 1);
        text(640, mid - 130 * k * .5f - 60, 130 * k, rgba(0x7dffb2, a), "GO!", 1);
    }
    if (numPlayers > 1 && race.clock > 1) {  // one small map for everyone, where the views meet
        const bool side = cfg.i(S_SPLIT) == 1;
        const float size = numPlayers == 2 ? 140 : 104, x = numPlayers == 2 && !side ? 930 : 640, y = numPlayers == 3 && !side ? 430 : numPlayers == 2 && side ? 400 : 360;
        arc(x, y, 0, size * .62f, 0, 2 * PI, rgba(C_INK, 150));
        map(x, y, size, &s, trackId, mirror, 3);
    }
}
