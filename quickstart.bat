@echo off
REM ESP32-P4 Mailbox Monitor - Quick Start Script (Windows)
REM This script helps you flash the firmware quickly

echo ========================================
echo ESP32-P4 Mailbox Monitor - Quick Start
echo ========================================
echo.

REM Check if ESP-IDF is in PATH
where idf.py >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: ESP-IDF not found in PATH!
    echo Please run this from ESP-IDF command prompt.
    echo.
    echo How to fix:
    echo 1. Open ESP-IDF CMD or PowerShell
    echo 2. Navigate to this directory
    echo 3. Run this script again
    pause
    exit /b 1
)

echo ESP-IDF found!
echo.

REM Detect available COM ports
echo Detecting COM ports...
echo.
mode | findstr "COM"
echo.

REM Ask user for COM port
set /p COMPORT="Enter your COM port (e.g., COM3): "

if "%COMPORT%"=="" (
    echo No COM port specified!
    pause
    exit /b 1
)

echo.
echo ========================================
echo Selected COM port: %COMPORT%
echo ========================================
echo.

REM Build project
echo Step 1/3: Building project...
echo This may take a few minutes on first build...
echo.
idf.py build

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo ERROR: Build failed!
    echo Check the error messages above.
    pause
    exit /b 1
)

echo.
echo Build successful!
echo.

REM Flash firmware
echo Step 2/3: Flashing firmware to %COMPORT%...
echo.
echo IMPORTANT: If flashing fails:
echo - Make sure board is powered on
echo - Try holding BOOT button while pressing RESET
echo - Try a different USB cable
echo.

idf.py -p %COMPORT% flash

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo ERROR: Flashing failed!
    echo.
    echo Troubleshooting:
    echo 1. Check USB cable is connected
    echo 2. Verify correct COM port
    echo 3. Try manual boot mode:
    echo    - Hold BOOT button
    echo    - Press RESET button
    echo    - Release BOOT button
    echo    - Run this script again
    echo.
    echo See FLASHING_GUIDE.md for detailed help.
    pause
    exit /b 1
)

echo.
echo Flash successful!
echo.

REM Start monitor
echo Step 3/3: Starting serial monitor...
echo Press Ctrl+] to exit monitor
echo.
pause

idf.py -p %COMPORT% monitor

echo.
echo ========================================
echo Done!
echo ========================================
echo.
pause
