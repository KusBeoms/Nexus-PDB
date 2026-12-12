#!/usr/bin/env bash
# Regenerate CubeMX code from NexusPDB.ioc (takes up to two minutes).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cubemx="/Applications/STMicroelectronics/STM32CubeMX.app/Contents/MacOs/STM32CubeMX"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

printf 'config load %s\nproject generate\nexit\n' "$root/NexusPDB.ioc" > "$work/script.txt"
"$cubemx" -q "$work/script.txt" > "$work/log.txt" 2>&1 || { tail -n 30 "$work/log.txt" >&2; exit 1; }
tail -n 3 "$work/log.txt"
if grep -q '^KO' "$work/log.txt"; then
  echo "CubeMX reported an error" >&2
  grep -B 3 '^KO' "$work/log.txt" >&2
  exit 1
fi
