#!/bin/sh
set -eu
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$script_dir/../../.." && pwd)
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/web3-controller.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT HUP INT TERM
${CC:-cc} -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer -I"$repo/src" \
  "$repo/src/vres13_bitmap.c" "$repo/src/vres13_ownership.c" \
  "$repo/src/vres13_runtime_compiler.c" "$repo/src/vres13_qualified_event_boundary.c" \
  "$repo/src/vres13_display_output_protocol.c" "$repo/src/vres13_publication_state.c" \
  "$repo/src/vres13_web2_protocol.c" "$repo/src/vres13_web3_protocol.c" \
  "$repo/src/vres13_animation_controller.c" "$script_dir/animation_controller_host_test.c" \
  -o "$build_dir/animation_controller_host_test"
ASAN_OPTIONS=detect_leaks=0 "$build_dir/animation_controller_host_test"
