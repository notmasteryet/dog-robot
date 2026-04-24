#pragma once
#include <stdint.h>

// Leg indices
#define LEG_FL 0   // front-left
#define LEG_FR 1   // front-right
#define LEG_BL 2   // back-left
#define LEG_BR 3   // back-right

bool servo_control_init();

// pct: 0.0 = fully down, 100.0 = fully up
void servo_set_leg(int leg, float pct);

// pct: 0.0 = full back, 50.0 = center, 100.0 = full forward
void servo_set_slider(float pct);

// pct: 0.0 = full left, 50.0 = center, 100.0 = full right
void servo_set_rotation(float pct);

// Current positions (for MCP response)
float servo_get_leg(int leg);
float servo_get_slider();
float servo_get_rotation();
