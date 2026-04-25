#include "gait.h"
#include "servo_control.h"
#include "mcp_server.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>

// Step timing (ms) — matches demo stepTime=200
#define STEP_MS  200

// Rotation servo turn position (% out of 100, 50% = center).
// Demo uses 800µs+100offset = 900µs ≈ 17% for both left and right turns.
// Turn direction is determined by which diagonal lifts first, not rotation direction.
#define TURN_ROT_PCT  17.0f

static volatile bool _busy = false;

bool gait_busy() { return _busy; }

// Send a minimal JSON-RPC result via SSE (skipped when id < 0, e.g. ESP-NOW)
static void send_done(int id, float angle, int steps) {
    if (id < 0) return;
    JsonDocument doc;
    doc["jsonrpc"] = "2.0";
    doc["id"] = id;
    doc["result"]["status"] = "done";
    doc["result"]["angle"]  = angle;
    doc["result"]["steps"]  = steps;
    String json;
    serializeJson(doc, json);
    mcp_send_raw(json.c_str());
}

// ── gait primitives ──────────────────────────────────────────────────────────

static void lift_diag_a() {   // FL + BR up
    servo_set_leg(LEG_FL, 100);
    servo_set_leg(LEG_BR, 100);
}
static void drop_diag_a() {   // FL + BR down
    servo_set_leg(LEG_FL, 0);
    servo_set_leg(LEG_BR, 0);
}
static void lift_diag_b() {   // FR + BL up
    servo_set_leg(LEG_FR, 100);
    servo_set_leg(LEG_BL, 100);
}
static void drop_diag_b() {   // FR + BL down
    servo_set_leg(LEG_FR, 0);
    servo_set_leg(LEG_BL, 0);
}

// ── universal step ───────────────────────────────────────────────────────────
//
// angle_deg: 0 = forward, 90 = right turn, 180 = backward, 270 = left turn
// Intermediate angles blend slider (forward/back) and rotation (turn).

static void walk_step(float angle_deg) {
    float rad  = angle_deg * (float)M_PI / 180.0f;
    float fwd  = cosf(rad);   // +1 = forward, -1 = backward
    float turn = sinf(rad);   // +1 = right,   -1 = left

    float slider_a = 50.0f - fwd * 50.0f;
    float slider_b = 50.0f + fwd * 50.0f;
    // Rotation always deflects toward TURN_ROT_PCT (same physical direction as demo).
    // Right vs left is determined by which diagonal lifts first, not rotation direction.
    float rot = 50.0f - fabsf(turn) * (50.0f - TURN_ROT_PCT);

    if (turn > 0) {
        // Right turn: lift diag_b first (FR+BL), matching original demo turn-right
        lift_diag_b();                            vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        servo_set_slider(slider_b);
        servo_set_rotation(rot);                  vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        drop_diag_b();                            vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        lift_diag_a();                            vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        servo_set_slider(slider_a);
        servo_set_rotation(50.0f);                vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        drop_diag_a();                            vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    } else {
        // Left turn or straight: lift diag_a first (FL+BR), matching original demo
        lift_diag_a();                            vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        servo_set_slider(slider_a);
        servo_set_rotation(rot);                  vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        drop_diag_a();                            vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        lift_diag_b();                            vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        servo_set_slider(slider_b);
        servo_set_rotation(50.0f);                vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        drop_diag_b();                            vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
    servo_set_slider(50.0f);
}

static void walk(float angle_deg, int steps) {
    for (int s = 0; s < steps; s++) {
        walk_step(angle_deg);
    }
}

// ── FreeRTOS task ────────────────────────────────────────────────────────────

struct WalkArg {
    int   id;
    int   steps;
    float angle;
};

static void walk_task(void* arg) {
    WalkArg* w = (WalkArg*)arg;
    walk(w->angle, w->steps);
    send_done(w->id, w->angle, w->steps);
    _busy = false;
    free(w);
    vTaskDelete(nullptr);
}

// ── public API ───────────────────────────────────────────────────────────────

void gait_walk(int mcp_id, float angle_deg, int steps) {
    WalkArg* arg = (WalkArg*)malloc(sizeof(WalkArg));
    arg->id    = mcp_id;
    arg->steps = steps;
    arg->angle = angle_deg;
    _busy = true;
    xTaskCreate(walk_task, "gait", 4096, arg, 1, nullptr);
}

void gait_walk(int mcp_id, const char* direction, int steps) {
    float angle;
    if      (strcmp(direction, "forward")  == 0) angle =   0.0f;
    else if (strcmp(direction, "right")    == 0) angle =  90.0f;
    else if (strcmp(direction, "backward") == 0) angle = 180.0f;
    else                                          angle = 270.0f; // left
    gait_walk(mcp_id, angle, steps);
}
