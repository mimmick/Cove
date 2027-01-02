#pragma once
#include "platform.h"
#include "input.h"

enum Setting {
    S_VSYNC, S_FPS_LIMIT, S_RESOLUTION, S_MSAA, S_SHOW_FPS, S_NAMEPLATES,
    S_FOV, S_CAM_DIST, S_CAM_HEIGHT, S_CAM_SHAKE,
    S_STEER_SENS, S_DEADZONE, S_AUTO_GAS, S_HELP,
    S_VOL_MASTER, S_VOL_ENGINE, S_VOL_SFX, S_VOL_MUSIC,
    S_CLASS, S_BOT_SKILL, S_MIRROR, S_CUP, S_TRACK, S_BODY, S_COLOUR,
    S_SPLIT, S_SPLIT_RACE, S_HINTS, S_TUBE,
    S_LEVEL, S_LEVEL_LAST = S_LEVEL + 2,  // how well the player does on each difficulty, see Race::level. In no menu
    S_HDR, S_SMOOTH,
    S_STEP,                               // how many steps below the chosen resolution the picture is, see Governor. In no menu
    S_HORNS,                              // rivals sound their horns and flash their lights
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

// What has been won. By track or cup, then speed class, then 1 for mirrored
struct Records {
    float race[16][3][2] = {}, lap[16][3][2] = {};  // time trials, in seconds. 0: none yet
    uint8_t cup[4][3][2] = {};                    // best place in a Grand Prix, from 1. 0: none yet
    void load(const char* dir);
    void save() const;
};
extern Records records;

constexpr int FPS_LIMITS[] = {30, 50, 60, 90, 120, 144, 165, 240, 0};  // 0 = unlimited
#if defined(_WIN32) || defined(COVE_STEAMOS)
constexpr int RES_HEIGHTS[] = {540, 720, 900, 1080, 1440, 1 << 20, 800};  // Preserve existing saved indices, including Full.
#else
constexpr int RES_HEIGHTS[] = {540, 720, 900, 1080, 800};
#endif
constexpr int RESOLUTIONS = sizeof RES_HEIGHTS / sizeof *RES_HEIGHTS;
constexpr int MSAA_SAMPLES[] = {0, 2, 4};
