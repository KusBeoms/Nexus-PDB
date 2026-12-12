#!/usr/bin/env bash
# Build and run every Tests/test_*.c on this computer.
set -euo pipefail
cd "$(dirname "$0")/.."
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

sources=()
for module in adc_convert charger power_manager led usb_cli status_regs usb_port; do
  [ -f "Core/Src/$module.c" ] && sources+=("Core/Src/$module.c")
done

failed=0
for test in Tests/test_*.c; do
  name="$(basename "$test" .c)"
  if cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -ITests/fake -ICore/Inc -ITests \
      "$test" ${sources[@]+"${sources[@]}"} -o "$work/$name" && "$work/$name"; then
    echo "PASS $name"
  else
    echo "FAIL $name"
    failed=1
  fi
done
[ "$failed" -eq 0 ] && echo "All tests passed"
exit "$failed"
