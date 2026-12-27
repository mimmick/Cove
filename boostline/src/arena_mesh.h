#pragma once
#include "common.h"
#include <vector>

// The arena is generated, not loaded. The cars and the ball drive on the fine one. It is drawn from the same outline in about
// half as many pieces, at most a few units off, which nobody can see.
enum Surface : uint8_t { S_RAMP, S_TRIM, S_WALL, S_TOP, S_POST, S_NET, S_NETFLOOR };
struct Tri { uint16_t a, b, c; Surface surf; uint8_t shade; };
struct ArenaMesh {
    std::vector<V3> verts;
    std::vector<Tri> tris;
};
void buildArena(ArenaMesh& m, bool fine = true);
// Outline of the flat part of the floor, counter-clockwise (x, y).
void floorOutline(std::vector<V3>& floor, std::vector<V3>& ceiling);
// Lights on the walls and the ceiling, in the style of that arena: hoops across the field, a ring round the top, panels, and lines
// that lead from bumper to bumper and from pad to pad. The glow round them leaves out the thinner ones. Each four points are one quad facing into the arena, 2 * half wide.
void wallLines(std::vector<V3>& quads, float half, int style, bool glow);
// Dark plates where the side walls curve into the ceiling, and over the middle of the field
void roofPlates(std::vector<V3>& quads, int style);
// The same inside the goal at one end: 0 for y < 0, 1 for y > 0
void goalLines(std::vector<V3>& quads, int end, float half);
// Moves a point inside the arena or a goal if it is not already.
// Where the arena, as it is drawn, is met behind (x, z) on the way from its middle to the orange end
std::vector<V3> ontoWall(const std::vector<V3>& at);
V3 keepInside(V3 p, float margin);
