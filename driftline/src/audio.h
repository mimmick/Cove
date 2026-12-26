#pragma once
#include "common.h"

// Every sound is synthesised while it plays. There are no audio files.
enum Sfx : uint8_t { SFX_MOVE, SFX_SELECT, SFX_BACK, SFX_JOIN, SFX_COUNT_LOW, SFX_COUNT_GO, SFX_START,
                     SFX_HOP, SFX_LAND, SFX_HIT, SFX_BUMP, SFX_TIER, SFX_KICK, SFX_DASH, SFX_TRICK, SFX_NOTE1, SFX_NOTE2, SFX_NOTE3, SFX_CHORD, SFX_SONIC, SFX_HOVER,
                     SFX_BOX, SFX_TICK, SFX_GOT, SFX_DISC, SFX_BOUNCE, SFX_SEEKER, SFX_GLITCH, SFX_WALL, SFX_SHIELD, SFX_BLOCK,
                     SFX_SURGE, SFX_EMP, SFX_PURGE, SFX_CLOCK, SFX_UPLINK, SFX_SPIN, SFX_BLAST, SFX_SLAM, SFX_WARN, SFX_DATA, SFX_CHARGE, SFX_COIL,
                     SFX_CLASH, SFX_FALL, SFX_RETURN, SFX_DRAFT, SFX_LAP, SFX_FINAL, SFX_WIN, SFX_LOSE,
                     SFX_TOTAL };
namespace audio {
struct Volumes { float master, engine, sfx, music; };
struct Engine { float speed = 0, throttle = 0, boost = 0, drift = 0, hover = 0; int tier = 0; bool active = false; };  // each 0 to 1
void play(Sfx s, float gain = 1);                // game thread
void engine(const Engine& e);
// What the score does. racing: 0 the calm menu music, 1 the full beat. urgent: 1 on the last lap, faster and a tone up
void score(int key, int progressions, float racing, float urgent, float muffled);
void volumes(const Volumes& v);
void render(float* mono, int frames, int rate);  // audio thread
}
