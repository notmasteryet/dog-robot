#include "espnow_rc.h"
#include "gait.h"
#include <EspNowRcLink/Receiver.h>
#include <Arduino.h>
#include <WiFi.h>
#include <math.h>

// getChannel() is 0-indexed: 0=ch1, 1=ch2, 2=ch3, 3=ch4
// Mode 2: CH3 (idx 2) = throttle stick vertical, CH4 (idx 3) = rudder
#define RC_CH_THROTTLE   2      // CH3 → forward / backward
#define RC_CH_YAW        3      // CH4 → left / right
#define RC_CENTER     1500.0f   // PWM center
#define RC_HALF_RANGE  620.0f   // max deflection from center (880–2120)
#define RC_DEADBAND      0.2f   // minimum stick magnitude to trigger a step
#define RC_TIMEOUT_MS   1000    // stop commanding if no packet for this long

static bool     _initialized = false;
static bool     _enabled     = false;
static uint32_t _last_rx_ms  = 0;
static EspNowRcLink::Receiver* _receiver = nullptr;

bool espnow_rc_enable(bool on) {
    if (on && !_initialized) {
        // fresh object each time so _state resets to BEACON
        _receiver = new EspNowRcLink::Receiver();
        int r = _receiver->begin(true);  // soft AP needed for ESP-NOW AP interface
        Serial.printf("[espnow_rc] begin: %s, WiFi ch=%d\n", r ? "ok" : "failed", WiFi.channel());
        _initialized = true;
        _last_rx_ms = 0;
    } else if (!on && _initialized) {
        _receiver->end();
        delete _receiver;
        _receiver = nullptr;
        _initialized = false;
        _last_rx_ms = 0;
    }
    _enabled = on;
    Serial.printf("[espnow_rc] %s\n", on ? "enabled — waiting for transmitter" : "disabled");
    return true;
}

bool espnow_rc_enabled() { return _enabled; }

void espnow_rc_loop() {
    if (!_enabled) return;
    _receiver->update();

    bool avail = _receiver->available();
    if (avail) {
        uint32_t now = millis();
        if (_last_rx_ms == 0) Serial.println("[espnow_rc] transmitter paired");
        _last_rx_ms = now;
    }
    // only enforce timeout after first packet — _last_rx_ms==0 means never paired yet
    if (_last_rx_ms == 0) return;
    static bool _no_signal_warned = false;
    if (millis() - _last_rx_ms > RC_TIMEOUT_MS) {
        if (!_no_signal_warned) { Serial.println("[espnow_rc] no signal"); _no_signal_warned = true; }
        return;
    }
    _no_signal_warned = false;

    if (gait_busy()) return;

    int16_t throttle = _receiver->getChannel(RC_CH_THROTTLE);
    int16_t yaw      = _receiver->getChannel(RC_CH_YAW);

    float fwd  = (throttle - RC_CENTER) / RC_HALF_RANGE;
    float turn = (yaw      - RC_CENTER) / RC_HALF_RANGE;
    float magnitude = sqrtf(fwd * fwd + turn * turn);
    if (magnitude < RC_DEADBAND) return;

    float angle = atan2f(turn, fwd) * 180.0f / (float)M_PI;
    Serial.printf("[espnow_rc] walk angle=%.0f (magnitude=%.2f)\n", angle, magnitude);
    gait_walk(-1, angle, 1);
}
