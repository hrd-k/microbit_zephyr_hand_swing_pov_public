#!/bin/sh
set -eu
repo=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
out="${WEB5_TARGET_OUT:-$repo/out/web5_target_build}"; build="$out/build_dynamic"
no_west="$repo/tests/target/prod_b3/no_west"
: "${ZEPHYR_BASE:?Set ZEPHYR_BASE to the approved local Zephyr tree}"
: "${ZEPHYR_MODULES:?Set ZEPHYR_MODULES to semicolon-separated local HAL module paths}"
python_bin=${PYTHON:-}
if [ -z "$python_bin" ] && [ -x /opt/python/venv/bin/python ]; then python_bin=/opt/python/venv/bin/python; fi
: "${python_bin:=python3}"
mkdir -p "$out"; cmake -E remove_directory "$build"
PYTHONPATH="$no_west" cmake -S "$repo" -B "$build" -GNinja -DPython3_EXECUTABLE="$python_bin" -DBOARD=bbc_microbit_v2 -DM6_PRODUCT_RUNTIME=VRES13_PROD_B3 -DM6_VRES13_WEB3=ON -DM6_VRES13_WEB2=OFF -DM6_VRES13_WEB5_PERSISTENCE=ON -DDTC_OVERLAY_FILE="$repo/overlays/web5_persistence.overlay" -DZEPHYR_MODULES="$ZEPHYR_MODULES" -DUSER_CACHE_DIR="$build/.cache" -DEXTRA_CONF_FILE="$repo/tests/target/prod_b3/resource_stack.conf" -DCMAKE_C_FLAGS=-Werror >"$out/web5_target_build.log" 2>&1
PYTHONPATH="$no_west" cmake --build "$build" >>"$out/web5_target_build.log" 2>&1
test -s "$build/zephyr/zephyr.hex"; grep -Fxq 'CONFIG_STACK_SENTINEL=y' "$build/zephyr/.config"; grep -Fxq 'CONFIG_FLASH_SIZE=488' "$build/zephyr/.config"; grep -Fq 'M6_VRES13_WEB5_PERSISTENCE=1' "$build/compile_commands.json"
grep -Fq 'web5_storage' "$build/zephyr/zephyr.dts"; grep -Fq 'reg = < 0x7e000 0x2000 >' "$build/zephyr/zephyr.dts"
! grep -Eiq '(^|[[:space:]])(warning|error):|undefined reference' "$out/web5_target_build.log"
sha256sum "$out/build_dynamic/zephyr/zephyr.hex" | awk '{print $1}' >"$out/web5_hex_sha256.txt"
printf '%s\n' 'WEB5_TARGET=PASS'
