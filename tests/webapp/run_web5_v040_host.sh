#!/bin/sh
set -eu
repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
out="$repo/out/web5_v040_20261203"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/web5-v040-host.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir -p "$out"
{
  echo 'WEB5 v0.40 host regression'
  node "$repo/tools/generate_web5_glyphs.mjs" /tmp/web5-v038-pixelmplus-approved-20261202 "$out"
  node --test "$repo/webapp/tests"/*.test.mjs
  cc -std=c11 -Wall -Wextra -Werror -pedantic -I"$repo/src" -I"$repo/tests/webapp" "$repo/tests/webapp/web5_capacity_test.c" "$repo/src/vres13_bitmap.c" -o "$tmp/web5_capacity_test"
  "$tmp/web5_capacity_test"
  cc -std=c11 -Wall -Wextra -Werror -pedantic -I"$repo/src" "$repo/tests/native/pub_h3c_p5/web5_persistence_test.c" "$repo/src/vres13_content_store.c" "$repo/src/vres13_web3_protocol.c" "$repo/src/vres13_web2_protocol.c" -o "$tmp/web5_persistence_test"
  "$tmp/web5_persistence_test"
  "$repo/tests/native/pub_h3c_p5/run_web2_host.sh"
  "$repo/tests/native/pub_h3c_p5/run_animation_controller_host.sh"
  echo 'WEB5_V040_HOST_RUNNER=PASS'
} >"$out/web5_v040_host.log" 2>&1
cat "$out/web5_v040_host.log"
