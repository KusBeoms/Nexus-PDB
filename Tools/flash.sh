#!/usr/bin/env bash
# Write Debug/NexusPDB.elf to the board. Usage: Tools/flash.sh [usb|swd]
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
elf="$root/Debug/NexusPDB.elf"
mode="${1:-usb}"
plugins="/Applications/STM32CubeIDE.app/Contents/Eclipse/plugins"
cli="$(find "$plugins" -path '*cubeprogrammer*/tools/bin/STM32_Programmer_CLI' -type f | sort | tail -n 1)"

[ -n "$cli" ] || { echo "STM32_Programmer_CLI not found in $plugins" >&2; exit 1; }
[ -f "$elf" ] || { echo "$elf not found. Run Tools/build.sh first." >&2; exit 1; }

case "$mode" in
  usb)
    devices="$("$cli" -l usb 2>&1 || true)"
    if [[ "$devices" == *'No STM32 device in DFU mode'* ]]; then
      echo 'No DFU device. Hold BOOT0, tap RESET, release BOOT0, then run this again.' >&2
      exit 1
    fi
    "$cli" -c port=USB1 -w "$elf" -v
    echo 'Done. Tap RESET once to start the firmware.'
    ;;
  swd) "$cli" -c port=SWD mode=UR -w "$elf" -v -rst ;;
  *) echo "usage: Tools/flash.sh [usb|swd]" >&2; exit 2 ;;
esac
