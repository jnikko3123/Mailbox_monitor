# Hardware Setup Guide

Complete wiring and hardware configuration for the ESP32-P4 Mailbox Monitor.

## Bill of Materials (BOM)

### Required Components

| Component | Quantity | Notes |
|-----------|----------|-------|
| Waveshare ESP32-P4-ETH | 1 | Main development board |
| LD2420 mmWave Sensor | 1 | 24GHz radar for mail detection |
| WS2812B LED Strip | 1 | 30-60 LEDs (5V, individually addressable) |
| Reed Switch | 1 | NC or NO, for door sensing |
| Ethernet Cable | 1 | CAT5e or better |
| USB-C Cable | 1 | Data-capable, for power and flashing |
| 5V Power Supply | 1 | 2A minimum (3A+ for 60 LEDs) |
| Jumper Wires | Set | Various colors, male-female |
| Project Enclosure | 1 | Weather-resistant recommended |
| Mounting Hardware | As needed | Screws, brackets, adhesive |

### Optional Components

| Component | Purpose |
|-----------|---------|
| Level Shifter (3.3V → 5V) | For WS2812B data signal reliability |
| 1000µF Capacitor | LED strip power smoothing |
| 470Ω Resistor | LED data line protection |
| External Antenna | Better WiFi range (if using WiFi module) |

## Wiring Diagram

### Waveshare ESP32-P4-ETH Pinout

```
                    ESP32-P4-ETH
                 ┌──────────────┐
         USB-C ──┤              │
                 │              │
       ETH RJ45 ──┤              │── GPIO 1  (Door Sensor)
                 │              │── GPIO 2  (LED Data)
                 │              │── GPIO 8  (LD2420 TX)
                 │              │── GPIO 9  (LD2420 RX)
                 │              │
         5V IN ──┤              │── GND
                 └──────────────┘
```

### Connection Table

#### LD2420 mmWave Sensor

| LD2420 Pin | ESP32-P4 Pin | Wire Color (suggested) |
|------------|--------------|------------------------|
| VCC (5V)   | 5V           | Red                    |
| GND        | GND          | Black                  |
| TX         | GPIO 9 (RX)  | Yellow                 |
| RX         | GPIO 8 (TX)  | Green                  |

**Note:** LD2420 TX connects to ESP32 RX, and vice versa.

#### WS2812B LED Strip

| LED Strip Wire | ESP32-P4 Pin | Wire Color | Notes |
|----------------|--------------|------------|-------|
| 5V / VCC       | 5V           | Red        | Use thick wire (18-20 AWG) |
| GND            | GND          | Black      | Use thick wire (18-20 AWG) |
| DIN / Data     | GPIO 2       | Any        | Can use 470Ω resistor in series |

**Power Considerations:**
- Each LED draws ~60mA at full white
- 30 LEDs = ~1.8A maximum
- 60 LEDs = ~3.6A maximum
- Use adequate power supply!

**Optional Improvements:**
```
                 470Ω
ESP32 GPIO2 ────[===]────┐
                         │
                    ┌────┴────┐
                    │  Level  │
                    │ Shifter │  (3.3V → 5V)
                    └────┬────┘
                         │
                    WS2812B DIN

    5V ────[1000µF]──── GND
    (Capacitor across LED strip power)
```

#### Reed Switch (Door Sensor)

| Reed Switch | ESP32-P4 Pin | Configuration |
|-------------|--------------|---------------|
| Terminal 1  | GPIO 1       | Input with internal pull-up |
| Terminal 2  | GND          | Ground |

**Switch Logic:**
- **Normally Closed (NC)**: Door closed = LOW (0), Door open = HIGH (1)
- **Normally Open (NO)**: Door closed = HIGH (1), Door open = LOW (0)

Adjust software logic accordingly.

### Power Distribution

```
                      5V Power Supply (2-3A)
                            │
                ┌───────────┴───────────┐
                │                       │
         ESP32-P4-ETH              WS2812B Strip
         (via USB-C)               (VCC wire)
                │                       │
                └───────┬───────────────┘
                        │
                       GND (Common Ground)
```

**CRITICAL:** All components must share a common ground!

## Physical Installation

### Mailbox Mounting

1. **LD2420 Sensor Placement**
   - Mount near mail slot opening
   - Point sensor beam toward mail drop zone
   - Distance: 10-30cm from slot
   - Avoid metal surfaces (blocks radar)

2. **LED Strip Placement**
   - Inside mailbox lid or walls
   - Consider diffuser for even lighting
   - Weatherproof if exposed

3. **Door Sensor Placement**
   - Reed switch on door frame
   - Magnet on door
   - Gap when closed: < 10mm
   - Test open/close detection

4. **ESP32-P4 Board**
   - Mount in weatherproof enclosure
   - Near power source
   - Ethernet cable access
   - USB access for updates

### Weatherproofing

- Use IP65+ rated enclosure for electronics
- Seal cable entry points with grommets
- Consider conformal coating on PCBs
- Use marine-grade heat shrink on connections

## Assembly Steps

### Step 1: Prepare Components

1. Cut LED strip to desired length
2. Strip and tin wire ends
3. Prepare jumper wires
4. Test reed switch with multimeter

### Step 2: Solder Connections (Optional)

For permanent installation:
- Solder wires to LED strip pads
- Add heat shrink tubing
- Solder resistor to LED data line
- Add capacitor to LED power

### Step 3: Connect Everything

Follow wiring diagram above:

1. Connect LD2420 (double-check TX/RX swap!)
2. Connect LED strip (mind polarity!)
3. Connect reed switch
4. Connect power
5. Connect Ethernet cable

### Step 4: Initial Testing

**Before sealing enclosure:**

1. Power on ESP32-P4
2. Flash firmware (see FLASHING_GUIDE.md)
3. Test each component:
   - LEDs light up
   - Door sensor responds
   - LD2420 detects motion
4. Check serial output for errors
5. Test network connectivity

### Step 5: Calibration

1. **LD2420 Sensitivity**
   - Adjust for mail-sized objects only
   - Avoid false triggers from wind/vibration

2. **LED Brightness**
   - Balance visibility vs. power consumption
   - Consider night mode

3. **Reed Switch**
   - Verify reliable open/close detection
   - Adjust magnet position if needed

## Troubleshooting Hardware

### LEDs Not Working

**Check:**
- [ ] Power supply adequate (2A+)
- [ ] Data wire connected to GPIO 2
- [ ] GND connected properly
- [ ] LED strip power wires correct polarity
- [ ] First LED not damaged

**Test:**
```c
// Simple LED test code
ws2812b_set_all(g_led_strip, 255, 0, 0);  // Red
ws2812b_refresh(g_led_strip);
```

### LD2420 No Detection

**Check:**
- [ ] TX/RX wires not swapped
- [ ] 5V power connected
- [ ] UART pins correct (GPIO 8, 9)
- [ ] Sensor powered (LED on sensor)
- [ ] No metal blocking radar

**Test:**
- Monitor serial output for UART data
- Move hand in front of sensor

### Door Sensor Not Responding

**Check:**
- [ ] Switch actually closes/opens
- [ ] Magnet within 10mm of switch
- [ ] GPIO 1 connection
- [ ] Pull-up enabled in code
- [ ] Switch polarity correct

**Test:**
```bash
# Monitor serial output
idf.py -p COM3 monitor

# Open/close door, watch for state changes
```

### Ethernet Not Connecting

**Check:**
- [ ] Ethernet cable plugged in both ends
- [ ] Cable not damaged
- [ ] Router DHCP enabled
- [ ] PHY address correct (usually 1)
- [ ] MDC/MDIO pins correct

**Test:**
- Check link LED on RJ45 connector
- Check router's connected devices

## Power Consumption

Typical current draw:

| Component | Idle | Active | Peak |
|-----------|------|--------|------|
| ESP32-P4  | 150mA | 250mA | 400mA |
| LD2420    | 50mA  | 100mA | 150mA |
| LEDs (30) | 0mA   | 500mA | 1800mA |
| **Total** | 200mA | 850mA | 2350mA |

Recommended PSU: **5V 3A** for safety margin

## Enclosure Recommendations

### Indoor Mailbox
- Simple plastic project box
- No weatherproofing needed
- Easy access for USB updates

### Outdoor Mailbox
- IP65+ rated enclosure
- Weather-resistant cable glands
- Sealed USB connector or OTA updates
- Consider solar panel + battery

## Maintenance

**Weekly:**
- Check LED functionality
- Verify network connection
- Test door sensor

**Monthly:**
- Clean sensor lenses
- Check for corrosion
- Verify all screws tight
- Test full system

**Annually:**
- Replace batteries (if battery backup)
- Check all solder joints
- Update firmware
- Replace worn components

## Safety Considerations

⚠️ **WARNINGS:**

- Never exceed 5V on ESP32 GPIO pins
- Ensure adequate ventilation for enclosed electronics
- Use proper gauge wire for LED power
- Keep water away from electronics
- Don't overload power supply
- Check local electrical codes

## Advanced Modifications

### Add Battery Backup

```
Solar Panel → Charge Controller → LiPo Battery → ESP32-P4
                                      ↓
                                  Voltage Regulator
```

### Add Camera Module

OV5647 camera via MIPI-CSI interface (requires additional firmware development)

### Add More Sensors

- Temperature/Humidity (DHT22 on available GPIO)
- Light sensor (for day/night mode)
- Weight sensor (detect package weight)

## Wiring Color Code Recommendations

| Signal Type | Wire Color |
|-------------|-----------|
| Power (5V)  | Red       |
| Ground      | Black     |
| UART TX     | Yellow    |
| UART RX     | Green     |
| I2C SDA     | Blue      |
| I2C SCL     | White     |
| LED Data    | Any       |
| Sensors     | Any       |

Consistency helps with troubleshooting!

## Next Steps

After hardware assembly:
1. See **FLASHING_GUIDE.md** for firmware installation
2. See **HOME_ASSISTANT.md** for smart home integration
3. See **README.md** for general usage
