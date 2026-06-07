#include <Arduino.h>
#include <WiFi.h>
#include "esp_camera.h"
 
// ── Credentials ──────────────────────────────────────────────────────────────
// TIP: move these to a secrets.h and add it to .gitignore
const char* ssid     = "Sana's Galaxy A54 5G";
const char* password = "Hamilton_44";
 
// ── Hardware ──────────────────────────────────────────────────────────────────
const int BUTTON_PIN = 4;
 
#define PWDN_GPIO_NUM    -1
#define RESET_GPIO_NUM   -1
#define XCLK_GPIO_NUM    42
#define SIOD_GPIO_NUM    41
#define SIOC_GPIO_NUM    40
#define Y9_GPIO_NUM      38
#define Y8_GPIO_NUM      39
#define Y7_GPIO_NUM      37
#define Y6_GPIO_NUM      36
#define Y5_GPIO_NUM      35
#define Y4_GPIO_NUM      0
#define Y3_GPIO_NUM      45
#define Y2_GPIO_NUM      44
#define VSYNC_GPIO_NUM   6
#define HREF_GPIO_NUM    7
#define PCLK_GPIO_NUM    5
 
// ── State ─────────────────────────────────────────────────────────────────────
WiFiServer server(80);
 
// NOTE: global_fb is only valid between capture and the HTTP response.
// We copy the JPEG into a heap buffer so we can return the framebuffer
// immediately, freeing the camera DMA slot for the next shot.
uint8_t* photo_buf  = NULL;
size_t   photo_len  = 0;
bool     photo_ready = false;
 
// ── Camera init ───────────────────────────────────────────────────────────────
bool initCamera() {
  Serial.println("DEBUG: entering initCamera");
    Serial.flush();

    delay(500);
    Serial.println("DEBUG: delay done, building config");
    Serial.flush();
    camera_config_t config;
    config.ledc_channel  = LEDC_CHANNEL_0;
    config.ledc_timer    = LEDC_TIMER_0;
    config.pin_d0        = Y2_GPIO_NUM;
    config.pin_d1        = Y3_GPIO_NUM;
    config.pin_d2        = Y4_GPIO_NUM;
    config.pin_d3        = Y5_GPIO_NUM;
    config.pin_d4        = Y6_GPIO_NUM;
    config.pin_d5        = Y7_GPIO_NUM;
    config.pin_d6        = Y8_GPIO_NUM;
    config.pin_d7        = Y9_GPIO_NUM;
    config.pin_xclk      = XCLK_GPIO_NUM;
    config.pin_pclk      = PCLK_GPIO_NUM;
    config.pin_vsync     = VSYNC_GPIO_NUM;
    config.pin_href      = HREF_GPIO_NUM;
    config.pin_sccb_sda  = SIOD_GPIO_NUM;
    config.pin_sccb_scl  = SIOC_GPIO_NUM;
    config.pin_pwdn      = PWDN_GPIO_NUM;
    config.pin_reset     = RESET_GPIO_NUM;
 
    // FIX #1: 60 MHz was the primary crash cause — OV3660 max is ~20 MHz.
    // 10 MHz is the safest starting point; bump to 20 MHz only if stable.
    config.xclk_freq_hz  = 10000000;
 
    config.frame_size    = FRAMESIZE_QVGA;     // 320×240 — safe for DRAM
    config.pixel_format  = PIXFORMAT_JPEG;
    config.grab_mode     = CAMERA_GRAB_LATEST;
 
    // FIX #2: removed duplicate fb_location line; DRAM is fine for QVGA JPEG.
    // Switch to CAMERA_FB_IN_PSRAM if you move to larger frame sizes.
    config.fb_location   = CAMERA_FB_IN_PSRAM;
 
    config.jpeg_quality  = 12;                 // 0 (best) – 63 (worst)
    config.fb_count      = 2;
    Serial.println("DEBUG: calling esp_camera_init");
    Serial.flush();

    esp_err_t err = esp_camera_init(&config);

    Serial.printf("DEBUG: esp_camera_init returned 0x%x\n", err);
    Serial.flush();
    
    if (err != ESP_OK) {
        Serial.printf("Camera init failed: 0x%x\n", err);
        return false;
    }
 
    // FIX #4: re-enable the sensor tweaks from your commented block.
    // These matter — vflip/hmirror orientation and disabling the colour bar
    // test pattern that can appear on first boot.
    sensor_t* s = esp_camera_sensor_get();
    if (s != NULL) {
        s->set_vflip(s, 0);
        s->set_hmirror(s, 0);
        s->set_colorbar(s, 0);   // disable test pattern
        Serial.println("Sensor settings applied.");
    }
 
    Serial.println("Camera initialised successfully.");
    return true;
}
 
// ── Setup ─────────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
 
    // FIX #5: don't block forever waiting for Serial — use a timeout so the
    // device works untethered (no PC attached).
    unsigned long t = millis();
    while (!Serial && (millis() - t < 3000)) { delay(10); }
    delay(2000);
 
    pinMode(BUTTON_PIN, INPUT_PULLUP);
 
    if (!initCamera()) {
        Serial.println("FATAL: Camera failed. Halting.");
        while (true) { delay(1000); }   // stop here rather than crash-loop
    }
 
    // FIX #6: re-enable WiFi sleep disable — without this a server drops
    // clients intermittently when the radio power-saves between packets.
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(ssid, password);
 
    Serial.println("=========================================");
    Serial.println("      ESP32-S3 CAM SERVER STARTUP       ");
    Serial.println("=========================================");
    Serial.printf("Connecting to: %s\n", ssid);
 
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
        int s = WiFi.status();
        if (s == WL_CONNECT_FAILED) Serial.println(" [Connection Failed]");
        if (s == WL_CONNECTION_LOST) Serial.println(" [Connection Lost]");
    }
 
    Serial.println("\nWi-Fi connected!");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
    server.begin();
    Serial.println("HTTP server started. Open the IP above in a browser.");
}
 
// ── Capture ───────────────────────────────────────────────────────────────────
void takePhoto() {
    // FIX #7: the throwaway frame from your comments was the right idea.
    // GRAB_LATEST still latches the previous frame on first call after idle.
    // Discard it, then grab the fresh one.
    camera_fb_t* stale = esp_camera_fb_get();
    if (stale) esp_camera_fb_return(stale);
    delay(50);   // give sensor one frame period to fill the new buffer
 
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) {
        Serial.println("Capture failed.");
        photo_ready = false;
        return;
    }
 
    // FIX #8: copy JPEG bytes into a plain heap buffer, then return the
    // framebuffer immediately. Your old code returned global_fb right after
    // capture, then tried to read global_fb->buf during the HTTP response —
    // that's a use-after-free (dangling pointer → corrupt image or crash).
    if (photo_buf) {
        free(photo_buf);
        photo_buf = NULL;
    }
    photo_buf = (uint8_t*)ps_malloc(fb->len);
    if (!photo_buf) {
        Serial.println("malloc failed — not enough DRAM.");
        esp_camera_fb_return(fb);
        photo_ready = false;
        return;
    }
    memcpy(photo_buf, fb->buf, fb->len);
    photo_len = fb->len;
    esp_camera_fb_return(fb);   // DMA slot is free again
 
    photo_ready = true;
    Serial.printf("Photo captured: %d bytes\n", photo_len);
}
 
// ── HTTP response helpers ─────────────────────────────────────────────────────
void servePhoto(WiFiClient& client) {
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: image/jpeg");
    // FIX #9: was "Connection-Length" — typo breaks browsers entirely.
    client.printf("Content-Length: %d\r\n", photo_len);
    client.println("Connection: close");
    client.println();
    client.write(photo_buf, photo_len);
}
 
void serveNoPhoto(WiFiClient& client) {
    const char* msg = "No photo yet. Press the button to take one.";
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/plain");
    client.printf("Content-Length: %d\r\n", (int)strlen(msg));
    client.println("Connection: close");
    client.println();
    client.print(msg);
}
 
// ── Loop ──────────────────────────────────────────────────────────────────────
void loop() {
    // ── Button handling ───────────────────────────────────────────────────────
    if (digitalRead(BUTTON_PIN) == LOW) {
        delay(50);  // debounce
        if (digitalRead(BUTTON_PIN) == LOW) {
            Serial.println("Button pressed — capturing...");
            takePhoto();
            while (digitalRead(BUTTON_PIN) == LOW) { delay(10); }  // wait for release
        }
    }
 
    // ── HTTP server ───────────────────────────────────────────────────────────
    WiFiClient client = server.available();
    if (!client) return;
 
    Serial.println("Client connected.");
    String currentLine = "";
    unsigned long timeout = millis();
 
    while (client.connected()) {
        if (millis() - timeout > 3000) {   // 3-second client timeout
            Serial.println("Client timed out.");
            break;
        }
        if (!client.available()) continue;
 
        char c = client.read();
        timeout = millis();   // reset timeout on activity
 
        if (c == '\n') {
            if (currentLine.length() == 0) {
                // Blank line = end of HTTP request headers → send response
                if (photo_ready && photo_buf != NULL) {
                    servePhoto(client);
                } else {
                    serveNoPhoto(client);
                }
                break;
            } else {
                currentLine = "";
            }
        } else if (c != '\r') {
            currentLine += c;
        }
    }
 
    client.stop();
    Serial.println("Client disconnected.");
}