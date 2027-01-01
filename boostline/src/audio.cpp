#include "audio.h"
#include <atomic>

// Two parts. Effects and the engine run at the full rate and go through a light bit crusher.
// The music, the crowd and the reverb run at half the rate, which halves their cost. Each part
// makes a short block before the next one starts, so that what it works with stays in registers.
namespace {
struct Cmd { Sfx s; float g, pan, dull; };
Cmd ring[32];
std::atomic<unsigned> wr{0}, rd{0};
std::atomic<float> aSpeed{0}, aThrottle{0}, aBoost{0}, aActive{0}, aCrowd{0}, aTension{0}, aFloat{0};
std::atomic<float> aFar[MAX_CARS][6];  // the engines of the others, as in audio::Far
std::atomic<bool> aMusic{true};
std::atomic<float> vMaster{.8f}, vEngine{.6f}, vSfx{1}, vMusic{.6f}, vCrowd{.7f};

struct Voice { Sfx s; float g, t, ph, lp; bool on; float side, open, l; } voice[14];
// How a sound that comes from pan is shared out, with the same power everywhere. The left ear hears mid + side, the right one mid - side
void share(float pan, float& mid, float& side) {
    const float a = (pan + 1) * float(M_PI) / 4, l = cosf(a), r = sinf(a);
    mid = (l + r) * .7071f;
    side = (l - r) * .7071f;
}
typedef uint32_t U4 __attribute__((vector_size(16)));
typedef int32_t I4 __attribute__((vector_size(16)));
typedef float F4 __attribute__((vector_size(16)));
constexpr float UNIT = 1.f / 2147483648.f;
constexpr int BLOCK = 32;  // samples at half the rate

struct Noise {  // everything that hisses has its own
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
    float s = 0, f = 0, len = 0.2f;
    auto fall = [&](float k) { return 1 / (1 + t * k + t * t * k * k); };
    auto low = [&](float x, float a) { return v.lp += (x - v.lp) * a; };
    auto end = [&] { return 1 - t / len; };
    // A bell: one sine bends the phase of another
    auto bell = [&](float ratio, float bend) { return osc(v.ph + osc(v.ph * ratio) * bend * fall(9)); };
    switch (v.s) {
    case SFX_MOVE: len = .075f; f = 540 + 420 * fall(35); s = (bell(2.01f, .14f) * .14f + low(noise(), .35f) * .06f) * end() * end(); break;
    case SFX_SELECT: len = .2f; f = t < .05f ? 587 : 880; s = bell(2, .3f) * .27f * end() * end(); break;
    case SFX_BACK: len = .18f; f = t < .05f ? 587 : 392; s = bell(2, .3f) * .25f * end() * end(); break;
    case SFX_COUNT_LOW: len = .24f; f = 440; s = low(saw(v.ph) + saw(v.ph * 1.006f), .22f) * .2f * end(); break;
    case SFX_COUNT_GO: len = .6f; f = 880; s = low(saw(v.ph) + saw(v.ph * 1.006f) + saw(v.ph * .5f), .1f + .3f * fall(6)) * .2f * end(); break;
    case SFX_JUMP: len = .15f; f = 150 + 1300 * t; s = osc(v.ph) * .36f * end() + low(noise(), .2f) * .22f * end(); break;
    case SFX_HIT:  // a thump, a click and a short ring
        len = .29f; f = 49 + 140 * fall(28);
        s = osc(v.ph) * .78f * fall(8) * end() + low(noise(), .63f) * .46f * fall(95) + (osc(t * 520) + .4f * osc(t * 887)) * .12f * fall(38) * end();
        break;
    case SFX_BOUNCE: len = .22f; f = 74 + 90 * fall(30); s = osc(v.ph) * .55f * fall(14) * end() + low(noise(), .25f) * .12f * fall(60); break;
    case SFX_PAD: len = .16f; f = 1175; s = bell(1.5f, .25f) * .15f * end() * end(); break;
    case SFX_PAD_BIG: len = .5f; f = t < .07f ? 440 : t < .14f ? 659 : 880; s = (bell(2, .35f) + low(saw(v.ph * .5f), .12f) * .6f) * .27f * end(); break;
    case SFX_GOAL: {  // a deep boom under three rising stabs and a held chord
        len = 2.6f;
        static const float notes[4] = {220, 262, 330, 440};
        f = notes[t < .54f ? int(t / .18f) : 3];
        const float k = t < .54f ? fmodf(t, .18f) : t - .54f, open = .06f + .3f / (1 + k * 5);
        const float chord = t < .54f ? saw(v.ph) + saw(v.ph * 1.007f) : saw(v.ph) + saw(v.ph * 1.007f) + saw(v.ph * .5946f) + saw(v.ph * .7491f) + saw(v.ph * .4985f);
        s = low(chord + noise() * 2.4f * fall(6), open) * .26f * end() + osc(t * (38 + 30 * fall(4))) * .75f * fall(2.2f) * end();
        break;
    }
    case SFX_DEMO: len = .9f; f = 42 + 90 * fall(9); s = low(noise(), .05f + .2f * fall(6)) * 1.7f * fall(4) * end() + osc(v.ph) * .65f * fall(4) * end(); break;
    case SFX_WHISTLE: len = 1.1f; f = 220; s = low(saw(v.ph) + saw(v.ph * 1.008f) + saw(v.ph * 1.498f), .2f) * .24f * fminf(1, (len - t) * 5) * fminf(1, t * 60); break;
    case SFX_SONIC: len = .6f; f = 60 + 260 * t; s = low(noise(), .06f + .5f * t) * .85f * end() * fminf(1, t * 30) + low(saw(v.ph), .1f) * .3f * end(); break;
    case SFX_RESET: len = .5f; f = t < .06f ? 659 : t < .12f ? 988 : 1319; s = bell(2, .4f) * .27f * end() * end(); break;
    case SFX_WARN: len = .7f; f = t < .2f ? 440 : 587; s = low(saw(v.ph) + saw(v.ph * 1.007f), .16f) * .27f * end(); break;
    case SFX_FLOAT: {  // the power goes: everything falls, and a shimmer rises out of it
        len = 2.6f;
        f = 34 + 260 * fall(2.4f);
        const float up = fminf(1, t * 1.2f);
        s = low(saw(v.ph) + saw(v.ph * 1.01f) + noise() * .8f, .03f + .2f * fall(2)) * .42f * end() + osc(t * (900 + 340 * t) + osc(t * 6) * .6f) * .05f * up * end() + osc(t * (1350 + 510 * t)) * .035f * up * end();
        break;
    }
    case SFX_LAND: len = .9f; f = 50 + 330 * t * t; s = low(saw(v.ph) + saw(v.ph * 1.5f), .05f + .2f * t) * .3f * end() * fminf(1, t * 20) + osc(t * 52) * .7f * fall(7) * end(); break;
    case SFX_SLICE: {  // a blade leaving its sheath, heard through a cheap converter: few samples a second, few steps
        len = .42f;
        const float q = down(t * 11000) / 11000, n = noise(), air = n - low(n, .35f);
        const float ring = osc(q * (2300 + 2100 * q) + osc(q * 1730) * .35f) + osc(q * (3650 + 2600 * q)) * .7f;
        s = (air * .13f * fall(9) + ring * .055f * end()) * fminf(1, t * 45) * end();
        s = down(s * 90 + .5f) / 90;
        break;
    }
    case SFX_PINCH:  // squeezed, then let go: a whip crack that dives into a deep, buzzing boom
        len = .75f; f = 46 + 900 * fall(26);
        s = osc(v.ph) * .75f * fall(5) * end() + low(saw(v.ph * 1.5f) + noise() * .8f, .06f + .5f * fall(14)) * .5f * fall(7) * end() + osc(t * (1900 - 900 * t)) * .1f * fall(12) * end();
        break;
    // The coloured hits, on top of the thump of the ball
    case SFX_RED:  // a fiery swipe downwards
        len = .34f; f = 190 + 620 * fall(13);
        s = low(saw(v.ph) + saw(v.ph * 1.02f) + noise() * .7f, .08f + .5f * fall(9)) * .42f * end() * end();
        break;
    case SFX_PURPLE:  // a bubble of a note that bends up, with a wobble
        len = .42f; f = 220 + 900 * t + 30 * osc(t * 22);
        s = (osc(v.ph + osc(v.ph * .5f) * .5f) * .34f + osc(v.ph * 2.01f) * .1f) * fminf(1, t * 90) * end();
        break;
    case SFX_GOLD: {  // a handful of coins: four quick bells climbing a chord
        len = .75f;
        static const float notes[4] = {1047, 1319, 1568, 2093};
        const int n = t < .15f ? int(t / .05f) : 3;
        const float k = t < .15f ? fmodf(t, .05f) : t - .15f;
        f = notes[n];
        s = osc(v.ph + osc(v.ph * 3.01f) * .35f / (1 + k * 14)) * .24f * end() * end() + osc(t * 3135) * .06f * end();
        break;
    }
    case SFX_AURA:  // the power of a flip reset lets go: a ringing sweep
        len = .5f; f = 330 + 1300 * t * t * 4;
        s = (bell(1.5f, .4f) * .22f + low(noise(), .3f) * .12f) * end();
        break;
    case SFX_CLANG: {  // the crossbar: a strike on steel wakes a horn the size of a building. It swells, growls, sags and is torn off
        len = 2.9f;
        const float swell = fminf(1, t * 7) * (.55f + .45f * fminf(1, t * 1.6f)), away = clampf((len - t) * .9f, 0, 1);
        f = 55 * (1 + .07f * fall(9) - .1f * fmaxf(0, t - 1.5f) * fmaxf(0, t - 1.5f));
        const float growl = 1 + .3f * osc(t * 23 + .4f * osc(t * 5));
        float x = saw(v.ph) + saw(v.ph * 1.009f) + saw(v.ph * 2.004f) * .8f + saw(v.ph * 2.985f) * .6f + saw(v.ph * .5f) * .7f;
        x = low(x * growl, .035f + .2f * swell * away * away) * 1.7f;
        x = x / (1 + fabsf(x));  // driven until it tears
        s = x * .6f * swell * away * away + osc(v.ph * .5f) * .35f * swell * away;
        s += (osc(t * 407) * .24f * fall(3) + osc(t * 1122) * .18f * fall(6) + osc(t * 2199) * .1f * fall(12)) + noise() * .22f * fall(70);
        break;
    }
    case SFX_FLIP: len = .26f; f = 300 - 500 * t; s = low(noise(), .1f + .25f * osc(t * 1.9f)) * .5f * fminf(1, t * 40) * end() + osc(v.ph) * .1f * end(); break;
    case SFX_SHATTER: {  // light that breaks: bits of glass at random pitches, falling, through a cheap converter
        len = .7f;
        const int bit = int(t * 38);
        f = 900 + 420 * ((bit * 7) % 5) - 700 * t;
        s = osc(v.ph + osc(v.ph * 2.76f) * .3f) * .24f * (1 - (t * 38 - bit)) * end() + low(noise(), .5f) * .3f * fall(12);
        s = down(s * 40 + .5f) / 40;
        break;
    }
    case SFX_BUMPER:  // the solenoid's thump, then the bell and a spring
        len = .55f; f = 70 + 240 * fall(30);
        s = osc(v.ph) * .8f * fall(12) * end() + low(noise(), .5f) * .35f * fall(80) +
            (osc(t * 1245 + osc(t * 2490) * .25f * fall(8)) * .26f + osc(t * 1870) * .12f) * fall(5) * end() + osc(t * (520 + 90 * osc(t * 28))) * .13f * fall(7) * end();
        break;
    case SFX_DANGER: {  // the ball has turned dangerous: a two-tone alarm over a roar
        len = 1.1f;
        const float hi = fmodf(t, .22f) < .11f ? 1 : .75f;
        f = 740 * hi;
        s = (osc(v.ph) + osc(v.ph * 2.01f) * .5f) * .24f * fall(1.6f) * end() + low(noise(), .12f) * .8f * fall(3) * end() + osc(t * (90 - 40 * t)) * .5f * fall(4);
        break;
    }
    case SFX_PARRY:  // steel on steel, then a clear bell a fifth apart
        len = .9f; f = 1320;
        s = (osc(v.ph) * .28f + osc(v.ph * 1.5f) * .22f + osc(v.ph * 2.76f) * .14f * fall(9)) * fall(4) * end() + low(noise(), .8f) * .5f * fall(60);
        break;
    case SFX_CATCH:  // the goalkeeper has the ball: a soft slap, then a shimmer of three rising notes
        len = .8f; f = 660 * (t < .09f ? 1 : t < .18f ? 1.25f : 1.5f);
        s = (osc(v.ph) * .26f + osc(v.ph * 2.003f) * .12f) * fall(3.6f) * end() + osc(t * 130) * .6f * fall(22) + low(noise(), .4f) * .3f * fall(50);
        break;
    case SFX_FLING:  // and throws it: a whip of air with a falling tone under it
        len = .6f; f = 240 + 700 * fall(9);
        s = osc(v.ph) * .4f * fall(6) * end() + low(noise(), .35f) * .6f * fall(9) * end();
        break;
    case SFX_LIFT:  // a floor bumper: a rising whoop with an airy tail
        len = .8f; f = 180 + 900 * (1 - fall(3.2f));
        s = (osc(v.ph) * .3f + osc(v.ph * 1.5f) * .14f) * fall(3.5f) * end() + low(noise(), .25f) * .22f * fall(4) * end();
        break;
    case SFX_BOOMER: {  // picked up: the charge climbs in steps, over a growl
        len = .95f;
        const float q = down(t * 14) / 14;
        f = 82 + 330 * q;
        s = low(saw(v.ph) + saw(v.ph * 1.012f) + saw(v.ph * .5f), .07f + .3f * t) * .34f * fminf(1, t * 25) * fminf(1, (len - t) * 7) + osc(t * (41 + 20 * t)) * .4f * end();
        break;
    }
    case SFX_BOOM:  // and let loose: a cannon
        len = 1.3f; f = 34 + 170 * fall(11);
        s = osc(v.ph) * 1.05f * fall(2.6f) * end() + low(noise(), .04f + .5f * fall(12)) * 1.3f * fall(4) * end() + low(saw(t * 70), .3f) * .2f * fall(6);
        break;
    case SFX_FIZZLE: len = .5f; f = 300 * fall(5) + 40; s = low(saw(v.ph) + noise() * .8f, .15f) * .22f * end() * end(); break;
    case SFX_TICK: len = .07f; f = 1480; s = low(osc(v.ph) > 0 ? 1.f : -1.f, .5f) * .13f * end(); break;
    case SFX_TARGET1: case SFX_TARGET2: case SFX_TARGET3: {  // one note higher for each target of the three
        static const float notes[3] = {784, 988, 1175};
        len = .6f; f = notes[v.s - SFX_TARGET1] * (t < .07f ? 1 : 1.5f);
        s = (bell(2, .4f) * .26f + low(osc(v.ph) > 0 ? 1.f : -1.f, .3f) * .07f) * end() * end();
        break;
    }
    case SFX_OVERLOAD:  // a siren over an engine that runs away
        len = 1.7f; f = 330 + 190 * osc(t * 3.2f);
        s = low(saw(v.ph) + saw(v.ph * 1.01f) * .8f, .2f) * .22f * fminf(1, (len - t) * 4) + low(saw(t * (60 + 160 * t)) + noise() * .5f, .12f) * .28f * fminf(1, t * 6) * end();
        break;
    case SFX_DOWN: len = 1.1f; f = 24 + 420 * fall(4.5f); s = low(saw(v.ph) + saw(v.ph * .502f) + noise() * .25f, .05f + .3f * fall(5)) * .42f * end(); break;
    case SFX_UP: {  // the propulsion starts again: three beeps, then a hum that catches
        len = .8f; f = t < .36f ? 523 + 131 * int(t / .12f) : 90 + 260 * (t - .36f);
        s = t < .36f ? osc(v.ph) * .2f * (fmodf(t, .12f) < .07f ? 1.f : 0.f) : low(saw(v.ph) + saw(v.ph * 1.5f), .16f) * .3f * fminf(1, (t - .36f) * 12) * end();
        break;
    }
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
    float next() { p += d; return int32_t(p) * UNIT; }
};
struct Band {  // a band-pass filter: k is 2 sin(pi f / rate)
    float l = 0, b = 0;
    float next(float x, float k, float damp) { l += k * b; b += k * (x - l - damp * b); return b; }
};

// The score. Every layer comes and goes on its own, section by section, so that it keeps
// changing: a slow pad, an arpeggio with an echo, an airy lead, a pulsing bass and a soft tick.
int16_t echo[12000];
struct Music {
    static constexpr float BPM = 100;
    Osc pad[4], low[2], arp[2], lead[3];
    float gain[5] = {}, want[5] = {};       // PAD, ARP, LEAD, BASS, TICK
    float step = 0, wob = 0, tense = 0, drift = 0;
    int at = -1;                             // sixteenths since the start
    uint32_t dice = 5;
    float l1 = 0, l2 = 0, a1 = 0, a2 = 0, arpEnv = 0, bassEnv = 0, b1 = 0, tickEnv = 0, leadEnv = 0, leadTo = 0, leadHz = 440, leadNow = 440, vib = 0, air = 0, out1 = 0, out2 = 0, cut = 1;
    int leadLeft = 0, tone = 2;
    int head = 0, gap = 10800;
    Band breath;
    Noise hush{77};

    static float hz(float semis) { return 55 * exp2f(semis / 12); }
    int roll(int n) { dice = dice * 1664525 + 1013904223; return int(dice >> 16) % n; }
    // Three progressions of four chords, in semitones above a low A
    const int8_t* chord() const {
        static const int8_t C[3][4][4] = {{{0, 7, 15, 19}, {-4, 8, 15, 20}, {3, 10, 15, 22}, {-2, 5, 14, 17}},
                                          {{0, 7, 15, 19}, {1, 8, 17, 20}, {-4, 8, 15, 20}, {-5, 7, 14, 23}},
                                          {{5, 12, 20, 24}, {0, 7, 15, 19}, {-4, 8, 15, 20}, {-5, 7, 14, 17}}};
        const int c = (at < 0 ? 0 : at) / 32;  // two bars each
        return C[c / 8 % 3][c % 4];
    }
    void sixteenth(float dt) {
        at++;
        const int section = at / 128, i = at % 32;
        const int8_t* c = chord();
        if (at % 128 == 0) {
            static const uint8_t PLAN[8] = {0b00011, 0b00111, 0b01011, 0b11111, 0b00101, 0b01110, 0b11011, 0b01111};  // which layers play
            for (int k = 0; k < 5; k++) want[k] = PLAN[section & 7] >> k & 1;
        }
        // The arpeggio walks the chord in one of four shapes, now and then an octave up
        static const uint8_t SHAPE[4][8] = {{0, 1, 2, 3, 2, 1, 2, 3}, {3, 2, 1, 3, 2, 1, 3, 2}, {0, 2, 1, 3, 0, 3, 1, 2}, {2, 9, 3, 9, 1, 2, 9, 3}};  // 9 rests
        const int shape = (section + i / 16 * (section & 1)) & 3, n = SHAPE[shape][at & 7];
        if (n < 9) {
            const float f = hz(c[n] + 24 + (n < 2 ? 12 : 0) + (roll(7) == 0 ? 12 : 0));
            arp[0].hz(f, dt); arp[1].hz(f * 1.006f, dt);
            arpEnv = at % 4 ? .75f : 1;
        }
        if (at % 2 == 0) bassEnv = 1;
        if (at % 4 == 2) tickEnv = 1;
        // The lead: long notes from the chord, moving by small steps, with gaps to breathe
        if (--leadLeft <= 0) {
            leadLeft = 6 + 2 * roll(6);
            leadTo = roll(4) ? 1.f : 0.f;
            tone = tone + roll(3) - 1;
            tone = tone < 0 ? 1 : tone > 4 ? 3 : tone;
            leadHz = hz(c[tone & 3] + (tone > 3 ? 48 : 36));
        } else if (leadLeft == 2) leadTo = 0;
    }
    void tune(float dt, float tension, float floating) {  // every block
        const float d = dt * BLOCK;
        tense += (tension - tense) * d * .7f;
        drift += (floating - drift) * d * (floating > drift ? .9f : 4);
        step += d * BPM / 15;
        if (step >= 1) { step -= 1; sixteenth(dt); }
        const float need[5] = {1, tense * 1.3f, drift, tense * 1.5f, tense};  // the last seconds bring in the pulse
        const float spare[5] = {1, 1 - drift, 1, 1 - drift, 1 - drift};       // and floating leaves only pad and lead
        for (int k = 0; k < 5; k++) gain[k] += (fminf(fmaxf(want[k], need[k]), 1) * spare[k] - gain[k]) * d * .8f;
        const int8_t* c = chord();
        vib += d * 5;
        const float bend = 1 - .055f * drift * (1 + .3f * osc(vib * .04f)), slow = osc(vib * .0375f), glide = 1 / 12.f;
        auto to = [&](Osc& o, float f) { o.d += int32_t(int32_t(uint32_t(f * bend * dt * 4294967296.f) - o.d) * glide); };
        to(low[0], hz(c[0])); to(low[1], hz(c[0]) * 2.006f);
        to(pad[0], hz(c[1])); to(pad[1], hz(c[2]) * (1 + .002f * slow)); to(pad[2], hz(c[2]) * 1.006f); to(pad[3], hz(c[3]) * (1 - .002f * slow));
        leadNow += (leadHz - leadNow) * d * 14;
        leadEnv += (leadTo - leadEnv) * d * (leadTo > leadEnv ? 2.6f : 1.5f);
        const float v = leadNow * (1 + .004f * osc(vib) * leadEnv);
        to(lead[0], v); to(lead[1], v * 1.005f); to(lead[2], v * .5f);
        air = fminf(2 * float(M_PI) * v * dt, .9f);
        wob = .058f + .028f * slow + .03f * tense;
        cut = 1 - .86f * drift;
        gap = int(3 * 15 / BPM / dt);
        if (gap > 11999) gap = 11999;
    }
    static float soft(float saw) { return saw * (1 - fabsf(saw)) * 4; }  // a sine-like wave from a saw
    void block(float* out, int n) {
        // A layer that cannot be heard costs nothing
        const bool bass = gain[3] > .001f, arps = gain[1] > .001f, sings = gain[2] > .001f, ticks = gain[4] > .001f;
        float send[BLOCK] = {};
        for (int i = 0; i < n; i++) {  // pad and drone
            const float deep = low[0].next() * .7f + low[1].next();
            l1 += ((deep * .9f + (pad[0].next() * 1.4f + pad[1].next() + pad[2].next() + pad[3].next()) * .42f) - l1) * wob;
            l2 += (l1 - l2) * (wob * 2);
            out[i] = l2 * .21f * gain[0];
            if (!bass) continue;
            bassEnv *= .99976f;  // the drone again, plucked in eighths
            b1 += (deep - b1) * (.02f + .10f * bassEnv * bassEnv);
            out[i] += b1 * bassEnv * .13f * gain[3];
        }
        if (arps) for (int i = 0; i < n; i++) {
            arpEnv *= .99965f;
            const float open = .03f + .26f * arpEnv * arpEnv;
            a1 += (arp[0].next() + arp[1].next() - a1) * open;
            a2 += (a1 - a2) * (open * 1.5f);
            const float ar = a2 * arpEnv * .2f * gain[1];
            out[i] += ar; send[i] += ar * .8f;
        }
        if (sings) for (int i = 0; i < n; i++) {  // soft waves and a breath of noise at the same pitch
            const float le = (soft(lead[0].next()) + soft(lead[1].next()) + soft(lead[2].next()) * .5f + breath.next(hush.next(), air, .12f) * .5f) * leadEnv * .07f * gain[2];
            out[i] += le * .7f; send[i] += le;
        }
        if (ticks) for (int i = 0; i < n; i++) {
            const float x = hush.next();
            tickEnv *= .9975f;
            out2 += (x - out2) * .6f;
            out[i] += (x - out2) * tickEnv * .02f * gain[4];
        }
        int from = head >= gap ? head - gap : head - gap + 12000;
        for (int i = 0; i < n; i++) {  // echo, a dotted eighth later
            const float e = echo[from] * (1 / 32768.f);
            echo[head] = int16_t(clampf(send[i] * 2 + e * .5f, -1, 1) * 32767);
            if (++head == 12000) head = 0;
            if (++from == 12000) from = 0;
            out1 += (out[i] + e * .33f - out1) * cut;
            out[i] = out1;
        }
    }
} music;

// The stands: twelve voices, each with its own pitch, breath and wobble, shaped by a throat with three resonances. Left alone they
// chant, low and slow, in a scale with a flattened second. Reactions break the chant up: everyone goes their own way, louder and higher.
struct Crowd {
    static constexpr int V = 12;
    U4 at[3] = {}, by[3] = {};  // the voices, four at a time: throat singers, men, and the ones who only join in when something happens
    F4 amp[3] = {};
    float want[V] = {}, pitch[V] = {}, breathe[V] = {}, clap = 0, clapWant = 0, clapHit = 0;
    float level = 0, base = 0, heat = 0, vowel = 0, bend = 1, bendWant = 1, hold = 0, voiced = 0, n1 = 0;
    float beat = 0, mouth = .3f, note = 1, puff = 0, env[2] = {};
    int syllable = 0;
    Band a, b, c;
    Noise breath{99};
    void react(Sfx s, float g) {
        if (s == SFX_CHEER) { heat = fmaxf(heat, 1.7f * g); hold = 2.8f * g; vowel = 1; bend = .8f; bendWant = 1.25f; clapWant = fmaxf(clapWant, g); }
        else if (s == SFX_OOH) { heat = fmaxf(heat, .62f * g); hold = .25f; vowel = 0; bend = 1.25f; bendWant = .72f; }
        else if (s == SFX_GASP) { heat = fmaxf(heat, .72f * g); hold = .1f; vowel = .55f; bend = .9f; bendWant = 1.35f; }
        else { heat = fmaxf(heat, .5f * g); hold = .5f; vowel = .9f; bendWant = 1.1f; clapWant = fmaxf(clapWant, g); }
    }
    float k1 = 0, k2 = 0, k3 = 0;
    void tune(float dt, float full) {  // every block
        const float step = dt * BLOCK;
        base += (full - base) * step * 1.2f;
        if (hold > 0) hold -= step;
        else { heat -= heat * step * 1.1f; bendWant += (1 - bendWant) * step * .8f; }
        clapWant -= clapWant * step * .45f;
        clap += (clapWant - clap) * step * 2;
        bend += (bendWant - bend) * step * 3;
        voiced += (fminf(heat, 1) - voiced) * step * 6;
        // The chant: syllables of an open or a closed vowel on one of three notes, then two beats to breathe in
        struct Syllable { float vowel, note, loud; };
        static const Syllable CHANT[16] = {{.15f, 1, 1}, {.9f, 1, .8f}, {.4f, 1, .7f}, {.1f, 1.0595f, 1}, {.95f, 1.0595f, .9f}, {.3f, 1, .8f}, {.05f, 1, .6f}, {0, 1, 0},
                                           {.1f, 1, 1}, {.8f, 1.1892f, 1}, {.45f, 1.0595f, .8f}, {.9f, 1, .9f}, {.2f, 1, .8f}, {.05f, .8909f, .9f}, {.05f, .8909f, .5f}, {0, 1, 0}};
        beat += step * (1.25f + .5f * voiced);
        if (beat >= 1) { beat -= 1; syllable = (syllable + 1) & 15; if (CHANT[syllable].loud > 0) puff = 1; }
        const Syllable& now = CHANT[syllable];
        puff -= puff * fminf(1, step * 22);  // the consonant that it starts with
        const float free = fminf(1, voiced * 1.6f);
        mouth += (lerpf(now.vowel, vowel, free) - mouth) * fminf(1, step * 11);
        note += (now.note - note) * step * 9;
        for (int i = 0; i < 2; i++) {  // the men come in a moment after the singers in the front
            const float t = beat - .07f * i, want = t < 0 ? .25f : now.loud * (t < .12f ? t / .12f : 1 - .55f * t);
            env[i] += (want - env[i]) * fminf(1, step * 16);
        }
        const float to = base * (.75f + .5f * heat);
        level += (to - level) * step * (to > level ? 9 : 2.5f);
        for (int i = 0; i < V; i++) {
            if ((breath.next(), breath.x >> 8 & 63) == 0) want[i] = 1 + breath.next() * (.012f + .16f * free);  // together, or each for themselves
            if ((breath.x >> 14 & 127) == 0) breathe[i] = .55f + .45f * breath.next();
            pitch[i] += (want[i] - pitch[i]) * step * 5;
            static const float HZ[V] = {55, 55.3f, 110, 82.4f, 109.6f, 110.5f, 164.8f, 131, 219, 248, 294, 331};
            const float shake = 1 + .008f * osc(beat * (4 + i % 3) + i * .37f);
            by[i / 4][i % 4] = uint32_t(HZ[i] * pitch[i] * shake * lerpf(note, bend, free) * dt * 4294967296.f);
            const float in = i < 4 ? env[0] : i < 8 ? env[1] : 0;
            amp[i / 4][i % 4] += ((.35f + breathe[i]) * lerpf(in, i < 4 ? .7f : 1.1f, free) * UNIT - amp[i / 4][i % 4]) * fminf(1, step * 14);
        }
        const float w = 2 * float(M_PI) * dt, size = lerpf(1, bend, .3f * free);  // oo, oh, ah
        k1 = w * (290 + 440 * mouth) * size;
        k2 = w * (760 + 360 * mouth) * size;
        k3 = w * 2350 * size;
    }
    void block(float* out, int n) {
        const float air = .035f + .08f * puff + .07f * voiced;
        for (int i = 0; i < n; i++) {
            for (int q = 0; q < 3; q++) at[q] += by[q];
            const F4 f = __builtin_convertvector((I4)at[0], F4) * amp[0] + __builtin_convertvector((I4)at[1], F4) * amp[1] + __builtin_convertvector((I4)at[2], F4) * amp[2];
            const float x = breath.next();
            n1 += (x - n1) * .5f;
            const float in = (f[0] + f[1] + f[2] + f[3]) * .1f + n1 * air;
            out[i] = (a.next(in, k1, .22f) + b.next(in, k2, .2f) * .55f + c.next(in, k3, .3f) * .25f + (x-n1)*.075f + n1*.11f) * level;
            if (clap > .02f) {  // hands: short bursts at random
                if ((breath.x >> 9 & 1023) < uint32_t(clap * 22)) clapHit = .5f + .5f * fabsf(x);
                clapHit *= .987f;
                out[i] += (x - n1) * clapHit * clap * base * .22f;
            }
        }
    }
} crowd;

// A hall: four combs that lose their treble, then two all-pass filters
struct Hall {
    static constexpr int C[4] = {971, 1049, 1129, 1201}, A[2] = {302, 240};
    float comb[4][1201], all[2][302];
    F4 lp;
    int ci[4], ai[2];
    void block(const float* in, float* out, int n) {
        for (int i = 0; i < n;) {  // the four combs side by side, up to where one of them starts again
            int run = n - i;
            for (int k = 0; k < 4; k++) if (C[k] - ci[k] < run) run = C[k] - ci[k];
            float *a = comb[0] + ci[0], *b = comb[1] + ci[1], *c = comb[2] + ci[2], *d = comb[3] + ci[3];
            for (const int to = i + run; i < to; i++) {
                const F4 was = {*a, *b, *c, *d};
                lp += (was - lp) * .55f;
                const F4 now = lp * .8f + in[i];
                *a++ = now[0]; *b++ = now[1]; *c++ = now[2]; *d++ = now[3];
                out[i] = (was[0] + was[1] + was[2] + was[3]) * .25f;
            }
            for (int k = 0; k < 4; k++) if ((ci[k] += run) == C[k]) ci[k] = 0;
        }
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < n; i++) {
                float& d = all[k][ai[k]];
                const float was = d;
                d = out[i] + was * .5f;
                out[i] = was - out[i] * .5f;
                if (++ai[k] == A[k]) ai[k] = 0;
            }
    }
} hall;

// The hum of the car climbs with speed, with a beat between two saws
struct Engine {
    // All start at the bottom of their wave: where their overtones meet, it is this that makes them add up
    Osc a{1u << 31}, b{1u << 31}, c{1u << 31}, half{1u << 31}, three{1u << 31};
    float sp = 0, th = 0, bo = 0, on = 0, l1 = 0, l2 = 0, lb = 0, exhaust = 0;
    Noise jet{55};
    void block(float* out, int n, float dt, float speed, float throttle, float boost, float active, float vol) {
        const float on1 = on + (active - on) * (.0005f * n), bo1 = bo + (boost - bo) * (.002f * n);
        const float up = (on1 - on) / n, more = (bo1 - bo) / n;
        if (on1 > .001f && vol > 0) {
            sp += (speed - sp) * (.0004f * n); th += (throttle - th) * (.0008f * n);
            const float hz = 39 + 165 * sp + 22 * th, open = .03f + .07f * th + .06f * sp, loud = .13f + .13f * th;
            a.hz(hz, dt); b.hz(hz * 1.01f, dt); c.hz(hz * 1.5f, dt); half.hz(hz * .5f, dt); three.hz(hz * 3, dt);
            for (int i = 0; i < n; i++) {
                on += up; bo += more;
                l1 += (a.next() + b.next() * .7f + c.next() * .5f - l1) * open;
                l2 += (l1 - l2) * .2f;
                const float w = half.next();
                exhaust += (jet.next() - exhaust) * .085f;
                float x = l2 * loud - w * (1 - fabsf(w)) * .28f + exhaust * (.025f + .075f * th) * (.5f + .5f * fabsf(w));
                const float t = three.next();
                if (bo > .01f) { lb += (jet.next() + t * .25f - lb) * .16f; x += lb * .5f * bo; }
                out[i] += x * on * vol;
            }
        }
        on = on1; bo = bo1;
    }
} motor;

// The engines of everybody else, all at once and at half the rate: two saws each and the hiss of their jets, muffled by distance
struct Pack {
    static constexpr int Q = (MAX_CARS + 3) / 4;
    U4 a[Q] = {}, b[Q] = {}, da[Q] = {}, db[Q] = {};
    F4 l1[Q] = {}, l2[Q] = {}, open[Q] = {}, jet[Q] = {}, mid[Q] = {}, side[Q] = {};
    float hush = 0;
    bool heard = false, on[Q] = {};
    Noise wind{31};
    void tune(float dt, float vol) {  // every block
        heard = false;
        for (bool& o : on) o = false;
        for (int i = 0; i < MAX_CARS; i++) {
            const int q = i / 4, k = i % 4;
            const float speed = aFar[i][0], pitch = aFar[i][1], boost = aFar[i][2], gain = aFar[i][3] * vol, dull = aFar[i][5];
            float m, s;
            share(aFar[i][4], m, s);
            mid[q][k] += (m * gain - mid[q][k]) * .1f;
            side[q][k] += (s * gain - side[q][k]) * .1f;
            jet[q][k] += (boost * .75f - jet[q][k]) * .06f;
            open[q][k] = (.1f + .16f * speed) * (1 - .75f * dull);
            if (mid[q][k] > .002f) heard = on[q] = true;
            static const float OWN[MAX_CARS] = {1, 1.07f, .93f, 1.15f, .87f, 1.03f, .96f, 1.11f, .9f, 1.18f};  // no two alike
            const float hz = (52 + 128 * speed) * pitch * OWN[i];
            da[q][k] = uint32_t(hz * dt * 4294967296.f);
            db[q][k] = uint32_t(hz * 1.505f * dt * 4294967296.f);
        }
    }
    void block(float* m, float* s, int n) {
        for (int i = 0; i < n; i++) {
            hush += (wind.next() - hush) * .3f;
            F4 to = {}, wide = {};
            for (int q = 0; q < Q; q++) {
                if (!on[q]) continue;
                a[q] += da[q]; b[q] += db[q];
                const F4 x = (__builtin_convertvector((I4)a[q], F4) + __builtin_convertvector((I4)b[q], F4) * .6f) * UNIT + hush * jet[q] * 3;
                l1[q] += (x - l1[q]) * open[q];
                l2[q] += (l1[q] - l2[q]) * (open[q] * 2);
                to += l2[q] * mid[q]; wide += l2[q] * side[q];
            }
            m[i] = (to[0] + to[1] + to[2] + to[3]) * .3f;
            s[i] = (wide[0] + wide[1] + wide[2] + wide[3]) * .3f;
        }
    }
} pack;

// What carries over from block to block
struct {
    float tune, held, send, wet0, wet1, wide0, wide1;
    int hold, left, quiet;  // quiet: how long nothing has gone into the hall
    bool second;            // the next sample is the second of a pair
} mix;
}  // namespace

void audio::play(Sfx s, float g, float pan, float dull) {
    unsigned w = wr.load(std::memory_order_relaxed);
    if (w - rd.load(std::memory_order_acquire) >= 32) return;
    ring[w & 31] = {s, g, pan, dull};
    wr.store(w + 1, std::memory_order_release);
}
void audio::engine(float speed, float throttle, bool boost, bool active) {
    aSpeed = speed; aThrottle = throttle; aBoost = boost; aActive = active;
}
void audio::others(const Far (&cars)[MAX_CARS]) {
    for (int i = 0; i < MAX_CARS; i++) {
        const float now[6] = {cars[i].speed, cars[i].pitch, cars[i].boost, cars[i].gain, cars[i].pan, cars[i].dull};
        for (int k = 0; k < 6; k++) aFar[i][k].store(now[k], std::memory_order_relaxed);
    }
}
void audio::quiet() { engine(0, 0, false, false); others({}); }
void audio::scene(float c, float t, float f) { aCrowd = c; aTension = t; aFloat = f; }
void audio::playMusic(bool on) { aMusic = on; }
void audio::volumes(const Volumes& v) { vMaster = v.master; vEngine = v.engine; vSfx = v.sfx; vMusic = v.music; vCrowd = v.crowd; }

void audio::render(float* out, int n, int rate, int channels) {
    unsigned r = rd.load(std::memory_order_relaxed), w = wr.load(std::memory_order_acquire);
    for (; r != w; r++) {
        const Cmd c = ring[r & 31];
        if (c.s >= SFX_CHEER) { crowd.react(c.s, c.g); continue; }
        Voice* v = nullptr;  // take a free voice, or the oldest
        bool sounds = false;
        for (Voice& o : voice) {
            if (o.on && o.s == SFX_CLANG && c.s == SFX_CLANG && o.t < 1) sounds = true;  // the ball rattles about, but there is one horn
            if (!v || (v->on && (!o.on || o.t > v->t))) v = &o;
        }
        if (sounds || (v->on && c.g < .2f)) continue;  // something faint does not cut another one off
        float mid = 1, side = 0;
        if (c.pan) share(c.pan, mid, side);
        *v = {c.s, c.g * mid, 0, 0, 0, true, side / mid, 1 - .8f * c.dull, 0};
    }
    rd.store(r, std::memory_order_release);

    const float dt = 1.f / rate, speed = aSpeed, throttle = aThrottle, boost = aBoost, active = aActive;
    const float m = vMaster * .8f, ve = vEngine, vs = vSfx, vm = aMusic ? vMusic.load() : 0.f, vc = vCrowd, full = vc > 0 ? aCrowd.load() : 0.f;
    const int crush = rate > 32000 ? 3 : 2;  // samples per step
    while (n > 0) {
        if (!mix.second && !mix.left) {
            mix.left = BLOCK;
            music.tune(dt * 2, aTension, aFloat);
            crowd.tune(dt * 2, full);
            pack.tune(dt * 2, ve);
        }
        const int len = n < mix.left * 2 + mix.second ? n : mix.left * 2 + mix.second, first = mix.second, slow = (len - first + 1) / 2;
        float s[BLOCK * 2 + 1] = {}, far[BLOCK * 2 + 1] = {}, wet[BLOCK], wide[BLOCK] = {}, in[BLOCK], more[BLOCK];  // far, wide: what the left ear has more of
        bool loud = false;
        for (Voice& v : voice) {
            if (!v.on) continue;
            loud = true;
            if (!v.side && v.open >= 1) { for (int i = 0; i < len && v.on; i++) v.on = run(v, dt, s[i]); continue; }
            for (int i = 0; i < len && v.on; i++) {
                float x = 0;
                v.on = run(v, dt, x);
                v.l += (x - v.l) * v.open;
                s[i] += v.l;
                far[i] += v.l * v.side;
            }
        }
        if (loud) for (int i = 0; i < len; i++) { s[i] *= vs; far[i] *= vs; }

        // At half the rate: the music, the crowd, and the hall that hears both and the effects
        if (first) mix.send += s[0];
        for (int j = 0; j < slow; j++) {
            const int i = first + j * 2;
            in[j] = (mix.send + s[i]) * .275f;
            mix.send = i + 1 < len ? s[i + 1] : 0;
        }
        const float was = mix.tune;
        mix.tune += (vm - was) * (.0002f * slow);  // about a quarter of a second
        const bool plays = mix.tune > .001f, cheers = crowd.base > .001f || crowd.level > .001f;
        for (int j = 0; j < slow; j++) wet[j] = 0;
        if (plays) {
            music.block(more, slow);
            for (int j = 0; j < slow; j++) { const float x = more[j] * mix.tune; wet[j] = x; in[j] += x * .25f; }
        }
        if (cheers) {
            crowd.block(more, slow);
            for (int j = 0; j < slow; j++) { const float x = more[j] * vc; wet[j] += x; in[j] += x * .3f; }
        }
        if (pack.heard) {
            pack.block(more, wide, slow);
            for (int j = 0; j < slow; j++) { wet[j] += more[j]; in[j] += more[j] * .2f; }
        }
        mix.quiet = plays || cheers || loud || pack.heard ? 0 : mix.quiet < rate * 2 ? mix.quiet + slow : mix.quiet;
        const bool rings = mix.quiet < rate * 2;  // two seconds or more, by when it has died away
        if (rings) {
            hall.block(in, more, slow);
            for (int j = 0; j < slow; j++) wet[j] += more[j] * .75f;
        }

        motor.block(s, len, dt, speed, throttle, boost, active, ve);
        for (int i = 0, j = 0; i < len; i++) {
            float x = s[i];
            if (++mix.hold >= crush) { mix.hold = 0; mix.held = down(x * 72 + .5f) * (1 / 72.f); }  // fewer steps in time and in level
            x += (mix.held - x) * .16f;
            float y = far[i];
            if (!mix.second) {
                mix.wet0 = mix.wet1; mix.wet1 = wet[j]; mix.wide0 = mix.wide1; mix.wide1 = wide[j++];
                x += (mix.wet0 + mix.wet1) * .5f; y += (mix.wide0 + mix.wide1) * .5f;
            } else { x += mix.wet1; y += mix.wide1; }
            mix.second = !mix.second;
            auto limit = [&](float v) { v *= m; return v / (1 + fabsf(v) * .35f); };  // softly
            if (channels == 1) { *out++ = limit(x); continue; }
            *out++ = limit(x + y);
            *out++ = limit(x - y);
            for (int k = 2; k < channels; k++) *out++ = 0;
        }
        mix.left -= slow;
        n -= len;
    }
}
