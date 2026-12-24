#pragma once
#include "render.h"
void itemIcon(ItemKind k, float x, float y, float size, int alpha, float time);  // centred on x, y
void timeText(float seconds, char* out, int n);
extern const char* const PLACE_END[MAX_CARS];
