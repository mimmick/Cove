// The model of a track and everything round it, made from its samples when it loads.
#pragma once
#include "mesh.h"

struct Pack {  // triangles over a list of distinct points, so that a shared corner is stored and worked out once
    std::vector<SV> points;
    std::vector<uint16_t> index;
    Mesh add(const MeshBuilder& b, const Mesh& m);  // moves one model in
};
struct Chunk { V3 centre; float radius; Mesh mesh; };
struct World {
    Pack pack;
    V3 origin;                      // what every point is relative to
    std::vector<Chunk> road, city;
    std::vector<Mesh> hazards;      // one for each hazard of the track, at its own centre
    Mesh traffic[NUM_LOOKS][2];     // the city's machines: what goes in front, and what it pulls
    Mesh sky, ground;
};
void buildWorld(const Track& t, World& w);
void buildSky(MeshBuilder& b, const Theme& t);
