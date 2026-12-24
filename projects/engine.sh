#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
bash prepare.sh
for format in 35 36; do
  root=build/engine$format
  clang -target arm64-apple-macos14 -O3 -ffp-contract=off -fwrapv -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast \
    -Ibuild/gen -I"$root/firmware/src" -I"$root/firmware/hal" -I"$root/tests" \
    -DFORMAT=$format Sources/Engine.c -o "build/Blueberry$format"
done
