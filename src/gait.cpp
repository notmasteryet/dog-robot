#include "gait.h"
#include "servo_control.h"
#include "mcp_server.h"
#include <Arduino.h>
#include <ArduinoJson.h>

// Step timing (ms) — matches demo stepTime=200
#define STEP_MS  200

// Turn rotation position (% out of 100). 50% = center.
// Demo targets ~900µs; with ROT range 600–2400µs that is ~17%.
// Adjust if the physical turn is too weak or too strong.
#define TURN_ROT_PCT  17.0f

static volatile bool _busy = false;

bool gait_busy() { return _busy; }

// Send a minimal JSON-RPC result via SSE (skipped when id < 0, e.g. ESP-NOW)
static void send_done(int id, const char* direction, int steps) {
    if (id < 0) return;
    JsonDocument doc;
    doc["jsonrpc"] = "2.0";
    doc["id"] = id;
    doc["result"]["status"]    = "done";
    doc["result"]["direction"] = direction;
    doc["result"]["steps"]     = steps;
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

// ── walk sequences ───────────────────────────────────────────────────────────

static void walk_forward(int steps) {
    for (int s = 0; s < steps; s++) {
        lift_diag_a();                       vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        servo_set_slider(0);                 vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        drop_diag_a();                       vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        lift_diag_b();                       vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        servo_set_slider(100);               vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        drop_diag_b();                       vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
    servo_set_slider(50);  // return slider to center
}

static void walk_backward(int steps) {
    for (int s = 0; s < steps; s++) {
        lift_diag_a();                       vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        servo_set_slider(100);               vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        drop_diag_a();                       vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        lift_diag_b();                       vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        servo_set_slider(0);                 vTaskDelay(pdMS_TO_TICKS(STEP_MS));
        drop_diag_b();                       vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
    servo_set_slider(50);
}

static void turn(int steps, bool left) {
    // Left turn: rotate while diag A is up, reset while diag B is up
    // Right turn: swap which diagonal is up first
    for (int s = 0; s < steps; s++) {
        if (left) lift_diag_a(); else lift_diag_b();
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));

        servo_set_slider(50);                              // center slider
        servo_set_rotation(TURN_ROT_PCT);                  // rotate
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));

        if (left) drop_diag_a(); else drop_diag_b();
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));

        if (left) lift_diag_b(); else lift_diag_a();
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));

        servo_set_rotation(50);                            // reset rotation
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));

        if (left) drop_diag_b(); else drop_diag_a();
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
}

// ── FreeRTOS task ────────────────────────────────────────────────────────────

struct WalkArg {
    int  id;
    int  steps;
    char direction[16];
};

static void walk_task(void* arg) {
    WalkArg* w = (WalkArg*)arg;

    if      (strcmp(w->direction, "forward")  == 0) walk_forward(w->steps);
    else if (strcmp(w->direction, "backward") == 0) walk_backward(w->steps);
    else if (strcmp(w->direction, "left")     == 0) turn(w->steps, true);
    else if (strcmp(w->direction, "right")    == 0) turn(w->steps, false);

    send_done(w->id, w->direction, w->steps);
    _busy = false;
    free(w);
    vTaskDelete(nullptr);
}

// ── public API ───────────────────────────────────────────────────────────────

void gait_walk(int mcp_id, const char* direction, int steps) {
    WalkArg* arg = (WalkArg*)malloc(sizeof(WalkArg));
    arg->id    = mcp_id;
    arg->steps = steps;
    strncpy(arg->direction, direction, sizeof(arg->direction) - 1);
    arg->direction[sizeof(arg->direction) - 1] = '\0';

    _busy = true;
    xTaskCreate(walk_task, "gait", 4096, arg, 1, nullptr);
}
