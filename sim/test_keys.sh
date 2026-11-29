#!/usr/bin/env bash
# Build and run the keyboard regression test (host, headless).
set -euo pipefail
cd "$(dirname "$0")/.."

CCACHE="tools/espressif/tools/ccache/ccache.exe"
if [ -x "$CCACHE" ]; then export CCACHE_DIR="$PWD/tools/ccache"; CC="$CCACHE zig cc"; else CC="zig cc"; fi
OUT="sim/out/test_keys.exe"
mkdir -p sim/out

LVGL_SRC=$(find firmware/components/lvgl/src -name '*.c' | tr '\n' ' ')
UI_SRC=$(find firmware/main/ui -name '*.c' | tr '\n' ' ')
ASSETS="firmware/main/assets/ui_icons.c $(find firmware/main/assets/fonts -name '*.c' | tr '\n' ' ')"

$CC -std=gnu11 -O1 -w \
  -DLV_CONF_INCLUDE_SIMPLE \
  -Isim -Isim/shim -Ifirmware/main -Ifirmware/main/ui -Ifirmware/main/net -Ifirmware/main/assets \
  -Ifirmware/components/lvgl -Ifirmware/components/lvgl/src \
  sim/test_keys.c sim/stubs.c firmware/main/util.c $UI_SRC $ASSETS $LVGL_SRC \
  -o "$OUT" -lm

echo "built $OUT"
"$OUT"
