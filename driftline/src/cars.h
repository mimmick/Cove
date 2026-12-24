#pragma once
#include "mesh.h"
#include "cycles.h"

struct Garage { Mesh body[NUM_BODIES], wheel, wheelFar, hoop, hoopFar, flame; };
void buildGarage(MeshBuilder& b, Garage& g);
extern const V3 NOZZLE[NUM_BODIES];
extern const char* const BODY_NAMES[NUM_BODIES];
