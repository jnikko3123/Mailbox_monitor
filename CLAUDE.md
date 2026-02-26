# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

ESP32-P4 Mailbox Monitor — an IoT smart mailbox system running on the Waveshare ESP32-P4-ETH board. Written in C using ESP-IDF v5.5+ with FreeRTOS. Detects incoming mail via LD2420 mmWave radar, monitors door state with a reed switch, provides visual feedback through WS2812B LEDs, captures images via OV5640 MIPI-CSI camera, and exposes an HTTP REST API over wired Ethernet.

## Build Commands

Requires ESP-IDF v5.5+ environment (`$IDF_PATH` set, toolchain sourced).

```bash
idf.py set-target esp32p4       # First-time target selection
idf.py build                    # Build firmware
idf.py fullclean && idf.py build  # Clean rebuild
idf.py -p /dev/ttyUSB0 flash monitor  # Flash and open serial monitor (Ctrl+] to exit)
idf.py menuconfig               # Interactive SDK configuration
```

No automated test suite or linter is configured. Testing is done via serial monitor logs and HTTP API endpoint verification.

## Architecture

Single ESP-IDF component in `main/` with four source files:

- **main.c** — Application entry point (`app_main`), global state (`mailbox_state_t`), HTTP server with all endpoint handlers, Ethernet init, door sensor task, Home Assistant webhook client, LED update loop
- **ld2420.c/h** — UART driver for the LD2420 24GHz mmWave presence sensor; runs its own FreeRTOS task; notifies main via callback on detection
- **ws2812b.c/h** — RMT-based WS2812B LED strip driver with custom RMT encoder; provides set_pixel/set_all/clear/refresh/brightness API
- **camera.c/h** — OV5640 MIPI-CSI camera driver using ISP for RAW8→RGB565 demosaicing and hardware JPEG encoding; supports single capture, MJPEG streaming, and async motion-triggered capture

### Task Model

- **Main loop** (`app_main`): LED status updates at 50ms intervals
- **door_sensor** task: GPIO polling at 100ms for reed switch state changes
- **LD2420 UART** task (internal to ld2420.c): Sensor data reception
- **HTTP server**: Built-in `esp_http_server` task handling requests

### State & Event Flow

Global `g_state` (mailbox_state_t) tracks door_open, mail_detected, led_enabled, mail_count, ip_address. Mail detection triggers only when door is closed and no prior detection in current cycle (resets on door close). Detection flow: LD2420 callback → increment count → trigger motion capture → send HA webhook → update LEDs.

### HTTP API Endpoints

| Endpoint | Method | Purpose |
|---|---|---|
| `/status` | GET | JSON system state |
| `/led` | POST | Body "on"/"off" to control LEDs |
| `/reset` | POST | Clear mail count and detection flag |
| `/capture` | GET | Single JPEG snapshot |
| `/stream` | GET | MJPEG live video stream |
| `/capture/motion` | GET | Last motion-triggered JPEG |

## Hardware Pin Map

All GPIO assignments are `#define`s at the top of `main/main.c`:

- GPIO 4: Door sensor (reed switch, internal pull-up)
- GPIO 2: WS2812B LED data (RMT)
- GPIO 5/6: LD2420 TX/RX (UART1)
- GPIO 7/8: Camera SCCB SDA/SCL (I2C)
- GPIO 31/52: Ethernet MDC/MDIO
- GPIO 51: Ethernet PHY power/reset

## Key Configuration

- **sdkconfig.defaults**: 16MB flash, PSRAM at 80MHz (required for camera buffers), IP101 PHY RMII, OV5647 MIPI RAW8 800x640, RMT IRAM-safe, size-optimized build
- **partitions.csv**: Custom partition table — NVS 6KB, PHY 4KB, factory app 3MB, SPIFFS storage 1MB
- Home Assistant webhook URL and API token are hardcoded `#define`s in `main/main.c` (lines 59-60)

## Dependencies

ESP-IDF components declared in `main/CMakeLists.txt`. External components (esp_cam_sensor, esp_sccb_intf) managed by ESP-Component Manager with versions locked in `dependencies.lock`.
