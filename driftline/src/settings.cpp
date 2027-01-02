#include "settings.h"
#include "audio.h"
#include "render.h"
#include <cstdio>
#include <initializer_list>

Settings cfg;
Records records;
static char path[512], recordPath[512];
constexpr uint32_t magic(int count, int version = 5) { return 0x444c0000 + version + (count << 8); }  // it goes up when the meaning of a setting changes
constexpr uint32_t RECORD_MAGIC = 0x444c5207, SMALL_RECORDS = 0x444c5206, OLD_RECORDS = 0x444c5201;  // 2.3 had half as many tracks, and before that they were others
constexpr int FIRST_COUNT = 27;  // settings in 1.0

void Settings::defaults() {
    const float d[S_COUNT] = {
        1, 8, PC ? RESOLUTIONS - 2.f : 1, 2, 0, 1,  // v-sync on, unlimited, 720p, 4x, no counter, nameplates
        84, 415, 168, 1,         // camera
        1, .12f, !PC, !PC,       // sticks. Automatic throttle and steering help for the TV remote only
        80, 55, 100, 65,
        1, 1, 0, 0, 0, 6, CYAN,  // the second speed class, with the first light cycle
        0, 0, 1, 1,              // button tips when they are useful, and the look of an old screen
        0, 0, 0,                 // nothing known yet about how well anybody drives
        0, 1, 0,                 // HDR only for who asks for it: not every device can show it at full speed. As sharp as stays smooth
        1,
    };
    memcpy(v, d, sizeof v);
    defaultBinds();
}

void Settings::defaultBinds() {
    using namespace key;
    // Columns: gamepad, twice more, keyboard, TV remote. Drift and brake share the left of a gamepad: see Game::control
    const uint16_t d[A_COUNT][BIND_SLOTS] = {
        {BTN_R1, axisCode(AX_RT, +1), 0, W, 0},           // Accelerate
        {BTN_L1, axisCode(AX_LT, +1), 0, S, DPAD_DOWN},   // Brake, reverse
        {axisCode(AX_LX, -1), 0, 0, A, DPAD_LEFT},        // Steer left
        {axisCode(AX_LX, +1), 0, 0, D, DPAD_RIGHT},       // Steer right
        {BTN_L1, axisCode(AX_LT, +1), 0, SPACE, MEDIA_PLAY_PAUSE},  // Drift, hop, trick
        {BTN_A, BTN_X, BTN_B, SHIFT_L, DPAD_UP},          // Boost, hover
        {BTN_Y, 0, 0, E, DPAD_CENTER},                    // Item
        {BTN_R3, BTN_SELECT, 0, Q, MENU},                 // Look behind
        {axisCode(AX_LY, +1), 0, 0, S, DPAD_DOWN},        // Nose up
        {axisCode(AX_LY, -1), 0, 0, 0, 0},                // Nose down
    };
    memcpy(bind, d, sizeof bind);
#if defined(_WIN32) || defined(COVE_STEAMOS)
    // The last column is the right half of a keyboard instead, with the arrow keys
    constexpr uint16_t SHIFT_R = 60, CTRL_R = 114, M = 41;
    const uint16_t arrows[A_COUNT] = {DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT, CTRL_R, SHIFT_R, ENTER, M, DPAD_DOWN, 0};
    for (int a = 0; a < A_COUNT; a++) bind[a][4] = arrows[a];
#endif
}

void Settings::load(const char* dir) {
    defaults();
    snprintf(path, sizeof path, "%s/settings.bin", dir);
    FILE* f = fopen(path, "rb");
    if (!f) return;
    uint32_t m = 0;
    Settings t = *this;  // a file from an earlier version has fewer: the rest keep their defaults
    bool got = fread(&m, 4, 1, f) == 1;
    const int n = m >> 8 & 0xff;
    got = got && n >= FIRST_COUNT && n <= S_COUNT && m >= magic(n, 1) && m <= magic(n) && fread(t.v, 4, n, f) == size_t(n);
    if (m >= magic(n, 3)) got = got && fread(t.bind, sizeof t.bind, 1, f) == 1;  // an earlier version had its buttons elsewhere: they start afresh
    fclose(f);
    if (!got) return;
    if (m < magic(n, 4)) t.v[S_HDR] = 0;  // 2.3.0 had it on by itself
    for (float x : t.v) if (!(std::isfinite(x) && fabsf(x) < 1000)) return;
    if (m < magic(n, 5)) {  // until 2.4 there were ten colours, in no order
        static constexpr uint8_t NOW[10] = {CYAN, 1, 14, 6, 2, 11, 0, 16, 7, 15};
        const int was = t.i(S_COLOUR);
        t.v[S_COLOUR] = was >= 0 && was < 10 ? NOW[was] : CYAN;
    }
    static const struct { Setting s; int n; } LIMITS[] = {{S_FPS_LIMIT, 9}, {S_RESOLUTION, RESOLUTIONS}, {S_MSAA, 3}, {S_AUTO_GAS, 3}, {S_HELP, 3}, {S_CLASS, 3}, {S_BOT_SKILL, 3},
        {S_MIRROR, 2}, {S_CUP, 4}, {S_TRACK, 16}, {S_BODY, NUM_BODIES}, {S_COLOUR, NUM_COLOURS}, {S_SPLIT, 2}, {S_SPLIT_RACE, 2}, {S_HINTS, 3}, {S_TUBE, 2}, {S_HDR, 3}, {S_SMOOTH, 2}, {S_STEP, 4}, {S_HORNS, 2}};
    for (auto& l : LIMITS) if (t.i(l.s) < 0 || t.i(l.s) >= l.n) return;
    if (n < S_LEVEL) {  // the camera moved back in 2.0: whoever never touched it gets the new one
        static constexpr float WAS[3] = {88, 330, 140};
        for (int k = 0; k < 3; k++) if (t.v[S_FOV + k] == WAS[k]) t.v[S_FOV + k] = v[S_FOV + k];
    }
    for (int k = S_LEVEL; k <= S_LEVEL_LAST; k++) t.v[k] = clampf(t.v[k], -1, 1);
    *this = t;
}

void applyVolumes() {
    auto v = [](Setting s) { return cfg.v[s] / 100; };
    audio::volumes({v(S_VOL_MASTER), v(S_VOL_ENGINE), v(S_VOL_SFX), v(S_VOL_MUSIC)});
}

// Written next to the old file first, so that losing power half way loses nothing
static void write(const char* path, uint32_t m, const void* data, size_t n) {
    if (!path[0]) return;
    char tmp[520];
    snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return;
    bool ok = fwrite(&m, 4, 1, f) == 1 && fwrite(data, n, 1, f) == 1;
    ok &= fclose(f) == 0;
#ifdef _WIN32
    if (ok) remove(path);  // Windows does not rename over a file
#endif
    if (ok) rename(tmp, path); else remove(tmp);
}
void Settings::save() const { write(path, magic(S_COUNT), this, sizeof *this); }

void Records::load(const char* dir) {
    snprintf(recordPath, sizeof recordPath, "%s/records.bin", dir);
    FILE* f = fopen(recordPath, "rb");
    if (!f) return;
    uint32_t m = 0;
    Records t;
    struct { float race[8][3][2], lap[8][3][2]; uint8_t cup[2][3][2]; } old;
    bool got = fread(&m, 4, 1, f) == 1 && m >= OLD_RECORDS && m <= RECORD_MAGIC;
    if (got && m < RECORD_MAGIC) {
        got = fread(&old, sizeof old, 1, f) == 1;
        if (got) { memcpy(t.race, old.race, sizeof old.race); memcpy(t.lap, old.lap, sizeof old.lap); memcpy(t.cup, old.cup, sizeof old.cup); }
    } else got = got && fread(&t, sizeof t, 1, f) == 1;
    if (got) {
        bool ok = true;
        for (auto* a : {&t.race, &t.lap}) for (auto& b : *a) for (auto& c : b) for (float x : c) ok &= std::isfinite(x) && x >= 0 && x < 6000;
        if (m < SMALL_RECORDS) for (auto* a : {&t.race, &t.lap}) for (auto& b : *a) for (auto& c : b) for (float& x : c) x = 0;  // the cups stay
        if (m < RECORD_MAGIC) for (auto* a : {&t.race, &t.lap}) for (auto& b : *a) for (int c = 0; c < 2; c++) for (float& x : b[c]) x = 0;  // the two slower classes used to be faster: nobody could beat those times
        if (ok) *this = t;
    }
    fclose(f);
}
void Records::save() const { write(recordPath, RECORD_MAGIC, this, sizeof *this); }
