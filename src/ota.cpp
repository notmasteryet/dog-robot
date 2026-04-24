#include "ota.h"
#include "secrets.h"
#include <ArduinoOTA.h>
#include <Arduino.h>

void ota_setup() {
    ArduinoOTA.setHostname(DOG_NAME);
    // Optional: ArduinoOTA.setPassword("your-ota-password");

    ArduinoOTA.onStart([]() {
        Serial.println("OTA: starting");
    });
    ArduinoOTA.onEnd([]() {
        Serial.println("OTA: done, rebooting");
    });
    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
        Serial.printf("OTA: %u%%\n", progress * 100 / total);
    });
    ArduinoOTA.onError([](ota_error_t error) {
        Serial.printf("OTA error %u\n", error);
    });

    ArduinoOTA.begin();
    Serial.println("OTA ready");
}

void ota_loop() {
    ArduinoOTA.handle();
}
