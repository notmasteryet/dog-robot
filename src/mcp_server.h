#pragma once

void mcp_server_start();

// Send a raw JSON string to all connected SSE clients (for use by gait module)
void mcp_send_raw(const char* json);
