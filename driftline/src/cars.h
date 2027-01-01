#pragma once
#include "mesh.h"
#include "vehicles.h"

struct Garage { Mesh body[VEHICLE_LEVELS][NUM_BODIES], wheel, wheelFar, fullWheel, fullWheelFar, hoop, hoopFar, bars, flame; };
void buildGarage(MeshBuilder& b, Garage& g);
static_assert(sizeof VEHICLES / sizeof *VEHICLES == NUM_BODIES);
