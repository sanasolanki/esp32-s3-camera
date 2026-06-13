#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include "esp_camera.h"
 

const char* ssid     = "Sana's Galaxy A54 5G";
const char* password = "Hamilton_44";
 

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
 

WiFiServer server(80);

uint8_t* photo_buf  = NULL;
size_t   photo_len  = 0;
bool     photo_ready = false;
 


bool initCamera() {
  Serial.println("DEBUG: entering initCamera");
    Serial.flush();

    delay(500);
/*
----- FUNCTION TO CHECK THE CAMERA MODULE ------
    // try every combination of likely SCCB pins
int sda_pins[] = {40, 41, 39, 38, 21, 8};
int scl_pins[] = {41, 40, 40, 39, 22, 9};

for (int p = 0; p < 6; p++) {
    Serial.printf("Trying SDA=%d SCL=%d\n", sda_pins[p], scl_pins[p]);
    Serial.flush();
    Wire.begin(sda_pins[p], scl_pins[p]);
    for (byte addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf("  FOUND device at 0x%02X\n", addr);
            Serial.flush();
        }
    }
    Wire.end();
    delay(100);
}
    */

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
    config.xclk_freq_hz  = 10000000;
    config.frame_size    = FRAMESIZE_QVGA;    
    config.pixel_format  = PIXFORMAT_JPEG;
    config.grab_mode     = CAMERA_GRAB_LATEST;
    config.fb_location   = CAMERA_FB_IN_PSRAM;
    config.jpeg_quality  = 12;                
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
 
    sensor_t* s = esp_camera_sensor_get();
    if (s != NULL) {
        s->set_vflip(s, 0);
        s->set_hmirror(s, 0);
        s->set_colorbar(s, 0); 
        Serial.println("Sensor settings applied.");
    }
 
    Serial.println("Camera initialised successfully.");
    return true;
}
 

void setup() {
    Serial.begin(115200);
 
    unsigned long t = millis();
    while (!Serial && (millis() - t < 3000)) { delay(10); }
    delay(2000);
 
    pinMode(BUTTON_PIN, INPUT_PULLUP);
 
    if (!initCamera()) {
        Serial.println("FATAL: Camera failed. Halting.");
        while (true) { delay(1000); }   // stop here rather than crash-loop
    }
 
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

void takePhoto() {
    camera_fb_t* stale = esp_camera_fb_get();
    if (stale) esp_camera_fb_return(stale);
    delay(50);   // give sensor one frame period to fill the new buffer
 
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) {
        Serial.println("Capture failed.");
        photo_ready = false;
        return;
    }
 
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
    esp_camera_fb_return(fb);   
 
    photo_ready = true;
    Serial.printf("Photo captured: %d bytes\n", photo_len);
}

void servePhoto(WiFiClient& client) {
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: image/jpeg");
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

void loop() {
    if (digitalRead(BUTTON_PIN) == LOW) {
        delay(50);  
        if (digitalRead(BUTTON_PIN) == LOW) {
            Serial.println("Button pressed — capturing...");
            takePhoto();
            while (digitalRead(BUTTON_PIN) == LOW) { delay(10); }  // wait for release
        }
    }

    WiFiClient client = server.available();
    if (!client) return;
 
    Serial.println("Client connected.");
    String currentLine = "";
    unsigned long timeout = millis();
 
    while (client.connected()) {
        if (millis() - timeout > 3000) {  
            Serial.println("Client timed out.");
            break;
        }
        if (!client.available()) continue;
 
        char c = client.read();
        timeout = millis();  
 
        if (c == '\n') {
            if (currentLine.length() == 0) {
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