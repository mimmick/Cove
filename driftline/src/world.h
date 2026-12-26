// The model of a track and everything round it, made from its samples when it loads.
#pragma once
#include "mesh.h"

struct Pack {  // triangles over a list of distinct points, so that a shared corner is stored and worked out once
    std::vector<SV> points;
    std::vector<uint16_t> index;
    Mesh add(const MeshBuilder& b, const Mesh& m);  // moves one model in
};
struct Chunk { V3 centre; float radius; Mesh mesh; };
// What moves in the background. It is only there to be looked at
enum PropKind : uint8_t { PR_DRONE, PR_HAULER, PR_RAY, PR_SHARD, PR_ROBOT, PR_ARMS, PR_GEAR, PR_CRANE, NUM_PROPS };
struct Mover {
    PropKind kind;
    bool flies;                     // along the road through the air, or on its own spot
    V3 at;
    float yaw, size, phase, speed, lat, height;
};
struct Lamp { V3 at; float size; uint32_t c; int power; };  // light that spills from something bright
struct World {
    static constexpr int AIR = 160;
    Pack pack;
    V3 origin;                      // what every point is relative to
    std::vector<Chunk> road, city;
    std::vector<Mesh> hazards;      // one for each hazard of the track, at its own centre
    Mesh traffic[NUM_LOOKS][2];     // the city's machines: what goes in front, and what it pulls
    std::vector<Mesh> features;     // the pads that move, or are not there in every lap: one for each feature, empty for the rest
    std::vector<Mover> movers;
    std::vector<Lamp> lamps;
    std::vector<V3> air;            // the way of what flies, a loop over the track
    Mesh prop[NUM_PROPS];
    Mesh sky, ground;
};
void buildWorld(const Track& t, World& w);
void buildSky(MeshBuilder& b, const Theme& t);
