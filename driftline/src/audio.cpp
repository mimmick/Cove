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

// The band: seven players and a machine, all reading from one song of songs.h. Each plays or rests on its own, by the
// section and by what happens in the race, so that the same song never goes the same way twice.
struct Music {
    enum { PAD, KEYS, BASS, HAT, DRUMS, PERC, LEAD, ARP, HITS, LAYERS };
    const Song* song = &SONGS[0];
    int id = 0, next_ = 0;                   // the song that plays, and the one that is wanted
    float race = 0, late = 0, heat = 0, front = 0, fade = 0, muff = 0;
    float gain[LAYERS] = {};
    int at = -1, chordNow = -1;              // sixteenths since the start
    float step = 0;
    uint32_t dice = 5;
    float half = 1 / 24000.f;

    Osc pad[4], low, arp[2], voice[4], lead[2];
    float notes[4] = {}, root = 0, after = 0;  // the chord, in semitones above the low A
    float p1 = 0, p2 = 0, wob = .06f, wow = 0, slow = 0;
    float bassEnv = 0, bassTo = 55, b1 = 0, b2 = 0;
    float keyEnv = 0, keyFall = .9997f, k1 = 0, swell = 0, trem = 0;
    float kick = 0, kickAt = 0, snare = 0, snareAt = 0, hat = 0, hatFall = .997f, ride = 0, perc = 0, percAt = 0, percHz = 300, h1 = 0, n1 = 0, duck = 0;
    uint32_t bell1 = 0, bell2 = 0;
    float leadOn = 0, leadEnv = 0, leadHz = 440, leadTo = 440, second = 1, l1 = 0, l2 = 0, lb = 0, vib = 0, since = 0, glide = 30;
    int deg = 7, solo = 0;
    float arpEnv = 0, a1 = 0, a2 = 0, hits = 0, hit1 = 0;
    int16_t echo[12000] = {};
    int head = 0, gap = 9000;
    float out1 = 0, cut = 1;

    int roll(int n) { dice = dice * 1664525 + 1013904223; return int(dice >> 16) % n; }
    float hz(float semis) const { return 55 * exp2f((semis + song->key + (late > .5f ? 1 : 0)) / 12); }
    int section() const { return at < 0 ? 0 : at / 128; }                // eight bars
    // How a song goes: which half of the chords, which riffs, and who rests. 4 is a solo
    struct Part { uint8_t half, riff; uint16_t rest; };
    const Part& part() const {
        static constexpr Part FORM[8] = {{0, 0, 1 << ARP}, {0, 0, 0}, {1, 2, 1 << PERC}, {0, 4, 1 << HITS}, {1, 9, 1 << DRUMS | 1 << HITS}, {0, 0, 0}, {1, 2, 0}, {1, 4, 1 << ARP | 1 << PAD}};
        return FORM[section() & 7];
    }
    // What stands above the root, without the root itself: that is the bass's
    static const int8_t* kind(char q) {
        static constexpr int8_t K[9][4] = {{3, 7, 10, 14}, {4, 7, 11, 14}, {4, 10, 14, 21}, {4, 10, 15, 20}, {5, 10, 14, 21}, {3, 6, 10, 14}, {3, 6, 9, 12}, {3, 7, 9, 14}, {3, 7, 12, 14}};
        for (int i = 0; i < 9; i++) if ("mM7xshd6n"[i] == q) return K[i];
        return K[0];
    }
    void chord(int bar) {  // the notes stay in the same octave, so that they move by small steps
        const char* c = song->chords[part().half] + bar % 8 * 2;
        auto num = [](char d) { return d <= '9' ? d - '0' : d - 'a' + 10; };
        const int r = num(c[0]), top = 29 - song->key;
        root = float(r > 7 - song->key ? r - 12 : r);
        const char* n = song->chords[part().half] + (bar + 1) % 8 * 2;
        const int r2 = num(n[0]);
        after = float(r2 > 7 - song->key ? r2 - 12 : r2);
        for (int i = 0; i < 4; i++) {
            int k = r + kind(c[1])[i];
            while (k < top - 11) k += 12;
            while (k > top) k -= 12;
            notes[i] = float(k);
        }
    }
    // A step of the song's scale, 0 the key note low in the range of the lead. Notes that carry weight go to the chord
    float scale(int d, bool weight) const {
        static constexpr int8_t S[7][7] = {{0, 2, 3, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 11}, {0, 1, 4, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11}};
        const int o = (d + 70) / 7 - 10;
        int s = o * 12 + S[song->scale][d - o * 7];
        auto in = [&](int k) {
            if ((k - int(root) + 120) % 12 == 0) return true;
            for (float n : notes) if ((k - int(n) + 120) % 12 == 0) return true;
            return false;
        };
        if (weight) for (int by : {0, -1, 1, -2, 2}) if (in(s + by)) { s += by; break; }
        return float(s + (song->lead == 2 ? song->key > 2 ? 24 : 36 : 24));
    }
    // Root, third, fifth and the root again, going up from about the middle of the keyboard: for the notes of the tricks
    void climb(float* to) const {
        const int r = (int(root) + 24) % 12;
        float third = 3;
        for (float n : notes) if ((int(n) - r + 120) % 12 == 4) third = 4;
        const float up[4] = {0, third, 7, 12};
        for (int i = 0; i < 4; i++) to[i] = hz(36 + r + up[i]);
    }
    void sing(int d, bool weight) {
        deg = d;
        const float s = scale(d, weight);
        leadTo = hz(s);
        second = exp2f((scale(d - 2, weight) - s) / 12);  // a voice below it
        leadOn = 1; since = 0;
        if (song->lead == 4 || leadEnv < .05f) leadHz = leadTo * (song->lead == 2 ? .94f : .985f);
    }
    void sixteenth(float dt) {
        at++;
        const Song& s = *song;
        const Part& p = part();
        const int q = at % 16, i = at % 32, bar = at / 16;
        if (q == 0) chord(bar);
        const bool fill = bar % 8 == 7 && q >= 8 && race > .5f;
        // Bass
        if (s.walk) {
            const char c = s.walk[i];
            const int up = c == '3' ? (notes[0] - root < 0 ? 3 : int(notes[0] - root) % 12) : c == '5' ? 7 : c == '7' ? 10 : c == '8' ? 12 : 0;
            if (c != '.' && c != '-') { bassTo = hz(root + float(up)); bassEnv = 1; }
        } else if (q % 4 == 0) {  // round the chord and into the next one from a half step away
            const int beat = q / 4, third = (int(notes[0]) - int(root) + 120) % 12;
            const float w = beat == 0 ? root : beat == 1 ? root + float(roll(3) ? third : 7) : beat == 2 ? root + float(roll(3) ? 7 : 12) : after + (roll(2) ? 1.f : -1.f);
            bassTo = hz(w); bassEnv = 1;
        } else if (q % 4 == 2 && roll(6) == 0) bassEnv = .8f;
        // Drums
        auto strike = [&](char c) { return c == 'x' ? 1.f : c == 'o' ? .42f : 0.f; };
        if (const float k = strike(s.kick[q]); k > 0 && !(fill && q > 10)) { kick = k; kickAt = 0; duck = k; }
        if (float k = strike(s.snare[q]); k > 0 || (fill && (q & 1 || q > 12))) { snare = fmaxf(k, fill ? .5f + .03f * float(q) : 0); snareAt = 0; }
        if (const float k = strike(s.ride[q]); k > 0) { hat = k; hatFall = q % 8 == 6 ? .9992f : .9975f; if (s.by == 8 || section() & 2) ride = k; }
        else if (late > .5f && q % 2 == 0) hat = .6f;
        if (const float k = strike(s.perc[q]); k > 0) { perc = k; percAt = 0; percHz = 260 + 90 * float((q * 5 + section()) % 4); }
        // Keys: the chord by its rhythm, now and then early or once more
        const char c = s.comp[i];
        if (c == 'x' || c == 'X' || (c == '.' && q % 4 == 2 && roll(14) == 0)) { keyEnv = 1; swell = 0; keyFall = c == 'X' ? .99994f : s.keys == 1 || s.keys == 4 ? .9996f : .9998f; }
        if (q == 0 || (q == 6 && roll(2)) || (late > .5f && q == 10)) hits = (q == 0 && bar % 4 == 0) || late > .5f || heat > .5f ? 1.f : hits;
        // The machine in the back: sixteenths up and down the chord
        static constexpr uint8_t SHAPE[4][8] = {{0, 1, 2, 3, 2, 1, 2, 3}, {3, 9, 1, 3, 9, 1, 3, 2}, {0, 2, 9, 3, 0, 3, 9, 2}, {2, 9, 3, 9, 1, 2, 9, 3}};  // 9 rests
        if (const int n = SHAPE[(id + section()) & 3][at & 7]; n < 9) {
            const float f = hz(notes[n] + 12);
            arp[0].hz(f, dt); arp[1].hz(f * 1.006f, dt);
            arpEnv = at % 4 ? .75f : 1;
        }
        // Lead: a riff and its answer, or a solo made up from small steps on the same scale
        bool improvise = p.riff == 4;
        if (p.riff == 9) leadOn = 0;
        else if (!improvise) {
            const int two = bar / 2 % 4;
            const char r = s.riff[p.riff + (two & 1)][i];
            if (two == 3 && i >= 16 && section() & 4) improvise = true;  // the last answer differs the second time round
            else if (r == '.') { if (i == 0 || leadOn > 0) leadOn = 0; }
            else if (r == 'x') { sing(4, false); leadTo = leadHz = hz(scale(4, false) - 1); }
            else if (r != '-') sing(r <= '7' ? r - '1' : r - 'a' + 7, q % 4 == 0 || s.riff[p.riff + (two & 1)][(i + 2) % 32] == '-');
        }
        if (improvise && --solo <= 0) {
            static constexpr uint8_t LONG[8] = {2, 2, 1, 1, 2, 4, 6, 3};
            solo = LONG[roll(8)];
            if (roll(5) == 0) { leadOn = 0; solo += 1 + roll(3); }
            else {
                int d = deg + (roll(4) ? roll(2) ? 1 : -1 : roll(5) - 2);
                if (d > 12) d -= 3;
                if (d < 1) d += 3;
                sing(d, q % 4 == 0 || solo > 2);
            }
        }
    }
    void tune(float dt, float racing, float muffled, float urgent, float hot, float ahead) {  // every 32 samples
        const float d = dt * 32;
        const Song& s = *song;
        race += (racing - race) * d * 1.5f;
        late += (urgent - late) * d * 2;
        heat += (hot - heat) * d * (hot > heat ? 5 : .8f);
        front += (ahead - front) * d * .7f;
        muff += (muffled - muff) * d * (muffled > muff ? .9f : 4);
        half = dt;
        if (id != next_) {  // out with the old song, then in with the new
            if ((fade -= d * 4) <= 0) { fade = 0; id = next_; song = &SONGS[id]; at = -1; step = .99f; leadOn = leadEnv = 0; }
        } else fade = fminf(1, fade + d * 3);
        // The first of each pair of notes takes longer than the second: that is the swing
        const float w = s.swing * .01f;
        const int q = at < 0 ? 3 : at % 4;
        const float len = s.by == 8 ? (q < 2 ? w : 1 - w) * 2 : (q & 1 ? 1 - w : w) * 2;
        const float bpm = s.bpm * (1 + .07f * late);
        step += d * bpm / 15 / len;
        if (step >= 1) { step -= 1; sixteenth(dt); }

        const uint16_t rest = part().rest;
        const bool menu = id < 2;
        const float full = menu ? .6f : race;
        const float want[LAYERS] = {1 - .35f * full, .75f + .25f * full, menu ? .8f : .25f + .75f * full, .4f + .6f * full, full, .3f + .7f * full,
                                    .25f + .55f * full + .3f * front + .15f * late, (menu ? .1f : .3f) + .3f * late, .5f * full + .5f * late};
        for (int k = 0; k < LAYERS; k++) {
            float g = want[k];
            if (rest >> k & 1 && late < .5f) g *= k == DRUMS ? .25f : 0;
            if (k == ARP) g = fminf(1, g * full + heat);
            if (k == HITS) g = fminf(1, g + heat * .6f);
            gain[k] += (g - gain[k]) * d * (k == ARP || k == HITS ? 4 : 1.6f);
        }
        slow += d * .19f; if (slow > 64) slow -= 64;
        wow += d * .8f; if (wow > 64) wow -= 64;
        vib += d * 5.3f; if (vib > 64) vib -= 64;
        trem = .75f + .25f * osc(vib * (s.keys == 1 ? 1.f : .8f));
        const float bend = 1 + .0011f * osc(wow) + .0014f * osc(slow);  // an old tape
        const float k = 4294967296.f * bend * dt;
        auto to = [&](Osc& o, float f, float g) { o.d += int32_t(int32_t(uint32_t(f * k) - o.d) * g); };
        for (int n = 0; n < 4; n++) { const float f = hz(notes[n]); to(pad[n], f * (n & 1 ? .5015f : 1.003f), .08f); to(voice[n], f, 1); }
        to(low, bassTo, s.bass == 0 ? .5f : .25f);
        since += d;
        glide = s.lead == 2 ? 9.f : 45.f;
        leadHz += (leadTo - leadHz) * fminf(1, d * glide);
        const float v = leadHz * (1 + (s.lead == 2 ? .011f : .006f) * osc(vib) * fminf(1, since * 2.2f));
        to(lead[0], v, 1); to(lead[1], v * lerpf(1.004f, second, front > .5f || late > .5f ? 1 : 0), 1);
        wob = .05f + .02f * osc(slow * .5f) + .05f * heat;
        cut = 1 - .86f * muff;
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
    template <class F> void melody(Bus& bus, int count, F tone) {  // tone: both voices, a sample's number, how open the player is, and the filter to set
        const int kind = song->lead;
        const float on = leadOn, rise = kind == 2 ? .0012f : .004f, loud = LOUD_LEAD[kind];
        const float g = gain[LEAD];
        Osc one = lead[0], two = lead[1];
        float env = leadEnv, f1 = l1, f2 = l2, f3 = lb;
        for (int k = 0; k < count; k++) {
            env += (on - env) * (on > env ? rise : .0009f);
            if (env <= .002f) continue;
            const float a = one.next(), b = two.next();
            float open;
            float x = tone(a, b, k, env, open, one.p, two.p);
            f1 += (x - f1) * open;
            f2 += (f1 - f2) * open * 1.5f;
            if (kind == 1) { f3 += (f2 - f3) * .09f; x = (f2 - f3) * 1.7f; } else x = f2;
            x = grit(x * 1.3f) * env * loud * g;
            bus.dry[k] += x; bus.send[k] += x * .55f;
        }
        lead[0] = one; lead[1] = two;
        leadEnv = env; l1 = f1; l2 = f2; lb = f3;
    }
    static constexpr float LOUD_KEYS[5] = {.19f, .2f, .17f, .24f, .2f}, LOUD_LEAD[5] = {.2f, .24f, .12f, .19f, .2f};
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
                    accent[k] = z * h * .15f * g2;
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
            const float fall = s.bass ? .99985f : .99979f, loud = (s.bass ? .135f : .2f) * gain[BASS], dg = gain[DRUMS];
            const int kind = s.bass;
            uint32_t p = low.p; const uint32_t d = low.d;
            float e = bassEnv, f = b1, l = b2, u = duck;
            for (int k = 0; k < count; k++) {
                e *= fall; p += d;
                const float body = sine(p);
                float x;
                if (kind == 0) x = body + sine(p * 2 + bent(body * .5f)) * .45f * e + sine(p * 3) * .2f * e * e;
                else {
                    f += (int32_t(p) * UNIT + (kind == 2 ? sine(p * 2) * .5f : 0) - f) * (.025f + .2f * e * e);
                    x = body * .6f + grit(f * (kind == 2 ? 3.f : 1.6f));
                }
                l += (x * fminf(1, e * 1.5f) - l) * .3f;
                u *= .9995f;
                dry[k] = (dry[k] + l * loud) * (1 - .4f * u * dg);
            }
            low.p = p; bassEnv = e; b1 = f; b2 = l; duck = u;
        }
        // Drums
        const float dg = gain[DRUMS], dt = half;
        {
            float e = kick, t = kickAt;
            for (int k = 0; k < count; k++) { e *= .99973f; t += dt; if (e > .003f) dry[k] += (osc(t * 46 + 1.5f * (1 - 1 / (1 + t * 42))) * e * .35f + hiss[k] * e * .12f / (1 + t * 900)) * dg; }
            kick = e; kickAt = t;
        }
        {
            float e = snare, t = snareAt;
            for (int k = 0; k < count; k++) {
                e *= .99955f; t += dt;
                if (e > .003f) { const float x = (hiss[k] * .3f + soft[k] * .05f + osc(t * 185 + .5f / (1 + t * 60)) * .13f) * e * e * dg; dry[k] += x; send[k] += x * .15f; }
            }
            snare = e; snareAt = t;
        }
        {
            float e = hat, r = ride, l = h1; const float fall = hatFall, g = gain[HAT];
            uint32_t a = bell1, b = bell2;  // two clangs for the cymbal
            for (int k = 0; k < count; k++) {
                e *= fall; r *= .99982f; a += 1057000000u; b += 1416000000u;
                const float x = hiss[k] * e * .19f + (float(int32_t(a ^ b) >> 30) + hiss[k]) * r * r * .036f;
                l += (x - l) * .7f;
                dry[k] += (x + (x - l) * .5f) * g;
            }
            hat = e; ride = r; h1 = l; bell1 = a; bell2 = b;
        }
        {
            float e = perc, t = percAt; const float f = percHz, g = gain[PERC];
            for (int k = 0; k < count; k++) {
                e *= .9991f; t += dt;
                if (e > .003f) { const float x = (osc(t * f * (1 + .25f / (1 + t * 90))) * .2f + hiss[k] * .09f) * e * e * g; dry[k] += x; send[k] += x * .5f; }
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
        if (leadEnv > .002f || leadOn > 0) switch (s.lead) {
            case 0: melody(bus, count, [&](float a, float b, int k, float e, float& open, uint32_t, uint32_t) { open = .1f + .22f * e; return a + .5f * b + hiss[k] * .25f; }); break;           // a saxophone, nearly
            case 1: melody(bus, count, [&](float a, float b, int, float, float& open, uint32_t, uint32_t) { open = .2f; return (a > .55f ? 1.3f : -.35f) + b * .4f; }); break;                  // a trumpet behind its mute
            case 2: melody(bus, count, [&](float, float, int k, float, float& open, uint32_t p, uint32_t q) { open = .7f; return sine(p) * 1.2f + sine(q) * .35f + soft[k] * .06f; }); break;   // something that whistles
            case 3: { const float h = .6f + .4f * heat; melody(bus, count, [&](float a, float b, int, float e, float& open, uint32_t, uint32_t) { open = .06f + .3f * e * h; return grit((a + b) * 2.4f); }); break; }  // a synthesiser through a broken amplifier
            default: { const float w = .7f + .3f / (1 + since * 6); melody(bus, count, [&](float a, float, int, float, float& open, uint32_t, uint32_t q) { open = .14f; return (a > 0 ? .75f : -.75f) * w + sine(q) * .3f; }); break; }  // a clarinet
        } else for (int k = 0; k < count; k++) leadEnv += (leadOn - leadEnv) * .0009f;
        // Echo, three sixteenths later
        {
            int h = head, back = head - gap; if (back < 0) back += 12000;
            float o = out1; const float c = cut, loud = 1.1f * fade;
            for (int k = 0; k < count; k++) {
                const float e = echo[back] * (1 / 32768.f);
                echo[h] = int16_t(clampf(send[k] * 2 + e * .42f, -1, 1) * 32767);
                if (++h == 12000) h = 0;
                if (++back == 12000) back = 0;
                o += (grit((dry[k] + e * .3f) * 1.6f) * loud - o) * c;  // tape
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
    float ph = 0, sp = 0, th = 0, bo = 0, ac = 0, dr = 0, ho = 0, lp1 = 0, lp2 = 0, blp = 0, dl = 0, dph = 0, hph = 0;
    struct Want { float speed, throttle, boost, drift, hover, active, squeal; };
    static void play(Motor& in, float* out, int count, const Want& w, float vol, float dt) {
        Motor m = in;  // a copy that nobody else can see stays in registers
        for (int i = 0; i < count; i++) {
            m.ac += (w.active - m.ac) * .0005f;
            if (m.ac <= .001f || vol <= 0) continue;
            m.sp += (w.speed - m.sp) * .0004f; m.th += (w.throttle - m.th) * .0008f; m.bo += (w.boost - m.bo) * .002f; m.dr += (w.drift - m.dr) * .002f; m.ho += (w.hover - m.ho) * .001f;
            m.ph += (46 + 128 * m.sp + 14 * m.th) * dt;
            if (m.ph > 200) m.ph -= 200;
            m.lp1 += (saw(m.ph) + saw(m.ph * 1.01f) * .7f + saw(m.ph * 1.5f) * .5f - m.lp1) * (.03f + .07f * m.th + .06f * m.sp);
            m.lp2 += (m.lp1 - m.lp2) * .2f;
            float x = m.lp2 * (.13f + .13f * m.th) * (1 - .5f * m.ho) + osc(m.ph * .5f) * .05f;
            const float no = m.bo > .01f || m.dr > .01f ? noise() : 0;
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
    float tune, held, send, wet0, wet1;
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
        if (c.s == SFX_NOTE1) music.climb(combo);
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
        for (int j = 0; j < slow; j++) in[j] = in[j] * .55f + band[j] * .22f;
        hall.play(in, wet, slow);
        for (int i = 0; i < len; i++) s[i] *= vs;
        Motor::play(motor, s, len, want, ve, dt);
        for (int i = 0; i < len; i++) {
            if (++mix.hold >= crush) { mix.hold = 0; mix.held = down(s[i] * 72 + .5f) * (1 / 72.f); }  // fewer steps in time and in level
            s[i] += (mix.held - s[i]) * .5f;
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
