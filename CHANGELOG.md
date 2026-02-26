# Changelog

All notable changes to the ESP32-P4 Mailbox Monitor project will be documented in this file.

## [1.0.0] - 2025-02-14

### Initial Release

#### Added
- Core mailbox monitoring functionality
- LD2420 mmWave sensor driver for mail detection
- WS2812B LED strip driver with status indication
- Reed switch door sensor monitoring
- Ethernet connectivity support
- HTTP REST API endpoints
  - GET /status - System status
  - POST /led - LED control
  - POST /reset - Reset mail counter
- Home Assistant webhook integration
- Comprehensive documentation
  - README.md - Project overview
  - FLASHING_GUIDE.md - Detailed flashing instructions
  - HARDWARE_SETUP.md - Complete wiring guide
  - HOME_ASSISTANT.md - HA integration guide
- Example Home Assistant configuration
- ESP-IDF project structure
- 16MB flash configuration
- Custom partition table

#### Fixed
- Integer overflow warnings in WS2812B timing calculations
  - Applied uint64_t casts to prevent 32-bit overflow
  - Updated all T0H, T0L, T1H, T1L timing calculations
  - Fixed RESET timing calculations
- Component dependency management
- Flash size configuration (default 2MB → 16MB)

#### Features
- Door open/close detection
- Mail drop detection via mmWave radar
- Visual feedback with LED states:
  - Dim blue: Idle
  - Green pulse: Mail detected
  - White: Door illumination
- Real-time webhook notifications
- Mail counter tracking
- LED brightness control
- Remote reset capability

#### Technical Details
- ESP-IDF 5.5 compatible
- RMT peripheral for WS2812B control
- UART communication for LD2420
- FreeRTOS task-based architecture
- Modular component design

### Known Issues
- Camera support not yet implemented (ESP32-P4 MIPI-CSI)
- Webhook implementation needs HTTP client library
- LD2420 protocol simplified (full protocol TBD)

### Planned Features
- [ ] Camera integration (OV5647)
- [ ] Image capture on mail detection
- [ ] MQTT support as alternative to webhooks
- [ ] OTA firmware updates
- [ ] Battery backup support with deep sleep
- [ ] Web dashboard for configuration
- [ ] Mail type classification (package vs. letter)
- [ ] Historical tracking and analytics
- [ ] Mobile app integration

---

## Version History

**v1.0.0** - Initial turnkey release with core functionality

---

## Update Instructions

To update from a previous version:

1. Backup your `sdkconfig` if you made custom changes
2. Extract new version
3. Copy any custom configurations
4. Clean build:
   ```bash
   idf.py fullclean
   idf.py build
   ```
5. Flash updated firmware:
   ```bash
   idf.py -p COM3 flash
   ```

## Compatibility

| ESP-IDF Version | Status |
|----------------|--------|
| v5.5.x         | ✅ Supported |
| v5.4.x         | ⚠️ Not tested |
| < v5.4         | ❌ Not supported |

| Hardware | Status |
|----------|--------|
| Waveshare ESP32-P4-ETH | ✅ Primary target |
| Other ESP32-P4 boards  | ⚠️ May require pin changes |
| ESP32-S3               | ❌ Not compatible |

## Contributors

- Initial development and documentation

## License

MIT License - See LICENSE file
