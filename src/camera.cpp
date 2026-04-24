#include "camera.h"
#include "camera_pins.h"
#include <Arduino.h>

bool camera_init() {
    camera_config_t config = {
        .pin_pwdn     = PWDN_GPIO_NUM,
        .pin_reset    = RESET_GPIO_NUM,
        .pin_xclk     = XCLK_GPIO_NUM,
        .pin_sccb_sda = SIOD_GPIO_NUM,
        .pin_sccb_scl = SIOC_GPIO_NUM,
        .pin_d7       = Y9_GPIO_NUM,
        .pin_d6       = Y8_GPIO_NUM,
        .pin_d5       = Y7_GPIO_NUM,
        .pin_d4       = Y6_GPIO_NUM,
        .pin_d3       = Y5_GPIO_NUM,
        .pin_d2       = Y4_GPIO_NUM,
        .pin_d1       = Y3_GPIO_NUM,
        .pin_d0       = Y2_GPIO_NUM,
        .pin_vsync    = VSYNC_GPIO_NUM,
        .pin_href     = HREF_GPIO_NUM,
        .pin_pclk     = PCLK_GPIO_NUM,

        .xclk_freq_hz = 20000000,
        .ledc_timer   = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,

        .pixel_format = PIXFORMAT_JPEG,
        .frame_size   = FRAMESIZE_QVGA,   // 320x240, fits in DRAM without PSRAM
        .jpeg_quality = 12,
        .fb_count     = 1,
        .fb_location  = CAMERA_FB_IN_DRAM,
        .grab_mode    = CAMERA_GRAB_WHEN_EMPTY,
    };

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("Camera init failed: 0x%x\n", err);
        return false;
    }
    sensor_t* s = esp_camera_sensor_get();
    s->set_brightness(s, 1);       // -2 to 2
    s->set_contrast(s, 1);         // -2 to 2
    s->set_saturation(s, 0);       // -2 to 2
    s->set_gainceiling(s, GAINCEILING_8X);
    s->set_exposure_ctrl(s, 1);    // auto exposure on
    s->set_gain_ctrl(s, 1);        // auto gain on
    s->set_aec2(s, 1);             // AEC DSP on
    s->set_aec_value(s, 400);      // longer exposure window
    s->set_whitebal(s, 1);         // auto white balance on
    s->set_awb_gain(s, 1);

    Serial.println("Camera ready");
    return true;
}

camera_fb_t* camera_capture() {
    return esp_camera_fb_get();
}

void camera_return_fb(camera_fb_t* fb) {
    esp_camera_fb_return(fb);
}
