# Quick Start Guide

Get your ESP32-P4 Mailbox Monitor up and running in 5 minutes!

## Prerequisites

✅ ESP-IDF v5.5 installed  
✅ USB cable connected  
✅ ESP32-P4 board powered  

## 3 Steps to Flash

### Option A: Automated Script (Easiest)

#### Windows
```batch
quickstart.bat
```

#### Linux/Mac
```bash
./quickstart.sh
```

### Option B: Manual Commands

```bash
# 1. Build
idf.py build

# 2. Flash (replace COM3 with your port)
idf.py -p COM3 flash monitor
```

## Finding Your Serial Port

### Windows
- Check Device Manager → Ports (COM & LPT)
- Look for COM3, COM4, etc.

### Linux
```bash
ls /dev/ttyUSB*
```

### Mac
```bash
ls /dev/cu.usbserial*
```

## First Boot

Watch the serial monitor for:
```
ESP32-P4 Mailbox Monitor Starting...
Ethernet Link Up
Ethernet Got IP Address
IP          : 192.168.1.XXX
HTTP server started
```

## Test the System

### Check Status
Open browser to: `http://192.168.1.XXX/status`

### Configure Home Assistant (NVS)
Set your webhook URL and token without re-flashing:
```bash
curl -X POST http://192.168.1.XXX/config -d "ha_url=http://HA_IP:8123/api/webhook/ID&ha_token=TOKEN"
```

### Control LEDs
```bash
# Turn on
curl -X POST http://192.168.1.XXX/led -d "on"
...
# Turn off
curl -X POST http://192.168.1.XXX/led -d "off"
```

### Reset Counter
```bash
curl -X POST http://192.168.1.XXX/reset
```

## Troubleshooting

**Can't find port?**
- Check USB cable (use data cable, not charge-only)
- Try different USB port
- Install USB drivers if needed

**Flash fails?**
1. Hold BOOT button
2. Press RESET button
3. Release BOOT
4. Try flashing again

**No network?**
- Check Ethernet cable is plugged in
- Verify link LED on RJ45 connector
- Check router shows new device

## Next Steps

1. ✅ **Hardware Setup**: See `HARDWARE_SETUP.md` for wiring
2. 🏠 **Home Assistant**: See `HOME_ASSISTANT.md` for integration
3. 📖 **Full Guide**: See `README.md` for all features

## Quick Reference

| Action | Command |
|--------|---------|
| Build | `idf.py build` |
| Flash | `idf.py -p COM3 flash` |
| Monitor | `idf.py -p COM3 monitor` |
| Clean | `idf.py fullclean` |
| Exit Monitor | `Ctrl + ]` |

## Default Configuration

- **Door Sensor**: GPIO 4
- **LED Data**: GPIO 2  
- **LD2420 TX**: GPIO 5
- **LD2420 RX**: GPIO 6
- **LED Count**: 30
- **HTTP Port**: 80

Change these in `main/main.c` if needed.

## Get Help

- **Flashing issues**: See `FLASHING_GUIDE.md`
- **Wiring help**: See `HARDWARE_SETUP.md`
- **HA integration**: See `HOME_ASSISTANT.md`
- **General info**: See `README.md`

Happy monitoring! 📬
