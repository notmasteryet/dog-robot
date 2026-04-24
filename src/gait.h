#pragma once

// Asynchronously execute a walk macro. The JSON-RPC response is sent via SSE
// when the sequence completes. direction: "forward","backward","left","right"
void gait_walk(int mcp_id, const char* direction, int steps);

// Returns true if a walk sequence is currently running
bool gait_busy();
