#pragma once
#include "mesh.h"
#include "vehicles.h"

struct Garage { Mesh body[NUM_BODIES], wheel, wheelFar, hoop, hoopFar, flame; };
void buildGarage(MeshBuilder& b, Garage& g);
static_assert(sizeof VEHICLES / sizeof *VEHICLES == NUM_BODIES);
