# ESP32-S3 Point and Shoot Camera

A point-and-shoot camera built with the OceanLabz ESP32-S3 N16R8 board and onboard OV3660 camera module. Press a physical button to capture a photo and serve it over WiFi to any device on the same network.

## Hardware
- OceanLabz ESP32-S3 WROOM N16R8 (16MB flash, 8MB PSRAM)
- Onboard OV3660 2MP camera
- External push button on GPIO 4

## Features
- Photo capture triggered by physical button press
- Image served over HTTP — open the ESP32's IP in any browser to view
- JPEG compression with configurable quality
- Non-blocking WiFi server

## What I learned
- ESP32-S3 camera driver configuration and debugging
- GPIO input with debouncing
- Non-blocking code with millis()
- HTTP server on a microcontroller
- PlatformIO + Arduino framework

## Setup
1. Clone the repo and open in VS Code with PlatformIO
2. Edit the WiFi credentials in `src/main.cpp`
3. Flash to the board
4. Open serial monitor to get the IP address
5. Open the IP in a browser after pressing the button

## Status
Work in progress — camera initialisation being debugged
