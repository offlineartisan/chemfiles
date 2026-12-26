# Flow Ledger: `chemfiles/chemfiles`

## 0. Upstream Policy & Provenance Checklist (`rattlecage-pr` §1)

- **Effective license:** `BSD-3-Clause` (repo root `LICENSE` + `include/chemfiles/types.hpp` + `tests/types.cpp`). Permissive; no copyleft restriction.
- **AI policy:** None stated (`Contributing.md` welcomes PRs and email patches; no AI restriction).
- **Issue-first gate:** None for optimizations/bug fixes (`Contributing.md` only asks for an issue when proposing a new feature).
- **Base branch & template:** `master` (pinned `upstream/master` = `7c2403d`). No `.github/PULL_REQUEST_TEMPLATE.md`.
- **Required checks:** Full CTest suite (295/295), `scripts/ci/check-exported-symbols.py` on shared build, strict warning flags in Debug/warnings mode, sanitizer checks.
- **Open/recent PR overlap:** PR `#546` (`src/UnitCell.cpp`) and PR `#381` (`src/Frame.cpp`) — both files strictly untouched. Zero open PRs touch `include/chemfiles/types.hpp` or `tests/types.cpp`.

## 1. Host Environment

- **CPU:** AMD Ryzen 9 7900X3D 12-Core Processor (AVX2, FMA, AVX-512)
- **OS:** Linux 7.3.6-11-omarchy x86_64
- **Compilers:** GCC `g++ 16.2.1 20260810`, Clang `clang++ 23.1.5`, Zig `0.17.1` (`zig c++ -target aarch64-linux-musl`), `qemu-aarch64-static`, CMake `4.5.1`, Bazel `8.4.2`

## 2. Step 1 Probe & Optimization Triage

Empirical probe on unmodified `upstream/master` (`7c2403d`), `N = 65536`, pinned `taskset -c 0`:
- **`Vector3D::norm()` overflow/underflow branch check (REJECTED for native perf branch):**
  - Unmodified `std::sqrt(dot(*this, *this))` overflows at `1e160` (`+inf`) and underflows at `1e-170` (`0.0`).
  - However, inserting a branch-predicted range check inside `Vector3D::norm()` breaks compiler auto-vectorization (`sqrtpd`/`vsqrtpd`):
    - GCC `-O3`: `61.63 us -> 122.06 us` (`0.50x`, 2.0x slower)
    - Clang `-O3`: `67.23 us -> 141.52 us` (`0.48x`, 2.1x slower)
    - GCC `-O3 -march=native`: `42.09 us -> 122.49 us` (`0.34x`, 2.9x slower)
    - Clang `-O3 -march=native`: `33.71 us -> 122.15 us` (`0.28x`, 3.6x slower)
  - Per `BACKPORT.md` §3-4, overflow/underflow scaling is a separate correctness trade-off, not a perf optimization, and is kept out of the native perf branch (demonstrated instead in proved Rattle `norm3_safe_scalar` via `math_f64::hypot_f64_scalar`).
- **`dot(Vector3D, Vector3D)` explicit `std::fma` (REJECTED for native perf branch):**
  - At default CMake Release `-O3` (x86-64 SSE2), `FP_FAST_FMA` is undefined; under `-march=native`, both GCC and Clang already fuse `lhs[0]*rhs[0] + lhs[1]*rhs[1] + lhs[2]*rhs[2]` via default FP contraction.
- **`Matrix3D::invert()` cofactor CSE + cold throw outline (Bucket A — KEPT):**
  - Unmodified `Matrix3D::invert()` calls `this->determinant()` (computing the three row-0 2x2 cofactors) and then recomputes all three row-0 cofactors again for column 0 (`xx`, `yx`, `zx`), while embedding an inline `throw Error("this matrix is not invertible")` that blocks Clang inlining and forces stack-canary overhead in callers.
  - CSEing `c00`, `c01`, `c02` (preserving exact IEEE-754 operation order of `determinant()`) and outlining `throw Error(...)` into a `[[noreturn]]` cold helper yields `0` bit diffs across all 6 GCC/Clang configurations and genuine speedups across both GCC and Clang.
- **Bucket B (Rattle-only):**
  - Proved `#![total]` SoA 4-lane AVX2 `f64x4` batch `dot3` & `norm3` (`//opt:chemfiles_opt`) with Regime C `Near`/`Estimate` forward-error proof and zero-bounds-check verified machine code.

## 3. Rattle Proof Verification (Pending)

To be populated after Step 2–3 builds and checks complete.
