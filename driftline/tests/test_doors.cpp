// The ways into and out of every backdoor, straight and mirrored: lanes over their whole width and at the height of
// a car, against everything solid and everything drawn. Nothing may stand in any of them.
#include "../src/world.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
struct Face { V3 a, b, c; };
static bool meets(V3 p, V3 q, const Face& t) {
    const V3 e1 = t.b - t.a, e2 = t.c - t.a, d = q - p, h = cross(d, e2), s = p - t.a, k = cross(s, e1);
    const float a = dot(e1, h);
    if (fabsf(a) < 1e-3f) return false;
    const float u = dot(s, h) / a, v = dot(d, k) / a, x = dot(e2, k) / a;
    return u >= 0 && v >= 0 && u + v <= 1 && x >= 0 && x <= 1;
}
int main(int argc, char** argv) {
    const int only = argc > 1 ? atoi(argv[1]) : -1;
    bool ok = true;
    for (int id = 0; id < NUM_TRACKS; id++) for (int mirror = 0; mirror < 2; mirror++) {
        if (only >= 0 && id != only) continue;
        static Track t;
        t.build(id, mirror);
        std::vector<Face> all[2];  // solid, drawn
        TrackMesh m;
        t.collision(m);
        for (const auto* l : {&m.tris, &m.walls}) for (const Tri& q : *l) all[0].push_back({m.verts[q.a], m.verts[q.b], m.verts[q.c]});
        World w;
        buildWorld(t, w);
        for (const auto* list : {&w.road, &w.city})
            for (const Chunk& q : *list)
                for (int i = 0; i + 2 < q.version[0].mesh.count; i += 3) {
                    const Mesh& c = q.version[0].mesh;
                    auto at = [&](int j) { const SV& s = w.pack.points[c.base + w.pack.index[c.first + i + j]]; return V3(s.x, s.y, s.z) + w.origin; };
                    all[1].push_back({at(0), at(1), at(2)});
                }
        int bad[2] = {}, lanes = 0;
        for (const Cut& c : t.cuts) for (int out = 0; out < 2; out++) {
            const Cut::Mouth& o = c.mouth[out];
            constexpr int R = Cut::Mouth::ROWS;
            const V3 u = c.sample[o.join].u, middle = o.at(R / 2, o.cols() / 2);
            std::vector<Face> near[2];
            for (int k = 0; k < 2; k++) for (const Face& q : all[k]) if (len((q.a + q.b + q.c) * (1 / 3.f) - middle) < 3200) near[k].push_back(q);
            for (int lane = 0; lane < 9; lane++) {
                const float x = (.12f + .76f * lane / 8) * o.cols();
                const int j = std::min(int(x), o.cols() - 1);
                auto row = [&](int r) { return lerp(o.at(r, j), o.at(r, j + 1), x - j); };
                std::vector<V3> way;  // from the road, over the mouth and on into the backdoor
                const V3 d = norm(row(1) - row(0));
                for (int b = 4; b > 0; b--) {
                    const Track::Place q = t.locate(row(0) - d * (b * 150.f), t.wrap(o.first));
                    const Sample s = t.at(q.s);
                    if (fabsf(q.lat) < s.half - 60) way.push_back(t.surface(s, q.lat));
                }
                for (int r = 0; r <= R; r++) way.push_back(row(r));
                const float side = dot(row(R) - c.sample[o.join].pos, c.sample[o.join].r);
                for (int b = 1; b < 6; b++) { const Sample& s = c.sample[o.join + (out ? -b : b)]; way.push_back(s.pos + s.r * side); }
                for (float h : {18.f, 35.f, 60.f, 95.f, 150.f}) {
                    lanes++;
                    for (int k = 0; k < 2; k++)
                        for (const Face& q : near[k]) for (size_t i = 0; i + 1 < way.size(); i++) if (len(way[i + 1] - way[i]) < 400 && meets(way[i] + u * h, way[i + 1] + u * h, q)) {
                            bad[k]++;
                            if (argc > 2) printf("  way %d %s, %s, lane %d, %.0f high, step %d of %d, at s %.0f, piece %.0f %.0f %.0f / %.0f %.0f %.0f / %.0f %.0f %.0f from there\n", int(&c - t.cuts.data()), out ? "out" : "in", k ? "drawn" : "solid", lane, h, int(i), int(way.size()), t.sample[t.wrap(o.first)].s, q.a.x - way[i].x, q.a.y - way[i].y, q.a.z - way[i].z, q.b.x - way[i].x, q.b.y - way[i].y, q.b.z - way[i].z, q.c.x - way[i].x, q.c.y - way[i].y, q.c.z - way[i].z);
                        }
                }
            }
        }
        float reach = 0;  // the model counts in 16 bits from the middle of the track
        auto far = [&](const Sample& k) { for (float e : {-1.f, 1.f}) { const V3 p = k.pos + k.r * (e * (k.half + 600)); reach = fmaxf(reach, fmaxf(fabsf(p.x - (t.lo.x + t.hi.x) / 2), fabsf(p.y - (t.lo.y + t.hi.y) / 2))); } };
        for (const Sample& k : t.sample) far(k);
        for (const Cut& c : t.cuts) for (const Sample& k : c.sample) far(k);
        if (reach > 32300) { printf("  it reaches %.0f from its middle, which is too far\n", reach); bad[0]++; }
        for (const Cut& c : t.cuts) if (c.from == c.to) { printf("  a way that never leaves the road\n"); bad[0]++; }
        const bool good = !bad[0] && !bad[1] && lanes;
        ok &= good;
        printf("%s %-19s%s backdoor: %d lanes in and out, %d blocked by something solid, %d by something drawn\n", good ? "ok  " : "FAIL", TRACKS[id].name, mirror ? " mirrored" : "", lanes, bad[0], bad[1]);
    }
    return !ok;
}
