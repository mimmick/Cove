#include "settings.h"
#include "audio.h"
#include <cstdio>
#include <initializer_list>

Settings cfg;
Records records;
static char path[512], recordPath[512];
constexpr uint32_t magic(int count, int version = 2) { return 0x444c0000 + version + (count << 8); }  // 2: the buttons of 1.1
constexpr uint32_t RECORD_MAGIC = 0x444c5203, OLD_RECORDS = 0x444c5201;  // from 1.0 up to this one: their times were set on other tracks
constexpr int FIRST_COUNT = 27;  // settings in 1.0

void Settings::defaults() {
    const float d[S_COUNT] = {
        1, 8, 1, 2, 0, 1,        // v-sync on, unlimited, 720p, 4x, no counter, nameplates
        88, 330, 140, 1,         // camera
        1, .12f, 1, 1,           // sticks. Automatic throttle and steering help for the TV remote only
        80, 55, 100, 65,
        1, 1, 0, 0, 0, 6, 0,     // the second speed class, with the first light cycle
        0, 0,
    };
    memcpy(v, d, sizeof v);
    defaultBinds();
}

void Settings::defaultBinds() {
    using namespace key;
    // Columns: gamepad, gamepad again, keyboard, TV remote
    const uint16_t d[A_COUNT][BIND_SLOTS] = {
        {BTN_A, 0, W, 0},                            // Accelerate
        {BTN_B, 0, S, DPAD_DOWN},                    // Brake, reverse
        {axisCode(AX_LX, -1), 0, A, DPAD_LEFT},      // Steer left
        {axisCode(AX_LX, +1), 0, D, DPAD_RIGHT},     // Steer right
        {BTN_R1, axisCode(AX_RT, +1), SPACE, MEDIA_PLAY_PAUSE},  // Hop, drift, trick
        {BTN_X, 0, SHIFT_L, DPAD_UP},                // Boost, hover
        {BTN_L1, axisCode(AX_LT, +1), E, DPAD_CENTER},  // Item
        {BTN_Y, BTN_R3, Q, MENU},                    // Look behind
        {axisCode(AX_LY, +1), 0, S, DPAD_DOWN},      // Nose up
        {axisCode(AX_LY, -1), 0, 0, 0},              // Nose down
    };
    memcpy(bind, d, sizeof bind);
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
    got = got && n >= FIRST_COUNT && n <= S_COUNT && (m == magic(n) || m == magic(n, 1)) && fread(t.v, 4, n, f) == size_t(n) && fread(t.bind, sizeof t.bind, 1, f) == 1;
    fclose(f);
    if (!got) return;
    for (float x : t.v) if (!(std::isfinite(x) && fabsf(x) < 1000)) return;
    static const struct { Setting s; int n; } LIMITS[] = {{S_FPS_LIMIT, 9}, {S_RESOLUTION, 4}, {S_MSAA, 3}, {S_AUTO_GAS, 3}, {S_HELP, 3}, {S_CLASS, 3}, {S_BOT_SKILL, 3},
        {S_MIRROR, 2}, {S_CUP, 2}, {S_TRACK, 8}, {S_BODY, NUM_BODIES}, {S_COLOUR, 10}, {S_SPLIT, 2}, {S_SPLIT_RACE, 2}};
    for (auto& l : LIMITS) if (t.i(l.s) < 0 || t.i(l.s) >= l.n) return;
    if (m == magic(n, 1)) memcpy(t.bind, bind, sizeof bind);  // 1.0 had its buttons elsewhere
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
    if (ok) rename(tmp, path); else remove(tmp);
}
void Settings::save() const { write(path, magic(S_COUNT), this, sizeof *this); }

void Records::load(const char* dir) {
    snprintf(recordPath, sizeof recordPath, "%s/records.bin", dir);
    FILE* f = fopen(recordPath, "rb");
    if (!f) return;
    uint32_t m = 0;
    Records t;
    if (fread(&m, 4, 1, f) == 1 && m >= OLD_RECORDS && m <= RECORD_MAGIC && fread(&t, sizeof t, 1, f) == 1) {
        bool ok = true;
        for (auto* a : {&t.race, &t.lap}) for (auto& b : *a) for (auto& c : b) for (float x : c) ok &= std::isfinite(x) && x >= 0 && x < 6000;
        if (m != RECORD_MAGIC) for (auto* a : {&t.race, &t.lap}) for (auto& b : *a) for (auto& c : b) for (float& x : c) x = 0;  // the cups stay
        if (ok) *this = t;
    }
    fclose(f);
}
void Records::save() const { write(recordPath, RECORD_MAGIC, this, sizeof *this); }
