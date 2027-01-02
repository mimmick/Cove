#include "foresight.h"
#ifndef NO_NET
#include "foresight_net.h"
#include "foresight_net_v2.h"
#include "foresight_net_mixed.h"
#include "foresight_net_solo.h"
#include "foresight_net_team.h"
#endif
#include <algorithm>

using namespace field;

namespace foresight {
void look(const Snapshot& s, const BallPath& path, int team, float* in) {
    const float side = team ? -1.f : 1.f, mx = s.ballPos.x < 0 ? -1.f : 1.f;
    auto turn = [&](V3 v) { return V3(v.x * mx, v.y * side, v.z); };
    const V3 b = turn(s.ballPos), v = turn(s.ballVel);
    float* o = in;
    *o++ = b.x / 3000; *o++ = b.y / Y; *o++ = b.z / 1000;
    *o++ = v.x / 2500; *o++ = v.y / 2500; *o++ = v.z / 1500;
    *o++ = path.goal < 0 ? 0 : (path.goal == 1 - team ? 1 : -1) * (1.2f - path.goalTime / 3);
    *o++ = s.numCars / 10.f;
    for (int t = 0; t < 2; t++, o += TEAM) {  // ours, then theirs
        const float way = t ? -1.f : 1.f;     // where that team attacks, in the turned field
        int first = -1, n = 0, behind = 0;
        float r1 = 3.6f, r2 = 3.6f, fuel = 0, deep = 0, line = 1, near = 1e9f;
        const V3 goalLine = norm(V3(0, -way * Y, 0) - flat(b));
        for (int i = 0; i < s.numCars; i++) {
            const CarView& c = s.cars[i];
            if ((c.team == team) == (t == 1)) continue;
            n++;
            if (c.demoed) continue;
            const float r = fminf(path.reach[i], 3.6f);
            if (first < 0 || r < r1) { r2 = r1; r1 = r; first = i; } else r2 = fminf(r2, r);
            const V3 p = turn(c.pos);
            const float back = (b.y - p.y) * way;  // how far on its own side of the ball
            fuel += c.boost;
            behind += back > 0;
            deep = fmaxf(deep, back);
            // How far off the straight line from the ball to its goal the best defender is
            const float along = dot(flat(p - b), goalLine);
            if (along > 0) line = fminf(line, len(flat(p - b) - goalLine * along) / 2500);
            near = fminf(near, len(flat(p) - V3(0, -way * Y, 0)));
        }
        o[0] = r1 / 2; o[1] = r2 / 2;
        o[2] = o[3] = o[4] = o[5] = o[6] = 0;
        if (first >= 0) {
            const CarView& c = s.cars[first];
            const V3 to = b - turn(c.pos), d = norm(to);
            o[2] = dot(d, norm(V3(0, way * (Y + 100), 0) - b));  // whether it stands behind the ball for a shot
            o[3] = dot(turn(c.vel), d) / 2000;
            o[4] = c.boost / 200;
            o[5] = fminf(len(to), 3000) / 1500;
            o[6] = c.onGround;
        }
        o[7] = n ? float(behind) / n : 0;
        o[8] = behind > 1;
        o[9] = fminf(deep, 6000) / 4000;
        o[10] = line;
        o[11] = fminf(near, 6000) / 4000;
        o[12] = n ? fuel / n / 200 : 0;
        // Whether anybody is there before a ball that goes in
        const bool in = path.goal >= 0 && path.goal == (t ? 1 - team : team);
        o[13] = in ? clampf(path.goalTime - r1, -1, 1) : 0;
    }
}
#ifndef NO_NET
static float side(const float* in) {
    float a[H1], b[H2], out = W3[H2] * S3;
    for (int k = 0; k < H1; k++) {
        const int8_t* w = W1 + k * (INPUTS + 1);
        float x = w[INPUTS];
        for (int i = 0; i < INPUTS; i++) x += w[i] * in[i];
        a[k] = fmaxf(x * S1, 0);
    }
    for (int k = 0; k < H2; k++) {
        const int8_t* w = W2 + k * (H1 + 1);
        float x = w[H1];
        for (int i = 0; i < H1; i++) x += w[i] * a[i];
        b[k] = fmaxf(x * S2, 0);
        out += W3[k] * S3 * b[k];
    }
    return out;
}
// The same small int8 architecture; alternate weights learned from the new bots' self-play.
static float sideV2(const float* in) {
    namespace n=foresight_v2;
    float a[n::H1], b[n::H2], out=n::W3[n::H2]*n::S3;
    for(int k=0;k<n::H1;k++){
        const int8_t* w=n::W1+k*(INPUTS+1);float x=w[INPUTS];
        for(int i=0;i<INPUTS;i++)x+=w[i]*in[i];
        a[k]=fmaxf(x*n::S1,0);
    }
    for(int k=0;k<n::H2;k++){
        const int8_t* w=n::W2+k*(n::H1+1);float x=w[n::H1];
        for(int i=0;i<n::H1;i++)x+=w[i]*a[i];
        b[k]=fmaxf(x*n::S2,0);out+=n::W3[k]*n::S3*b[k];
    }
    return out;
}
float valueV2(const Snapshot& s, const BallPath& path, int team) {
    float in[INPUTS],x[2];
    for(int t=0;t<2;t++){look(s,path,t?1-team:team,in);x[t]=sideV2(in);}
    return tanhf(x[0]-x[1]);
}
static float sideMixed(const float* in) {
    namespace n=foresight_mixed;
    float a[n::H1], b[n::H2], out=n::W3[n::H2]*n::S3;
    for(int k=0;k<n::H1;k++){
        const int8_t* w=n::W1+k*(INPUTS+1);float x=w[INPUTS];
        for(int i=0;i<INPUTS;i++)x+=w[i]*in[i];
        a[k]=fmaxf(x*n::S1,0);
    }
    for(int k=0;k<n::H2;k++){
        const int8_t* w=n::W2+k*(n::H1+1);float x=w[n::H1];
        for(int i=0;i<n::H1;i++)x+=w[i]*a[i];
        b[k]=fmaxf(x*n::S2,0);out+=n::W3[k]*n::S3*b[k];
    }
    return out;
}
// Learned from matches of the bots that see the ball's true path: one network for 1v1 and one for everything larger
template <int H1, int H2> static float through(const int8_t* W1, const int8_t* W2, const int8_t* W3, float S1, float S2, float S3, const float* in) {
    float a[H1], b[H2], out = W3[H2] * S3;
    for (int k = 0; k < H1; k++, W1 += INPUTS + 1) {
        float x = W1[INPUTS];
        for (int i = 0; i < INPUTS; i++) x += W1[i] * in[i];
        a[k] = fmaxf(x * S1, 0);
    }
    for (int k = 0; k < H2; k++, W2 += H1 + 1) {
        float x = W2[H1];
        for (int i = 0; i < H1; i++) x += W2[i] * a[i];
        b[k] = fmaxf(x * S2, 0);
        out += W3[k] * S3 * b[k];
    }
    return out;
}
float valueNew(const Snapshot& s, const BallPath& path, int team) {
    float in[INPUTS], x[2];
    for (int t = 0; t < 2; t++) {
        look(s, path, t ? 1 - team : team, in);
        { namespace n = foresight_solo; if (s.numCars <= 2) { x[t] = through<n::H1, n::H2>(n::W1, n::W2, n::W3, n::S1, n::S2, n::S3, in); continue; } }
        namespace n = foresight_team;
        x[t] = through<n::H1, n::H2>(n::W1, n::W2, n::W3, n::S1, n::S2, n::S3, in);
    }
    return tanhf(x[0] - x[1]);
}
float valueMixed(const Snapshot& s, const BallPath& path, int team) {
    float in[INPUTS],x[2];
    for(int t=0;t<2;t++){look(s,path,t?1-team:team,in);x[t]=sideMixed(in);}
    return tanhf(x[0]-x[1]);
}
float value(const Snapshot& s, const BallPath& path, int team) {
    float in[INPUTS], x[2];
    for (int t = 0; t < 2; t++) { look(s, path, t ? 1 - team : team, in); x[t] = side(in); }
    return tanhf(x[0] - x[1]);  // the same situation is just as good for one as it is bad for the other
}
#endif
}
