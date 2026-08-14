#!/usr/bin/env bash
# Build a .uf2 for drag-and-drop flashing. Does NOT touch the USB bus.
#
#   ./build-uf2.sh              # the brooch firmware
#   ./build-uf2.sh probe        # the panel-geometry prober
#
# Prefer this over ./flash.sh on this machine: serial DFU drives two abrupt USB
# CDC detach/attach cycles per upload, which panics com.apple.driver.usb.cdc on
# macOS 26.5.1 and reboots the host (kernel NULL deref, confirmed from
# /Library/Logs/DiagnosticReports). The UF2 bootloader programs over USB Mass
# Storage instead, so that driver is never involved.
#
# To flash: double-tap RESET on the XIAO (the LED pulses red, a XIAO-SENSE
# volume mounts), then drag the .uf2 onto it. The board reboots on its own.
set -euo pipefail

CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
FQBN="Seeeduino:nrf52:xiaonRF52840Sense"
ROOT="$(cd "$(dirname "$0")" && pwd)"
SKETCH="${1:-firmware}"

# The core's DFU packaging step shells out to `python`, which does not exist on
# a python3-only machine.
if ! command -v python >/dev/null 2>&1; then
  SHIM="$(mktemp -d)"
  trap 'rm -rf "$SHIM"' EXIT
  printf '#!/bin/sh\nexec %s "$@"\n' "$(command -v python3)" > "$SHIM/python"
  chmod +x "$SHIM/python"
  PATH="$SHIM:$PATH"
fi

"$CLI" compile --fqbn "$FQBN" --output-dir "$ROOT/build" "$ROOT/$SKETCH"
python3 "$ROOT/tools/hex2uf2.py" \
    "$ROOT/build/$SKETCH.ino.hex" "$ROOT/build/$SKETCH.uf2"

echo
echo "Double-tap RESET on the XIAO, then drag this onto the XIAO-SENSE volume:"
echo "  $ROOT/build/$SKETCH.uf2"
