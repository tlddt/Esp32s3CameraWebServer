#include "esp_camera.h"
#include <WiFi.h>

//
// ==== 1. 設定你的 WiFi ====
const char* ssid = "WinPOS_Office";
const char* password = "0286657955";

//
// ==== 2. ESP32-CAM (AI Thinker) + OV3660 專用腳位 ====
//
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27

#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22


//
// ==== 3. Camera Web Server ====
//
//#include "camera_pins.h"
//#include "esp_timer.h"
//#include "img_converters.h"
//#include "fb_gfx.h"
//#include "fd_forward.h"
//#include "fr_forward.h"
//#include "app_httpd.h"


//
// ==== 4. Camera Init（OV3660 專用修正） ====
//
bool init_camera()
{
    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer   = LEDC_TIMER_0;

    config.pin_d0 = Y2_GPIO_NUM;
    config.pin_d1 = Y3_GPIO_NUM;
    config.pin_d2 = Y4_GPIO_NUM;
    config.pin_d3 = Y5_GPIO_NUM;
    config.pin_d4 = Y6_GPIO_NUM;
    config.pin_d5 = Y7_GPIO_NUM;
    config.pin_d6 = Y8_GPIO_NUM;
    config.pin_d7 = Y9_GPIO_NUM;
    config.pin_xclk = XCLK_GPIO_NUM;
    config.pin_pclk = PCLK_GPIO_NUM;
    config.pin_vsync = VSYNC_GPIO_NUM;
    config.pin_href = HREF_GPIO_NUM;
    config.pin_sccb_sda = SIOD_GPIO_NUM;
    config.pin_sccb_scl = SIOC_GPIO_NUM;
    config.pin_pwdn = PWDN_GPIO_NUM;
    config.pin_reset = RESET_GPIO_NUM;

    // === OV3660 一定要 20MHz ===
    config.xclk_freq_hz = 20000000;

    // === Format ===
    config.pixel_format = PIXFORMAT_JPEG;

    // 使用 UXGA (1600x1200) 是 OV3660 最穩
    config.frame_size = FRAMESIZE_UXGA;
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.jpeg_quality = 10;
    config.fb_count = 2;

    // === 初始化相機 ===
    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("Camera init failed with error 0x%x\n", err);
        return false;
    }

    sensor_t * s = esp_camera_sensor_get();
    if (s == NULL) {
        Serial.println("Camera sensor not found!");
        return false;
    }

    // 自動偵測 OV3660 / OV2640
    Serial.printf("Detected Camera PID: 0x%02X\n", s->id.PID);

    if (s->id.PID == OV3660_PID) {
        Serial.println("OV3660 detected, applying settings...");
        s->set_vflip(s, 1);
        s->set_brightness(s, 1);
        s->set_contrast(s, 1);
    }

    return true;
}

void startCameraServer();
void setupLedlash(int pin);
//
// ==== 5. Setup ====
void setup()
{
    Serial.begin(115200);
    delay(3000);

    Serial.println("\nInitializing camera...");
    if (!init_camera()) {
        Serial.println("Camera init failed. Stopping.");
        while(true) delay(100);
    }

    //setupLedFlash(LED_GPIO_NUM);

    Serial.printf("Connecting to WiFi: %s\n", ssid);
    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println("\nWiFi connected");
    Serial.print("Camera Stream URL: http://");
    Serial.print(WiFi.localIP());
    Serial.println(":81/stream");

    startCameraServer();
}

//
// ==== 6. Loop ====
void loop()
{
    delay(100);
}
