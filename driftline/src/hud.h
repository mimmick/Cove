#pragma once
#include "render.h"
void itemIcon(ItemKind k, float x, float y, float size, int alpha, float time);  // centred on x, y
void timeText(float seconds, char* out, int n);
extern const char* const PLACE_END[MAX_CARS];

// Buttons as they look on what the player holds. Each returns its width, and draws nothing while `a`, its opacity, is 0
float keyCap(float x, float y, float h, uint16_t code, uint8_t make, int a = 255);
float keyCaps(float x, float y, float h, const uint16_t* codes, int n, uint8_t make, int a = 255);
