#pragma once
#include "common.h"

// Every sound is synthesised while it plays. There are no audio files.
enum Sfx : uint8_t { SFX_MOVE, SFX_SELECT, SFX_BACK, SFX_COUNT_LOW, SFX_COUNT_GO, SFX_JUMP, SFX_HIT, SFX_BOUNCE,
                     SFX_PAD, SFX_PAD_BIG, SFX_GOAL, SFX_DEMO, SFX_WHISTLE,
                     SFX_SONIC, SFX_RESET, SFX_WARN, SFX_TOTAL };
namespace audio {
void play(Sfx s, float gain = 1);                       // game thread
void engine(float speed, float throttle, bool boost, bool active);
void volumes(float master, float engine, float sfx);
void render(float* mono, int frames, int rate);         // audio thread
}
