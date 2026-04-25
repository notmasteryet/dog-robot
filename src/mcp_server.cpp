#include "mcp_server.h"
#include "camera.h"
#include "servo_control.h"
#include "gait.h"
#include "espnow_rc.h"
#include <Arduino.h>
#include <WiFi.h>
#include "secrets.h"
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include "mbedtls/base64.h"

static AsyncWebServer server(80);
static AsyncEventSource events("/sse");

void mcp_send_raw(const char* json) {
    events.send(json, "message");
}

// Send a JSON-RPC response to all connected SSE clients
static void send_sse(const JsonDocument& doc) {
    String json;
    serializeJson(doc, json);
    events.send(json.c_str(), "message");
}

static void handle_initialize(int id) {
    JsonDocument doc;
    doc["jsonrpc"] = "2.0";
    doc["id"] = id;
    doc["result"]["protocolVersion"] = "2024-11-05";
    doc["result"]["capabilities"]["tools"] = JsonObject();
    doc["result"]["serverInfo"]["name"] = "dog-robot";
    doc["result"]["serverInfo"]["version"] = "1.0.0";
    send_sse(doc);
}

static void handle_tools_list(int id) {
    JsonDocument doc;
    doc["jsonrpc"] = "2.0";
    doc["id"] = id;

    JsonObject t1 = doc["result"]["tools"].add<JsonObject>();
    t1["name"] = "take_picture";
    t1["description"] = "Capture a JPEG photo from the robot's front camera";
    t1["inputSchema"]["type"] = "object";
    t1["inputSchema"]["properties"] = JsonObject();

    JsonObject t2 = doc["result"]["tools"].add<JsonObject>();
    t2["name"] = "set_servos";
    t2["description"] = "Set leg heights (0=down, 100=up) and slider/rotation (0-100, 50=center). All parameters optional — omit to leave unchanged.";
    t2["inputSchema"]["type"] = "object";
    JsonObject props = t2["inputSchema"]["properties"].to<JsonObject>();
    for (const char* leg : {"front_left", "front_right", "back_left", "back_right",
                            "slider", "rotation"}) {
        props[leg]["type"] = "number";
        props[leg]["minimum"] = 0;
        props[leg]["maximum"] = 100;
    }

    JsonObject t3 = doc["result"]["tools"].add<JsonObject>();
    t3["name"] = "walk";
    t3["description"] = "Execute a walk/turn sequence. Responds via SSE when complete.";
    t3["inputSchema"]["type"] = "object";
    t3["inputSchema"]["required"].add<const char*>("direction");
    t3["inputSchema"]["properties"]["direction"]["type"] = "string";
    t3["inputSchema"]["properties"]["direction"]["enum"].add<const char*>("forward");
    t3["inputSchema"]["properties"]["direction"]["enum"].add<const char*>("backward");
    t3["inputSchema"]["properties"]["direction"]["enum"].add<const char*>("left");
    t3["inputSchema"]["properties"]["direction"]["enum"].add<const char*>("right");
    t3["inputSchema"]["properties"]["steps"]["type"] = "integer";
    t3["inputSchema"]["properties"]["steps"]["minimum"] = 1;
    t3["inputSchema"]["properties"]["steps"]["default"] = 1;

    JsonObject t4 = doc["result"]["tools"].add<JsonObject>();
    t4["name"] = "walk_angle";
    t4["description"] = "Walk at an arbitrary angle. 0=forward, 90=right, 180=backward, 270=left. Intermediate angles blend forward/back and rotation.";
    t4["inputSchema"]["type"] = "object";
    t4["inputSchema"]["required"].add<const char*>("angle");
    t4["inputSchema"]["properties"]["angle"]["type"] = "number";
    t4["inputSchema"]["properties"]["angle"]["minimum"] = 0;
    t4["inputSchema"]["properties"]["angle"]["maximum"] = 360;
    t4["inputSchema"]["properties"]["steps"]["type"] = "integer";
    t4["inputSchema"]["properties"]["steps"]["minimum"] = 1;
    t4["inputSchema"]["properties"]["steps"]["default"] = 1;

    JsonObject t5 = doc["result"]["tools"].add<JsonObject>();
    t5["name"] = "set_espnow_rc";
    t4["description"] = "Enable or disable ESP-NOW RC link joystick control. When enabled, a paired ESP32 transmitter can drive the robot via CH2 (forward/back) and CH4 (left/right).";
    t4["inputSchema"]["type"] = "object";
    t4["inputSchema"]["required"].add<const char*>("enabled");
    t4["inputSchema"]["properties"]["enabled"]["type"] = "boolean";

    send_sse(doc);
}

static void send_error(int id, int code, const char* message) {
    JsonDocument doc;
    doc["jsonrpc"] = "2.0";
    doc["id"] = id;
    doc["error"]["code"] = code;
    doc["error"]["message"] = message;
    send_sse(doc);
}

static void handle_set_servos(int id, JsonObject params) {
    if (params["front_left"].is<float>())  servo_set_leg(LEG_FL, params["front_left"].as<float>());
    if (params["front_right"].is<float>()) servo_set_leg(LEG_FR, params["front_right"].as<float>());
    if (params["back_left"].is<float>())   servo_set_leg(LEG_BL, params["back_left"].as<float>());
    if (params["back_right"].is<float>())  servo_set_leg(LEG_BR, params["back_right"].as<float>());
    if (params["slider"].is<float>())      servo_set_slider(params["slider"].as<float>());
    if (params["rotation"].is<float>())    servo_set_rotation(params["rotation"].as<float>());

    JsonDocument doc;
    doc["jsonrpc"] = "2.0";
    doc["id"] = id;
    doc["result"]["front_left"]  = servo_get_leg(LEG_FL);
    doc["result"]["front_right"] = servo_get_leg(LEG_FR);
    doc["result"]["back_left"]   = servo_get_leg(LEG_BL);
    doc["result"]["back_right"]  = servo_get_leg(LEG_BR);
    doc["result"]["slider"]      = servo_get_slider();
    doc["result"]["rotation"]    = servo_get_rotation();
    send_sse(doc);
}

static void handle_take_picture(int id) {
    camera_fb_t* fb = camera_capture();
    if (!fb) {
        send_error(id, -32000, "Camera capture failed");
        return;
    }

    size_t b64_len = ((fb->len + 2) / 3) * 4 + 1;
    char* b64 = (char*)malloc(b64_len);
    if (!b64) {
        camera_return_fb(fb);
        send_error(id, -32000, "Out of memory");
        return;
    }

    size_t out_len = 0;
    mbedtls_base64_encode((unsigned char*)b64, b64_len, &out_len, fb->buf, fb->len);
    b64[out_len] = '\0';
    camera_return_fb(fb);

    // Build response directly as a string to avoid double-buffering the image
    String json;
    json.reserve(out_len + 128);
    json  = "{\"jsonrpc\":\"2.0\",\"id\":";
    json += id;
    json += ",\"result\":{\"content\":[{\"type\":\"image\",\"data\":\"";
    json += b64;
    json += "\",\"mimeType\":\"image/jpeg\"}]}}";
    free(b64);

    events.send(json.c_str(), "message");
    Serial.printf("Sent image: %zu bytes JPEG -> %zu bytes base64\n", fb->len, out_len);
}

static void handle_set_espnow_rc(int id, bool enabled) {
    espnow_rc_enable(enabled);
    JsonDocument doc;
    doc["jsonrpc"] = "2.0";
    doc["id"] = id;
    doc["result"]["espnow_rc"] = espnow_rc_enabled();
    send_sse(doc);
}

static void on_message(AsyncWebServerRequest* request,
                        uint8_t* data, size_t len,
                        size_t index, size_t total) {
    // Only process when we have the complete body
    if (index + len != total) return;

    JsonDocument doc;
    if (deserializeJson(doc, data, len) != DeserializationError::Ok) {
        request->send(400, "text/plain", "Invalid JSON");
        return;
    }
    request->send(202); // Accepted — response comes via SSE

    const char* method = doc["method"] | "";
    int id = doc["id"] | -1;

    if (strcmp(method, "initialize") == 0) {
        handle_initialize(id);
    } else if (strcmp(method, "notifications/initialized") == 0) {
        // notification, no response
    } else if (strcmp(method, "tools/list") == 0) {
        handle_tools_list(id);
    } else if (strcmp(method, "tools/call") == 0) {
        const char* name = doc["params"]["name"] | "";
        if (strcmp(name, "take_picture") == 0) {
            handle_take_picture(id);
        } else if (strcmp(name, "set_servos") == 0) {
            JsonObject args = doc["params"]["arguments"].as<JsonObject>();
            handle_set_servos(id, args);
        } else if (strcmp(name, "walk") == 0) {
            const char* dir = doc["params"]["arguments"]["direction"] | "forward";
            int steps = doc["params"]["arguments"]["steps"] | 1;
            if (gait_busy()) {
                send_error(id, -32000, "Walk already in progress");
            } else {
                gait_walk(id, dir, steps);
            }
        } else if (strcmp(name, "walk_angle") == 0) {
            float angle = doc["params"]["arguments"]["angle"] | 0.0f;
            int steps = doc["params"]["arguments"]["steps"] | 1;
            if (gait_busy()) {
                send_error(id, -32000, "Walk already in progress");
            } else {
                gait_walk(id, angle, steps);
            }
        } else if (strcmp(name, "set_espnow_rc") == 0) {
            bool en = doc["params"]["arguments"]["enabled"] | false;
            handle_set_espnow_rc(id, en);
        } else {
            send_error(id, -32601, "Unknown tool");
        }
    } else {
        if (id >= 0) send_error(id, -32601, "Method not found");
    }
}

void mcp_server_start() {
    events.onConnect([](AsyncEventSourceClient* client) {
        String url = "http://" DOG_NAME ".local/message";
        client->send(url.c_str(), "endpoint");
        Serial.printf("MCP client connected, endpoint: %s\n", url.c_str());
    });

    server.addHandler(&events);

    server.on("/message", HTTP_POST,
        [](AsyncWebServerRequest* r) {},   // handled in body callback
        nullptr,
        on_message
    );

    server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(200, "text/plain", "dog-robot MCP server\nSSE: /sse\nPOST: /message\n");
    });

    server.on("/heap", HTTP_GET, [](AsyncWebServerRequest* request) {
        char buf[64];
        snprintf(buf, sizeof(buf), "free heap: %u bytes\n", ESP.getFreeHeap());
        request->send(200, "text/plain", buf);
    });

    server.begin();
    Serial.printf("MCP server listening on http://%s\n",
                  WiFi.localIP().toString().c_str());
}
