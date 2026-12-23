#include "audio.h"
#include <atomic>

// Two parts. Effects and the engine run at the full rate and go through a light bit crusher.
// The music, the crowd and the reverb run at half the rate, which halves their cost.
namespace {
struct Cmd { Sfx s; float g; };
Cmd ring[32];
std::atomic<unsigned> wr{0}, rd{0};
std::atomic<float> aSpeed{0}, aThrottle{0}, aBoost{0}, aActive{0}, aCrowd{0}, aTension{0};
std::atomic<float> vMaster{.8f}, vEngine{.6f}, vSfx{1}, vMusic{.6f}, vCrowd{.7f};

struct Voice { Sfx s; float g, t, ph, lp; bool on; } voice[10];
uint32_t seed = 1;
float noise() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return int32_t(seed) * (1.f / 2147483648.f); }
// Parabolic sine, x in turns
float osc(float x) { x -= floorf(x); x = x * 2 - 1; return -4 * x * (1 - fabsf(x)); }
float saw(float x) { x -= floorf(x); return x * 2 - 1; }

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
    case SFX_MOVE: len = .06f; f = 740; s = bell(2, .2f) * .17f * end(); break;
    case SFX_SELECT: len = .2f; f = t < .05f ? 587 : 880; s = bell(2, .3f) * .27f * end() * end(); break;
    case SFX_BACK: len = .18f; f = t < .05f ? 587 : 392; s = bell(2, .3f) * .25f * end() * end(); break;
    case SFX_COUNT_LOW: len = .24f; f = 440; s = low(saw(v.ph) + saw(v.ph * 1.006f), .22f) * .2f * end(); break;
    case SFX_COUNT_GO: len = .6f; f = 880; s = low(saw(v.ph) + saw(v.ph * 1.006f) + saw(v.ph * .5f), .1f + .3f * fall(6)) * .2f * end(); break;
    case SFX_JUMP: len = .15f; f = 150 + 1300 * t; s = osc(v.ph) * .36f * end() + low(noise(), .2f) * .22f * end(); break;
    case SFX_HIT:  // a thump, a click and a short ring
        len = .34f; f = 58 + 180 * fall(25);
        s = osc(v.ph) * .95f * fall(9) * end() + low(noise(), .5f) * .5f * fall(70) + osc(t * 640) * .13f * fall(28) * end();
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

// Low chords that change every eight seconds, breathing slowly
struct Music {
    Osc o[7];
    float beat = 0, l1 = 0, l2 = 0, wob = 0, tense = 0;
    void tune(float dt) {  // every 32 samples
        static const float chords[4][4] = {{55, 82.4f, 130.8f, 164.8f}, {43.65f, 87.3f, 130.8f, 174.6f}, {65.4f, 98, 130.8f, 196}, {49, 73.4f, 123.5f, 146.8f}};
        beat += dt * 32;
        if (beat >= 32) beat -= 32;
        const float* c = chords[int(beat / 8) & 3];
        const float drift = 1 + .0022f * osc(beat * .1875f);
        const float f[7] = {c[0], c[0] * 2.006f * drift, c[1] * .998f, c[2] * drift, c[2] * 1.006f, c[3] / drift, c[3] * 1.005f};
        for (int i = 0; i < 7; i++) o[i].d += int32_t(uint32_t(f[i] * dt * 4294967296.f) - o[i].d) / 12;  // glides to the next chord
        wob = .062f + .03f * osc(beat * .09375f) + .05f * tense;
        const float pulse = beat * 4 - floorf(beat * 4);  // eighths at 120, only when it matters
        duck = 1 - .55f * tense * (1 - pulse);
    }
    float duck = 1;
    float next() {
        const float bass = o[0].next() * .7f + o[1].next() + o[2].next() * .7f, pad = o[3].next() + o[4].next() + o[5].next() + o[6].next();
        l1 += (bass * .9f + pad * .42f - l1) * wob;
        l2 += (l1 - l2) * (wob * 2);
        return l2 * .27f * duck;
    }
} music;

// A few voices and a lot of noise, both shaped into a vowel. Reactions move the pitch, the vowel and the level.
struct Crowd {
    Osc o[8];
    float want[8] = {}, pitch[8] = {}, clap = 0, clapWant = 0, clapHit = 0;
    float level = 0, base = 0, heat = 0, vowel = 0, bend = 1, bendWant = 1, hold = 0, l = 0, swell = 0, voiced = 0, n1 = 0;
    Band a, b, hiss;
    void react(Sfx s, float g) {
        if (s == SFX_CHEER) { heat = fmaxf(heat, 1.15f * g); hold = 2.8f * g; vowel = 1; bend = .8f; bendWant = 1.25f; clapWant = fmaxf(clapWant, g); }
        else if (s == SFX_OOH) { heat = fmaxf(heat, .62f * g); hold = .25f; vowel = 0; bend = 1.25f; bendWant = .72f; }
        else if (s == SFX_GASP) { heat = fmaxf(heat, .72f * g); hold = .1f; vowel = .55f; bend = .9f; bendWant = 1.35f; }
        else { heat = fmaxf(heat, .5f * g); hold = .5f; vowel = .9f; bendWant = 1.1f; clapWant = fmaxf(clapWant, g); }
    }
    float k1 = 0, k2 = 0;
    void tune(float dt, float full) {  // every 32 samples
        const float step = dt * 32;
        base += (full - base) * step * 1.2f;
        if (hold > 0) hold -= step;
        else { heat -= heat * step * 1.1f; bendWant += (1 - bendWant) * step * .8f; vowel += (.35f - vowel) * step * .6f; }
        clapWant -= clapWant * step * .45f;
        clap += (clapWant - clap) * step * 2;
        bend += (bendWant - bend) * step * 3;
        swell += (noise() * .5f - swell) * step * .9f;  // the murmur is never quite steady
        const float to = base * (.3f + swell * .5f + heat);
        level += (to - level) * step * (to > level ? 9 : 2.5f);
        voiced += (heat - voiced) * step * 6;
        for (int i = 0; i < 8; i++) {
            if ((seed >> i & 63) == 0) want[i] = 1 + noise() * .13f;
            pitch[i] += (want[i] - pitch[i]) * step * 4;
            static const float at[8] = {118, 137, 156, 183, 214, 247, 281, 322};
            o[i].hz(at[i] * pitch[i] * bend, dt);
        }
        const float w = 2 * float(M_PI) * dt;
        k1 = w * lerpf(420, 820, vowel) * lerpf(1, bend, .4f);
        k2 = w * lerpf(900, 1350, vowel);
    }
    float next() {
        float v = 0;
        for (Osc& x : o) v += x.next();
        const float n = noise();
        n1 += (n - n1) * .5f;
        const float x = v * .055f * (.25f + voiced) + n1 * .9f;
        float s = a.next(x, k1, .5f) + b.next(x, k2, .45f) * .6f + hiss.next(n, .62f, .9f) * .12f * voiced;
        s *= level;
        if (clap > .02f) {  // hands: short bursts at random
            if ((seed >> 9 & 1023) < uint32_t(clap * 22)) clapHit = .5f + .5f * fabsf(n);
            clapHit *= .987f;
            s += (n - n1) * clapHit * clap * base * .22f;
        }
        return s;
    }
} crowd;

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
    if (w - rd.load(std::memory_order_acquire) >= 32) return;
    ring[w & 31] = {s, g};
    wr.store(w + 1, std::memory_order_release);
}
void audio::engine(float speed, float throttle, bool boost, bool active) {
    aSpeed = speed; aThrottle = throttle; aBoost = boost; aActive = active;
}
void audio::scene(float c, float t) { aCrowd = c; aTension = t; }
void audio::volumes(const Volumes& v) { vMaster = v.master; vEngine = v.engine; vSfx = v.sfx; vMusic = v.music; vCrowd = v.crowd; }

void audio::render(float* out, int n, int rate) {
    unsigned r = rd.load(std::memory_order_relaxed), w = wr.load(std::memory_order_acquire);
    for (; r != w; r++) {
        const Cmd c = ring[r & 31];
        if (c.s >= SFX_CHEER) { crowd.react(c.s, c.g); continue; }
        Voice* v = &voice[0];  // take a free voice, or the oldest
        for (Voice& o : voice) { if (!o.on) { v = &o; break; } if (o.t > v->t) v = &o; }
        *v = {c.s, c.g, 0, 0, 0, true};
    }
    rd.store(r, std::memory_order_release);

    static float ph = 0, sp = 0, th = 0, bo = 0, ac = 0, lp1 = 0, lp2 = 0, blp = 0;
    static float held = 0, send = 0, wet0 = 0, wet1 = 0;
    static int hold = 0, half = 0, slow = 0;
    const float dt = 1.f / rate, tsp = aSpeed, tth = aThrottle, tbo = aBoost, tac = aActive;
    const float m = vMaster * .8f, ve = vEngine, vs = vSfx, vm = vMusic, vc = vCrowd, full = aCrowd, tense = aTension;
    const int crush = rate > 32000 ? 3 : 2;  // samples per step
    for (int i = 0; i < n; i++) {
        float s = 0;
        for (Voice& v : voice) if (v.on) v.on = run(v, dt, s);
        s *= vs;
        send += s * .5f;
        ac += (tac - ac) * .0005f;
        if (ac > .001f && ve > 0) {  // a hum that climbs with speed, with a beat between two saws
            sp += (tsp - sp) * .0004f; th += (tth - th) * .0008f; bo += (tbo - bo) * .002f;
            ph += (46 + 128 * sp + 14 * th) * dt;
            if (ph > 200) ph -= 200;
            lp1 += (saw(ph) + saw(ph * 1.01f) * .7f + saw(ph * 1.5f) * .5f - lp1) * (.03f + .07f * th + .06f * sp);
            lp2 += (lp1 - lp2) * .2f;
            float x = lp2 * (.13f + .13f * th) + osc(ph * .5f) * .05f;
            if (bo > .01f) { blp += (noise() + saw(ph * 3) * .25f - blp) * .16f; x += blp * .5f * bo; }
            s += x * ac * ve;
        }
        if (++hold >= crush) { hold = 0; held = roundf(s * 72) * (1 / 72.f); }  // fewer steps in time and in level
        s += (held - s) * .5f;

        if ((half ^= 1)) {
            if (slow++ % 32 == 0) {
                music.tense += (tense - music.tense) * dt * 64 * .7f;
                music.tune(dt * 2);
                crowd.tune(dt * 2, vc > 0 ? full : 0);
            }
            const float mu = vm > 0 ? music.next() * vm : 0, cr = crowd.base > .001f || crowd.level > .001f ? crowd.next() * vc : 0;
            wet0 = wet1;
            wet1 = mu + cr + hall.next(send * .55f + cr * .3f + mu * .25f) * .75f;
            send = 0;
            s += (wet0 + wet1) * .5f;
        } else s += wet1;
        s *= m;
        out[i] = s / (1 + fabsf(s) * .35f);  // soft limit
    }
}
