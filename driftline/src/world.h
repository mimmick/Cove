// The model of a track and everything round it, made from its samples when it loads.
#pragma once
#include "mesh.h"

const V3 SUN = norm(V3(.35f, -.45f, .82f));
struct Pack {  // triangles over a list of distinct points, so that a shared corner is stored and worked out once
    std::vector<SV> points;
    std::vector<uint16_t> index;
    int base = 0;  // what the newest models count their points from. Many share one, so that drawing one after another needs no new pointers
    int room(int corners) { if (int(points.size()) - base + corners > 65536) base = int(points.size()); return base; }
    // Moves one model in. The light on one that stands still never changes, so it is worked out here, and neighbours of the
    // same colour can share their corners however they are turned
    Mesh add(const MeshBuilder& b, const Mesh& m, bool still = false);
};
struct Chunk {
    static constexpr int FINE = 4;
    static constexpr float FROM[FINE] = {4500, 9000, 17000, 26000};  // beyond these, what is thinner than THIN is left out: about half a pixel. All for a picture 1280 wide, see `sharp` in render.cpp
    static constexpr float THIN[FINE] = {4, 8, 15, 23};
    static constexpr float BLEND = 500;                                // over how much further one gives way to the other
    static constexpr float ROUGH = 4000;                              // and beyond this the second version is drawn, if there is one
    V3 centre; float radius = 0;
    struct Version {
        Mesh mesh{0, 0, 0};
        int upTo[FINE] = {};  // the thinnest come last, so that drawing can stop before them
    } version[2];
    Mesh light{0, 0, 0};      // what is only light: the glow round what lies on the road, and panes of glass
};
// What moves in the background. It is only there to be looked at
enum PropKind : uint8_t { PR_DRONE, PR_HAULER, PR_RAY, PR_SHARD, PR_ROBOT, PR_ARMS, PR_GEAR, PR_CRANE, PR_BLOCKS, PR_CRITTER, PR_TOP, NUM_PROPS };
struct Mover {
    PropKind kind;
    bool flies;                     // along the road through the air, or on its own spot
    V3 at;
    float yaw, size, phase, speed, lat, height;
};
struct World {
    static constexpr int AIR = 160;
    Pack pack;
    V3 origin;                      // what every point is relative to
    std::vector<Chunk> road, city;
    std::vector<Mesh> hazards;      // one for each hazard of the track, at its own centre
    Mesh traffic[NUM_LOOKS][2];     // the city's machines: what goes in front, and what it pulls
    std::vector<Mesh> features;     // the pads that move, or are not there in every lap: one for each feature, empty for the rest
    std::vector<V3> featureAt, hazardAt;  // where each one is, to leave out quickly what is not in the picture
    std::vector<Mover> movers;
    std::vector<V3> air;            // the way of what flies, a loop over the track
    Mesh prop[NUM_PROPS];
    Mesh sky, ground;
    // What of the sky can be in the picture, looking each way round: the same triangles in the same order, without the rest
    static constexpr int WAYS = 24;
    static constexpr float WIDE = 64 * float(M_PI) / 180;  // how far each reaches to either side
    Mesh skyWay[WAYS];
};
// What light a thing that lies on the road throws round itself, or 0
inline uint32_t glowOf(FeatureKind k) { return k == FT_DASH ? 0xff4fa8 : k == FT_KICK ? 0x5cffe0 : k == FT_CHARGE ? 0x7dffb2 : k == FT_BELT ? 0x7a7aff : k == FT_CHAMBER ? 0x8f9bff : k == FT_SLUDGE ? 0xff9a3a : 0; }
void buildWorld(const Track& t, World& w);
void buildSky(MeshBuilder& b, const Theme& t);
