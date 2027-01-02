#include "audio.h"
#include "songs.h"
#include <algorithm>
#include <atomic>
#include <initializer_list>

// Two parts. Effects and the engine run at the full rate and go through a light bit crusher.
// The music and the reverb run at half the rate, which halves their cost. Each part makes a short block before the
// next one starts, so that what it works with stays in the processor's registers.
namespace {
// Four at a time, which 32-bit ARM can do as well
typedef uint32_t U4 __attribute__((vector_size(16)));
typedef int32_t I4 __attribute__((vector_size(16)));
typedef float F4 __attribute__((vector_size(16)));
inline float sum(F4 x) { return x[0] + x[1] + x[2] + x[3]; }

struct Cmd { Sfx s; float g; };
Cmd ring[32];
std::atomic<unsigned> wr{0}, rd{0};
std::atomic<float> aSpeed{0}, aThrottle{0}, aBoost{0}, aDrift{0}, aHover{0}, aActive{0}, aRacing{0}, aUrgent{0}, aMuffled{0}, aHeat{0}, aFront{0};
std::atomic<int> aTier{0}, aSong{0};
std::atomic<float> vMaster{.8f}, vEngine{.6f}, vSfx{1}, vMusic{.6f};

float combo[4] = {440, 554, 659, 880};  // the chord that the tricks of this jump climb, in tune with the music
struct Voice { Sfx s; float g, t, ph, lp; bool on; } voice[10];
constexpr float UNIT = 1.f / 2147483648.f;
constexpr int BLOCK = 32;  // samples at half the rate
struct Noise {
    uint32_t x;
    float next() { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return int32_t(x) * UNIT; }
} fizz{1};
float noise() { return fizz.next(); }
// floorf is a call into the maths library on 32-bit ARM, and there are several for every sample
inline float down(float x) { const float i = float(int(x)); return i > x ? i - 1 : i; }
// Parabolic sine, x in turns
float osc(float x) { x -= down(x); x = x * 2 - 1; return -4 * x * (1 - fabsf(x)); }
float saw(float x) { x -= down(x); return x * 2 - 1; }

// One sample of a voice. Returns false when it has finished.
bool run(Voice& v, float dt, float& out) {
    const float t = v.t;
    if (t < 0) { v.t += dt; return true; }  // not yet
    float s = 0, f = 0, len = 0.2f;
    auto fall = [&](float k) { return 1 / (1 + t * k + t * t * k * k); };
    auto low = [&](float x, float a) { return v.lp += (x - v.lp) * a; };
    auto end = [&] { return 1 - t / len; };
    // A bell: one sine bends the phase of another
    auto bell = [&](float ratio, float bend) { return osc(v.ph + osc(v.ph * ratio) * bend * fall(9)); };
    // Notes one after another, each this long. The last one rings on
    auto tune = [&](const float* n, int count, float each) { const int i = int(t / each); f = n[i < count ? i : count - 1]; return t - (i < count ? i : count - 1) * each; };
    switch (v.s) {
    case SFX_MOVE: len = .075f; f = 540 + 420 * fall(35); s = (bell(2.01f, .14f) * .14f + low(noise(), .35f) * .06f) * end() * end(); break;
    case SFX_SELECT: len = .2f; f = t < .05f ? 587 : 880; s = bell(2, .3f) * .27f * end() * end(); break;
    case SFX_BACK: len = .18f; f = t < .05f ? 587 : 392; s = bell(2, .3f) * .25f * end() * end(); break;
    case SFX_JOIN: len = .5f; f = t < .07f ? 440 : t < .14f ? 659 : 880; s = (bell(2, .35f) + low(saw(v.ph * .5f), .12f) * .6f) * .27f * end(); break;
    case SFX_COUNT_LOW: len = .3f; f = 440; s = low(saw(v.ph) + saw(v.ph * 1.006f), .22f) * .24f * end(); break;
    case SFX_COUNT_GO: len = .8f; f = 880; s = low(saw(v.ph) + saw(v.ph * 1.006f) + saw(v.ph * .5f), .1f + .3f * fall(6)) * .24f * end(); break;
    case SFX_START: len = .7f; f = 90 + 700 * t; s = low(saw(v.ph) + noise() * .8f, .1f + .5f * t) * .5f * end(); break;
    case SFX_HOP: len = .12f; f = 170 + 1200 * t; s = osc(v.ph) * .26f * end() + low(noise(), .2f) * .14f * end(); break;
    case SFX_LAND: len = .22f; f = 74 + 90 * fall(30); s = osc(v.ph) * .5f * fall(14) * end() + low(noise(), .25f) * .2f * fall(40); break;
    case SFX_HIT:  // a thump, a click and a short ring
        len = .29f; f = 49 + 140 * fall(28);
        s = osc(v.ph) * .78f * fall(8) * end() + low(noise(), .63f) * .46f * fall(95) + (osc(t * 520) + .4f * osc(t * 887)) * .12f * fall(38) * end();
        break;
    case SFX_BUMP: len = .2f; f = 90 + 160 * fall(30); s = osc(v.ph) * .55f * fall(14) * end() + osc(t * 410) * .1f * fall(30) * end(); break;
    case SFX_TIER: len = .22f; f = t < .05f ? 988 : 1480; s = bell(3, .35f) * .2f * end() * end(); break;
    case SFX_KICK: len = .4f; f = 120 + 520 * t; s = low(noise(), .1f + .5f * t) * .6f * end() * fminf(1, t * 60) + low(saw(v.ph), .2f) * .24f * end(); break;
    case SFX_DASH: { len = .42f; static const float n[3] = {523, 784, 1047}; const float k = tune(n, 3, .05f); s = (bell(2, .3f) * .22f + low(noise(), .3f) * .2f) * end() * (1 - k * .5f); break; }
    case SFX_TRICK: { len = .5f; static const float n[4] = {659, 880, 1109, 1319}; tune(n, 4, .055f); s = bell(2, .4f) * .24f * end() * end(); break; }
    case SFX_NOTE1: case SFX_NOTE2: case SFX_NOTE3:  // they ring on into each other, so that three of them make the chord
        len = 1.3f; f = v.lp; s = (bell(2, .3f) * .2f + osc(v.ph * 2.003f) * .06f * fall(5) + osc(v.ph * .5f) * .05f) * fminf(1, t * 250) * end() * end() * (.45f + .55f * fall(3)); break;
    case SFX_CHORD: return false;  // four of those, see render()
    case SFX_SONIC: len = .6f; f = 60 + 260 * t; s = low(noise(), .06f + .5f * t) * .85f * end() * fminf(1, t * 30) + low(saw(v.ph), .1f) * .3f * end(); break;
    case SFX_HOVER: len = .55f; f = 110 + 420 * smooth(t * 3); s = (osc(v.ph) * .2f + osc(v.ph * 1.5f) * .12f + low(noise(), .1f) * .2f) * end() * fminf(1, t * 25); break;
    case SFX_BOX: len = .4f; f = 1760 - 900 * t; s = (bell(2.76f, .5f) * .2f + low(noise(), .6f) * .3f * fall(30)) * end() * end(); break;
    case SFX_TICK: len = .05f; f = 1175; s = osc(v.ph) * .11f * end(); break;
    case SFX_GOT: { len = .5f; static const float n[3] = {784, 988, 1175}; tune(n, 3, .06f); s = (bell(2, .4f) + osc(v.ph * .5f) * .4f) * .24f * end() * end(); break; }
    case SFX_DISC: len = .45f; f = 1300 - 1500 * t; s = (bell(1.41f, .6f) * .2f + low(noise(), .5f) * .16f) * end() * (.7f + .3f * osc(t * 38)); break;
    case SFX_BOUNCE: len = .25f; f = 1980; s = bell(1.41f, .5f) * .16f * end() * end(); break;
    case SFX_SEEKER: len = .6f; f = 300 + 500 * fall(5); s = low(saw(v.ph) + noise() * .5f, .3f) * .3f * end() * (.6f + .4f * osc(t * 22)); break;
    case SFX_GLITCH: len = .3f; f = 200 + 110 * float(int(t * 40) * 7 % 5); s = (saw(v.ph) > 0 ? .15f : -.15f) * end(); break;
    case SFX_WALL: len = .8f; f = 110 + 330 * smooth(t * 2); s = low(saw(v.ph) + saw(v.ph * 1.007f) + saw(v.ph * 1.5f), .2f) * .2f * end() * fminf(1, t * 30); break;
    case SFX_SHIELD: len = .7f; f = 440 + 440 * smooth(t * 3); s = (osc(v.ph) + osc(v.ph * 1.5f) + osc(v.ph * 2.01f) * .6f) * .1f * end() * fminf(1, t * 20); break;
    case SFX_BLOCK: len = .6f; f = 1319; s = (bell(2.76f, .7f) * .26f + low(noise(), .6f) * .3f * fall(30)) * end(); break;
    case SFX_SURGE: len = .8f; f = 70 + 420 * t; s = low(noise() + saw(v.ph) * .6f, .1f + .5f * t) * .7f * end() * fminf(1, t * 50); break;
    case SFX_EMP: len = 1.6f; f = 34 + 420 * fall(4); s = low(saw(v.ph) + saw(v.ph * 1.01f) + noise() * .9f, .04f + .3f * fall(3)) * .5f * end() + (fabsf(noise()) > .985f ? .3f : 0) * end(); break;
    case SFX_PURGE: len = 1.3f; f = 660 + 220 * (int(t * 7) & 1); s = low(saw(v.ph), .3f) * .16f * end() * fminf(1, t * 20) + osc(t * (60 + 40 * t)) * .25f * end(); break;
    case SFX_CLOCK: { len = 1.f; static const float n[8] = {523, 659, 784, 1047, 1319, 1568, 2093, 2637}; tune(n, 8, .06f); s = (bell(2, .4f) + low(saw(v.ph * .5f), .2f) * .5f) * .22f * end(); break; }
    case SFX_UPLINK: len = 1.4f; f = 60 + 600 * t * t; s = low(saw(v.ph) + saw(v.ph * 1.5f) + noise() * .6f, .05f + .3f * t) * .35f * end() * fminf(1, t * 12) + osc(t * (900 + 900 * t)) * .06f * end(); break;
    case SFX_SPIN: len = .9f; f = 420 - 260 * t + 60 * osc(t * 9); s = low(saw(v.ph) + noise() * .5f, .3f) * .3f * end(); break;
    case SFX_BLAST: len = 1.5f; f = 38 + 90 * fall(7); s = low(noise(), .04f + .3f * fall(5)) * 1.9f * fall(2.6f) * end() + osc(v.ph) * .8f * fall(2.5f) * end(); break;
    case SFX_SLAM: len = .5f; f = 45 + 80 * fall(12); s = osc(v.ph) * .9f * fall(6) * end() + low(noise(), .3f) * .6f * fall(30); break;
    case SFX_WARN: len = .1f; f = 988; s = low(saw(v.ph), .3f) * .2f * end(); break;
    case SFX_DATA: len = .22f; f = t < .045f ? 1319 : 1976; s = (bell(2, .3f) + osc(v.ph * 2) * .25f) * .15f * end() * end(); break;
    case SFX_CHARGE: len = .75f; f = 180 + 900 * t * t; s = (low(saw(v.ph) + saw(v.ph * 1.5f), .25f) * .2f + osc(v.ph * 2) * .08f) * end() * fminf(1, t * 25) * (.7f + .3f * osc(t * (18 + 20 * t))); break;
    case SFX_COIL: len = 1.f; f = 70 + 520 * t; s = (low(saw(v.ph) + saw(v.ph * 1.01f), .12f + .3f * t) * .4f + low(noise(), .1f + .4f * t) * .4f) * end() * fminf(1, t * 20) * (.55f + .45f * osc(t * (14 + 16 * t))); break;
    case SFX_CLASH:  // two blades of light: a crack, then a buzz that spits
        len = .42f; f = 96 + 240 * fall(22);
        s = (low(saw(v.ph) + saw(v.ph * 1.51f) + noise() * 1.2f, .55f) * .34f * (.55f + .45f * osc(t * 47)) * fall(5) + noise() * .4f * fall(60) + (fabsf(noise()) > .93f ? noise() * .4f * fall(6) : 0)) * end();
        break;
    case SFX_FALL: len = 1.1f; f = 700 - 560 * t; s = (osc(v.ph) * .24f + low(noise(), .1f) * .3f) * end(); break;
    case SFX_RETURN: len = .8f; f = 200 + 700 * smooth(t * 2); s = (bell(1.5f, .4f) * .2f + low(noise(), .3f) * .12f) * end() * fminf(1, t * 8); break;
    case SFX_DRAFT: len = .7f; f = 200 + 300 * t; s = low(noise(), .1f + .4f * t) * .7f * end() * fminf(1, t * 10); break;
    case SFX_LAP: { len = .7f; static const float n[3] = {659, 880, 1319}; tune(n, 3, .09f); s = (bell(2, .3f) + low(saw(v.ph * .5f), .15f) * .5f) * .26f * end(); break; }
    case SFX_FINAL: { len = 1.5f; static const float n[8] = {659, 659, 880, 659, 880, 1109, 1319, 1319}; const float k = tune(n, 8, .1f); s = low(saw(v.ph) + saw(v.ph * 1.007f) + saw(v.ph * .5f), .1f + .3f / (1 + k * 8)) * .24f * end(); break; }
    case SFX_WIN: { len = 2.8f; static const float n[7] = {440, 554, 659, 880, 659, 880, 1109}; const float k = tune(n, 7, .13f); s = low(saw(v.ph) + saw(v.ph * 1.007f) + saw(v.ph * .7491f) + saw(v.ph * .5f), .07f + .35f / (1 + k * 6)) * .22f * end(); break; }
    case SFX_LOSE: { len = 1.8f; static const float n[4] = {659, 587, 523, 440}; const float k = tune(n, 4, .17f); s = low(saw(v.ph) + saw(v.ph * 1.007f) + saw(v.ph * .5f), .05f + .2f / (1 + k * 6)) * .24f * end(); break; }
    // Two short toots, and a longer one from somebody who is cross
    case SFX_HONK: len = .34f; f = 392; s = low(saw(v.ph) + saw(v.ph * 1.26f), .3f) * .2f * end() * fminf(1, t * 80) * (t > .12f && t < .17f ? 0.f : 1.f); break;
    case SFX_HONK_MAD: len = .55f; f = 311 - 40 * t; s = low(saw(v.ph) + saw(v.ph * 1.19f), .3f) * .22f * end() * fminf(1, t * 60); break;
    default: return false;
    }
    v.ph += f * dt;
    v.t += dt;
    out += s * v.g;
    return v.t < len;
}

// Slow parts ----------------------------------------------------------------
struct Osc {  // a sawtooth that costs one addition
    uint32_t p = 0, d = 0;
    void hz(float f, float dt) { d = uint32_t(f * dt * 4294967296.f); }
    float next() { p += d; return int32_t(p) * (1.f / 2147483648.f); }
};

// The band: seven players and a machine, all reading from one song of songs.h. A song has parts: it waits on its intro until the
// race starts, goes through verses, choruses, a break and a solo, and jumps to its last chorus for the last lap.
struct Music {
    enum { PAD, KEYS, BASS, HAT, DRUMS, PERC, LEAD, ARP, HITS, LAYERS };
    const Song* song = &SONGS[0];
    int id = 0, next_ = 0;                   // the song that plays, and the one that is wanted
    float race = 0, late = 0, heat = 0, front = 0, fade = 0, muff = 0;
    float gain[LAYERS] = {};
    int where = 0, at = -1;                  // the part, and how many sixteenths into it
    bool go = false, last = false, jumped = false, lift = false;
    float step = 0, half = 1 / 24000.f;

    Osc pad[4], low, arp[2], voice[4], lead[4];
    float notes[4] = {}, root = 0, after = 0;  // the chord, in semitones above the low A
    char type = 'm';
    float p1 = 0, p2 = 0, wob = .06f, wow = 0, slow = 0;
    float bassEnv = 0, bassTo = 55, bassLeft = 0, pop = 0, b1 = 0, b2 = 0;
    float keyEnv = 0, keyFall = .9997f, k1 = 0, swell = 0, trem = 0;
    float kick = 0, kickAt = 0, snare = 0, snareAt = 0, hat = 0, hatFall = .997f, ride = 0, crash = 0, perc = 0, percAt = 0, percHz = 300, h1 = 0, n1 = 0, duck = 0, rise = 0, r1 = 0;
    bool clap = false;
    uint32_t bell1 = 0, bell2 = 0;
    float leadOn = 0, leadEnv = 0, leadLeft = 0, leadHz = 440, leadTo = 440, second = 1, both = 0, bite = 0, l1 = 0, l2 = 0, lb = 0, vib = 0, since = 0;
    float arpEnv = 0, a1 = 0, a2 = 0, hits = 0, hit1 = 0;
    int16_t echo[12000] = {};
    int head = 0, gap = 9000;
    float out1 = 0, cut = 1;

    float hz(float semis) const { return 55 * exp2f((semis + song->key + (lift ? 1 : 0)) / 12); }
    // bars: how long. text: which tune, and which chords. band: the groove of the verse or of the chorus. loud: each layer, in tenths
    enum { VERSE, BUILD, HOOK, BREAK_, SOLO, NONE };
    struct Part { uint8_t bars, text, chords, band; bool thick; uint8_t loud[LAYERS]; };
    enum { P_INTRO, P_START, P_VERSE, P_SOLO = 10, P_ROLL, P_BIG, PARTS };
    const Part& part() const {
        static constexpr Part FORM[PARTS] = {
            {4, NONE, 0, 0, false, {10, 6, 5, 6, 4, 6, 0, 5, 0}},          // before the start
            {4, NONE, 2, 1, false, {5, 10, 10, 10, 10, 10, 0, 7, 10}},     // GO
            {8, VERSE, 0, 0, false, {4, 7, 10, 8, 9, 4, 9, 0, 0}},
            {4, BUILD, 1, 0, false, {8, 7, 9, 8, 9, 8, 9, 7, 0}},
            {8, HOOK, 2, 1, false, {8, 10, 10, 10, 10, 8, 10, 3, 8}},
            {4, NONE, 2, 1, false, {4, 10, 10, 10, 10, 10, 0, 8, 10}},
            {8, VERSE, 0, 0, false, {6, 9, 10, 9, 10, 9, 9, 4, 3}},
            {4, BUILD, 1, 0, true, {9, 8, 9, 9, 9, 9, 9, 8, 0}},
            {8, HOOK, 2, 1, true, {9, 10, 10, 10, 10, 9, 10, 6, 9}},
            {8, BREAK_, 3, 0, false, {10, 6, 8, 4, 8, 4, 9, 3, 0}},        // at half the pace
            {8, SOLO, 0, 1, false, {5, 9, 10, 10, 10, 10, 10, 0, 6}},
            {4, BUILD, 1, 0, true, {8, 6, 5, 7, 9, 5, 9, 10, 0}},          // a roll that gets faster, then nothing at all for a beat
            {16, HOOK, 2, 1, true, {10, 10, 10, 10, 10, 10, 10, 8, 10}}};  // the big one
        return FORM[where];
    }
    // What stands above the root, without the root itself: that is the bass's
    static const int8_t* kind(char q) {
        static constexpr int8_t K[10][4] = {{3, 7, 10, 14}, {4, 7, 11, 14}, {4, 7, 10, 14}, {4, 10, 13, 16}, {5, 10, 14, 21}, {3, 6, 10, 12}, {3, 6, 9, 12}, {3, 7, 9, 14}, {3, 7, 12, 14}, {7, 10, 14, 21}};
        for (int i = 0; i < 10; i++) if ("mM7xshd6no"[i] == q) return K[i];
        return K[0];
    }
    void chord(int bar) {  // the notes stay in the same octave, so that they move by small steps
        const char* c = song->chords[part().chords];
        const int count = part().chords == 1 ? 4 : 8, high = 7 - song->key;
        auto num = [&](int b) { const char d = c[b % count * 2]; return d <= '9' ? d - '0' : d - 'a' + 10; };
        const int r = num(bar), r2 = num(bar + 1), top = 29 - song->key;
        type = c[bar % count * 2 + 1];
        root = float(r > high ? r - 12 : r);
        after = float(r2 > high ? r2 - 12 : r2);
        for (int i = 0; i < 4; i++) {
            int k = r + kind(type)[i];
            while (k < top - 11) k += 12;
            while (k > top) k -= 12;
            notes[i] = float(k);
        }
    }
    bool fits(int k) const {
        if ((k - int(root) + 120) % 12 == 0) return true;
        for (float n : notes) if ((k - int(n) + 120) % 12 == 0) return true;
        return false;
    }
    // A note of the text in semitones above the low A
    int note(char c, int below = 0) const {
        static constexpr int8_t S[7][7] = {{0, 2, 3, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 11}, {0, 1, 4, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11}};
        int d = c <= '7' ? c - '1' : c >= 'a' ? c - 'a' + 7 : c - 'A' + 14, off = 0;
        if (c == 'n') d = 7, off = -1;
        else if (c == 'N') d = 14, off = -1;
        else if (c == 'x') d = 4, off = -1;
        else if (c == 'X') d = 11, off = -1;
        if (below) d -= below, off = 0;
        const int o = (d + 7) / 7 - 1;
        return 24 + o * 12 + S[song->scale][d - o * 7] + off;
    }
    // Root, third, fifth and the root again, going up from about the middle of the keyboard: for the notes of the tricks
    void climb(float* to) const {
        const int r = (int(root) + 24) % 12;
        float third = 3;
        for (float n : notes) if ((int(n) - r + 120) % 12 == 4) third = 4;
        const float up[4] = {0, third, 7, 12};
        for (int i = 0; i < 4; i++) to[i] = hz(36 + r + up[i]);
    }
    void sing(const char* t, int i) {
        const int k = note(t[i]);
        int size = 1;
        while (i + size < 32 && t[i + size] == '-') size++;
        const bool open = i + size < 32 && t[i + size] == '.', rested = leadOn == 0 && since > .2f;
        leadLeft = float(size) + (open ? .5f : -.16f);
        leadTo = hz(float(k));
        int under = note(t[i], 2);  // a voice below it, on a note of the chord if there is one near
        if (!fits(under) && fits(note(t[i], 3))) under = note(t[i], 3);
        second = exp2f(float(under - k) / 12);
        // Up into it from half a step below after a rest, or over from the last one if that is close
        const float from = leadHz / leadTo;
        if (rested && size > 1) leadHz = leadTo * .944f;
        else if (!(song->lead == 2 || song->lead == 3 || song->lead == 6) || rested || from < .8f || from > 1.25f) leadHz = leadTo;
        if (t[i] == 'X' || t[i] == 'x') leadHz = leadTo * .944f;
        leadOn = i % 4 == 0 || size > 1 ? 1 : .84f;
        bite = leadOn; since = 0;
    }
    void sixteenth(float dt) {
        const Song& s = *song;
        const bool menu = id < 2;
        at++;
        if (at >= part().bars * 16) {
            at = 0;
            if (where != P_INTRO || menu) where = where == P_BIG ? last ? P_SOLO : P_VERSE : where + 1;
            if (where == P_BIG || !last) lift = last;
        }
        if (!menu) {  // what the race asks for does not wait for the end of a part
            if (go && where == P_INTRO && at % 4 == 0) { where = P_START; at = 0; }
            if (!go && where != P_INTRO && at % 16 == 0) { where = P_INTRO; at = 0; lift = jumped = false; }
            if (!last) jumped = false;
            else if (!jumped && at % 16 == 0) { jumped = true; if (where != P_BIG && where != P_ROLL) { where = P_ROLL; at = 32; } }
        }
        const Part& p = part();
        const int q = at % 16, i = at % 32, bar = at / 16, left = p.bars * 16 - at;
        const bool slowed = p.text == BREAK_, roll = where == P_ROLL, stop = roll && left <= 4;
        if (q == 0) chord(bar);
        if (at == 0 && where != P_INTRO && !slowed && p.text != BUILD) crash = 1;
        // Bass
        if (const char c = s.walk[p.band][i]; stop) bassLeft = 0;
        else if (slowed || roll) { if (q == 0 || (slowed && q == 10)) { bassTo = hz(root); bassEnv = 1; pop = .3f; bassLeft = q ? 5 : 9; } }
        else if (c != '.' && c != '-') {
            const int up = c == '3' ? type == 'm' || type == 'h' ? 3 : 4 : c == '5' ? type == 'h' ? 6 : 7 : c == '6' ? 9 : c == '7' ? type == 'M' ? 11 : 10 : c == '8' ? 12 : 0;
            bassTo = hz(c == 'n' ? after - 1 : root + float(up));
            bassEnv = q % 4 == 0 ? 1 : .88f; pop = c == '8' ? 1 : .45f;
            int size = 1;
            while (i + size < 32 && s.walk[p.band][i + size] == '-') size++;
            bassLeft = float(size) + (s.walk[p.band][(i + size) % 32] == '.' ? .35f : -.12f);
        }
        // Drums
        const Groove& g = GROOVES[s.groove[p.band]];
        auto strike = [&](const char* t) { const char c = t[t[16] ? i : q]; return c == 'x' || c == 'O' ? 1.f : c == 'o' ? .38f : 0.f; };
        float k = strike(g.kick), n = strike(g.snare), h = strike(g.hat), o = strike(g.perc);
        const bool ring = g.hat[q] == 'O';
        percHz = 230 + 85 * float((q * 5 + bar) % 4);
        if (where == P_INTRO) { k = q % 4 == 0; n = 0; }
        else if (slowed) { k = q == 0 || (q == 10 && bar & 1); n = q == 8; h = q % 4 == 0 ? .6f : 0; if (left <= 8) n = .5f; }
        else if (roll) {
            const int every = bar == 0 ? 4 : bar == 1 ? 2 : 1;
            k = q % 4 == 0; n = at % every == 0 ? .35f + .65f * float(at) / 64 : 0;
        } else if (left <= (p.text == BUILD ? 8 : 6) && p.bars > 4 - (p.text == BUILD)) {  // a fill, down over the toms
            n = left & 1 ? .5f : 1; k = left % 4 == 0; o = left <= 4; percHz = 130 + 45 * float(left);
        }
        if (stop) k = n = h = o = 0;
        if (k > 0) { kick = k; kickAt = 0; duck = k; }
        if (n > 0) { snare = n; snareAt = 0; clap = p.band == 1 && s.kit > 0 && n == 1; }
        if (h > 0) { hat = h; hatFall = ring ? .9994f : .9972f; }
        if (s.kit == 0 ? q % 4 == 0 : p.band == 1 && s.kit == 3 && q % 4 == 0) ride = .8f;
        if (o > 0) { perc = o; percAt = 0; }
        // Keys: the chord by its rhythm
        const char c = stop ? '.' : slowed || where == P_INTRO ? q == 0 ? 'X' : '.' : s.comp[p.band][i];
        if (c == 'x' || c == 'X') { keyEnv = 1; swell = 0; keyFall = c == 'X' ? .9999f : s.keys == 2 || s.keys == 0 ? .99975f : .9994f; }
        if (q == 0 && bar % 4 == 0) hits = 1;
        else if (p.band && c == 'X') hits = 1;
        else if (heat > .5f && q % 8 == 6) hits = .8f;
        // The machine in the back: sixteenths up and down the chord
        static constexpr uint8_t SHAPE[4][8] = {{0, 1, 2, 3, 2, 1, 2, 3}, {3, 9, 1, 3, 9, 1, 3, 2}, {0, 2, 9, 3, 0, 3, 9, 2}, {2, 9, 3, 9, 1, 2, 9, 3}};  // 9 rests
        if (const int m = SHAPE[id & 3][at & 7]; m < 9 && !stop) {
            const float f = hz(notes[m] + 12);
            arp[0].hz(f, dt); arp[1].hz(f * 1.006f, dt);
            arpEnv = at % 4 ? .75f : 1;
        }
        // Lead
        if (p.text != NONE && !stop) {
            const char *const *const lines[5] = {s.verse, s.build, s.hook, s.bridge, s.solo};
            const int line = at / 32 % (p.text == BUILD ? 2 : 4);
            const char* t = lines[p.text][line];
            if (!t) t = lines[p.text][line - 2];
            if (t[i] != '.' && t[i] != '-') sing(t, i);
        }
        both = p.thick || song->lead == 4 ? 1 : 0;
    }
    void tune(float dt, float racing, float muffled, float urgent, float hot, float ahead) {  // every 32 samples
        const float d = dt * 32;
        const Song& s = *song;
        go = racing > .5f; last = urgent > .5f;
        race += (racing - race) * d * 6;
        late += (urgent - late) * d * 2;
        heat += (hot - heat) * d * (hot > heat ? 5 : .8f);
        front += (ahead - front) * d * .7f;
        muff += (muffled - muff) * d * (muffled > muff ? .9f : 4);
        half = dt;
        if (id != next_) {  // out with the old song, then in with the new
            if ((fade -= d * 4) <= 0) { fade = 0; id = next_; song = &SONGS[id]; at = -1; where = 0; lift = jumped = false; step = .99f; leadOn = leadEnv = crash = 0; }
        } else fade = fminf(1, fade + d * 3);
        // The first of each pair of notes takes longer than the second: that is the swing
        const float w = s.swing * .01f;
        const int q = at < 0 ? 3 : at % 4;
        const float size = s.by == 8 ? (q < 2 ? w : 1 - w) * 2 : (q & 1 ? 1 - w : w) * 2;
        const float bpm = s.bpm * (1 + .05f * late), by = d * bpm / 15 / size;
        step += by;
        if ((leadLeft -= by) <= 0) leadOn = 0;
        bassLeft -= by;
        if (step >= 1) { step -= 1; sixteenth(dt); }

        const Part& p = part();
        const bool menu = id < 2, roll = where == P_ROLL;
        for (int k = 0; k < LAYERS; k++) {
            float g = p.loud[k] * .1f;
            if (menu && (k == DRUMS || k == HITS || k == LEAD)) g *= .8f;
            if (k == ARP || k == HITS) g = fminf(1, g + heat * .5f);
            if (k == PERC) g = fminf(1, g + front * .3f);
            gain[k] += (g - gain[k]) * d * (where == P_INTRO ? 3 : 14);
        }
        // Air that rises into the next chorus
        const float to_go = float(p.bars * 16 - at) / 64;
        rise = p.text == BUILD ? (1 - to_go) * (roll ? 1 : .5f) : 0;
        if (roll && to_go < .07f) rise = 0;
        slow += d * .19f; if (slow > 64) slow -= 64;
        wow += d * .8f; if (wow > 64) wow -= 64;
        vib += d * 5.6f; if (vib > 64) vib -= 64;
        trem = .8f + .2f * osc(vib * (s.keys == 1 ? 1.f : .8f));
        const float k = 4294967296.f * dt;
        auto to = [&](Osc& o, float f, float g) { o.d += int32_t(int32_t(uint32_t(f * k) - o.d) * g); };
        for (int n = 0; n < 4; n++) { const float f = hz(notes[n]); to(pad[n], f * (n & 1 ? .5015f : 1.003f), .3f); to(voice[n], f, 1); }
        to(low, bassTo, s.bass == 0 ? .6f : .4f);
        since += d;
        leadHz += (leadTo - leadHz) * fminf(1, d * (s.lead == 2 ? 22.f : 38.f));
        const float v = leadHz * (1 + (s.lead == 2 ? .011f : s.lead == 5 ? 0 : .007f) * osc(vib) * clampf(since * 4 - .8f, 0, 1));
        // What the voices of the lead add to the note itself, and the second voice
        static constexpr float WITH[7][2] = {{1.0075f, .5f}, {1.004f, .5f}, {2, 3}, {1.006f, .5f}, {1.005f, .9955f}, {3.5f, 2}, {1.004f, .5f}};
        to(lead[0], v, 1); to(lead[1], v * WITH[s.lead][0], 1); to(lead[2], v * WITH[s.lead][1], 1); to(lead[3], v * second, 1);
        wob = .05f + .02f * osc(slow * .5f) + .05f * heat + .12f * rise;
        cut = (1 - .86f * muff) * (where == P_INTRO ? .45f : roll ? clampf(1.15f - to_go, .35f, 1) : 1);
        // What has died away goes to a clean zero: numbers too small for their format cost some processors many times more
        for (float* e : {&bassEnv, &pop, &keyEnv, &swell, &kick, &snare, &hat, &ride, &crash, &perc, &duck, &r1, &leadEnv, &bite, &arpEnv, &hits, &h1, &k1, &l1, &l2, &lb, &b1, &b2, &a1, &a2, &hit1}) if (fabsf(*e) < 1e-6f) *e = 0;
        gap = int(3 * 15 / bpm / dt);
        if (gap > 11999) gap = 11999;
    }
    static float sine(uint32_t p) { const float s = int32_t(p) * (1.f / 2147483648.f); return s * (1 - fabsf(s)) * 4; }
    static uint32_t bent(float x) { return uint32_t(int32_t(x * 1073741824.f)); }  // a quarter turn for 1, at most 2
    static F4 saws(U4 p) { return __builtin_convertvector((I4)p, F4) * UNIT; }
    static F4 sines(U4 p) { const F4 s = saws(p); return s * (1 - (F4)((U4)s & 0x7fffffffu)) * 4; }
    static U4 bents(F4 x) { return (U4)__builtin_convertvector(x * 1073741824.f, I4); }
    static float grit(float x) { return x / (1 + fabsf(x)); }
    // Adds up what a part plays. dry is heard as it is, and send goes into the echo
    struct Bus { float dry[BLOCK], send[BLOCK]; };
    template <class F> void keys(Bus& bus, int count, F tone) {  // tone: four strings, how hard the key was hit, and that with its swell
        const float rise = song->keys == 4 ? .0035f : .02f, fall = keyFall, loud = LOUD_KEYS[song->keys] * gain[KEYS];
        U4 p = {voice[0].p, voice[1].p, voice[2].p, voice[3].p};
        const U4 d = {voice[0].d, voice[1].d, voice[2].d, voice[3].d};
        float env = keyEnv, sw = swell;
        for (int k = 0; k < count; k++) {
            env *= fall;
            if (env <= .002f) continue;
            sw += (1 - sw) * rise;
            p += d;
            const float x = tone(p, env, env * sw) * loud;
            bus.dry[k] += x; bus.send[k] += x * .35f;
        }
        for (int i = 0; i < 4; i++) voice[i].p = p[i];
        keyEnv = env; swell = sw;
    }
    template <class F> void melody(Bus& bus, int count, float up, float fall, F tone) {  // tone: four oscillators, a sample's number, how hard the note was hit, and the filter to set
        const float on = leadOn, down = since > .02f && leadLeft < -.3f ? .0012f : .005f, loud = LOUD_LEAD[song->lead] * gain[LEAD];
        U4 p = {lead[0].p, lead[1].p, lead[2].p, lead[3].p};
        const U4 d = {lead[0].d, lead[1].d, lead[2].d, lead[3].d};
        float env = leadEnv, hit = bite, f1 = l1, f2 = l2;
        for (int k = 0; k < count; k++) {
            env += (on - env) * (on > env ? up : down);
            hit *= fall;
            if (env <= .002f) continue;
            p += d;
            float open;
            const float x = tone(p, k, hit, open);
            f1 += (x - f1) * open;
            f2 += (f1 - f2) * fminf(1, open * 1.6f);
            const float y = grit((f2 + (f1 - f2) * .5f) * 1.4f) * env * (.72f + .4f * hit) * loud;
            bus.dry[k] += y; bus.send[k] += y * .4f;
        }
        for (int i = 0; i < 4; i++) lead[i].p = p[i];
        leadEnv = env; bite = hit; l1 = f1; l2 = f2;
    }
    static constexpr float LOUD_KEYS[5] = {.25f, .26f, .22f, .31f, .26f}, LOUD_LEAD[7] = {.28f, .3f, .27f, .28f, .25f, .2f, .43f};
    Noise air{7};
    void play(float* out, int count) {
        const Song& s = *song;
        Bus bus = {};
        float *const dry = bus.dry, *const send = bus.send, hiss[BLOCK], soft[BLOCK];
        {
            Noise a = air; float l = n1;
            for (int k = 0; k < count; k++) { const float n = a.next(); l += (n - l) * .55f; soft[k] = l; hiss[k] = n - l; }
            air = a; n1 = l;
        }
        {  // A warm chord of old oscillators
            U4 p = {pad[0].p, pad[1].p, pad[2].p, pad[3].p};
            const U4 d = {pad[0].d, pad[1].d, pad[2].d, pad[3].d};
            const F4 share = {1, 1.3f, 1, 1.3f};
            float x = p1, y = p2; const float w = wob, w2 = wob * 1.6f, g = gain[PAD];
            for (int k = 0; k < count; k++) {
                p += d;
                x += (sum(saws(p) * share) - x) * w;
                y += (x - y) * w2;
                dry[k] += y * .07f * g;
            }
            // The accents below hear these four as well
            if (hits > .01f && gain[HITS] > .01f) {
                float h = hits, z = hit1; const float g2 = gain[HITS];
                Osc e = pad[0], f = pad[1], i = pad[2];
                for (int k = 0; k < count; k++) {
                    h *= .99962f;
                    e.p += e.d; f.p += f.d; i.p += i.d;
                    z += (e.p * (UNIT * .5f) + i.p * (UNIT * .5f) - 1 + (f.p * (UNIT * .5f) - .5f) * 2 - z) * (.05f + .4f * h * h);
                    accent[k] = z * h * .26f * g2;
                }
                hits = h; hit1 = z; accents = true;
            } else { for (int k = 0; k < count; k++) hits *= .99962f; accents = false; }
            for (int i = 0; i < 4; i++) pad[i].p = p[i];
            p1 = x; p2 = y;
        }
        if (keyEnv * keyFall > .002f) switch (s.keys) {
            case 0: { const float t = trem; keys(bus, count, [t](U4 p, float e, float g) { const float m = .12f + .55f * e * e; const float x = sum(sines(p + bents(sines(p) * m))); return grit(x * .5f * g) * 1.5f * t; }); break; }  // an electric piano
            case 1: { const float t = trem; keys(bus, count, [t](U4 p, float, float g) { const float x = sum(sines(p) * .7f + sines(p * 2) * .4f + sines(p * 3) * .3f); return grit(x * .6f) * fminf(1, g * 3) * t * .8f; }); break; }  // an organ
            case 2: { const float t = trem; keys(bus, count, [t](U4 p, float e, float g) { const float x = sum(sines(p) + sines(p * 4) * (.3f * e * e)); return x * .55f * g * t; }); break; }  // a vibraphone
            case 3: { float f = k1; keys(bus, count, [&f](U4 p, float e, float g) { const float x = sum(saws(p)); f += (x - f) * (.05f + .5f * e * e); return grit(f * g) * .9f; }); k1 = f; break; }  // plucked, with a bite
            default: { float f = k1; keys(bus, count, [&f](U4 p, float, float g) { const float x = sum(saws(p)); f += (x - f) * (.03f + .32f * g); return grit(f * 1.2f * g); }); k1 = f; break; }  // brass
        } else for (int k = 0; k < count; k++) keyEnv *= keyFall;
        {  // Bass, and the kick that ducks it all
            const float fall = bassLeft <= 0 ? .9975f : s.bass ? .99988f : .99982f, loud = (s.bass ? .155f : .22f) * gain[BASS], dg = gain[DRUMS];
            const int kind = s.bass;
            uint32_t p = low.p; const uint32_t d = low.d;
            float e = bassEnv, f = b1, l = b2, u = duck, z = pop;
            for (int k = 0; k < count; k++) {
                e *= fall; z *= .9994f; p += d;
                const float body = sine(p);
                float x;
                if (kind == 0) x = body + sine(p * 2 + bent(body * .5f)) * .45f * e + sine(p * 3) * .2f * e * e;
                else if (kind == 1) {  // made of rubber
                    f += (int32_t(p) * UNIT - f) * (.03f + .1f * e * e + .4f * z);
                    x = body * .7f + grit(f * 2);
                } else {  // it growls
                    f += (int32_t(p) * UNIT + (p * 2 > 0x90000000u ? .6f : -.6f) - f) * (.05f + .14f * e * e + .35f * z);
                    x = body * .6f + grit(f * 3.2f);
                }
                l += (x * fminf(1, e * 1.5f) - l) * .4f;
                u *= .9996f;
                dry[k] = (dry[k] * (1 - .6f * u * dg)) + l * loud * (1 - .35f * u * dg);
            }
            low.p = p; bassEnv = e; b1 = f; b2 = l; duck = u; pop = z;
        }
        // Drums
        const float dg = gain[DRUMS], dt = half;
        {
            float e = kick, t = kickAt;
            // How low a kick ends, how far it falls, how long it lasts and how hard it clicks; then the note, the noise and the length of the snare
            struct Kit { float low, drop, fall, click, note, air, ring; };
            static constexpr Kit KITS[4] = {{52, 1.1f, .9997f, .1f, 190, .28f, .99945f}, {47, 1.9f, .99972f, .2f, 175, .34f, .9995f}, {42, 2.6f, .99976f, .32f, 150, .42f, .9996f}, {50, 1.7f, .99965f, .24f, 205, .38f, .9994f}};
            const Kit kit = KITS[s.kit];
            for (int k = 0; k < count; k++) { e *= kit.fall; t += dt; if (e > .003f) dry[k] += (osc(t * kit.low + kit.drop * (1 - 1 / (1 + t * 42))) * e * .46f + hiss[k] * e * kit.click / (1 + t * 900)) * dg; }
            kick = e; kickAt = t;
            e = snare; t = snareAt;
            for (int k = 0; k < count; k++) {
                e *= kit.ring; t += dt;
                if (e > .003f) {
                    float x = (hiss[k] * kit.air + soft[k] * .07f) * e * e + osc(t * kit.note + .6f / (1 + t * 60)) * .2f * e * e * e;
                    if (clap && t < .034f) x += (hiss[k] + soft[k] * .6f) * .4f * (1 - (t * 88 - float(int(t * 88))));  // three hands, not quite together
                    x *= dg; dry[k] += x; send[k] += x * .12f;
                }
            }
            snare = e; snareAt = t;
        }
        {
            float e = hat, r = ride, l = h1, c = crash, up = r1; const float fall = hatFall, g = gain[HAT];
            uint32_t a = bell1, b = bell2;  // two clangs for the cymbal
            for (int k = 0; k < count; k++) {
                e *= fall; r *= .99982f; c *= .99993f; up += (soft[k] - up) * (.05f + .8f * rise); a += 1057000000u; b += 1416000000u;
                const float x = hiss[k] * e * .27f + (float(int32_t(a ^ b) >> 30) + hiss[k]) * r * r * .036f + hiss[k] * c * c * .3f;
                l += (x - l) * .7f;
                dry[k] += (x + (x - l) * .5f) * g + up * rise * rise * .2f;
            }
            hat = e; ride = r; h1 = l; crash = c; r1 = up; bell1 = a; bell2 = b;
        }
        {
            float e = perc, t = percAt; const float f = percHz, g = gain[PERC];
            for (int k = 0; k < count; k++) {
                e *= .9991f; t += dt;
                if (e > .003f) { const float x = (osc(t * f * (1 + .25f / (1 + t * 90))) * .27f + hiss[k] * .11f) * e * e * g; dry[k] += x; send[k] += x * .5f; }
            }
            perc = e; percAt = t;
        }
        // The machine
        if (gain[ARP] > .01f) {
            Osc a = arp[0], b = arp[1];
            float e = arpEnv, f = a1, l = a2; const float g = gain[ARP], bite = .2f + .25f * heat;
            for (int k = 0; k < count; k++) {
                e *= .99955f;
                const float open = .04f + bite * e * e;
                f += (a.next() + b.next() - f) * open;
                l += (f - l) * open * 1.4f;
                const float x = l * e * .13f * g;
                dry[k] += x; send[k] += x * .7f;
            }
            arp[0] = a; arp[1] = b; arpEnv = e; a1 = f; a2 = l;
        } else for (int k = 0; k < count; k++) arpEnv *= .99955f;
        if (accents) for (int k = 0; k < count; k++) { dry[k] += accent[k]; send[k] += accent[k] * .6f; }
        // Lead
        if (leadEnv > .002f || leadOn > 0) {
            const float h = both, hot = .06f * heat;
            switch (s.lead) {
            case 0: { const F4 m = {.8f, .7f, .5f, .75f * h}; melody(bus, count, .02f, .99985f, [=](U4 p, int, float hit, float& open) { open = .1f + hot + .34f * hit * hit; return sum(saws(p) * m) * 1.15f; }); break; }  // a wall of synthesisers
            case 1: { const float m = .6f * h; float f = lb; melody(bus, count, .008f, .9998f, [=, &f](U4 p, int k, float hit, float& open) {  // a trumpet with its mute in
                open = .3f + .2f * hit; const F4 w = saws(p); const float x = (w[0] > .5f ? 1.2f : -.4f) + w[1] * .5f + w[3] * m + hiss[k] * .15f; f += (x - f) * .1f; return (x - f) * 1.2f; }); lb = f; break; }
            case 2: { const F4 m = {1.15f, .32f, .12f, .7f * h}; melody(bus, count, .004f, .9998f, [=](U4 p, int k, float hit, float& open) { open = .8f; return sum(sines(p) * m) + soft[k] * (.1f + .5f * hit * hit); }); break; }  // something that whistles
            case 3: { const F4 m = {1, .9f, .8f, .8f * h}; melody(bus, count, .025f, .99982f, [=](U4 p, int, float hit, float& open) { open = .16f + hot + .4f * hit * hit; return grit(sum(saws(p) * m) * 2.6f) * 1.2f; }); break; }  // a guitar, or a synthesiser that thinks it is one
            case 4: { const F4 m = {.9f, .8f, .7f, .8f * h}; melody(bus, count, .01f, .9997f, [=](U4 p, int, float hit, float& open) { open = .07f + hot + .4f * (1 - hit) * hit + .1f * hit; return sum(saws(p) * m) * 1.1f; }); break; }  // four horns
            case 6: { const F4 m = {.55f, .4f, .4f, .4f * h}, body = {.7f, 0, .45f, .4f * h}; melody(bus, count, .03f, .99975f, [=](U4 p, int, float hit, float& open) {  // a warm string: only the pick is bright
                open = .06f + hot + .42f * hit * hit * hit; return grit(sum(saws(p) * m + sines(p) * body) * .8f) * 1.5f; }); break; }
            default: { const float m = .7f * h; melody(bus, count, .05f, .99987f, [=](U4 p, int, float hit, float& open) {  // bells
                open = .4f; const F4 w = sines(p); const uint32_t b = bent(w[1] * .55f * hit * hit); return (sine(p[0] + b) * 1.3f + w[2] * .35f * hit + sine(p[3] + b) * m) * (.25f + hit); }); break; }
            }
        } else for (int k = 0; k < count; k++) leadEnv += (leadOn - leadEnv) * .0009f;
        // Echo, three sixteenths later
        {
            int h = head, back = head - gap; if (back < 0) back += 12000;
            float o = out1; const float c = cut, loud = .85f * fade;
            for (int k = 0; k < count; k++) {
                const float e = echo[back] * (1 / 32768.f);
                echo[h] = int16_t(clampf(send[k] * 2 + e * .42f, -1, 1) * 32767);
                if (++h == 12000) h = 0;
                if (++back == 12000) back = 0;
                const float x = clampf((dry[k] + e * .3f) * 1.25f, -3, 3), y = x * x;
                o += (x * (27 + y) / (27 + 9 * y) * loud - o) * c;  // tape
                out[k] = o;
            }
            head = h; out1 = o;
        }
    }
    float accent[BLOCK]; bool accents = false;
} music;

// A hall: four combs that lose their treble, then two all-pass filters
struct Hall {
    static constexpr int C[4] = {971, 1049, 1129, 1201}, A[2] = {302, 240};
    float comb[4][1201], all[2][302], lp[4];
    int ci[4], ai[2];
    void play(const float* in, float* out, int count) {  // no more than the shortest of them holds
        F4 l = {lp[0], lp[1], lp[2], lp[3]};
        for (int k = 0; k < count;) {
            int len = count - k;  // until the first of them starts over
            for (int i = 0; i < 4; i++) len = std::min(len, C[i] - ci[i]);
            float *const a = comb[0] + ci[0], *const b = comb[1] + ci[1], *const c = comb[2] + ci[2], *const d = comb[3] + ci[3];
            for (int n = 0; n < len; n++) {
                const F4 was = {a[n], b[n], c[n], d[n]};
                l += (was - l) * .55f;
                const F4 now = in[k + n] + l * .8f;
                a[n] = now[0]; b[n] = now[1]; c[n] = now[2]; d[n] = now[3];
                out[k + n] = sum(was);
            }
            for (int i = 0; i < 4; i++) if ((ci[i] += len) == C[i]) ci[i] = 0;
            k += len;
        }
        for (int i = 0; i < 4; i++) lp[i] = l[i];
        for (int i = 0; i < 2; i++) {
            float* const line = all[i]; int at = ai[i]; const float g = i ? 1 : .25f;
            for (int k = 0; k < count; k++) {
                const float was = line[at], y = out[k] * g, d = y + was * .5f;
                line[at] = d;
                out[k] = was - y * .5f;
                if (++at == A[i]) at = 0;
            }
            ai[i] = at;
        }
        for (int k = 0; k < count; k++) out[k] += 1e-9f;
    }
} hall;

// A hum that climbs with speed, with a beat between two saws, and what the tyres and the hover field do
struct Motor {
    float ph = 0, sp = 0, th = 0, bo = 0, ac = 0, dr = 0, ho = 0, lp1 = 0, lp2 = 0, blp = 0, dl = 0, dph = 0, hph = 0, exhaust = 0;
    struct Want { float speed, throttle, boost, drift, hover, active, squeal; };
    static void play(Motor& in, float* out, int count, const Want& w, float vol, float dt) {
        Motor m = in;  // a copy that nobody else can see stays in registers
        for (int i = 0; i < count; i++) {
            m.ac += (w.active - m.ac) * .0005f;
            if (m.ac <= .001f || vol <= 0) continue;
            m.sp += (w.speed - m.sp) * .0004f; m.th += (w.throttle - m.th) * .0008f; m.bo += (w.boost - m.bo) * .002f; m.dr += (w.drift - m.dr) * .002f; m.ho += (w.hover - m.ho) * .001f;
            m.ph += (39 + 165 * m.sp + 22 * m.th) * dt;
            if (m.ph > 200) m.ph -= 200;
            m.lp1 += (saw(m.ph) + saw(m.ph * 1.01f) * .7f + saw(m.ph * 1.5f) * .5f - m.lp1) * (.03f + .07f * m.th + .06f * m.sp);
            m.lp2 += (m.lp1 - m.lp2) * .2f;
            float x = m.lp2 * (.13f + .13f * m.th) * (1 - .5f * m.ho) + osc(m.ph * .5f) * .05f;
            const float no = noise();
            m.exhaust += (no-m.exhaust)*.085f;
            x += m.exhaust*(.025f+.075f*m.th)*(.5f+.5f*fabsf(osc(m.ph*.5f)));
            if (m.bo > .01f) { m.blp += (no + saw(m.ph * 3) * .25f - m.blp) * .16f; x += m.blp * .45f * m.bo; }
            if (m.dr > .01f) {  // tyres, sparks and a tone that climbs with the drift
                m.dph += w.squeal * (1 + .03f * no) * dt; if (m.dph > 100) m.dph -= 100;
                m.dl += (no - m.dl) * .45f;
                x += ((no - m.dl) * .1f + osc(m.dph) * .035f) * m.dr;
            }
            if (m.ho > .01f) {  // the hover field
                m.hph += (150 + 60 * m.sp) * dt; if (m.hph > 100) m.hph -= 100;
                x += (osc(m.hph) + osc(m.hph * 1.503f) * .7f + osc(m.hph * 2.01f) * .4f) * .07f * m.ho * (.8f + .2f * osc(m.hph * .06f));
            }
            out[i] += x * m.ac * vol;
        }
        in = m;
    }
} motor;

// What carries over from block to block
struct {
    float tune, held, send, wet0, wet1, crowdSlow, crowdFast, crowdGain;
    uint32_t crowdSeed=987654321u;
    int hold, left;
    bool second;  // the next sample is the second of a pair
} mix;
}  // namespace

void audio::play(Sfx s, float g) {
    unsigned w = wr.load(std::memory_order_relaxed);
    if (g < .02f || w - rd.load(std::memory_order_acquire) >= 32) return;
    ring[w & 31] = {s, g};
    wr.store(w + 1, std::memory_order_release);
}
void audio::engine(const Engine& e) {
    aSpeed = e.speed; aThrottle = e.throttle; aBoost = e.boost; aDrift = e.drift; aHover = e.hover; aTier = e.tier; aActive = e.active;
}
void audio::score(const Score& c) { aSong = c.song; aRacing = c.racing; aUrgent = c.urgent; aMuffled = c.muffled; aHeat = c.heat; aFront = c.front; }
void audio::volumes(const Volumes& v) { vMaster = v.master; vEngine = v.engine; vSfx = v.sfx; vMusic = v.music; }

void audio::render(float* out, int n, int rate) {
    unsigned r = rd.load(std::memory_order_relaxed), w = wr.load(std::memory_order_acquire);
    for (; r != w; r++) {
        const Cmd c = ring[r & 31];
        auto start = [&](Sfx s, float g, float wait, float hz) {
            Voice* v = &voice[0];  // take a free voice, or the oldest
            for (Voice& o : voice) { if (!o.on) { v = &o; break; } if (o.t > v->t) v = &o; }
            *v = {s, g, -wait, 0, hz, true};
        };
        if (c.s == SFX_NOTE1 || (c.s == SFX_CHORD && !music.go)) music.climb(combo);
        if (c.s == SFX_CHORD) for (int i = 0; i < 4; i++) start(SFX_NOTE1, c.g * .75f, i * .035f, combo[i]);
        else start(c.s, c.g, 0, c.s >= SFX_NOTE1 && c.s <= SFX_NOTE3 ? combo[c.s - SFX_NOTE1] : 0);
    }
    rd.store(r, std::memory_order_release);

    const float dt = 1.f / rate;
    const Motor::Want want = {aSpeed, aThrottle, aBoost, aDrift, aHover, aActive, 620.f + 190 * aTier};
    const float m = vMaster * .8f, ve = vEngine, vs = vSfx, vm = vMusic, racing = aRacing, urgent = aUrgent, muffled = aMuffled, heat = aHeat, front = aFront;
    music.next_ = aSong;
    const int crush = rate > 32000 ? 3 : 2;  // samples per step
    while (n > 0) {
        if (!mix.second && !mix.left) { mix.left = BLOCK; music.tune(dt * 2, racing, muffled, urgent, heat, front); }
        const int first = mix.second, len = std::min(n, mix.left * 2 + first), slow = (len - first + 1) / 2;
        float s[BLOCK * 2 + 1] = {}, band[BLOCK] = {}, in[BLOCK], wet[BLOCK];
        for (Voice& o : voice) {
            if (!o.on) continue;
            Voice v = o;
            for (int i = 0; i < len && v.on; i++) v.on = run(v, dt, s[i]);
            o = v;
        }
        // At half the rate: the music, and the hall that hears it and the effects
        if (first) mix.send += s[0] * vs * .5f;
        for (int j = 0; j < slow; j++) {
            const int i = first + j * 2;
            in[j] = mix.send + s[i] * vs * .5f;
            mix.send = i + 1 < len ? s[i + 1] * vs * .5f : 0;
        }
        if (slow && (mix.tune > .001f || vm > 0)) {
            music.play(band, slow);
            for (int j = 0; j < slow; j++) { mix.tune += (vm - mix.tune) * .0002f; band[j] *= mix.tune; }  // about a quarter of a second
        }
        for (int j = 0; j < slow; j++) {
            // A diffuse race-side audience: cheap half-rate filtered noise with
            // a slow reaction to racing intensity, completely silent outside races.
            mix.crowdGain += (racing*(.032f+.035f*urgent+.025f*heat)*vs-mix.crowdGain)*.00035f;
            if (mix.crowdGain > .0001f) {
                mix.crowdSeed ^= mix.crowdSeed << 13; mix.crowdSeed ^= mix.crowdSeed >> 17; mix.crowdSeed ^= mix.crowdSeed << 5;
                float z = float(int32_t(mix.crowdSeed)) / 2147483648.f;
                mix.crowdFast += (z-mix.crowdFast)*.13f;
                mix.crowdSlow += (z-mix.crowdSlow)*.009f;
                const float crowd=(mix.crowdFast-mix.crowdSlow)*mix.crowdGain*3;
                band[j] += crowd;
            }
            in[j] = in[j] * .55f + band[j] * .22f;
        }
        hall.play(in, wet, slow);
        for (int i = 0; i < len; i++) s[i] *= vs;
        Motor::play(motor, s, len, want, ve, dt);
        for (int i = 0; i < len; i++) {
            if (++mix.hold >= crush) { mix.hold = 0; mix.held = down(s[i] * 72 + .5f) * (1 / 72.f); }  // fewer steps in time and in level
            s[i] += (mix.held - s[i]) * .16f;
        }
        if (first) s[0] += mix.wet1;
        for (int j = 0; j < slow; j++) {
            const int i = first + j * 2;
            mix.wet0 = mix.wet1;
            mix.wet1 = band[j] + wet[j] * .75f;
            s[i] += (mix.wet0 + mix.wet1) * .5f;
            if (i + 1 < len) s[i + 1] += mix.wet1;
        }
        for (int i = 0; i < len; i++) { const float x = s[i] * m; out[i] = x / (1 + fabsf(x) * .35f); }  // soft limit
        mix.left -= slow;
        mix.second = (first + len) & 1;
        out += len; n -= len;
    }
}
