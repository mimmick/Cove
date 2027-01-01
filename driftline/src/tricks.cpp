#include "tricks.h"

namespace {
constexpr float PI = float(M_PI), D = PI / 180;
struct Key { float t, roll, pitch, yaw; };  // degrees. Roll and yaw to the right, pitch forward: over its nose
struct Clip {
    const char* name;
    uint8_t asks, lo, hi;    // which directions of the stick, and how wild: see Kart::stunt
    float time;              // how long it takes at its own pace
    Key key[5];              // between flat at 0 and flat again at 1, or round by whole turns. The first with t = 0 is not used
};
constexpr float SLOW = 1.25f;  // how much longer than that they all take, so that there is time to see them
constexpr uint8_t N = ASK_NONE, S = ASK_SIDE, F = ASK_FRONT, B = ASK_BACK, FS = ASK_FRONT_SIDE, BS = ASK_BACK_SIDE;
// The styled ones are laid over, held a moment while they still move a little, and snapped back past the middle.
// Those that go round start with a kick, hang at the top and slow down before they are flat
constexpr Clip CLIPS[] = {
    // Whips and other ways of throwing it sideways
    {"WHIP", N | S, 0, 2, .75f, {{.3f, 40, -8, 46}, {.55f, 48, -5, 60}, {.86f, -6, 2, -6}}},
    {"BIG WHIP", S, 1, 3, .95f, {{.28f, 62, -14, 66}, {.58f, 72, -6, 100}, {.87f, -8, 3, -9}}},
    {"TABLETOP", N | S, 0, 3, .85f, {{.3f, 78, -16, 22}, {.6f, 96, -10, 32}, {.88f, -7, 2, -4}}},
    {"SCRUB", S | FS, 0, 3, .7f, {{.2f, 54, 12, -26}, {.5f, 68, 16, -36}, {.84f, -6, -3, 7}}},
    {"TAIL SWEEP", S | BS, 1, 3, 1.f, {{.34f, 26, -20, 130}, {.6f, 30, -14, 166}, {.9f, -5, 2, -8}}},
    {"TURNDOWN", BS | N, 0, 3, .9f, {{.32f, 60, -44, 70}, {.6f, 74, -52, 92}, {.88f, -6, 5, -6}}},
    {"NOSE WHIP", FS, 0, 3, .85f, {{.3f, 40, 36, 52}, {.58f, 50, 44, 74}, {.87f, -6, -4, -6}}},
    {"SWITCH WHIP", N | S, 1, 3, 1.05f, {{.24f, 46, -8, 52}, {.44f, 10, -12, 6}, {.68f, -52, -6, -58}, {.9f, 5, 2, 6}}},
    {"STALE WHIP", BS, 1, 3, 1.f, {{.26f, -34, -26, 60}, {.58f, -48, -30, 96}, {.87f, 6, 4, -8}}},
    // Nose up, nose down
    {"WHEELIE HANG", B, 0, 1, .8f, {{.3f, 0, -58, 0}, {.62f, 4, -70, 0}, {.88f, 0, 7, 0}}},
    {"CLIFF HANGER", B, 1, 3, 1.f, {{.26f, 12, -74, 0}, {.48f, -14, -88, 6}, {.68f, 10, -78, -4}, {.9f, 0, 8, 0}}},
    {"NOSE DIVE", F, 0, 1, .8f, {{.3f, 0, 50, 0}, {.62f, 4, 60, 0}, {.88f, 0, -6, 0}}},
    {"NOSE STAND TWIST", F, 1, 3, 1.05f, {{.24f, 0, 66, 40}, {.5f, 0, 74, 200}, {.76f, 0, 50, 330}, {1, 0, 0, 360}}},
    // Round its length
    {"BARREL ROLL", S, 0, 2, .68f, {{.14f, 34, -6, 6}, {.5f, 196, -12, 12}, {.8f, 330, -4, 4}, {1, 360, 0, 0}}},
    {"LAZY ROLL", S | N, 0, 2, .95f, {{.26f, 58, -14, 26}, {.46f, 104, -16, 34}, {.8f, 326, -6, 8}, {1, 360, 0, 0}}},
    {"WHIP TO ROLL", S, 1, 3, 1.f, {{.22f, -46, -8, -48}, {.38f, -50, -10, -54}, {.74f, 268, -10, -10}, {1, 360, 0, 0}}},
    {"CORKSCREW", S | BS, 1, 3, .9f, {{.16f, 44, -14, 30}, {.5f, 190, -22, 176}, {.82f, 332, -8, 336}, {1, 360, 0, 360}}},
    {"DIVE ROLL", F | FS, 1, 3, .85f, {{.2f, 40, 44, 6}, {.52f, 200, 56, 12}, {.8f, 330, 26, 6}, {1, 360, 0, 0}}},
    {"RISING ROLL", B | BS, 1, 3, .85f, {{.2f, 40, -40, 6}, {.52f, 200, -54, 12}, {.8f, 330, -22, 6}, {1, 360, 0, 0}}},
    {"DOUBLE BARREL ROLL", S, 2, 3, 1.f, {{.12f, 60, -8, 8}, {.5f, 386, -14, 14}, {.82f, 676, -4, 4}, {1, 720, 0, 0}}},
    {"ROCKET DRILL", F, 2, 3, 1.05f, {{.18f, 90, 58, 0}, {.52f, 390, 72, 0}, {.82f, 670, 30, 0}, {1, 720, 0, 0}}},
    {"HYPERDRILL", F | FS, 3, 3, 1.2f, {{.16f, 130, 56, 0}, {.52f, 590, 74, 0}, {.84f, 1030, 26, 0}, {1, 1080, 0, 0}}},
    {"TRIPLE CORKSCREW", S, 3, 3, 1.2f, {{.14f, 110, -14, 30}, {.5f, 560, -20, 180}, {.84f, 1030, -8, 336}, {1, 1080, 0, 360}}},
    // Upright, or lying on its side
    {"SPIN 360", N | S, 0, 2, .75f, {{.16f, 16, -6, 40}, {.5f, 24, -4, 196}, {.82f, 8, 0, 334}, {1, 0, 0, 360}}},
    {"SPIN 720", N, 1, 3, 1.f, {{.14f, 18, -8, 70}, {.5f, 26, -6, 384}, {.84f, 8, 0, 690}, {1, 0, 0, 720}}},
    {"TABLETOP 360", N | S, 1, 3, 1.f, {{.24f, 74, -12, 60}, {.54f, 88, -10, 200}, {.82f, 24, -2, 334}, {1, 0, 0, 360}}},
    {"FLAT SPIN", N, 2, 3, 1.05f, {{.2f, 70, -8, 110}, {.52f, 80, -6, 390}, {.84f, 22, 0, 680}, {1, 0, 0, 720}}},
    {"HELICOPTER", F | N, 2, 3, 1.05f, {{.2f, 0, 36, 110}, {.52f, 0, 46, 390}, {.84f, 0, 14, 684}, {1, 0, 0, 720}}},
    {"VORTEX", N, 3, 3, 1.2f, {{.16f, 44, -24, 140}, {.52f, 56, -26, 600}, {.86f, 14, -4, 1040}, {1, 0, 0, 1080}}},
    {"GYRO", N, 3, 3, 1.2f, {{.2f, 60, -40, 90}, {.5f, 180, 0, 360}, {.8f, 310, 34, 640}, {1, 360, 0, 720}}},
    // Backwards
    {"BACKFLIP", B, 0, 2, .78f, {{.14f, 0, -36, 0}, {.48f, 0, -190, 0}, {.8f, 0, -328, 0}, {1, 0, -360, 0}}},
    {"LAZY BACKFLIP", B, 0, 3, 1.02f, {{.24f, 6, -66, 6}, {.46f, 14, -122, 12}, {.8f, 4, -326, 2}, {1, 0, -360, 0}}},
    {"BACKFLIP WHIP", B | BS, 1, 3, 1.f, {{.2f, 34, -60, 34}, {.5f, 62, -188, 52}, {.8f, 12, -322, 8}, {1, 0, -360, 0}}},
    {"BACKFLIP TABLETOP", B, 1, 3, 1.02f, {{.2f, 40, -56, 6}, {.5f, 86, -186, 14}, {.8f, 18, -324, 4}, {1, 0, -360, 0}}},
    {"TWISTED BACKFLIP", B, 1, 3, .95f, {{.16f, 36, -40, 0}, {.5f, 186, -186, 10}, {.82f, 334, -330, 0}, {1, 360, -360, 0}}},
    {"RODEO", BS, 1, 3, 1.f, {{.18f, 40, -46, 30}, {.5f, 58, -184, 182}, {.82f, 12, -330, 334}, {1, 0, -360, 360}}},
    {"BACKFLIP 360", BS | B, 1, 3, 1.f, {{.16f, 0, -48, 20}, {.5f, 0, -190, 170}, {.82f, 0, -334, 338}, {1, 0, -360, 360}}},
    {"UNDERFLIP", BS, 1, 3, .95f, {{.18f, 60, -46, -10}, {.5f, 204, -72, -60}, {.8f, 330, -28, -14}, {1, 360, 0, 0}}},
    {"CORK 720", BS, 2, 3, 1.12f, {{.16f, 40, -34, 86}, {.5f, 64, -58, 372}, {.84f, 14, -12, 686}, {1, 0, 0, 720}}},
    {"DOUBLE BACKFLIP", B, 2, 3, 1.08f, {{.12f, 0, -66, 0}, {.5f, 0, -384, 0}, {.84f, 0, -688, 0}, {1, 0, -720, 0}}},
    {"TWISTED DOUBLE BACKFLIP", B, 3, 3, 1.2f, {{.12f, 24, -70, 0}, {.5f, 184, -384, 8}, {.84f, 338, -690, 0}, {1, 360, -720, 0}}},
    {"DOUBLE RODEO", BS, 3, 3, 1.25f, {{.14f, 30, -70, 30}, {.5f, 50, -380, 180}, {.84f, 12, -690, 336}, {1, 0, -720, 360}}},
    // Forwards
    {"FRONT FLIP", F, 0, 2, .78f, {{.14f, 0, 36, 0}, {.48f, 0, 190, 0}, {.8f, 0, 328, 0}, {1, 0, 360, 0}}},
    {"LAZY FRONT FLIP", F, 0, 3, 1.02f, {{.24f, -6, 60, 6}, {.46f, -12, 116, 12}, {.8f, -4, 326, 2}, {1, 0, 360, 0}}},
    {"FRONT FLIP WHIP", F | FS, 1, 3, 1.f, {{.2f, 34, 56, 34}, {.5f, 60, 186, 50}, {.8f, 12, 322, 8}, {1, 0, 360, 0}}},
    {"TWISTED FRONT FLIP", F, 1, 3, .95f, {{.16f, 36, 40, 0}, {.5f, 186, 186, 10}, {.82f, 334, 330, 0}, {1, 360, 360, 0}}},
    {"MISTY", FS, 1, 3, 1.f, {{.18f, 36, 46, 30}, {.5f, 50, 184, 182}, {.82f, 12, 330, 334}, {1, 0, 360, 360}}},
    {"LINCOLN LOOP", FS, 0, 3, .85f, {{.18f, 56, 14, -8}, {.5f, 196, 28, -24}, {.8f, 328, 10, -6}, {1, 360, 0, 0}}},
    {"SCREW DIVE", FS, 1, 3, .95f, {{.18f, 50, 40, 36}, {.5f, 194, 54, 180}, {.82f, 334, 20, 336}, {1, 360, 0, 360}}},
    {"DOUBLE FRONT FLIP", F, 2, 3, 1.08f, {{.12f, 0, 66, 0}, {.5f, 0, 384, 0}, {.84f, 0, 688, 0}, {1, 0, 720, 0}}},
    {"DOUBLE MISTY", FS, 2, 3, 1.2f, {{.14f, 30, 70, 30}, {.5f, 46, 380, 180}, {.84f, 12, 690, 336}, {1, 0, 720, 360}}},
    {"SYSTEM OVERRIDE", N | F, 3, 3, 1.25f, {{.14f, 40, 60, 30}, {.5f, 190, 380, 184}, {.84f, 336, 690, 336}, {1, 360, 720, 360}}},
};
constexpr int COUNT = sizeof CLIPS / sizeof *CLIPS;
static_assert(COUNT <= tricks::MAX);

// Every clip as it is played: a pose for each frame, and how it turns there over the whole of the clip
struct Track1 { Quat pose[tricks::FRAMES + 1]; V3 spin[tricks::FRAMES + 1]; };
Track1 baked[COUNT];

Quat pose(float roll, float pitch, float yaw) { return quat({0, 0, yaw * D}) * quat({0, pitch * D, 0}) * quat({-roll * D, 0, 0}); }
Quat straight(Quat q) { const float l = sqrtf(q.w * q.w + dot(q.v, q.v)); return {q.w / l, q.v * (1 / l)}; }
Quat mirrored(const Quat& q) { return {q.w, {-q.v.x, q.v.y, -q.v.z}}; }
V3 mirrored(V3 w) { return {-w.x, w.y, -w.z}; }
struct Frame { Quat pose; V3 spin; };
Frame frame(int clip, float at, int way) {
    const Track1& t = baked[clip];
    const float x = clampf(at, 0, 1) * tricks::FRAMES;
    const int i = x >= tricks::FRAMES ? tricks::FRAMES - 1 : int(x);
    const float k = x - i;
    const Quat &a = t.pose[i], &b = t.pose[i + 1];  // neighbours lie on the same side, see prepare()
    Frame o{straight({lerpf(a.w, b.w, k), lerp(a.v, b.v, k)}), lerp(t.spin[i], t.spin[i + 1], k)};
    if (way < 0) o = {mirrored(o.pose), mirrored(o.spin)};
    return o;
}
}  // namespace

Quat quat(V3 r) {
    const float a = len(r);
    return a < 1e-5f ? Quat{1, r * .5f} : Quat{cosf(a / 2), r * (sinf(a / 2) / a)};
}
V3 angle(const Quat& q) {
    const float s = len(q.v), w = q.w < 0 ? -q.w : q.w;
    if (s < 1e-5f) return q.v * (q.w < 0 ? -2.f : 2.f);
    return q.v * ((q.w < 0 ? -2 : 2) * atan2f(s, w) / s);
}

void tricks::prepare() {
    for (int c = 0; c < COUNT; c++) {
        // The keys, with a slope for each that looks at both of its neighbours. It starts and ends at rest
        Key k[7] = {};
        int n = 1;
        for (const Key& q : CLIPS[c].key) if (q.t > 0) k[n++] = q;
        if (k[n - 1].t < 1) k[n++] = {1, 0, 0, 0};
        auto value = [&](float Key::*m, float t) {
            int i = 0;
            while (i + 2 < n && k[i + 1].t < t) i++;
            auto slope = [&](int j) { return j == 0 || j == n - 1 ? 0 : (k[j + 1].*m - k[j - 1].*m) / (k[j + 1].t - k[j - 1].t); };
            const float h = k[i + 1].t - k[i].t, u = (t - k[i].t) / h, u2 = u * u, u3 = u2 * u;
            return k[i].*m * (2 * u3 - 3 * u2 + 1) + slope(i) * h * (u3 - 2 * u2 + u) + k[i + 1].*m * (3 * u2 - 2 * u3) + slope(i + 1) * h * (u3 - u2);
        };
        auto at = [&](float t) { return pose(value(&Key::roll, t), value(&Key::pitch, t), value(&Key::yaw, t)); };
        for (int f = 0; f <= FRAMES; f++) {
            const float t = float(f) / FRAMES, d = .002f, t0 = fmaxf(0, t - d), t1 = fminf(1, t + d);
            Quat q = at(t);
            if (f) if (const Quat& p = baked[c].pose[f - 1]; p.w * q.w + dot(p.v, q.v) < 0) q = {-q.w, -q.v};
            baked[c].pose[f] = q;
            baked[c].spin[f] = angle(at(t1) * ~at(t0)) * (1 / (t1 - t0));
        }
    }
}
int tricks::count() { return COUNT; }
const char* tricks::name(int c) { return CLIPS[c].name; }
int tricks::asks(int c) { return CLIPS[c].asks; }
bool tricks::fits(int c, int stunt) { return stunt >= CLIPS[c].lo && stunt <= CLIPS[c].hi; }

// Motion matching. Every clip that suits the stick is tried from several of its frames, and the best one is where the
// car could already be: near its pose now, turning the way it turns now, with as much of the clip left as there is time
int tricks::match(const Motion& m, const Kart& k, uint32_t& rng, float& at) {
    const Ask ask = asked(k.askSide, k.askPitch);
    const float left = fmaxf(k.stuntTime, .15f);
    const bool resting = m.clip < 0 && fabsf(m.whip) < .15f;
    int best = 0;
    float least = 1e9f;
    for (int c = 0; c < COUNT; c++) {
        const Clip& q = CLIPS[c];
        float cost = 0;
        if (!(q.asks & ask)) {
            const bool near = (ask == ASK_FRONT_SIDE && q.asks & (F | S)) || (ask == ASK_BACK_SIDE && q.asks & (B | S));
            cost += near ? 5 : 12;
        }
        if (!fits(c, k.stunt)) cost += 12;
        for (int j = 0; j < 4; j++) if (m.last[j] == c) cost += 2.4f - .5f * j;
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        cost += float(rng & 1023) * (1.1f / 1023);
        if (cost >= least) continue;
        for (int f = 0; f <= (resting ? 0 : FRAMES * 9 / 16); f += 2) {
            const float s = float(f) / FRAMES, rate = (1 - s) / left, pace = rate * q.time * SLOW;
            const float hurry = fabsf(logf(pace));
            float sum = cost + 1.7f * hurry * hurry + (pace > 1.35f ? 8 * (pace - 1.35f) : 0);
            if (sum >= least) break;  // from here on there is only less of it left
            const Frame o = frame(c, s, k.way);
            sum += .9f * len(angle(m.pose * ~o.pose)) + .13f * len(m.spin - o.spin * rate);
            if (sum < least) { least = sum; best = c; at = s; }
        }
    }
    return best;
}

void Motion::step(const Kart& k, float side, float pitch, uint32_t& rng) {
    const float DT = TICK_DT;
    const bool flying = !k.onGround && (k.air > .05f || k.trick > 0) && k.gone <= 0 && k.spin <= 0;
    const Quat was = pose;
    // The stick by itself: the tail swings out and the car lies over, or its nose goes up or down. It straightens out before the ground
    auto spring = [DT](float& x, float& v, float to, float K) { v += ((to - x) * K * K - v * 1.5f * K) * DT; x += v * DT; };
    const float room = flying ? smooth((k.land - .16f) / .3f) * smooth(k.air / .3f) * (k.trick > 0 ? .45f : 1) : 0;
    spring(whip, whipV, room * side, flying ? 8 : 15);
    spring(dip, dipV, room * pitch, flying ? 8 : 15);
    const Quat sway = quat({0, 0, whip * .62f}) * quat({0, -dip * .5f, 0}) * quat({-whip * .6f, 0, 0});

    Frame to{};
    if (k.trick > 0 && flying) {
        if (clip < 0 || seen != k.moves) {
            seen = k.moves;
            Quat bare = pose * ~sway;  // the stick's share stays on top
            const Quat keep = pose;
            pose = bare;
            const int old = clip;
            float from = 0;
            const int next = tricks::match(*this, k, rng, from);
            pose = keep;
            if (old >= 0 || clip != next) for (int j = 3; j > 0; j--) last[j] = last[j - 1];
            last[0] = uint8_t(next);
            clip = int8_t(next); at = from; way = k.way;
            rate = (1 - at) / fmaxf(k.stuntTime, .15f);
            const Frame o = frame(clip, at, way);
            rest = angle(bare * ~o.pose);
            restV = spin - o.spin * rate;
        }
        // It ends just before the car is down, by where that will be as seen from here
        const float want = (1 - at) / fmaxf(k.land - .07f, .05f);
        rate += (clampf(want, .55f / (CLIPS[clip].time * SLOW), 2.6f / (CLIPS[clip].time * SLOW)) - rate) * fminf(1, 7.2f * DT);
        at = fminf(1, at + rate * DT);
        to = frame(clip, at, way);
    } else if (clip >= 0) {  // down, or hit: whatever is left goes in a moment
        rest = angle(pose * ~sway);
        restV = spin * .35f;
        clip = -1; at = 0;
    }
    const float K = clip >= 0 ? clampf(4.2f / fmaxf(k.land, .1f), 6.5f, 13) : 15;
    if (dot(rest, rest) + dot(restV, restV) > 1e-6f) { restV += (rest * -(K * K) - restV * (2 * K)) * DT; rest += restV * DT; } else rest = restV = {};
    pose = straight(quat(rest) * to.pose * sway);
    if (k.trick <= 0 && !flying && dot(pose.v, pose.v) < 1e-6f) pose = {};
    spin = angle(pose * ~was) * (1 / DT);
}
