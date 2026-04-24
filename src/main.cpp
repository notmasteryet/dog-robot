#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include "camera.h"
#include "servo_control.h"
#include "mcp_server.h"
#include "ota.h"
#include "espnow_rc.h"
#include "secrets.h"

void setup() {
    Serial.begin(115200);
    Serial.println("\ndog-robot booting...");

    if (!camera_init()) {
        Serial.println("Camera init failed — halting");
        while (true) delay(1000);
    }

    Serial.printf("Connecting to %s", WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.printf("\nIP: %s\n", WiFi.localIP().toString().c_str());

    if (MDNS.begin(DOG_NAME)) {
        Serial.printf("mDNS: http://%s.local\n", DOG_NAME);
    } else {
        Serial.println("mDNS failed");
    }

    mcp_server_start();
    servo_control_init();
    ota_setup();
}

void loop() {
    ota_loop();
    espnow_rc_loop();
}
