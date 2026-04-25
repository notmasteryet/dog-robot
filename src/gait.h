#pragma once

// Walk at angle_deg: 0=forward, 90=right turn, 180=backward, 270=left turn.
// Intermediate angles blend slider and rotation proportionally.
// Response sent via SSE when done; id<0 suppresses response (e.g. ESP-NOW).
void gait_walk(int mcp_id, float angle_deg, int steps);
void gait_walk(int mcp_id, const char* direction, int steps);

bool gait_busy();
