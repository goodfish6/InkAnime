#pragma once
#include <esp_camera.h>

// XIAO ESP32S3 Sense onboard camera, QVGA JPEG, one internal RAM buffer.
esp_err_t initCamera() {
  camera_config_t camera{};
  camera.ledc_channel = LEDC_CHANNEL_0;
  camera.ledc_timer = LEDC_TIMER_0;
  camera.pin_d0 = 15;
  camera.pin_d1 = 17;
  camera.pin_d2 = 18;
  camera.pin_d3 = 16;
  camera.pin_d4 = 14;
  camera.pin_d5 = 12;
  camera.pin_d6 = 11;
  camera.pin_d7 = 48;
  camera.pin_xclk = 10;
  camera.pin_pclk = 13;
  camera.pin_vsync = 38;
  camera.pin_href = 47;
  camera.pin_sccb_sda = 40;
  camera.pin_sccb_scl = 39;
  camera.pin_pwdn = -1;
  camera.pin_reset = -1;
  camera.xclk_freq_hz = 20000000;
  camera.pixel_format = PIXFORMAT_JPEG;
  camera.frame_size = FRAMESIZE_QVGA;
  camera.jpeg_quality = 12;
  camera.fb_count = 1;
  camera.fb_location = CAMERA_FB_IN_DRAM;
  camera.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  return esp_camera_init(&camera);
}

