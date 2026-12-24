#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
# The fixtures are synthetic emulator images. Never substitute real device backups.
for file in test35-PUYA test35-UCUN test36-PUYA jump8; do
  test -f "build/$file.bin" || { echo "Missing build/$file.bin"; exit 1; }
done
app="build/Blueberry Projects.app"
codesign --verify --strict --deep "$app"
plutil -lint "$app/Contents/Info.plist"
unzip -tq build/Blueberry-Projects-Mac.zip
export PATH="$HOME/.cargo/bin:$PATH" CARGO_TARGET_DIR="$PWD/build/cargo" MACOSX_DEPLOYMENT_TARGET=14.0
BLUEBERRY_TEST_ARCHIVE=$(mktemp -d "$PWD/build/reader-tests.XXXXXXXX")
export BLUEBERRY_TEST_ARCHIVE
trap 'rm -rf "$BLUEBERRY_TEST_ARCHIVE"' EXIT
cargo test --release --offline --locked --manifest-path Reader/Cargo.toml
swiftc -module-cache-path "$PWD/build/cache" -swift-version 5 -O Sources/Archive.swift Sources/USB.swift Tests/Runner.swift -o build/Runner
# Test-only dry control for comparison with the signed 0.1.6 helper.
root=build/engine35
sed -n '/^static void sysex_byte(/,/^\/\* one EP1 OUT packet/{ /^\/\* one EP1 OUT packet/!p; }' "$root/firmware/src/usb.c" >build/midi-parser.h
clang -Ibuild Tests/usb.c -o build/TestUSB
build/Runner --request | build/TestUSB
gen=build/gen
sed '/mini_jump(first,0);/a\
    for(unsigned k=0;k<NTRK;k++)trk[k].p[P_REV]=trk[k].p[P_CHOR]=trk[k].p[P_DLY]=0;
' Sources/Engine.c >build/Dry.c
clang -O3 -ffp-contract=off -fwrapv -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast \
    -I"$gen" -I"$root/firmware/src" -I"$root/firmware/hal" -I"$root/tests" \
    -DFORMAT=35 build/Dry.c -o build/Dry
sed '/^int main(int argc/,$d' Sources/Engine.c >build/FixtureEngine.h
echo '#endif' >>build/FixtureEngine.h
clang -O2 -ffp-contract=off -fwrapv -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast \
    -Ibuild -I"$gen" -I"$root/firmware/src" -I"$root/firmware/hal" -I"$root/tests" \
    -DFORMAT=35 Tests/variant.c -o build/Variant
build/Variant <build/test35-PUYA.bin >build/disabled.bin
python3 Tests/verify.py
