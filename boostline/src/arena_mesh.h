#pragma once
#include "common.h"
#include <vector>

// The arena is generated, not loaded. The same triangles are used for the
// collision mesh and for drawing, so what you see is what you hit.
enum Surface : uint8_t { S_RAMP, S_TRIM, S_WALL, S_TOP, S_POST, S_NET, S_NETFLOOR };
struct Tri { uint16_t a, b, c; Surface surf; uint8_t shade; };
struct ArenaMesh {
    std::vector<V3> verts;
    std::vector<Tri> tris;
};
void buildArena(ArenaMesh& out);
// Outline of the flat part of the floor, counter-clockwise (x, y).
void floorOutline(std::vector<V3>& floor, std::vector<V3>& ceiling);
// Keeps a point (the camera) inside the arena or a goal.
V3 keepInside(V3 p, float margin);
