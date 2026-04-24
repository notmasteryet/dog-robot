#include "servo_control.h"
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <Arduino.h>

// PCA9685 on I2C GPIO 13 (SDA) / 14 (SCL), default address 0x40
#define PCA9685_SDA  13
#define PCA9685_SCL  14
#define PCA9685_ADDR 0x40

// PCA9685 channels — match demo servo pin numbers
#define CH_FL  2   // front-left leg  (servo1, was pin 2)
#define CH_BR  3   // back-right leg  (servo2, was pin 3)
#define CH_FR  4   // front-right leg (servo3, was pin 4)
#define CH_BL  5   // back-left leg   (servo4, was pin 5)
#define CH_SLD 6   // slider          (servo5, was pin 6)
#define CH_ROT 7   // rotation        (servo6, was pin 7)

// Microsecond ranges from the original demo
// FL/FR: 0%=1800 (down), 100%=1000 (up)
#define FL_US_DOWN 1800
#define FL_US_UP   1000
// BL/BR: 0%=1200 (down), 100%=2000 (up)
#define BL_US_DOWN 1200
#define BL_US_UP   2000
// Slider: 0%=1000, 50%=1500 (center), 100%=2000
#define SLD_US_MIN  1000
#define SLD_US_MAX  2000
// Rotation: wider range to allow turns; 0%=600, 50%=1500 (center), 100%=2400
#define ROT_US_MIN  600
#define ROT_US_MAX  2400

// Per-servo trim offsets in microseconds — positive = more µs, negative = less
// Adjust ROT_TRIM_US to fix forward walking drift (negative = less right)
#define TRIM_FL_US    0
#define TRIM_FR_US    0
#define TRIM_BL_US    0
#define TRIM_BR_US    100
#define TRIM_SLD_US   0
#define TRIM_ROT_US  30

// IIR filter coefficient — matches demo filterVal=5
// Each 10ms tick: current += (target - current) / 6
// Convergence: ~97% after 200ms (one stepTime)
#define FILTER_VAL  5

static Adafruit_PWMServoDriver pca(PCA9685_ADDR);

static const uint8_t LEG_CH[4] = { CH_FL, CH_FR, CH_BL, CH_BR };

// Target positions (set by callers)
static float leg_target[4]  = {0, 0, 0, 0};
static float sld_target      = 50.0f;
static float rot_target      = 50.0f;

// Current smoothed positions (written to PCA9685 by filter task)
static float leg_cur[4]  = {0, 0, 0, 0};
static float sld_cur      = 50.0f;
static float rot_cur      = 50.0f;

// ── microsecond conversion ────────────────────────────────────────────────────

static uint16_t leg_us(int leg, float pct) {
    int trim = (leg == LEG_FL) ? TRIM_FL_US :
               (leg == LEG_FR) ? TRIM_FR_US :
               (leg == LEG_BL) ? TRIM_BL_US : TRIM_BR_US;
    if (leg == LEG_FL || leg == LEG_FR)
        return (uint16_t)constrain((int)(FL_US_DOWN + pct * (FL_US_UP  - FL_US_DOWN) / 100.0f) + trim, 500, 2500);
    else
        return (uint16_t)constrain((int)(BL_US_DOWN + pct * (BL_US_UP  - BL_US_DOWN) / 100.0f) + trim, 500, 2500);
}

static uint16_t slider_us(float pct) {
    return (uint16_t)constrain((int)(SLD_US_MIN + pct * (SLD_US_MAX - SLD_US_MIN) / 100.0f) + TRIM_SLD_US, 500, 2500);
}

static uint16_t rotation_us(float pct) {
    return (uint16_t)constrain((int)(ROT_US_MIN + pct * (ROT_US_MAX - ROT_US_MIN) / 100.0f) + TRIM_ROT_US, 500, 2500);
}

// ── IIR filter ────────────────────────────────────────────────────────────────
// Same formula as demo: filtered = (target + current * FILTER_VAL) / (FILTER_VAL + 1)

static inline float iir(float target, float current) {
    return (target + current * FILTER_VAL) / (FILTER_VAL + 1);
}

// ── background smooth task ────────────────────────────────────────────────────

static void smooth_task(void*) {
    while (true) {
        for (int i = 0; i < 4; i++) {
            leg_cur[i] = iir(leg_target[i], leg_cur[i]);
            pca.writeMicroseconds(LEG_CH[i], leg_us(i, leg_cur[i]));
        }
        sld_cur = iir(sld_target, sld_cur);
        pca.writeMicroseconds(CH_SLD, slider_us(sld_cur));

        rot_cur = iir(rot_target, rot_cur);
        pca.writeMicroseconds(CH_ROT, rotation_us(rot_cur));

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// ── public API ────────────────────────────────────────────────────────────────

bool servo_control_init() {
    Serial.println("Servo: Wire.begin...");
    Wire.begin(PCA9685_SDA, PCA9685_SCL);

    Serial.println("Servo: pca.begin...");
    if (!pca.begin()) {
        Serial.println("Servo: PCA9685 not found!");
        return false;
    }

    Serial.println("Servo: setOscillatorFrequency...");
    pca.setOscillatorFrequency(27000000);

    Serial.println("Servo: setPWMFreq...");
    pca.setPWMFreq(50);
    delay(10);

    Serial.println("Servo: writing initial positions...");
    for (int i = 0; i < 4; i++)
        pca.writeMicroseconds(LEG_CH[i], leg_us(i, 0.0f));
    pca.writeMicroseconds(CH_SLD, slider_us(50.0f));
    pca.writeMicroseconds(CH_ROT, rotation_us(50.0f));

    Serial.println("Servo: starting smooth task...");
    xTaskCreate(smooth_task, "servo_smooth", 4096, nullptr, 1, nullptr);

    Serial.println("Servo control ready");
    return true;
}

void servo_set_leg(int leg, float pct) {
    if (leg < 0 || leg > 3) return;
    leg_target[leg] = constrain(pct, 0.0f, 100.0f);
}

void servo_set_slider(float pct) {
    sld_target = constrain(pct, 0.0f, 100.0f);
}

void servo_set_rotation(float pct) {
    rot_target = constrain(pct, 0.0f, 100.0f);
}

float servo_get_leg(int leg)  { return (leg >= 0 && leg < 4) ? leg_target[leg] : 0; }
float servo_get_slider()      { return sld_target; }
float servo_get_rotation()    { return rot_target; }
