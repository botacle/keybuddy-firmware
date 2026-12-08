#!/bin/zsh
# Build the firmware, flash it to the board on USB, and open the serial monitor.
#   ./flash.sh                     (finds the board automatically)
#   ./flash.sh /dev/cu.usbmodem1101
# Needs arduino-cli (https://arduino.github.io/arduino-cli/) with the esp32 core
# 3.3.x and the libraries listed in README.md.
set -e
cd "$(dirname "$0")"

CLI="${ARDUINO_CLI:-$(command -v arduino-cli || echo "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli")}"
FQBN="esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,CDCOnBoot=cdc"

ports=(/dev/cu.usbmodem*(N) /dev/ttyACM*(N))
PORT="${1:-${ports[1]}}"
if [[ -z "$PORT" ]]; then
  echo "No board found. Plug it in with a USB-C data cable (if it still does not show,"
  echo "hold BOOT, tap RESET / replug, release BOOT) and try again."
  exit 1
fi

ARDUINO_CLI="$CLI" python3 -I tools/patch_libs.py  # WebSockets library: bad-link fixes
"$CLI" compile --fqbn "$FQBN" --build-path .build AiBuddy
"$CLI" upload --fqbn "$FQBN" --input-dir .build -p "$PORT"
echo "\nSerial monitor (Ctrl+C to quit):"
sleep 2
"$CLI" monitor -p "$PORT" -c baudrate=115200
