#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
RATTLE_OPT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
REPO_DIR="$(cd "$RATTLE_OPT_DIR/.." && pwd)"

export RATTLE_BAZEL_DISK_CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"

cd "$RATTLE_OPT_DIR"
bazel test --disk_cache="$RATTLE_BAZEL_DISK_CACHE" --jobs=2 --nocache_test_results //base/... //opt/...
bazel build --disk_cache="$RATTLE_BAZEL_DISK_CACHE" --jobs=2 //:glimpsw_bridge //:libglimpsw_rattle.so

mkdir -p "$RATTLE_OPT_DIR/build"
cp "$RATTLE_OPT_DIR/bazel-bin/libglimpsw_rattle.so" "$RATTLE_OPT_DIR/build/"

cd "$REPO_DIR"
clang++ -std=c++20 -O3 -march=native -mprefer-vector-width=512 -ffast-math -fno-stack-protector \
    -Isrc/SwRast -Ibuild-clang/_deps/glm-src -Irattle_opt/include \
    rattle_opt/harness/test_rattle_ffi.cpp \
    -Lrattle_opt/build -Wl,-rpath,"$RATTLE_OPT_DIR/build" -lglimpsw_rattle \
    -o rattle_opt/build/test_rattle_ffi

taskset -c 0 "$RATTLE_OPT_DIR/build/test_rattle_ffi" --exhaustive
