# ESP32-P4 Flashing Guide

This guide covers everything you need to successfully flash your ESP32-P4 board.

## Prerequisites Checklist

- [ ] ESP-IDF installed and working
- [ ] USB cable (data-capable, not charge-only)
- [ ] ESP32-P4 board powered
- [ ] USB drivers installed
- [ ] Project built successfully (`idf.py build`)

## Step-by-Step Flashing Process

### Step 1: Connect Hardware

1. Connect USB cable from PC to ESP32-P4 board
2. Verify power LED is lit on the board
3. Wait 3 seconds for USB enumeration

### Step 2: Identify COM Port

#### Windows

**Method 1: Device Manager**
1. Press `Win + X`
2. Select "Device Manager"
3. Expand "Ports (COM & LPT)"
4. Look for "USB Serial Port (COM#)" or similar
5. Note the COM number (e.g., COM3, COM5)

**Method 2: Command Line**
```bash
mode
```
Or list ports:
```bash
idf.py -p list
```

#### Linux

```bash
ls /dev/ttyUSB*
# or
ls /dev/ttyACM*
```

Common ports:
- `/dev/ttyUSB0`
- `/dev/ttyUSB1`
- `/dev/ttyACM0`

#### macOS

```bash
ls /dev/cu.usbserial*
# or
ls /dev/tty.usbserial*
```

### Step 3: Enter Download Mode (If Needed)

Some boards require manual boot mode:

1. **Hold** the BOOT button (sometimes labeled BOOT or GPIO0)
2. While holding BOOT, **press and release** the RESET button (EN)
3. **Release** the BOOT button
4. Board is now in download mode

Try flashing first WITHOUT this - many boards auto-detect.

### Step 4: Flash the Firmware

#### Standard Flash Command

```bash
idf.py -p COM3 flash monitor
```

Replace `COM3` with your actual port.

#### Common Flash Variations

**Flash without monitor:**
```bash
idf.py -p COM3 flash
```

**Flash with slower baud rate (more reliable):**
```bash
idf.py -p COM3 -b 115200 flash
```

**Flash with faster baud rate:**
```bash
idf.py -p COM3 -b 921600 flash
```

**Erase flash first (clean slate):**
```bash
idf.py -p COM3 erase-flash
idf.py -p COM3 flash
```

#### Linux/Mac Permissions

If you get "permission denied":

```bash
# One-time (requires password each time)
sudo idf.py -p /dev/ttyUSB0 flash

# OR add yourself to dialout group (permanent, requires logout)
sudo usermod -a -G dialout $USER
# Log out and back in
```

### Step 5: Verify Flashing

Successful flash output looks like:

```
Connecting.....
Detecting chip type... ESP32-P4
Chip is ESP32-P4 (revision v0.0)
Features: WiFi, BLE, Embedded Flash 16MB
Crystal is 40MHz
MAC: xx:xx:xx:xx:xx:xx
Uploading stub...
Running stub...
Stub running...
Configuring flash size...
Flash will be erased from 0x00000000 to 0x00004fff...
Flash will be erased from 0x00010000 to 0x0033ffff...
Compressed 18800 bytes to 11234...
Wrote 18800 bytes (11234 compressed) at 0x00000000 in 0.3 seconds
Hash of data verified.
Compressed 3342336 bytes to 1234567...
Wrote 3342336 bytes (1234567 compressed) at 0x00010000 in 45.6 seconds
Hash of data verified.

Leaving...
Hard resetting via RTS pin...
```

## Common Issues and Solutions

### Issue: "Failed to connect to ESP32"

**Solutions:**

1. **Check USB cable**
   - Try a different cable
   - Ensure it's a data cable, not charge-only

2. **Try manual boot mode**
   - Hold BOOT, press RESET, release BOOT
   - Try flashing immediately

3. **Check drivers**
   - Windows: Install CH340 or CP210x drivers
   - Linux: Check `lsusb` shows device

4. **Try different USB port**
   - Use USB 2.0 port instead of 3.0
   - Try port directly on motherboard, not hub

5. **Power cycle**
   - Unplug USB
   - Wait 5 seconds
   - Plug back in
   - Try again

### Issue: "A serial exception error occurred"

**Solution:**
```bash
# Close any serial monitors first
# Then flash again
idf.py -p COM3 flash
```

### Issue: "Timed out waiting for packet header"

**Solutions:**

1. Enter boot mode manually (see Step 3)

2. Try slower baud rate:
   ```bash
   idf.py -p COM3 -b 115200 flash
   ```

3. Shorter USB cable (< 1 meter)

### Issue: Port not showing up

**Windows:**
- Install USB drivers:
  - CH340: https://sparks.gogo.co.nz/ch340.html
  - CP210x: https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers

**Linux:**
- Check kernel messages:
  ```bash
  dmesg | grep tty
  ```

**macOS:**
- Install drivers from manufacturer

### Issue: "Flash size mismatch"

**Solution:**

The project is configured for 16MB flash. If you have different size:

1. Edit `sdkconfig.defaults`:
   ```
   CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y
   CONFIG_ESPTOOLPY_FLASHSIZE="8MB"
   ```

2. Rebuild:
   ```bash
   idf.py fullclean
   idf.py build
   idf.py -p COM3 flash
   ```

### Issue: "Brownout detector triggered"

**Solutions:**
- Use better power supply (2A minimum)
- Use shorter/thicker USB cable
- Add external 5V power supply

## Advanced Troubleshooting

### View Detailed Flash Progress

```bash
idf.py -p COM3 -v flash
```

### Manual Flashing with esptool

If `idf.py` fails, try direct esptool:

```bash
python -m esptool --chip esp32p4 --port COM3 write_flash 0x0 build/bootloader/bootloader.bin 0x8000 build/partition_table/partition-table.bin 0x10000 build/mailbox-monitor.bin
```

### Check Flash Chip

```bash
python -m esptool --port COM3 flash_id
```

### Read Flash Contents

```bash
python -m esptool --port COM3 read_flash 0x0 0x400000 flash_dump.bin
```

## Post-Flash Verification

### 1. Monitor Serial Output

```bash
idf.py -p COM3 monitor
```

Look for:
```
ESP32-P4 Mailbox Monitor Starting...
Ethernet Link Up
Ethernet Got IP Address
IP          : 192.168.1.100
HTTP server started
```

### 2. Test HTTP Endpoint

```bash
curl http://192.168.1.100/status
```

Should return JSON with system status.

### 3. Check LEDs

- LEDs should show dim blue (idle state)
- If LEDs don't work, check wiring

## Flashing Over Ethernet (Future Feature)

*OTA updates coming soon - will allow flashing without USB cable*

## Need More Help?

1. **Check serial output** - Most informative
2. **Enable verbose logging** - Add `-v` flag
3. **Try different computer** - Rule out driver issues
4. **Check hardware** - Verify board isn't damaged

## Quick Reference Commands

```bash
# Standard flash
idf.py -p COM3 flash monitor

# Flash only
idf.py -p COM3 flash

# Monitor only
idf.py -p COM3 monitor

# Erase and flash
idf.py -p COM3 erase-flash
idf.py -p COM3 flash

# Slow flash (reliable)
idf.py -p COM3 -b 115200 flash

# Fast flash
idf.py -p COM3 -b 921600 flash

# Verbose output
idf.py -p COM3 -v flash
```

## Exit Monitor

Press `Ctrl + ]` to exit the monitor.
