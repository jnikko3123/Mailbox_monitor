# Project Structure

```
esp32-p4-mailbox-monitor/
│
├── README.md                       ⭐ Start here! Project overview and features
├── QUICKSTART.md                   🚀 5-minute setup guide
├── FLASHING_GUIDE.md              🔧 Detailed flashing instructions
├── HARDWARE_SETUP.md              🔌 Complete wiring guide
├── HOME_ASSISTANT.md              🏠 Home Assistant integration
├── CHANGELOG.md                    📝 Version history
├── LICENSE                         📄 MIT License
│
├── quickstart.bat                  ⚡ Windows quick flash script
├── quickstart.sh                   ⚡ Linux/Mac quick flash script
├── home_assistant_example.yaml     📋 HA configuration template
│
├── CMakeLists.txt                  🔨 Main build configuration
├── sdkconfig.defaults              ⚙️ Default ESP-IDF settings
├── partitions.csv                  💾 Flash partition table
├── .gitignore                      🚫 Git ignore rules
│
├── main/                           📱 Main application
│   ├── CMakeLists.txt
│   └── main.c                      ⭐ Core application code
│
└── components/                     🧩 Custom components
    │
    ├── ws2812b/                    💡 LED strip driver
    │   ├── CMakeLists.txt
    │   ├── ws2812b.c               🔧 Implementation (overflow fixes applied)
    │   └── include/
    │       └── ws2812b.h           📋 Header file
    │
    └── ld2420/                     📡 mmWave sensor driver
        ├── CMakeLists.txt
        ├── ld2420.c                🔧 Implementation
        └── include/
            └── ld2420.h            📋 Header file
```

## Quick Navigation

### Getting Started
1. Read `QUICKSTART.md` for 5-minute setup
2. Run `quickstart.bat` (Windows) or `./quickstart.sh` (Linux/Mac)
3. Check `README.md` for full documentation

### Detailed Guides
- **Flashing problems?** → `FLASHING_GUIDE.md`
- **Hardware wiring?** → `HARDWARE_SETUP.md`  
- **Home Assistant?** → `HOME_ASSISTANT.md`

### Development
- **Main code**: `main/main.c`
- **LED driver**: `components/ws2812b/`
- **Sensor driver**: `components/ld2420/`
- **Configuration**: `sdkconfig.defaults`

## File Descriptions

| File | Purpose |
|------|---------|
| `main.c` | Core application logic, HTTP server, sensors |
| `ws2812b.c` | WS2812B LED driver with integer overflow fixes |
| `ld2420.c` | LD2420 mmWave sensor UART driver |
| `sdkconfig.defaults` | 16MB flash config, Ethernet settings |
| `partitions.csv` | Flash memory layout |
| `home_assistant_example.yaml` | Copy-paste HA config |

## Build Artifacts (Generated)

After building, you'll see:
```
build/                  # Build output (not in package)
├── bootloader/
├── partition_table/
└── mailbox-monitor.bin # Main firmware
```

## Total Files

- **Source Files**: 3 (main.c, ws2812b.c, ld2420.c)
- **Headers**: 2 (ws2812b.h, ld2420.h)
- **Documentation**: 6 markdown files
- **Configuration**: 4 files
- **Scripts**: 2 (Windows + Linux/Mac)
- **Examples**: 1 (Home Assistant config)

## Package Size

- Source code: ~25 KB
- Documentation: ~100 KB
- Total package: ~125 KB
- Compiled firmware: ~3 MB

---

**Version**: 1.0.0  
**Last Updated**: 2025-02-14  
**ESP-IDF**: v5.5+  
**License**: MIT
