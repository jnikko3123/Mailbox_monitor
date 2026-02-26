#!/bin/bash
# ESP32-P4 Mailbox Monitor - Quick Start Script (Linux/Mac)
# This script helps you flash the firmware quickly

set -e  # Exit on error

echo "========================================"
echo "ESP32-P4 Mailbox Monitor - Quick Start"
echo "========================================"
echo ""

# Check if ESP-IDF is available
if ! command -v idf.py &> /dev/null; then
    echo "ERROR: ESP-IDF not found in PATH!"
    echo "Please source the ESP-IDF export script first:"
    echo ""
    echo "  . \$HOME/esp/esp-idf/export.sh"
    echo ""
    echo "Or if installed elsewhere, adjust the path accordingly."
    exit 1
fi

echo "ESP-IDF found!"
echo ""

# Detect available serial ports
echo "Detecting serial ports..."
echo ""

if [[ "$OSTYPE" == "linux-gnu"* ]]; then
    # Linux
    PORTS=$(ls /dev/ttyUSB* /dev/ttyACM* 2>/dev/null || true)
    if [ -n "$PORTS" ]; then
        echo "Available ports:"
        echo "$PORTS"
        # Auto-select if only one port is available
        PORT_COUNT=$(echo "$PORTS" | wc -l)
        if [ "$PORT_COUNT" -eq 1 ]; then
            PORT="$PORTS"
            echo ""
            echo "Auto-selected: $PORT"
            read -p "Use this port? (Y/n): " CONFIRM
            if [[ "$CONFIRM" =~ ^[Nn]$ ]]; then
                read -p "Enter your serial port: " PORT
            fi
        else
            echo ""
            read -p "Enter your serial port (e.g., /dev/ttyACM0 or /dev/ttyUSB0): " PORT
        fi
    else
        echo "No USB serial ports found!"
        echo ""
        read -p "Enter your serial port (e.g., /dev/ttyACM0 or /dev/ttyUSB0): " PORT
    fi
elif [[ "$OSTYPE" == "darwin"* ]]; then
    # macOS
    echo "Available ports:"
    ls /dev/cu.usbserial* /dev/cu.wchusbserial* /dev/cu.usbmodem* 2>/dev/null || echo "No USB serial ports found!"
    echo ""
    read -p "Enter your serial port (e.g., /dev/cu.usbserial-0001): " PORT
else
    echo "Unsupported OS. Please specify port manually."
    read -p "Enter your serial port: " PORT
fi

if [ -z "$PORT" ]; then
    echo "No port specified!"
    exit 1
fi

# Check if port exists
if [ ! -e "$PORT" ]; then
    echo "ERROR: Port $PORT does not exist!"
    echo "Please check the port name and try again."
    exit 1
fi

# Check permissions (Linux only)
if [[ "$OSTYPE" == "linux-gnu"* ]]; then
    if [ ! -w "$PORT" ]; then
        echo ""
        echo "WARNING: No write permission for $PORT"
        echo "You may need to:"
        echo "  1. Run with sudo: sudo ./quickstart.sh"
        echo "  2. Add yourself to dialout group:"
        echo "     sudo usermod -a -G dialout \$USER"
        echo "     (requires logout/login)"
        echo ""
        read -p "Continue anyway? (y/N): " CONTINUE
        if [[ ! "$CONTINUE" =~ ^[Yy]$ ]]; then
            exit 1
        fi
    fi
fi

echo ""
echo "========================================"
echo "Selected port: $PORT"
echo "========================================"
echo ""

# Build project
echo "Step 1/3: Building project..."
echo "This may take a few minutes on first build..."
echo ""

idf.py build

echo ""
echo "Build successful!"
echo ""

# Flash firmware
echo "Step 2/3: Flashing firmware to $PORT..."
echo ""
echo "IMPORTANT: If flashing fails:"
echo "- Make sure board is powered on"
echo "- Try holding BOOT button while pressing RESET"
echo "- Try a different USB cable"
echo ""

idf.py -p "$PORT" flash

echo ""
echo "Flash successful!"
echo ""

# Start monitor
echo "Step 3/3: Starting serial monitor..."
echo "Press Ctrl+] to exit monitor"
echo ""
read -p "Press Enter to start monitor..."

idf.py -p "$PORT" monitor

echo ""
echo "========================================"
echo "Done!"
echo "========================================"
echo ""
