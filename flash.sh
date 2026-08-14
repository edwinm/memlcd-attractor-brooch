#!/usr/bin/env bash
# Build and flash to the XIAO nRF52840.
#
#   ./flash.sh              # the brooch firmware
#   ./flash.sh probe        # the panel-geometry prober
#   ./flash.sh firmware /dev/cu.usbmodem101
#
# Uses the arduino-cli bundled inside Arduino IDE 2.x with Seeed's own nRF52
# board package. (PlatformIO's official nordicnrf52 platform has no XIAO board
# definition, and the Seeed core is the vendor-supported path.)
set -euo pipefail

CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
FQBN="Seeeduino:nrf52:xiaonRF52840Sense"
ROOT="$(cd "$(dirname "$0")" && pwd)"
SKETCH="${1:-firmware}"
PORT="${2:-/dev/cu.usbmodem101}"

# The core's DFU packaging step shells out to `python`, which on a python3-only
# machine does not exist. Shim it into a temp dir rather than touching the
# system PATH.
if ! command -v python >/dev/null 2>&1; then
  SHIM="$(mktemp -d)"
  trap 'rm -rf "$SHIM"' EXIT
  printf '#!/bin/sh\nexec %s "$@"\n' "$(command -v python3)" > "$SHIM/python"
  chmod +x "$SHIM/python"
  PATH="$SHIM:$PATH"
fi

"$CLI" compile --fqbn "$FQBN" "$ROOT/$SKETCH"
"$CLI" upload -p "$PORT" --fqbn "$FQBN" "$ROOT/$SKETCH"

echo
echo "Flashed $SKETCH. Watch serial with:"
echo "  \"$CLI\" monitor -p $PORT -c baudrate=115200"
