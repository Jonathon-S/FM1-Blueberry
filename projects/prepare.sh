#!/bin/bash
# Build from disposable copies of the renderer. Do not modify the device firmware.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build/gen
for pair in tables:tables font:font fm6_patches:fm6 additive_stub:samples; do
  python3 "../tools/gen_${pair%:*}.py" "build/gen/felucca_${pair#*:}.h"
done
for format in 35 36; do
  root=build/engine$format
  rm -rf "$root/firmware"
  mkdir -p "$root/tests"
  cp -R ../firmware "$root/"
  cp ../tests/{minimal_test,cpu1_host}.c "$root/tests/"
  if [[ $format == 36 ]]; then
    patch -f -s -d "$root" -p1 < Sources/format36.patch
  fi
  python3 Sources/routing.py "$root"
done
