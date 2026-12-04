#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/web5-public-host.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

cc_bin=${CC:-cc}
cc_flags='-std=c11 -O1 -g -Wall -Wextra -Werror -pedantic'

echo 'WEBAPP_NODE_TESTS=START'
node --test "$repo/webapp/tests"/*.test.mjs
echo 'WEBAPP_NODE_TESTS=PASS'

echo 'WEB2_PROTOCOL_RX=START'
"$repo/tests/native/pub_h3c_p5/run_web2_host.sh"
echo 'WEB2_PROTOCOL_RX=PASS'

echo 'WEB3_ANIMATION=START'
"$repo/tests/native/pub_h3c_p5/run_animation_controller_host.sh"
echo 'WEB3_ANIMATION=PASS'

echo 'WEB5_PERSISTENCE=START'
# This is the existing persistence unit test; no glyph generator or checkout is used.
# shellcheck disable=SC2086
$cc_bin $cc_flags -I"$repo/src" \
  "$repo/tests/native/pub_h3c_p5/web5_persistence_test.c" \
  "$repo/src/vres13_content_store.c" \
  "$repo/src/vres13_web3_protocol.c" \
  "$repo/src/vres13_web2_protocol.c" \
  -o "$tmp/web5_persistence_test"
"$tmp/web5_persistence_test"
echo 'WEB5_PERSISTENCE=PASS'

echo 'GLYPH_CAPACITY=START'
# The fixture contains all 297 checked-in glyphs. The test asserts both event
# directions are <=85 for every glyph and reports the observed maxima.
# shellcheck disable=SC2086
$cc_bin $cc_flags -I"$repo/src" -I"$repo/tests/webapp" \
  "$repo/tests/webapp/web5_capacity_test.c" "$repo/src/vres13_bitmap.c" \
  -o "$tmp/web5_capacity_test"
"$tmp/web5_capacity_test"
echo 'GLYPH_CAPACITY=PASS'
echo 'PUBLIC_HOST_RUNNER=PASS'
