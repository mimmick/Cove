#pragma once
#include "common.h"

// Every sound is synthesised while it plays. There are no audio files.
enum Sfx : uint8_t { SFX_MOVE, SFX_SELECT, SFX_BACK, SFX_COUNT_LOW, SFX_COUNT_GO, SFX_JUMP, SFX_HIT, SFX_BOUNCE,
                     SFX_PAD, SFX_PAD_BIG, SFX_GOAL, SFX_DEMO, SFX_WHISTLE,
                     SFX_SONIC, SFX_RESET, SFX_WARN, SFX_FLOAT, SFX_LAND, SFX_SLICE, SFX_PINCH,
                     SFX_RED, SFX_PURPLE, SFX_GOLD, SFX_AURA, SFX_CLANG, SFX_BUMPER, SFX_LIFT, SFX_DANGER, SFX_PARRY, SFX_CATCH, SFX_FLING, SFX_BOOMER, SFX_BOOM, SFX_FIZZLE, SFX_TICK,
                     SFX_TARGET1, SFX_TARGET2, SFX_TARGET3, SFX_OVERLOAD, SFX_DOWN, SFX_UP,
                     SFX_CHEER, SFX_OOH, SFX_GASP, SFX_CLAP,  // the crowd: these steer it instead of starting a sound
                     SFX_TOTAL };
namespace audio {
struct Volumes { float master, engine, sfx, music, crowd; };
void play(Sfx s, float gain = 1);                       // game thread
void engine(float speed, float throttle, bool boost, bool active);
void scene(float crowd, float tension, float floating); // how full the stands sound, how tense the music is and whether gravity is off, 0 to 1
void playMusic(bool on);                                   // fades it in or out
void volumes(const Volumes& v);
void render(float* mono, int frames, int rate);         // audio thread
}
