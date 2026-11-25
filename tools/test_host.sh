#!/usr/bin/env bash
set -euo pipefail
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FILTER="${1:-all}"

build_host_tests() {
  cmake -S "$PROJ/native/tests" -B "$PROJ/native/build-host" -DCMAKE_BUILD_TYPE=Debug >/dev/null
  cmake --build "$PROJ/native/build-host" -j"$(nproc)" >/dev/null
}

build_and_run_lv_conf() {
  local LV_SRC="$PROJ/native/third_party/src/lvgl-9.2.2"
  local LV_CONF="$PROJ/native/third_party/lvgl"
  local LV_BUILD="$PROJ/native/build-host/lvgl-host"
  if [ ! -f "$LV_BUILD/lib/liblvgl.a" ]; then
    cmake -S "$LV_SRC" -B "$LV_BUILD" \
      -DCMAKE_BUILD_TYPE=Debug \
      -DBUILD_SHARED_LIBS=OFF \
      -DLV_CONF_BUILD_DISABLE_EXAMPLES=ON \
      -DLV_CONF_BUILD_DISABLE_DEMOS=ON \
      -DLV_CONF_BUILD_DISABLE_THORVG_INTERNAL=ON \
      -DLV_CONF_PATH="$LV_CONF/lv_conf.h" \
      -DLV_CONF_INCLUDE_SIMPLE=OFF >/dev/null
    cmake --build "$LV_BUILD" -j"$(nproc)" >/dev/null
  fi
  local ART
  ART="$(find "$LV_BUILD" -name 'liblvgl.a' -type f | head -1)"
  gcc -I"$LV_CONF" -I"$LV_SRC" -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE \
    "$PROJ/native/tests/test_lv_conf.c" "$ART" -lm -o "$PROJ/native/build-host/test_lv_conf"
  "$PROJ/native/build-host/test_lv_conf"
}

if [ "$FILTER" = "lv_conf" ]; then
  mkdir -p "$PROJ/native/build-host"
  build_and_run_lv_conf
  exit 0
fi

build_host_tests
if [ "$FILTER" = "all" ]; then
  "$PROJ/native/build-host/host_tests"
  build_and_run_lv_conf
else
  "$PROJ/native/build-host/host_tests" --filter "$FILTER"
fi
