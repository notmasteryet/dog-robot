#pragma once

// Initialize (once) and enable/disable ESP-NOW RC link control.
// When enabled, espnow_rc_loop() maps joystick channels to gait_walk() calls.
bool espnow_rc_enable(bool on);
bool espnow_rc_enabled();
void espnow_rc_loop();
