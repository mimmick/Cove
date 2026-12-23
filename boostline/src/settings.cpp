#include "settings.h"
#include <cstdio>

Settings cfg;
static char path[512];
constexpr uint32_t MAGIC = 0x424c0002 + (S_COUNT << 8) + (A_COUNT << 16);
// Files from 1.0 to 1.2: no look deadzone, and other defaults for the camera and sticks
constexpr int OLD_COUNT = 25;
constexpr uint32_t OLD_MAGIC = 0x424c0001 + (OLD_COUNT << 8) + (A_COUNT << 16);

void Settings::defaults() {
    const float d[S_COUNT] = {
        1, 8, 1, 2, 0,                          // v-sync on, unlimited, 720p, 4x, no counter
        110, 270, 90, -4, 0.4f, 5, 1, 0,        // camera
        2.1f, 1.79f, 0.09f, 0.23f, 1,           // controls
        80, 60, 100,
        0, 1, 5, 0,
        0.1f,                                   // look stick
    };
    memcpy(v, d, sizeof v);
    defaultBinds();
}

void Settings::defaultBinds() {
    using namespace key;
    // Columns: gamepad, keyboard, TV remote
    const uint16_t d[A_COUNT][BIND_SLOTS] = {
        {axisCode(AX_RT, +1), W, DPAD_UP},      // Throttle
        {axisCode(AX_LT, +1), S, DPAD_DOWN},    // Reverse
        {axisCode(AX_LX, -1), A, DPAD_LEFT},    // Steer left
        {axisCode(AX_LX, +1), D, DPAD_RIGHT},   // Steer right
        {BTN_A, SPACE, DPAD_CENTER},            // Jump
        {BTN_B, SHIFT_L, MEDIA_PLAY_PAUSE},     // Boost
        {BTN_X, CTRL_L, 0},                     // Powerslide
        {BTN_X, CTRL_L, 0},                     // Air roll (hold)
        {BTN_L1, Q, 0},                         // Air roll left
        {BTN_R1, E, 0},                         // Air roll right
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
    } else got = got && m == MAGIC && fread(&t, sizeof t, 1, f) == 1;
    if (got) {
        bool ok = true;
        for (float x : t.v) ok &= std::isfinite(x) && fabsf(x) < 1000;
        ok &= t.i(S_FPS_LIMIT) >= 0 && t.i(S_FPS_LIMIT) < 9 && t.i(S_RESOLUTION) >= 0 && t.i(S_RESOLUTION) < 4 &&
              t.i(S_MSAA) >= 0 && t.i(S_MSAA) < 3 && t.i(S_TEAM_SIZE) >= 0 && t.i(S_TEAM_SIZE) < 3 &&
              t.i(S_BODY) >= 0 && t.i(S_BODY) < 3 && t.i(S_BOT_SKILL) >= 0 && t.i(S_BOT_SKILL) < 3;
        if (ok) *this = t;
    }
    fclose(f);
}

void Settings::save() const {
    if (!path[0]) return;
    char tmp[520];
    snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return;
    bool ok = fwrite(&MAGIC, 4, 1, f) == 1 && fwrite(this, sizeof *this, 1, f) == 1;
    ok &= fclose(f) == 0;
    if (ok) rename(tmp, path); else remove(tmp);
}
