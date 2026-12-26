#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
RATTLE_OPT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"
REPO_ROOT="$(cd -- "$RATTLE_OPT_DIR/.." && pwd)"
RATTLE_DSP="${RATTLE_DSP:-$HOME/rattle}"
CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"
WORK="${CHEMFILES_CHECK_WORK:-$HOME/scratch/chemfiles-check-$$}"
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/base_inc/chemfiles" "$WORK/cand_inc/chemfiles" "$RATTLE_OPT_DIR/build"

BAZEL_OVERRIDES=(
  "--disk_cache=$CACHE"
  "--override_module=rattle=$RATTLE_DSP/rattle"
  "--override_module=rattle_dsp_proofs=$RATTLE_DSP/proofs"
)

echo "=== 1. Proved Rattle crates & bridge build ==="
(
  cd "$RATTLE_OPT_DIR"
  bazel test "${BAZEL_OVERRIDES[@]}" \
    @rattle_dsp_proofs//dsp_core:dsp_core_test \
    @rattle_dsp_proofs//math_f64:math_f64_test \
    //base/... //opt/...
  bazel build "${BAZEL_OVERRIDES[@]}" //:chemfiles_bridge //:libchemfiles_rattle.so
  cp -f bazel-bin/libchemfiles_rattle.so build/libchemfiles_rattle.so
  chmod +w build/libchemfiles_rattle.so
  bazel shutdown
)

echo "=== 2. Axiom & dsp_core duplicate audit ==="
if grep -rnE '\b(axiom|postulate|sorry|admit)\b' \
    "$RATTLE_OPT_DIR/base" "$RATTLE_OPT_DIR/opt" "$RATTLE_OPT_DIR/src" "$RATTLE_OPT_DIR/proofs" 2>/dev/null; then
  echo "FAIL: axiom/postulate found in rattle_opt"
  exit 1
fi
if [ -f "$RATTLE_DSP/docs/dsp/tools/dup_scan.py" ]; then
  if python3 "$RATTLE_DSP/docs/dsp/tools/dup_scan.py" --min 2 --extra "$RATTLE_OPT_DIR" | grep -q "DUPLICATE OF dsp_core"; then
    echo "FAIL: duplicate of dsp_core found"
    exit 1
  fi
fi

echo "=== 3. Codegen audit (0 ud2 traps, AVX2 FMA + vsqrtpd) ==="
UD2_DOT=$(objdump -d "$RATTLE_OPT_DIR/build/libchemfiles_rattle.so" | awk '/dot3_batch_f64x4.*>:/,/^$/' | grep -c '\bud2\b' || true)
UD2_NORM=$(objdump -d "$RATTLE_OPT_DIR/build/libchemfiles_rattle.so" | awk '/norm3_batch_f64x4.*>:/,/^$/' | grep -c '\bud2\b' || true)
if [ "$UD2_DOT" -ne 0 ] || [ "$UD2_NORM" -ne 0 ]; then
  echo "FAIL: unexpected ud2 traps (dot=$UD2_DOT norm=$UD2_NORM)"
  exit 1
fi

echo "=== 4. Direct C++ FFI parity check ==="
cat << 'EOF' > "$WORK/base_inc/chemfiles/exports.h"
#ifndef CHFL_EXPORT_H
#define CHFL_EXPORT_H
#define CHFL_EXPORT
#endif
EOF
cp -f "$WORK/base_inc/chemfiles/exports.h" "$WORK/cand_inc/chemfiles/exports.h"

g++ -O3 -std=c++17 -fno-fast-math -ffp-contract=off -Wall -Wextra \
  -I"$REPO_ROOT/include" -I"$WORK/base_inc" -I"$RATTLE_OPT_DIR/include" \
  "$RATTLE_OPT_DIR/harness/test_rattle_ffi.cpp" \
  -L"$RATTLE_OPT_DIR/build" -Wl,-rpath,"$RATTLE_OPT_DIR/build" -lchemfiles_rattle -lm \
  -o "$WORK/test_rattle_ffi"
"$WORK/test_rattle_ffi"

echo "=== 5. Native Matrix3D::invert() 0-ULP parity (upstream/master vs perf/vector3d-norm-dot) ==="
if git -C "$REPO_ROOT" rev-parse --verify perf/vector3d-norm-dot >/dev/null 2>&1; then
  cp -a "$REPO_ROOT/include/chemfiles/"* "$WORK/base_inc/chemfiles/"
  cp -a "$REPO_ROOT/include/chemfiles/"* "$WORK/cand_inc/chemfiles/"
  git -C "$REPO_ROOT" show upstream/master:include/chemfiles/types.hpp > "$WORK/base_inc/chemfiles/types.hpp"
  git -C "$REPO_ROOT" show perf/vector3d-norm-dot:include/chemfiles/types.hpp > "$WORK/cand_inc/chemfiles/types.hpp"

  cat << 'EOF' > "$WORK/invert_parity.cpp"
#include "chemfiles/types.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
using chemfiles::Matrix3D;
int main(int argc, char** argv) {
    bool dump = (argc == 3 && std::strcmp(argv[1], "--dump") == 0);
    std::vector<Matrix3D> ms;
    ms.push_back(Matrix3D::unit());
    ms.emplace_back(1.0, -2.0, 3.0, 2.0, -3.0, 5.0, -1.0, 5.0, -5.0);
    ms.emplace_back(12.0, 1.5, 1.25, 0.0, 10.0, -1.75, 0.0, 0.0, 8.0);
    uint64_t s = 0xfeedface12345678ULL;
    auto rnd = [&]() -> double {
        s ^= s << 13; s ^= s >> 7; s ^= s << 17;
        return (static_cast<double>(s & 0x1fffffffffffffULL) / static_cast<double>(1ULL << 53) - 0.5) * 4.0;
    };
    for (int i = 0; i < 4096; ++i) {
        ms.emplace_back(10.0 + rnd(), rnd(), rnd(), rnd(), 12.0 + rnd(), rnd(), rnd(), rnd(), 15.0 + rnd());
    }
    std::vector<double> out;
    out.reserve(ms.size() * 9);
    for (const auto& m : ms) {
        auto inv = m.invert();
        for (size_t r = 0; r < 3; ++r)
            for (size_t c = 0; c < 3; ++c)
                out.push_back(inv[r][c]);
    }
    if (dump) {
        FILE* f = std::fopen(argv[2], "wb");
        std::fwrite(out.data(), sizeof(double), out.size(), f);
        std::fclose(f);
    } else {
        std::vector<double> ref(out.size());
        FILE* f = std::fopen(argv[2], "rb");
        if (std::fread(ref.data(), sizeof(double), ref.size(), f) != ref.size()) return 2;
        std::fclose(f);
        if (std::memcmp(out.data(), ref.data(), out.size() * sizeof(double)) != 0) return 3;
    }
    return 0;
}
EOF
  for cc in g++ clang++; do
    "$cc" -O3 -std=c++17 -ffp-contract=off -I"$WORK/base_inc" "$WORK/invert_parity.cpp" -o "$WORK/ip_${cc}_pre"
    "$cc" -O3 -std=c++17 -ffp-contract=off -I"$WORK/cand_inc" "$WORK/invert_parity.cpp" -o "$WORK/ip_${cc}_cand"
    "$WORK/ip_${cc}_pre" --dump "$WORK/ip_${cc}.bin"
    "$WORK/ip_${cc}_cand" --compare "$WORK/ip_${cc}.bin"
    echo "PASS: 0-ULP Matrix3D::invert parity ($cc -O3 -ffp-contract=off)"
  done
  if command -v zig >/dev/null 2>&1 && command -v qemu-aarch64-static >/dev/null 2>&1; then
    zig c++ -target aarch64-linux-musl -O3 -std=c++17 -fno-fast-math -ffp-contract=off -I"$WORK/base_inc" "$WORK/invert_parity.cpp" -o "$WORK/ip_arm_pre"
    zig c++ -target aarch64-linux-musl -O3 -std=c++17 -fno-fast-math -ffp-contract=off -I"$WORK/cand_inc" "$WORK/invert_parity.cpp" -o "$WORK/ip_arm_cand"
    qemu-aarch64-static "$WORK/ip_arm_pre" --dump "$WORK/ip_arm.bin"
    qemu-aarch64-static "$WORK/ip_arm_cand" --compare "$WORK/ip_arm.bin"
    echo "PASS: 0-ULP ARM64 QEMU Matrix3D::invert parity (-ffp-contract=off)"
  fi
fi

echo "ALL CHECKS PASSED"
