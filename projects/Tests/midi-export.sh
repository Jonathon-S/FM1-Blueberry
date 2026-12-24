#!/bin/bash
# Use synthetic flash fixtures only. Optional source directory for format 36.
set -euo pipefail
cd "$(dirname "$0")/.."
f=${1:-../firmware/src}
{
  sed -n '
    /^static uint8_t sx_frame\[/,/^static volatile uint32_t so_w/p
    /^static void sysex_byte(/,/^\/\* one EP1 OUT packet/{ /^\/\* one EP1 OUT packet/!p; }
    /^static int ota_wire_send(/,/^static void ota_frame_done(/p
    /^static void ota_frame_done(/,/^}/{ /^static void ota_frame_done(/!p; }
  ' "$f/usb.c"
  sed -n '
    /^static uint32_t st_crc_update(/,/^static uint32_t st_crc32(/p
    /^static uint32_t st_crc32(/,/^}/{ /^static uint32_t st_crc32(/!p; }
  ' "$f/storage.c"
} >build/midi-transport.h
cc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Ibuild -I"$f" Tests/midi-export.c -o build/midi-export
for format in 35 36;do
  build/midi-export <"build/test$format-PUYA.bin" >"build/usb$format.frames"
  test "$(wc -c <"build/usb$format.frames" | tr -d ' ')" = 311040
  echo "PASS USB project blocks, format $format"
done
