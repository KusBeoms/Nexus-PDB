#!/usr/bin/env bash
# Clean build of the Debug configuration. Output: Debug/NexusPDB.elf
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
ide="/Applications/STM32CubeIDE.app/Contents/MacOS/STM32CubeIDE"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

rc=0
"$ide" --launcher.suppressErrors -nosplash \
  -application org.eclipse.cdt.managedbuilder.core.headlessbuild \
  -data "$work/ws" -import "$root" -cleanBuild NexusPDB/Debug > "$work/log.txt" 2>&1 || rc=$?

grep -E 'warning:|error:|undefined reference|cannot find|NexusPDB\.elf$|Build (Finished|Failed)' "$work/log.txt" || true
if [ "$rc" -ne 0 ] || grep -q 'Build Failed' "$work/log.txt" || ! grep -q 'Build Finished\. 0 errors' "$work/log.txt"; then
  echo "Build did not succeed" >&2
  tail -n 15 "$work/log.txt" >&2
  exit 1
fi
