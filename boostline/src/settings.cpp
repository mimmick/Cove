#include "settings.h"
#include "audio.h"
#include "bot.h"
#include <cstdio>

Settings cfg;
static char path[512];
constexpr uint32_t magic(int version, int count) { return 0x424c0000 + version + (count << 8) + (A_COUNT << 16); }
constexpr uint32_t MAGIC = magic(3, S_COUNT);  // 3: the default buttons of 1.23
constexpr int FIRST_COUNT = 26;  // settings in 1.3, the first version of this format
// Files from 1.0 to 1.2: no look deadzone, and other defaults for the camera and sticks
constexpr int OLD_COUNT = 25;
constexpr uint32_t OLD_MAGIC = magic(1, OLD_COUNT);

void Settings::defaults() {
    const float d[S_COUNT] = {
        1, 8, PC ? RESOLUTIONS - 2.f : 1, 2, 0, // v-sync on, unlimited, 720p, 4x, no counter
        110, 270, 90, -4, 0.4f, 5, 1, 0,        // camera
        2.1f, 1.79f, 0.09f, 0.23f, 1,           // controls
        80, 60, 100,
        0, 1, 5, 0,
        0.1f,                                   // look stick
        1, 1,                                   // nameplates, unlimited boost in free play
        60, 70,                                 // music, crowd
        0,                                      // two or three views: stacked
        0,                                      // no music during a match
        0,                                      // form
        0, 1, 0,                                // no HDR until it is picked, and as sharp as stays smooth
        1, 0,                                   // goal replays, the first arena
    };
    memcpy(v, d, sizeof v);
    defaultBinds();
}

void Settings::defaultBinds() {
    using namespace key;
    // Columns: gamepad, keyboard, TV remote. Enter does what OK does, and right shift what Play/Pause does, see Pad::read
    const uint16_t d[A_COUNT][BIND_SLOTS] = {
        {axisCode(AX_RT, +1), W, DPAD_UP},      // Throttle
        {axisCode(AX_LT, +1), S, DPAD_DOWN},    // Reverse
        {axisCode(AX_LX, -1), A, DPAD_LEFT},    // Steer left
        {axisCode(AX_LX, +1), D, DPAD_RIGHT},   // Steer right
        {BTN_A, SPACE, DPAD_CENTER},            // Jump
        {BTN_R1, SHIFT_L, MEDIA_PLAY_PAUSE},    // Boost
        {BTN_L1, CTRL_L, CTRL_R},               // Powerslide
        {BTN_L1, CTRL_L, CTRL_R},               // Air roll (hold)
        {BTN_X, Q, 0},                          // Air roll left
        {BTN_B, E, 0},                          // Air roll right
        {axisCode(AX_LY, +1), S, DPAD_DOWN},    // Nose up
        {axisCode(AX_LY, -1), W, DPAD_UP},      // Nose down
        {axisCode(AX_LX, -1), A, DPAD_LEFT},    // Yaw left
        {axisCode(AX_LX, +1), D, DPAD_RIGHT},   // Yaw right
        {BTN_Y, C, MENU},                       // Ball camera
        {BTN_R3, TAB, 0},                       // Look behind
        {axisCode(AX_RX, -1), 0, 0},            // Look left
        {axisCode(AX_RX, +1), 0, 0},            // Look right
        {axisCode(AX_RY, -1), 0, 0},            // Look up
        {axisCode(AX_RY, +1), 0, 0},            // Look down
        {BTN_SELECT, R, 0},                     // Reset ball (free play)
    };
    memcpy(bind, d, sizeof bind);
#if defined(_WIN32) || defined(COVE_STEAMOS)
    // The last column is the right half of a keyboard instead, with the arrow keys
    constexpr uint16_t M = 41;
    const uint16_t arrows[A_COUNT] = {DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT, ENTER, SHIFT_R, CTRL_R, CTRL_R, 0, 0, DPAD_DOWN, DPAD_UP, DPAD_LEFT, DPAD_RIGHT, M};
    for (int a = 0; a < A_COUNT; a++) bind[a][2] = arrows[a];
#endif
}

// Up to 1.22 boost was on B, sliding on X and the air rolls on the shoulder buttons. Whoever still has all of that gets the new buttons
static void newButtons(Settings& t, const Settings& now) {
    using namespace key;
    static const uint16_t old[] = {BTN_A, BTN_B, BTN_X, BTN_X, BTN_L1, BTN_R1};
    bool same = true;
    for (int k = 0; k < 6; k++) same &= t.bind[A_JUMP + k][0] == old[k];
    for (int k = 0; k < 6 && same; k++) t.bind[A_JUMP + k][0] = now.bind[A_JUMP + k][0];
    bool taken = false;
    for (auto& a : t.bind) for (uint16_t b : a) taken |= b == CTRL_R;
    for (int a = A_SLIDE; a <= A_AIRROLL; a++) if (!taken && !t.bind[a][2]) t.bind[a][2] = CTRL_R;
}

void Settings::load(const char* dir) {
    defaults();
    snprintf(path, sizeof path, "%s/settings.bin", dir);
    FILE* f = fopen(path, "rb");
    if (!f) return;
    uint32_t m = 0;
    Settings t;
    bool got = fread(&m, 4, 1, f) == 1;
    if (got && m == OLD_MAGIC) {
        // Values left at the old defaults move to the new ones. Anything the player changed stays.
        got = fread(t.v, 4, OLD_COUNT, f) == OLD_COUNT && fread(t.bind, sizeof t.bind, 1, f) == 1;
        const float old[] = {110, 270, 110, -4, 0.45f, 4, 1.2f, 1, 1, 1, 0.15f, 0.5f};
        for (int k = 0; k < 12; k++) if (fabsf(t.v[S_FOV + k] - old[k]) < 1e-4f) t.v[S_FOV + k] = v[S_FOV + k];
        for (int k = OLD_COUNT; k < S_COUNT; k++) t.v[k] = v[k];
    } else {
        const int n = m >> 8 & 0xff;  // a file from an earlier version has fewer: the rest keep their defaults
        got = got && n >= FIRST_COUNT && n <= S_COUNT && (m == magic(2, n) || m == magic(3, n));
        memcpy(t.v, v, sizeof v);
        got = got && fread(t.v, 4, n, f) == size_t(n) && fread(t.bind, sizeof t.bind, 1, f) == 1;
    }
    if (got) {
        bool ok = true;
        for (float x : t.v) ok &= std::isfinite(x) && fabsf(x) < 1000;
        ok &= t.i(S_FPS_LIMIT) >= 0 && t.i(S_FPS_LIMIT) < 9 && t.i(S_RESOLUTION) >= 0 && t.i(S_RESOLUTION) < RESOLUTIONS &&
              t.i(S_MSAA) >= 0 && t.i(S_MSAA) < 3 && t.i(S_TEAM_SIZE) >= 0 && t.i(S_TEAM_SIZE) < MAX_CARS / 2 &&
              t.i(S_BODY) >= 0 && t.i(S_BODY) < NUM_BODIES && t.i(S_BOT_SKILL) >= 0 && t.i(S_BOT_SKILL) < BOT_SKILLS && t.i(S_SPLIT) >= 0 && t.i(S_SPLIT) < 2 && fabsf(t.v[S_FORM]) <= 1 &&
              t.i(S_HDR) >= 0 && t.i(S_HDR) < 3 && t.i(S_SMOOTH) >= 0 && t.i(S_SMOOTH) < 2 && t.i(S_STEP) >= 0 && t.i(S_STEP) < 4 && t.i(S_REPLAYS) >= 0 && t.i(S_REPLAYS) < 2 && t.i(S_ARENA) >= 0 && t.i(S_ARENA) < ARENAS;
        if (ok && m != magic(3, m >> 8 & 0xff)) newButtons(t, *this);
        if (ok) *this = t;
    }
    fclose(f);
}

void applyVolumes() {
    auto v = [](Setting s) { return cfg.v[s] / 100; };
    audio::volumes({v(S_VOL_MASTER), v(S_VOL_ENGINE), v(S_VOL_SFX), v(S_VOL_MUSIC), v(S_VOL_CROWD)});
}

void Settings::save() const {
    if (!path[0]) return;
    char tmp[520];
    snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return;
    bool ok = fwrite(&MAGIC, 4, 1, f) == 1 && fwrite(this, sizeof *this, 1, f) == 1;
    ok &= fclose(f) == 0;
#ifdef _WIN32
    if (ok) remove(path);  // Windows does not rename over a file
#endif
    if (ok) rename(tmp, path); else remove(tmp);
}
