#include "audio.h"
#include <atomic>

// Two parts. Effects and the engine run at the full rate and go through a light bit crusher.
// The music and the reverb run at half the rate, which halves their cost.
namespace {
struct Cmd { Sfx s; float g; };
Cmd ring[32];
std::atomic<unsigned> wr{0}, rd{0};
std::atomic<float> aSpeed{0}, aThrottle{0}, aBoost{0}, aDrift{0}, aHover{0}, aActive{0}, aRacing{0}, aUrgent{0}, aMuffled{0};
std::atomic<int> aTier{0}, aKey{0}, aSet{0};
std::atomic<float> vMaster{.8f}, vEngine{.6f}, vSfx{1}, vMusic{.6f};

float combo[4] = {440, 554, 659, 880};  // the chord that the tricks of this jump climb, in tune with the music
struct Voice { Sfx s; float g, t, ph, lp; bool on; } voice[10];
uint32_t seed = 1;
float noise() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return int32_t(seed) * (1.f / 2147483648.f); }
// Parabolic sine, x in turns
float osc(float x) { x -= floorf(x); x = x * 2 - 1; return -4 * x * (1 - fabsf(x)); }
float saw(float x) { x -= floorf(x); return x * 2 - 1; }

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
    case SFX_MOVE: len = .06f; f = 740; s = bell(2, .2f) * .17f * end(); break;
    case SFX_SELECT: len = .2f; f = t < .05f ? 587 : 880; s = bell(2, .3f) * .27f * end() * end(); break;
    case SFX_BACK: len = .18f; f = t < .05f ? 587 : 392; s = bell(2, .3f) * .25f * end() * end(); break;
    case SFX_JOIN: len = .5f; f = t < .07f ? 440 : t < .14f ? 659 : 880; s = (bell(2, .35f) + low(saw(v.ph * .5f), .12f) * .6f) * .27f * end(); break;
    case SFX_COUNT_LOW: len = .3f; f = 440; s = low(saw(v.ph) + saw(v.ph * 1.006f), .22f) * .24f * end(); break;
    case SFX_COUNT_GO: len = .8f; f = 880; s = low(saw(v.ph) + saw(v.ph * 1.006f) + saw(v.ph * .5f), .1f + .3f * fall(6)) * .24f * end(); break;
    case SFX_START: len = .7f; f = 90 + 700 * t; s = low(saw(v.ph) + noise() * .8f, .1f + .5f * t) * .5f * end(); break;
    case SFX_HOP: len = .12f; f = 170 + 1200 * t; s = osc(v.ph) * .26f * end() + low(noise(), .2f) * .14f * end(); break;
    case SFX_LAND: len = .22f; f = 74 + 90 * fall(30); s = osc(v.ph) * .5f * fall(14) * end() + low(noise(), .25f) * .2f * fall(40); break;
    case SFX_HIT:  // a thump, a click and a short ring
        len = .34f; f = 58 + 180 * fall(25);
        s = osc(v.ph) * .95f * fall(9) * end() + low(noise(), .5f) * .5f * fall(70) + osc(t * 640) * .13f * fall(28) * end();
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
struct Band {  // a band-pass filter: k is 2 sin(pi f / rate)
    float l = 0, b = 0;
    float next(float x, float k, float damp) { l += k * b; b += k * (x - l - damp * b); return b; }
};

// The score. Every layer comes and goes on its own, section by section, so that it keeps
// changing: a slow pad, an arpeggio with an echo, an airy lead, a pulsing bass and a soft tick.
struct Music {
    float bpm = 100, race = 0, late = 0, muff = 0;
    int key = 0, set = 0;
    float kick = 0, kickAt = 0, snare = 0, snareTone = 0, stab = 0, st1 = 0, st2 = 0, duck = 0;
    Osc pad[4], low[2], arp[2], lead[3];
    float gain[5] = {}, want[5] = {};       // PAD, ARP, LEAD, BASS, TICK
    float step = 0, wob = 0, tense = 0, drift = 0;
    int at = -1;                             // sixteenths since the start
    uint32_t dice = 5;
    float l1 = 0, l2 = 0, a1 = 0, a2 = 0, arpEnv = 0, bassEnv = 0, b1 = 0, tickEnv = 0, leadEnv = 0, leadTo = 0, leadHz = 440, leadNow = 440, vib = 0, air = 0, out1 = 0, out2 = 0, cut = 1;
    int leadLeft = 0, tone = 2;
    int16_t echo[12000] = {};
    int head = 0, gap = 10800;
    float half = 1 / 24000.f;
    Band breath;

    float hz(float semis) const { return 55 * exp2f((semis + key + (late > .5f ? 1 : 0)) / 12); }
    int roll(int n) { dice = dice * 1664525 + 1013904223; return int(dice >> 16) % n; }
    // Three progressions of four chords, in semitones above a low A
    const int8_t* chord() const {
        static const int8_t C[3][4][4] = {{{0, 7, 15, 19}, {-4, 8, 15, 20}, {3, 10, 15, 22}, {-2, 5, 14, 17}},
                                          {{0, 7, 15, 19}, {1, 8, 17, 20}, {-4, 8, 15, 20}, {-5, 7, 14, 23}},
                                          {{5, 12, 20, 24}, {0, 7, 15, 19}, {-4, 8, 15, 20}, {-5, 7, 14, 17}}};
        const int c = (at < 0 ? 0 : at) / 32;  // two bars each
        return C[(c / 8 + set) % 3][c % 4];
    }
    // Root, third, fifth and the root again, going up from about the middle of the keyboard
    void climb(float* to) const {
        const int8_t* c = chord();
        const int root = (c[0] + 24) % 12;
        int third = 0;
        for (int i = 1; i < 4; i++) if (const int n = (c[i] - c[0]) % 12; n == 3 || n == 4) third = n;
        if (!third) third = 0b010110101101 >> (root + 3) % 12 & 1 ? 3 : 4;  // left out of the chord: the one of the two in A minor
        const int step[4] = {0, third, 7, 12};
        for (int i = 0; i < 4; i++) to[i] = hz(float(36 + root + step[i]));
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
        // On the track the bass gallops, and drums come in under it, dropping out for a moment now and then
        const bool hold = race > .5f && section % 6 == 5 && i < 16;
        if (at % 2 == 0 || (race > .5f && at % 4 == 3)) bassEnv = 1;
        if (race > .5f && !hold) {
            const int q = at % 16;
            if (q % 4 == 0 || (set == 1 && q == 10) || (set == 2 && (q == 7 || q == 14))) { kick = 1; kickAt = 0; duck = 1; }
            if (q == 4 || q == 12 || (at % 64 > 59 && at % 2)) snare = 1;
            if (q % 4 == 2 || (late > .5f && q % 2 == 0)) tickEnv = 1.6f;
            if ((q == 3 || q == 6 || q == 11) && section % 2) stab = 1;
        }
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
    void tune(float dt, float tension, float floating, float urgent) {  // every 32 samples
        const float d = dt * 32;
        tense += (tension - tense) * d * .7f;
        drift += (floating - drift) * d * (floating > drift ? .9f : 4);
        race += (tension - race) * d * 1.5f;
        late += (urgent - late) * d * 2;
        bpm = 96 + 40 * tense + 14 * late;
        half = dt;
        step += d * bpm / 15;
        if (step >= 1) { step -= 1; sixteenth(dt); }
        const float need[5] = {1, tense * 1.1f, 0, tense * 1.5f, tense};  // a race brings in the pulse
                for (int k = 0; k < 5; k++) gain[k] += (fminf(fmaxf(want[k], need[k]), 1) - gain[k]) * d * .8f;
        const int8_t* c = chord();
        vib += d * 5;
        const float bend = 1, slow = osc(vib * .0375f), glide = 1 / 12.f;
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
        gap = int(3 * 15 / bpm / dt);
        if (gap > 11999) gap = 11999;
    }
    static float soft(float saw) { return saw * (1 - fabsf(saw)) * 4; }  // a sine-like wave from a saw
    float next() {
        // Pad and drone
        const float deep = low[0].next() * .7f + low[1].next();
        l1 += ((deep * .9f + (pad[0].next() * 1.4f + pad[1].next() + pad[2].next() + pad[3].next()) * .42f) - l1) * wob;
        l2 += (l1 - l2) * (wob * 2);
        float dry = l2 * .21f * gain[0], send = 0;
        // Bass: the drone again, plucked in eighths
        bassEnv *= .99976f;
        b1 += (deep - b1) * (.02f + .10f * bassEnv * bassEnv);
        duck *= .9996f;
        dry = (dry + b1 * bassEnv * (.13f + .09f * tense) * gain[3]) * (1 - .5f * duck * tense);
        // Arpeggio
        arpEnv *= .99965f;
        const float open = .03f + .26f * arpEnv * arpEnv;
        a1 += (arp[0].next() + arp[1].next() - a1) * open;
        a2 += (a1 - a2) * (open * 1.5f);
        const float ar = a2 * arpEnv * .2f * gain[1];
        dry += ar; send += ar * .8f;
        // Lead: soft waves and a breath of noise at the same pitch
        const float n = noise();
        const float le = (soft(lead[0].next()) + soft(lead[1].next()) + soft(lead[2].next()) * .5f + breath.next(n, air, .12f) * .5f) * leadEnv * .07f * gain[2];
        dry += le * .7f; send += le;
        tickEnv *= .9975f;
        out2 += (n - out2) * .6f;
        dry += (n - out2) * tickEnv * .02f * gain[4];
        // Drums and a chord stab
        if (tense > .01f) {
            const float kt = kickAt += half;
            kick *= .99972f;
            dry += osc(kt * 47 + 1.6f * (1 - 1 / (1 + kt * 40))) * kick * kick * .34f * tense;
            snare *= .9995f;
            snareTone += half * 190;
            dry += ((n - out2) * .16f + osc(snareTone) * .08f) * snare * snare * tense;
            stab *= .99965f;
            if (stab > .01f) {
                st1 += (pad[1].d ? pad[1].next() + pad[2].next() + pad[3].next() - st1 : 0) * (.08f + .4f * stab * stab);
                const float x = st1 * stab * .07f * tense;
                dry += x; send += x;
            }
        }
        // Echo, a dotted eighth later
        const float e = echo[(head - gap + 12000) % 12000] * (1 / 32768.f);
        echo[head] = int16_t(clampf(send * 2 + e * .5f, -1, 1) * 32767);
        if (++head == 12000) head = 0;
        dry += e * .33f;
        out1 += (dry - out1) * cut;
        return out1;
    }
} music;

// A hall: four combs that lose their treble, then two all-pass filters
struct Hall {
    static constexpr int C[4] = {971, 1049, 1129, 1201}, A[2] = {302, 240};
    float comb[4][1201], all[2][302], lp[4];
    int ci[4], ai[2];
    float next(float x) {
        float y = 0;
        for (int i = 0; i < 4; i++) {
            float& d = comb[i][ci[i]];
            y += d;
            lp[i] += (d - lp[i]) * .55f;
            d = x + lp[i] * .8f;
            if (++ci[i] == C[i]) ci[i] = 0;
        }
        y *= .25f;
        for (int i = 0; i < 2; i++) {
            float& d = all[i][ai[i]];
            const float was = d;
            d = y + was * .5f;
            y = was - y * .5f;
            if (++ai[i] == A[i]) ai[i] = 0;
        }
        return y + 1e-9f;
    }
} hall;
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
void audio::score(int key, int set, float racing, float urgent, float muffled) { aKey = key; aSet = set; aRacing = racing; aUrgent = urgent; aMuffled = muffled; }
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
        if (c.s == SFX_NOTE1) music.climb(combo);
        if (c.s == SFX_CHORD) for (int i = 0; i < 4; i++) start(SFX_NOTE1, c.g * .75f, i * .035f, combo[i]);
        else start(c.s, c.g, 0, c.s >= SFX_NOTE1 && c.s <= SFX_NOTE3 ? combo[c.s - SFX_NOTE1] : 0);
    }
    rd.store(r, std::memory_order_release);

    static float ph = 0, sp = 0, th = 0, bo = 0, ac = 0, dr = 0, ho = 0, lp1 = 0, lp2 = 0, blp = 0, dl = 0, dph = 0, hph = 0;
    static float tune = 0, held = 0, send = 0, wet0 = 0, wet1 = 0;
    static int hold = 0, half = 0, slow = 0;
    const float dt = 1.f / rate, tsp = aSpeed, tth = aThrottle, tbo = aBoost, tdr = aDrift, tho = aHover, tac = aActive;
    const float m = vMaster * .8f, ve = vEngine, vs = vSfx, vm = vMusic, racing = aRacing, urgent = aUrgent, muffled = aMuffled;
    const float squeal = 620 + 190 * aTier;
    if (music.key != aKey || music.set != aSet) { music.key = aKey; music.set = aSet; music.at = -1; music.step = .99f; }
    const int crush = rate > 32000 ? 3 : 2;  // samples per step
    for (int i = 0; i < n; i++) {
        float s = 0;
        for (Voice& v : voice) if (v.on) v.on = run(v, dt, s);
        s *= vs;
        send += s * .5f;
        ac += (tac - ac) * .0005f;
        if (ac > .001f && ve > 0) {  // a hum that climbs with speed, with a beat between two saws
            sp += (tsp - sp) * .0004f; th += (tth - th) * .0008f; bo += (tbo - bo) * .002f; dr += (tdr - dr) * .002f; ho += (tho - ho) * .001f;
            ph += (46 + 128 * sp + 14 * th) * dt;
            if (ph > 200) ph -= 200;
            lp1 += (saw(ph) + saw(ph * 1.01f) * .7f + saw(ph * 1.5f) * .5f - lp1) * (.03f + .07f * th + .06f * sp);
            lp2 += (lp1 - lp2) * .2f;
            float x = lp2 * (.13f + .13f * th) * (1 - .5f * ho) + osc(ph * .5f) * .05f;
            const float no = bo > .01f || dr > .01f ? noise() : 0;
            if (bo > .01f) { blp += (no + saw(ph * 3) * .25f - blp) * .16f; x += blp * .45f * bo; }
            if (dr > .01f) {  // tyres, sparks and a tone that climbs with the drift
                dph += squeal * (1 + .03f * no) * dt; if (dph > 100) dph -= 100;
                dl += (no - dl) * .45f;
                x += ((no - dl) * .1f + osc(dph) * .035f) * dr;
            }
            if (ho > .01f) {  // the hover field
                hph += (150 + 60 * sp) * dt; if (hph > 100) hph -= 100;
                x += (osc(hph) + osc(hph * 1.503f) * .7f + osc(hph * 2.01f) * .4f) * .07f * ho * (.8f + .2f * osc(hph * .06f));
            }
            s += x * ac * ve;
        }
        if (++hold >= crush) { hold = 0; held = roundf(s * 72) * (1 / 72.f); }  // fewer steps in time and in level
        s += (held - s) * .5f;

        if ((half ^= 1)) {
            if (slow++ % 32 == 0) music.tune(dt * 2, racing, muffled, urgent);
            tune += (vm - tune) * .0002f;  // about a quarter of a second
            const float mu = tune > .001f ? music.next() * tune : 0;
            wet0 = wet1;
            wet1 = mu + hall.next(send * .55f + mu * .22f) * .75f;
            send = 0;
            s += (wet0 + wet1) * .5f;
        } else s += wet1;
        s *= m;
        out[i] = s / (1 + fabsf(s) * .35f);  // soft limit
    }
}
