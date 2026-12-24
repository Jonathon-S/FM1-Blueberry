#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
bash prepare.sh
mkdir -p ../docs
cp ../assets/blueberry.png ../docs/
for format in 35 36; do
  root=build/engine$format
  mkdir -p "$root/web"
  sed '/#include <pthread.h>/d' "$root/tests/minimal_test.c" >"$root/web/minimal_test.c"
  cp Sources/inline.c "$root/web/cpu1_host.c"
  "$WASI_SDK_PATH/bin/clang" -mexec-model=reactor -O3 -ffp-contract=off -fwrapv -DFORMAT=$format \
    -Ibuild/gen -I"$root/firmware/src" -I"$root/firmware/hal" -I"$root/web" \
    -Wl,--export=input_buffer,--export=process_project,-z,stack-size=2097152,--strip-all \
    Sources/Engine.c -o "../docs/blueberry$format.wasm"
done
