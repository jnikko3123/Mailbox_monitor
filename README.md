# ESP32-P4 Mailbox Monitor

A comprehensive smart mailbox monitoring system using the Waveshare ESP32-P4-ETH development board.

## Features

- **Mail Detection**: LD2420 24GHz mmWave radar sensor detects mail drops through slot
- **Door Monitoring**: Reed switches track mailbox door status
- **LED Indicators**: WS2812B LED strips provide visual feedback
- **Ethernet Connectivity**: Reliable network communication
- **Home Assistant Integration**: Real-time webhooks and status updates
- **HTTP API**: RESTful endpoints for status and control

## Hardware Requirements

### Main Board
- Waveshare ESP32-P4-ETH Development Board

### Sensors & Peripherals
- **LD2420 mmWave Sensor** - Mail detection
  - TX → GPIO 5
  - RX → GPIO 6
  - VCC → 5V
  - GND → GND

- **Reed Switch** - Door sensor
  - Signal → GPIO 4
  - Other terminal → GND
  - (Internal pull-up enabled)

- **WS2812B LED Strip** - Status indication
  - Data → GPIO 2
  - VCC → 5V
  - GND → GND

### Power
- 5V/2A USB-C power supply (minimum)
- Higher current recommended if using 30+ LEDs

## Software Requirements

- ESP-IDF v5.5 or later
- Python 3.8+
- USB drivers for your operating system

## Quick Start

### 1. Install ESP-IDF

Follow the official guide: https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/

### 2. Clone/Extract This Project

```bash
cd /path/to/this/project
```

### 3. Configure WiFi/Network Settings

Edit `main/main.c` if you need to customize:
- GPIO pins
- LED count
- Ethernet PHY settings
- Home Assistant webhook URL

### 4. Build the Project

```bash
idf.py build
```

### 5. Flash to ESP32-P4

**First-time flashing:**

```bash
idf.py -p COM3 flash monitor
```

Replace `COM3` with your actual port:
- Windows: `COM3`, `COM4`, etc.
- Linux: `/dev/ttyUSB0`, `/dev/ttyACM0`
- Mac: `/dev/cu.usbserial-*`

**To find your port:**

Windows:
```bash
# Check Device Manager → Ports (COM & LPT)
# Or use:
idf.py -p list
```

Linux/Mac:
```bash
ls /dev/tty*
```

### 6. Monitor Output

The `monitor` flag shows real-time serial output. Exit with `Ctrl+]`.

## Troubleshooting Flashing

### "Failed to connect to ESP32-P4"

1. **Check USB cable** - Use a data cable, not charge-only
2. **Check power** - Board should have power LED on
3. **Try boot mode**:
   - Hold BOOT button
   - Press and release RESET button
   - Release BOOT button
   - Try flashing again

4. **Try different baud rate**:
   ```bash
   idf.py -p COM3 -b 115200 flash
   ```

### "Port not found"

- Check Device Manager (Windows) or `ls /dev/tty*` (Linux/Mac)
- Install USB-to-Serial drivers if needed
- Try different USB port

### "Insufficient permissions" (Linux)

```bash
sudo usermod -a -G dialout $USER
# Log out and back in
```

Or use:
```bash
sudo idf.py -p /dev/ttyUSB0 flash
```

## Configuration

### LED Count

Edit `main/main.c`:

```c
#define NUM_LEDS 30  // Change to your LED strip length
```

### GPIO Pins

Default pinout in `main/main.c`:

```c
#define DOOR_SENSOR_GPIO    GPIO_NUM_4
#define LED_DATA_GPIO       GPIO_NUM_2
#define LD2420_TX_GPIO      GPIO_NUM_5
#define LD2420_RX_GPIO      GPIO_NUM_6
```

### Home Assistant Integration

The system uses persistent NVS storage for the Home Assistant Webhook URL and API Token. You can configure these remotely without re-flashing.

#### 1. Configure via API

Once the device is on your network, use `curl` to set your credentials:

```bash
curl -X POST http://<ESP32_IP>/config \
  -d "ha_url=http://172.16.100.20:8123/api/webhook/mailbox_event&ha_token=YOUR_LONG_LIVED_ACCESS_TOKEN"
```

*Note: These values are saved to Non-Volatile Storage (NVS) and will persist across reboots.*

#### 2. Home Assistant Automation

In your Home Assistant `configuration.yaml`:

```yaml
automation:
  - alias: "Mailbox - Mail Detected"
    trigger:
      - platform: webhook
        webhook_id: mailbox_event
    condition:
      - condition: template
        value_template: "{{ trigger.json.event == 'mail_detected' }}"
    action:
      - service: notify.mobile_app
        data:
          message: "You've got mail!"
```

### API Endpoints

Once the device gets an IP address, you can access:

### GET /status

Returns current system state:

```json
{
  "door_open": false,
  "mail_detected": true,
  "mail_count": 5,
  "led_enabled": true,
  "ip_address": "192.168.1.100"
}
```

### POST /config

Update Home Assistant settings:

```bash
curl -X POST http://<IP>/config -d "ha_url=...&ha_token=..."
```

### POST /led

Control LED strip:
...

## LED Behavior

- **Dim Blue**: Normal idle state
- **Green Pulse**: Mail detected (waiting for door to open)
- **White**: Door open (illumination mode)
- **Off**: LED disabled via API

## Project Structure

```
mailbox-monitor/
├── CMakeLists.txt              # Main build configuration
├── sdkconfig.defaults          # Default configuration
├── partitions.csv              # Flash partition table
├── main/
│   ├── CMakeLists.txt
│   └── main.c                  # Main application
├── components/
│   ├── ws2812b/               # WS2812B LED driver
│   │   ├── CMakeLists.txt
│   │   ├── ws2812b.c
│   │   └── include/
│   │       └── ws2812b.h
│   └── ld2420/                # LD2420 mmWave driver
│       ├── CMakeLists.txt
│       ├── ld2420.c
│       └── include/
│           └── ld2420.h
└── README.md                   # This file
```

## Development

### Clean Build

```bash
idf.py fullclean
idf.py build
```

### Reconfigure

```bash
idf.py menuconfig
```

### Only Flash (skip build)

```bash
idf.py -p COM3 flash
```

### Only Monitor

```bash
idf.py -p COM3 monitor
```

## Customization Ideas

- Add MQTT support for better HA integration
- Implement camera capture when mail detected
- Add temperature/humidity sensors
- Create mobile app
- Add battery backup with deep sleep

## License

MIT License - See LICENSE file

## Support

For issues:
1. Check serial monitor output
2. Verify hardware connections
3. Check ESP-IDF version compatibility
4. Review Home Assistant logs

## Credits

Built with ESP-IDF framework by Espressif Systems.
