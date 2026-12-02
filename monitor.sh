#!/bin/zsh
# Open the serial monitor (Ctrl+C to quit).
#   ./monitor.sh                     (finds the board automatically)
#   ./monitor.sh /dev/cu.usbmodem1101
cd "$(dirname "$0")"
CLI="${ARDUINO_CLI:-$(command -v arduino-cli || echo "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli")}"
ports=(/dev/cu.usbmodem*(N) /dev/ttyACM*(N))
PORT="${1:-${ports[1]}}"
if [[ -z "$PORT" ]]; then
  echo "No board found on USB."
  exit 1
fi
"$CLI" monitor -p "$PORT" -c baudrate=115200
