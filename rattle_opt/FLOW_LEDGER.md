# Flow Ledger: `chemfiles/chemfiles`

## 0. Upstream Policy & Provenance Checklist (`rattlecage-pr` §1)

- **Effective license:** `BSD-3-Clause` (repo root `LICENSE`, `include/chemfiles/types.hpp`, `tests/types.cpp`). Permissive; zero copyleft files or flags.
- **AI policy:** None stated (`Contributing.md` welcomes PRs and email patches; no AI restriction).
- **Issue-first gate:** None for optimizations/bug fixes (`Contributing.md` requests an issue only for new features).
- **Base branch & template:** `master` (`upstream/master` = `7c2403d`). No `.github/PULL_REQUEST_TEMPLATE.md`.
- **Required checks:** Full CTest suite (295/295), `scripts/ci/check-exported-symbols.py` on shared build, strict warning flags (`-DCHFL_USE_WARNINGS=ON`), ASan/UBSan.
- **Open/recent PR overlap:** PR `#546` (`src/UnitCell.cpp`) and PR `#381` (`src/Frame.cpp`) — both strictly untouched. Zero open PRs touch `include/chemfiles/types.hpp` or `tests/types.cpp`.

## 1. Host Environment

- **CPU:** AMD Ryzen 9 7900X3D 12-Core Processor (x86-64, AVX2, FMA, AVX-512)
- **OS:** Linux 7.3.6-11-omarchy x86_64
- **Toolchain:** GCC `g++ 16.2.1 20260810`, Clang `clang++ 23.1.5`, Zig `0.17.1` (`aarch64-linux-musl`), `qemu-aarch64-static`, CMake `4.5.1`, Ninja, Bazel `8.4.2`, Python `3.14.10` (`fractions.Fraction`)

## 2. Optimization Triage & Bucket Classification

| Candidate | Bucket | Measurement / Decision |
|---|---|---|
| `Matrix3D::invert()` row-0 cofactor CSE + cold `[[noreturn]]` throw helper | **Bucket A (Native C++17)** | **KEPT** on `perf/vector3d-norm-dot` (`1745004`). Reuses `c00`, `c10`, `c20` between determinant and first column (saving 6 muls + 3 subs) and moves `throw Error(...)` into `detail::throw_matrix_not_invertible()` (`noinline, cold`), unlocking Clang inlining and removing hot-path stack canary overhead. |
| `Vector3D::norm()` branch-predicted overflow/underflow scaling | **Rejected for native perf** | Measured `2.0x–3.6x` slowdown on vector norm loops (breaks GCC/Clang `sqrtpd`/`vsqrtpd` auto-vectorization: GCC `-O3` `61.63 -> 122.06 us`, Clang `-O3 -march=native` `33.71 -> 122.15 us`). Scaling is a correctness trade-off, not a speedup; demonstrated in proved Rattle `norm3_safe_scalar` (`math_f64::hypot_f64_scalar`). |
| `dot(Vector3D, Vector3D)` explicit `std::fma` | **Rejected for native perf** | `FP_FAST_FMA` is undefined at default x86-64 `-O3`; under `-march=native`, both GCC and Clang already contract `dot` to `vfmadd231*`. |
| SoA 4-lane AVX2 `f64x4` `dot3` / `norm3` + Regime C `Near`/`Estimate` | **Bucket B (Rattle-only)** | Proved `#![total]`, `proved = True`, 0-axiom kernels in `rattle_opt/base/` & `rattle_opt/opt/` providing verified x86-64 reference ceilings (`2.00x` vs AoS C++ `norm3`, `3.97x` vs scalar Rattle `norm3`). |

## 3. Proved Rattle Kernels (`rattle-opt` branch only)

- **Trust tier:** `#![total]`, `proved = True`, **0 axioms**, **0 `dsp_core` duplicates** (`dup_scan.py --min 2 --extra rattle_opt`).
- **Reused shared proofs:**
  - `@rattle_dsp_proofs//dsp_core::{dot3_fma64, sqrt64_total, load_f64x4, store_f64x4, dot3_fma_f64x4}`
  - `@rattle_dsp_proofs//dsp_core::lemmas::{Near, Estimate, ErrorExamples::dot3_fma64_near, SimdLanes64::simd_sqrt64, Canon}`
  - `@rattle_dsp_proofs//math_f64::hypot_f64_scalar`
- **Targets verified (`bazel test --nocache_test_results`):**
  - `@rattle_dsp_proofs//dsp_core:dsp_core_test` — PASSED
  - `@rattle_dsp_proofs//math_f64:math_f64_test` — PASSED
  - `//base:chemfiles_base_test` — PASSED
  - `//opt:chemfiles_opt_test` — PASSED (includes Regime C forward-error theorem `chemfiles_dot3_lane_near`: `Near (whole 3 * (s * t)) (whole 6 * ulp binary64 * (s * t))`)
  - `//:chemfiles_bridge` & `//:libchemfiles_rattle.so` — BUILT (`0 ud2` traps in `dot3_batch_f64x4` and `norm3_batch_f64x4`; verified `vmulpd`, `vfmadd231pd`, `vsqrtpd` via `objdump -d`).
- **Rattle planted-bug checks:**
  1. `base/src/lib.rt`: `dot3_fma64(x, y, z, x, y, z)` -> `dot3_fma64(x, y, z, x, y, x)` — **REJECTED** (`norm3_scalar` theorem goal failed).
  2. `opt/src/lib.rt`: `dot3_fma_f64x4(vax, vay, vaz, ...)` -> `dot3_fma_f64x4(vax, vaz, vay, ...)` — **REJECTED** (`dot3_batch_f64x4-vec4-preserved` proof failed).
- **Direct C++ FFI parity (`test_rattle_ffi.cpp`, `N = 10,003`, GCC `-O3 -ffp-contract=off`):**
  - `dot3_base` vs `dot3_opt`: **0 ULP** (`0` bit diffs)
  - `norm3_base` vs `norm3_opt`: **0 ULP** (`0` bit diffs)
  - `dot3_base` / `norm3_base` vs C++ `std::fma` reference: **0 ULP** (`0` bit diffs)
  - `norm3_safe_scalar(1e160, 1e160, 1e160)` and `(1e-170, 1e-170, 1e-170)`: **0 ULP** vs `scale * sqrt(3)`
- **Rattle FFI Pinned CPU-0 Benchmark (`taskset -c 0`, 31 rounds, AMD Ryzen 9 7900X3D, GCC 16.2.1 `-O3`):**
  - `dot3` (`N=65536`): native AoS `71.34 us`, `rattle_base` `35.95 us`, `rattle_opt` `36.16 us` (`1.97x` vs native AoS)
  - `norm3` (`N=65536`): native AoS `61.82 us`, `rattle_base` `122.78 us`, `rattle_opt` `30.90 us` (`2.00x` vs native AoS, `3.97x` vs `rattle_base`), `rattle_safe` `507.29 us`

## 4. Native C++ Backport Verification (`perf/vector3d-norm-dot`, commit `1745004`)

### 4.1 Test Suites, Sanitizers, Warnings & Symbols

| Check | Compiler / Target | Result |
|---|---|---|
| Full CTest suite (default Release, shared lib, warnings ON) | GCC 16.2.1 `-O3 -DBUILD_SHARED_LIBS=ON -DCHFL_USE_WARNINGS=ON` | **295/295 PASSED**, 0 warnings in `types.hpp`/`types.cpp` |
| Exported symbol gate (`check-exported-symbols.py`) | GCC 16.2.1 `libchemfiles.so` | **PASSED** (0 unauthorized exported symbols) |
| Full CTest suite (Release, warnings ON) | Clang 23.1.5 `-O3 -DCHFL_USE_WARNINGS=ON` | **295/295 PASSED**, 0 warnings in `types.hpp`/`types.cpp` |
| ASan + UBSan (`-fsanitize=address,undefined`) | Clang 23.1.5 `-O1 -g -Wall -Wextra -Wconversion -Wpedantic` | **PASSED** (72/72 assertions in `tests/types.cpp`) |
| Native planted-bug audit (12 mutations in `Matrix3D::invert()`) | GCC 16.2.1 on chemfiles' own `tests/types.cpp` | **12/12 CAUGHT** (`c00`, `c10`, `c20`, `det` sign, `DBL_EPSILON` guard, `xy`, `xz`, `yy`, `yz`, `zy`, `zz`, `invdet`) |

### 4.2 Two References (Compatibility & Accuracy) + Cross-Architecture ARM64

| Configuration / Arch | Method | Inputs | Diffs vs Upstream Oracle | Max Abs Diff |
|---|---|---|---|---|
| x86-64 GCC 16.2.1 `-O3` (default Release) | **Run** (native) | 65,536 matrices (589,824 doubles) | **0 bit diffs** (`memcmp == 0`) | `0.0` |
| x86-64 Clang 23.1.5 `-O3` (default Release) | **Run** (native) | 65,536 matrices (589,824 doubles) | **0 bit diffs** (`memcmp == 0`) | `0.0` |
| x86-64 GCC 16.2.1 `-O3 -ffp-contract=off` | **Run** (native) | 65,536 matrices (589,824 doubles) | **0 bit diffs** (`memcmp == 0`) | `0.0` |
| x86-64 Clang 23.1.5 `-O3 -ffp-contract=off` | **Run** (native) | 65,536 matrices (589,824 doubles) | **0 bit diffs** (`memcmp == 0`) | `0.0` |
| x86-64 GCC 16.2.1 `-O3 -march=native` (FMA ON) | **Run** (native) | 65,536 matrices (589,824 doubles) | 3,880 (1-ULP FMA contraction order on `c10`) | `2.776e-17` |
| x86-64 Clang 23.1.5 `-O3 -march=native` (FMA ON) | **Run** (native) | 65,536 matrices (589,824 doubles) | 961 (1-ULP FMA contraction order on `c10`) | `4.163e-17` |
| ARM64 `zig c++ -target aarch64-linux-musl -O3 -ffp-contract=off` | **Run** (`qemu-aarch64-static`, correctness only) | 4,101 matrices (36,909 doubles) | **0 bit diffs** (`memcmp == 0`) | `0.0` |
| ARM64 `zig c++ -target aarch64-linux-musl -O3` (default FMA ON) | **Run** (`qemu-aarch64-static`, correctness only) | 4,101 matrices (36,909 doubles) | 120 (1-ULP `fmsub` operand order on `c10`) | `2.776e-17` |
| Independent exact `ℚ` (`fractions.Fraction`) | Python reference | 505 matrices (4,545 entries) | Identical accuracy to upstream (`max_abs_err = 3.925e-17`) | `3.925e-17` |
| macOS Apple Silicon / Windows MSVC | **Not tested** | — | Guarded with `#if defined(__GNUC__) \|\| defined(__clang__)` | — |

### 4.3 Pinned CPU-0 Benchmark Matrix (`taskset -c 0`, Quiet CPU, 31 Rounds After 5 Warmup)

Machine: AMD Ryzen 9 7900X3D, Linux 7.3.6-11-omarchy x86_64. Header-only `include/chemfiles/types.hpp` (`Matrix3D::invert()`).

| Compiler & Flags | Workload | `upstream-shipped` | `native-backport` | Speedup |
|---|---|---:|---:|---:|
| **GCC 16.2.1 `-O3` (default Release)** | `UnitCell(Matrix3D)` end-to-end (`N=16,384`) | 966.11 us | 800.56 us | **1.21x** |
| **Clang 23.1.5 `-O3` (default Release)** | `UnitCell(Matrix3D)` end-to-end (`N=16,384`) | 706.20 us | 643.99 us | **1.10x** |
| **GCC 16.2.1 `-O3` (default Release)** | `invert` L1-hot `batch` / `reduce` / `single` (`N=256`) | 1.53 / 0.93 / 1.21 us | 1.05 / 0.60 / 1.08 us | **1.46x / 1.55x / 1.12x** |
| **GCC 16.2.1 `-O3` (default Release)** | `invert` large `batch` / `reduce` / `single` (`N=65,536`) | 290.91 / 171.44 / 323.77 us | 283.56 / 170.60 / 291.27 us | **1.03x / 1.00x / 1.11x** |
| **Clang 23.1.5 `-O3` (default Release)** | `invert` L1-hot `batch` / `reduce` / `single` (`N=256`) | 1.85 / 1.58 / 1.49 us | 1.08 / 0.79 / 1.18 us | **1.71x / 2.00x / 1.26x** |
| **Clang 23.1.5 `-O3` (default Release)** | `invert` large `batch` / `reduce` / `single` (`N=65,536`) | 474.80 / 408.03 / 369.33 us | 288.94 / 204.75 / 305.44 us | **1.64x / 1.99x / 1.21x** |
| **GCC 16.2.1 `-O3 -ffp-contract=off`** | `invert` large `batch` / `reduce` / `single` (`N=65,536`) | 289.72 / 173.15 / 321.90 us | 300.35 / 170.54 / 298.12 us | 0.96x / 1.02x / **1.08x** |
| **Clang 23.1.5 `-O3 -ffp-contract=off`** | `invert` large `batch` / `reduce` / `single` (`N=65,536`) | 489.15 / 391.91 / 367.72 us | 307.04 / 173.40 / 316.39 us | **1.59x / 2.26x / 1.16x** |
| **GCC 16.2.1 `-O3 -march=native`** | `invert` large `batch` / `reduce` / `single` (`N=65,536`) | 253.71 / 137.96 / 281.91 us | 245.15 / 140.46 / 269.18 us | **1.03x** / 0.98x / **1.05x** |
| **Clang 23.1.5 `-O3 -march=native`** | `invert` large `batch` / `reduce` / `single` (`N=65,536`) | 545.69 / 557.05 / 537.37 us | 227.94 / 143.98 / 248.86 us | **2.39x / 3.87x / 2.16x** |

### 4.4 Complete Cost Audit

| Cost Metric | Before (`upstream/master`) | After (`perf/vector3d-norm-dot`) | Delta |
|---|---:|---:|---:|
| Linked minimal binary `.text` (GCC 16.2.1 `-O3`) | 4,474 B | 4,426 B | **-48 B** |
| Linked minimal binary `.text` (Clang 23.1.5 `-O3`) | 4,919 B | 4,791 B | **-128 B** |
| Runtime helpers (`nm -u` diff, GCC & Clang) | — | — | **0 new symbols** |
| Stack frame `UnitCell::UnitCell(Matrix3D)` (`gcc -O3 -fstack-usage`) | 320 B | 272 B | **-48 B** |
| Stack frame `CIF.cpp` / `CSSR.cpp` callers | unchanged | unchanged | **0 B** |
| Maintenance (LoC delta) | — | — | +29 net lines in `types.hpp`, +84 test lines in `tests/types.cpp`, 0 new options |
