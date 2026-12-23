#include "audio.h"
#include <atomic>

namespace {
struct Cmd { Sfx s; float g; };
Cmd ring[32];
std::atomic<unsigned> wr{0}, rd{0};
std::atomic<float> aSpeed{0}, aThrottle{0}, aBoost{0}, aActive{0}, vMaster{.8f}, vEngine{.6f}, vSfx{1};

struct Voice { Sfx s; float g, t, ph, lp; bool on; } voice[10];
uint32_t seed = 1;
float noise() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return int32_t(seed) * (1.f / 2147483648.f); }
// Parabolic sine, x in turns
float osc(float x) { x -= floorf(x); x = x * 2 - 1; return -4 * x * (1 - fabsf(x)); }
float tri(float x) { x -= floorf(x); return 4 * fabsf(x - 0.5f) - 1; }
float sq(float x) { x -= floorf(x); return x < 0.5f ? 1.f : -1.f; }

// One sample of a voice. Returns false when it has finished.
bool run(Voice& v, float dt, float& out) {
    float t = v.t, s = 0, f = 0, len = 0.2f;
    auto fall = [&](float k) { return 1 / (1 + t * k + t * t * k * k); };
    auto low = [&](float x, float a) { return v.lp += (x - v.lp) * a; };
    switch (v.s) {
    case SFX_MOVE: len = .05f; f = 620; s = tri(v.ph) * .25f * (1 - t / len); break;
    case SFX_SELECT: len = .13f; f = t < .05f ? 520 : 780; s = tri(v.ph) * .35f * (1 - t / len); break;
    case SFX_BACK: len = .12f; f = t < .05f ? 520 : 350; s = tri(v.ph) * .3f * (1 - t / len); break;
    case SFX_COUNT_LOW: len = .18f; f = 440; s = sq(v.ph) * .14f * (1 - t / len); break;
    case SFX_COUNT_GO: len = .45f; f = 880; s = sq(v.ph) * .15f * (1 - t / len); break;
    case SFX_JUMP: len = .13f; f = 160 + 1500 * t; s = osc(v.ph) * .4f * (1 - t / len) + low(noise(), .2f) * .2f * (1 - t / len); break;
    case SFX_HIT: len = .32f; f = 60 + 170 * fall(25); s = osc(v.ph) * .95f * fall(9) * (1 - t / len) + low(noise(), .5f) * .5f * fall(70); break;
    case SFX_BOUNCE: len = .2f; f = 80 + 90 * fall(30); s = osc(v.ph) * .55f * fall(14) * (1 - t / len); break;
    case SFX_PAD: len = .1f; f = 900 + 3000 * t; s = osc(v.ph) * .16f * (1 - t / len); break;
    case SFX_PAD_BIG: len = .35f; f = t < .08f ? 520 : t < .16f ? 780 : 1040; s = tri(v.ph) * .3f * (1 - t / len); break;
    case SFX_GOAL: {
        len = 1.8f;
        static const float notes[4] = {262, 330, 392, 523};
        f = notes[t < .54f ? int(t / .18f) : 3];
        s = low(noise(), .06f) * 2.4f * fall(3) * (1 - t / len) + (sq(v.ph) + tri(v.ph * 1.5f)) * .09f * (1 - t / len);
        break;
    }
    case SFX_DEMO: len = .8f; f = 45 + 80 * fall(9); s = low(noise(), .12f) * 1.6f * fall(5) * (1 - t / len) + osc(v.ph) * .6f * fall(5) * (1 - t / len); break;
    case SFX_WHISTLE: len = .6f; f = 1500 + 60 * osc(t * 28); s = osc(v.ph) * .22f * fminf(1, (len - t) * 12); break;
    case SFX_SONIC: len = .5f; f = 70 + 260 * t; s = low(noise(), .06f + .5f * t) * .9f * (1 - t / len) * fminf(1, t * 30) + osc(v.ph) * .3f * (1 - t / len); break;
    case SFX_RESET: len = .32f; f = t < .07f ? 660 : t < .14f ? 990 : 1320; s = tri(v.ph) * .3f * (1 - t / len); break;
    case SFX_WARN: len = .5f; f = t < .2f ? 587 : 784; s = (tri(v.ph) + sq(v.ph) * .3f) * .24f * (1 - t / len); break;
    default: return false;
    }
    v.ph += f * dt;
    v.t += dt;
    out += s * v.g;
    return v.t < len;
}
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
void audio::volumes(float m, float e, float s) { vMaster = m; vEngine = e; vSfx = s; }

void audio::render(float* out, int n, int rate) {
    unsigned r = rd.load(std::memory_order_relaxed), w = wr.load(std::memory_order_acquire);
    for (; r != w; r++) {
        Voice* v = &voice[0];  // take a free voice, or the oldest
        for (Voice& c : voice) { if (!c.on) { v = &c; break; } if (c.t > v->t) v = &c; }
        *v = {ring[r & 31].s, ring[r & 31].g, 0, 0, 0, true};
    }
    rd.store(r, std::memory_order_release);

    static float ph = 0, sp = 0, th = 0, bo = 0, ac = 0, lp1 = 0, lp2 = 0, blp = 0;
    const float dt = 1.f / rate, tsp = aSpeed, tth = aThrottle, tbo = aBoost, tac = aActive;
    const float m = vMaster * .8f, ve = vEngine, vs = vSfx;
    for (int i = 0; i < n; i++) {
        float s = 0;
        for (Voice& v : voice) if (v.on) v.on = run(v, dt, s);
        s *= vs;
        ac += (tac - ac) * .0005f;
        if (ac > .001f && ve > 0) {
            sp += (tsp - sp) * .0004f; th += (tth - th) * .0008f; bo += (tbo - bo) * .002f;
            ph += (42 + 125 * sp + 14 * th) * dt;
            if (ph > 64) ph -= 64;
            float saw = (ph - floorf(ph)) + (ph * 1.5f - floorf(ph * 1.5f)) - 1;
            lp1 += (saw - lp1) * (.04f + .09f * th + .05f * sp);
            lp2 += (lp1 - lp2) * .2f;
            float x = lp2 * (.16f + .16f * th);
            if (bo > .01f) { blp += (noise() - blp) * .16f; x += blp * .55f * bo; }
            s += x * ac * ve;
        }
        s *= m;
        out[i] = s / (1 + fabsf(s) * .35f);  // soft limit
    }
}
