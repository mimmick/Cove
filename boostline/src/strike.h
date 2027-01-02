#pragma once
#include "bot.h"

// Hits, imagined before they are made. A car that jumps, flips or just drives on and the ball are followed for a moment with the
// rules that the physics use, until they meet, and then the ball's new way is worked out as the physics would. A few microseconds
// each, so a bot can try a handful of flips in its head and make the one that sends the ball where it wants it.
namespace strike {
struct Plan { int hold = 0, wait = 0; float pitch = 0, yaw = 0; bool flip = false, led = false; V3 to; };  // wait: ticks until the jump. led: it steers at `to`
struct Result { bool hit = false; float when = 0; V3 ball, at; };                        // the ball's speed after it, and where

inline V3 turned(V3 v, V3 axis, float a) {  // round a unit axis
    const float c = cosf(a), s = sinf(a);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1 - c));
}
inline Result imagine(const CarView& c, V3 half, V3 off, V3 ball, V3 ballVel, const Plan& plan, float steer, float most) {
    constexpr float DT = 1 / 120.f, R = 91.25f, CAR = 180, BALL = 30, G = -650;
    V3 p = c.pos, v = c.vel, f = c.rot.f, r = c.rot.r, u = c.rot.u, w;
    Result out;
    const V3 ahead = norm(flat(f)), right(-ahead.y, ahead.x, 0);
    bool up = false;
    int since = -1;  // ticks since the flip began
    float drawn = 0; // by the help that flips at the ball get
    for (int t = 0; t * DT < most; t++) {
        const int j = plan.flip || plan.hold ? t - plan.wait : -1;
        if (j == 0) { v += u * 291.7f; up = true; }
        if (!up) {  // on its wheels: the tyres hold it in line, and it turns as far as its speed lets it
            const float go = dot(v, f), a = fabsf(go), tight = a < 500 ? .0069f - a * 5.8e-6f : a < 1000 ? .0056f - a * 3.25e-6f : a < 1750 ? .0036f - a * 1.4e-6f : .0018f - a * 4e-7f;
            if (plan.led) {
                const V3 way = plan.to - p;
                steer = clampf(atan2f(dot(way, r), dot(way, f)) * 3.5f, -1, 1);
            }
            const float yaw = steer * tight * go * DT;
            f = turned(f, u, yaw); r = turned(r, u, yaw);
            w = u * (yaw / DT);
            v = f * fminf(go + ((c.boosting ? 991.f : 0.f) + (go < 1400 ? fminf(1600 - go, 1600) * fminf(1, (1410 - go) / 10) : 0.f)) * DT, 2300) + r * (dot(v, r) * .93f);
        } else {
            v.z += G * DT;
            if (j < plan.hold) v += u * (1458 * DT);
            if (plan.flip && j == plan.hold + 4) {
                since = 0;
                const float share = clampf(fabsf(dot(v, f)) / 2300, 0, 1);
                v += ahead * (-plan.pitch * 500) + right * (plan.yaw * 500 * (1 + .9f * share));
                if (len(v) > 2300) v = norm(v) * 2300;
            }
            if (since >= 0) {
                // It tumbles at full speed almost at once: nose down for a flip ahead, over its side for one to the side
                w = norm(r * -plan.pitch * 1.f + f * -plan.yaw) * fminf(5.5f, 2.f * (since + 1));
                if (since >= 18 && since < 78 && (v.z < 0 || since < 25)) v.z *= .65f;
                since++;
                const V3 to = ball - p, rel = v - ballVel;
                const float d = len(to), in = dot(rel, to) / fmaxf(d, 1);
                if (d < arcade::RED_REACH && in > 150 && in > .6f * len(rel) && drawn < arcade::RED_MOST) {
                    const V3 along = norm(rel), miss = to - along * dot(to, along);
                    const float add = fminf(arcade::RED_PULL * clampf((arcade::RED_REACH - d) / 160, .35f, 1) * DT, arcade::RED_MOST - drawn);
                    v += norm(to * (1 / fmaxf(d, 1)) + miss * (1 / 50.f)) * add;
                    drawn += add;
                }
            } else w = w * .98f;
            const float turn = len(w) * DT;
            if (turn > 1e-5f) { const V3 a = norm(w); f = turned(f, a, turn); r = turned(r, a, turn); u = turned(u, a, turn); }
        }
        p += v * DT;
        ballVel.z += G * DT;
        ball += ballVel * DT;
        if (ball.z < 93 && ballVel.z < 0) { ball.z = 93; ballVel.z = ballVel.z < -60 ? ballVel.z * -.6f : 0; }
        const V3 mid = p + f * off.x + u * off.z, d = ball - mid;
        if (dot(d, d) > 200 * 200) continue;
        const V3 on = mid + f * clampf(dot(d, f), -half.x, half.x) + r * clampf(dot(d, r), -half.y, half.y) + u * clampf(dot(d, u), -half.z, half.z);
        const V3 gap = ball - on;
        const float far = len(gap);
        if (far > R || far < 1) continue;
        const V3 n = gap * (1 / far), arm = on - p, rel = v + cross(w, arm) - ballVel;
        const float in = dot(rel, n);
        V3 dv;
        if (in > 0) {
            // The box's own resistance to being turned by the hit
            const V3 h = half, tq = cross(arm, n);
            const float ix = CAR / 3 * (h.y * h.y + h.z * h.z), iy = CAR / 3 * (h.x * h.x + h.z * h.z), iz = CAR / 3 * (h.x * h.x + h.y * h.y);
            const float ang = dot(tq, f) * dot(tq, f) / ix + dot(tq, r) * dot(tq, r) / iy + dot(tq, u) * dot(tq, u) / iz;
            const float J = in / (1 / BALL + 1 / CAR + ang);
            const V3 side = rel - n * in;
            dv = n * (J / BALL);
            if (len(side) > 1) dv += norm(side) * (fminf(2 * J, len(side) / (3.5f / BALL + 1 / CAR)) / BALL);
        }
        V3 push = (ball - p);
        push.z *= .35f;
        push = norm(push);
        push = norm(push - f * (dot(push, f) * .35f));
        const float close = fminf(len(ballVel - v), 4600);
        const float share = close < 500 ? .65f : close < 2300 ? .65f - (close - 500) * (.1f / 1800) : .55f - (close - 2300) * (.25f / 2300);
        out.hit = true;
        out.when = (t + 1) * DT;
        out.ball = ballVel + (dv + push * (close * share)) * (since >= 0 ? 1.1f : 1.f);
        out.at = ball;
        return out;
    }
    return out;
}
}
