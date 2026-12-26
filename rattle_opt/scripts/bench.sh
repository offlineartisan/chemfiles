#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
RATTLE_OPT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"
REPO_ROOT="$(cd -- "$RATTLE_OPT_DIR/.." && pwd)"
RATTLE_DSP="${RATTLE_DSP:-$HOME/rattle}"
CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"
WORK="${CHEMFILES_BENCH_WORK:-$HOME/scratch/chemfiles-bench-$$}"
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/inc/chemfiles" "$RATTLE_OPT_DIR/build"

# Generate minimal exports.h stub for standalone header-only types.hpp benchmark
cat << 'EOF' > "$WORK/inc/chemfiles/exports.h"
#ifndef CHFL_EXPORT_H
#define CHFL_EXPORT_H
#define CHFL_EXPORT
#endif
EOF

BAZEL_OVERRIDES=(
  "--disk_cache=$CACHE"
  "--override_module=rattle=$RATTLE_DSP/rattle"
  "--override_module=rattle_dsp_proofs=$RATTLE_DSP/proofs"
)

(
  cd "$RATTLE_OPT_DIR"
  bazel build "${BAZEL_OVERRIDES[@]}" //:libchemfiles_rattle.so
  cp -f bazel-bin/libchemfiles_rattle.so build/libchemfiles_rattle.so
  chmod +w build/libchemfiles_rattle.so
)

INC="-I$REPO_ROOT/include -I$WORK/inc -I$RATTLE_OPT_DIR/include"
LIBS="-L$RATTLE_OPT_DIR/build -Wl,-rpath,$RATTLE_OPT_DIR/build -lchemfiles_rattle -lm"

for cc in g++ clang++; do
  if ! command -v "$cc" >/dev/null 2>&1; then
    continue
  fi
  echo "=== Pinned CPU-0 Benchmark ($cc -O3) ==="
  "$cc" -O3 -std=c++17 -Wall -Wextra $INC \
    "$RATTLE_OPT_DIR/harness/bench_rattle_ffi.cpp" $LIBS \
    -o "$WORK/bench_${cc}"
  taskset -c 0 "$WORK/bench_${cc}"
done
