#pragma once
#include "input.h"
#include "platform.h"

enum Setting {
    S_VSYNC, S_FPS_LIMIT, S_RESOLUTION, S_MSAA, S_SHOW_FPS,
    S_FOV, S_CAM_DIST, S_CAM_HEIGHT, S_CAM_ANGLE, S_CAM_STIFF, S_CAM_SWIVEL, S_CAM_TRANSITION, S_CAM_SHAKE,
    S_STEER_SENS, S_AIR_SENS, S_DEADZONE, S_DODGE_DEADZONE, S_REMOTE_ASSIST,
    S_VOL_MASTER, S_VOL_ENGINE, S_VOL_SFX,
    S_TEAM_SIZE, S_BOT_SKILL, S_MATCH_MIN, S_BODY,
    S_LOOK_DEADZONE,
    S_NAMEPLATES, S_FREE_BOOST, S_VOL_MUSIC, S_VOL_CROWD, S_SPLIT, S_MATCH_MUSIC,
    S_FORM,  // not in a menu: how well the player has been doing against the bots, -1 to 1
    S_HDR, S_SMOOTH,
    S_STEP,  // not in a menu: how many steps below the chosen resolution it draws, see governor.h
    S_REPLAYS, S_ARENA,
    // new settings go at the end, so that older files still load
    S_COUNT
};
struct Settings {
    float v[S_COUNT];
    uint16_t bind[A_COUNT][BIND_SLOTS];
    int i(Setting s) const { return int(v[s] + 0.5f); }
    bool on(Setting s) const { return v[s] > 0.5f; }
    void defaults();
    void defaultBinds();
    void load(const char* dir);
    void save() const;
};
extern Settings cfg;
void applyVolumes();

constexpr int ARENAS = 2;
constexpr int FPS_LIMITS[] = {30, 50, 60, 90, 120, 144, 165, 240, 0};  // 0 = unlimited
#if defined(_WIN32) || defined(COVE_STEAMOS)
constexpr int RES_HEIGHTS[] = {540, 720, 900, 1080, 1440, 1 << 20, 800};  // Preserve existing saved indices, including Full.
#else
constexpr int RES_HEIGHTS[] = {540, 720, 900, 1080, 800};
#endif
constexpr int RESOLUTIONS = sizeof RES_HEIGHTS / sizeof *RES_HEIGHTS;
constexpr int MSAA_SAMPLES[] = {0, 2, 4};
