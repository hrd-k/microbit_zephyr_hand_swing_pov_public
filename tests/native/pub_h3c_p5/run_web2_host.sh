#!/bin/sh
set -eu
repo=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/web2-host.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT HUP INT TERM
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -I"$repo/src" \
  "$repo/tests/native/pub_h3c_p5/web2_protocol_test.c" \
  "$repo/src/vres13_web2_protocol.c" -o "$build_dir/web2_protocol_test"
"$build_dir/web2_protocol_test"
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -I"$repo/src" \
  "$repo/tests/native/pub_h3c_p5/web2_rx_ring_test.c" \
  "$repo/src/vres13_web2_rx_ring.c" -o "$build_dir/web2_rx_ring_test"
"$build_dir/web2_rx_ring_test"
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -I"$repo/src" \
  "$repo/src/vres13_bitmap.c" "$repo/src/vres13_ownership.c" \
  "$repo/src/vres13_runtime_compiler.c" \
  "$repo/src/vres13_qualified_event_boundary.c" \
  "$repo/src/vres13_display_output_protocol.c" \
  "$repo/src/vres13_publication_state.c" \
  "$repo/tests/native/pub_h3c_p5/dynamic_face_resume_transaction_test.c" \
  -o "$build_dir/publication_resume_transaction_test"
"$build_dir/publication_resume_transaction_test" >/dev/null
echo 'WEB2_PUBLICATION_TRANSACTION_RECOVERY=PASS'
node --test "$repo/webapp/tests/roundtrip.test.mjs" "$repo/webapp/tests/web2.test.mjs"
echo 'WEB2_HOST=PASS'
