# Target Sheet: `chemfiles/chemfiles` (`include/chemfiles/types.hpp`)

## 1. Repository & Upstream Policy

- **Upstream URL:** `https://github.com/chemfiles/chemfiles`
- **Fork URL:** `https://github.com/offlineartisan/chemfiles`
- **License (repo root & touched files):** `BSD-3-Clause` (`LICENSE`, `include/chemfiles/types.hpp` header: `Copyright (C) Guillaume Fraux and contributors -- BSD license`, `tests/types.cpp` header: `BSD license`). Zero copyleft files, zero optional GPL build flags. `rattle-opt` is permissive and cleanroom.
- **PR base branch:** `master` (`upstream/master` pinned at `7c2403d`).
- **AI policy:** None stated in `Contributing.md`, `README.md`, or `.github/`. `Contributing.md` welcomes bug fixes and improvements to existing C++ code via GitHub PR or email patch; issues are only requested for new features ("If you want to add a new feature to chemfiles, please create an issue...").
- **C++ standard & compiler warnings:** C++17 (`set(CMAKE_CXX_STANDARD 17)`, `target_compile_features(chemfiles PUBLIC cxx_std_17 c_std_99)`). `cmake/CompilerFlags.cmake` enables strict warnings in Debug or `-DCHFL_USE_WARNINGS=ON` (`-Wall -Wextra -Wconversion -Wsign-conversion -Wpedantic -Wold-style-cast -Wcast-align=strict -Wmissing-declarations -Weverything` with explicit opt-outs).
- **Sanitizers:** `-DCHFL_SANITIZER=address|undefined|memory|thread`.
- **Exported symbol gate:** `scripts/ci/check-exported-symbols.py build/libchemfiles.so` checks that every global `T` symbol starts with `chemfiles::`, `chfl_`, `std::`, `transaction clone`, `_init`, or `_fini`.
- **Coding conventions (`include/chemfiles/types.hpp`):**
  - 4-space indentation, `inline` free functions and member definitions in `namespace chemfiles`, `double` storage (`std::array<double, 3>` and `std::array<std::array<double, 3>, 3>`), `static_assert(std::is_standard_layout<Vector3D>::value, ...)` preserving `double[3]` C ABI compatibility with `chfl_vector3d`.
  - Error reporting via `throw Error(...)`.
- **Work in flight (as of 2026-12-26):**
  - Open PR `#546` touches `src/UnitCell.cpp`, `tests/cell.cpp`, `tests/frame.cpp` — **DO NOT TOUCH `src/UnitCell.cpp`**.
  - Stale PR `#381` touches `src/Frame.cpp` — **DO NOT TOUCH `src/Frame.cpp`**.
  - Open PRs `#566`, `#565`, `#562`, `#560`, `#558`, `#527` touch format parsers/readers (`XDRFile`, `mmCIF`, `Trajectory`, `LAMMPSTrajectory`, `_CON`).
  - **Zero open PRs touch `include/chemfiles/types.hpp` or `tests/types.cpp`.**

## 2. Intended Execution Environments & Build Matrix

| Target / Preset | Hot-Path Backend | Compiler / Arch | Default FP Contraction | Stack Constraints | Verification Method |
|---|---|---|---|---|---|
| Linux x86-64 Release (default) | Header-only C++17 `types.hpp` (scalar / auto-vectorized SSE2) | GCC 16.2.1 `-O3` (`-DCMAKE_BUILD_TYPE=Release`) | `-ffp-contract=fast` (no FMA without `-mfma`) | Standard Linux thread stack (8 MB); keep frames tiny | **Run** (native, CTest 295/295 + pinned CPU-0 bench) |
| Linux x86-64 Release (Clang) | Header-only C++17 `types.hpp` | Clang 23.1.5 `-O3` | `-ffp-contract=on` (no FMA without `-mfma`) | Standard Linux thread stack | **Run** (native, CTest 295/295 + pinned CPU-0 bench) |
| Linux x86-64 AVX2+FMA | Header-only C++17 `types.hpp` | GCC 16.2.1 / Clang 23.1.5 `-O3 -march=native` | FMA enabled (`vfmadd*`) | Standard Linux thread stack | **Run** (native parity + pinned CPU-0 bench) |
| Linux x86-64 Debug + Warnings + Shared | Header-only C++17 `types.hpp` | GCC 16.2.1 / Clang 23.1.5 `-DCHFL_USE_WARNINGS=ON -DBUILD_SHARED_LIBS=ON` | Compiler default | Checked via `-fstack-usage` | **Run** (native + `check-exported-symbols.py`) |
| Linux x86-64 ASan + UBSan | Header-only C++17 `types.hpp` | Clang 23.1.5 `-fsanitize=address,undefined` | Compiler default | Standard | **Run** (native) |
| ARM64 Linux (cross-arch check) | Header-only C++17 `types.hpp` | `zig c++ -target aarch64-linux-musl -O3` (default + `-ffp-contract=off`) | Default ON (`fmadd`), also checked OFF | Standard | **Run** (correctness only via `qemu-aarch64-static`; no ARM speed claims) |
| macOS / Apple Silicon | Header-only C++17 `types.hpp` | Apple Clang arm64 | `-ffp-contract=on` | Standard | **Not tested** (no macOS hardware run in this session) |
| Windows MSVC / MinGW | Header-only C++17 `types.hpp` | MSVC 17 / MinGW64 | `/fp:precise` | Standard | **Not tested** (portable C++17 guarded with `#if defined(__GNUC__) || defined(__clang__)`) |

## 3. Configuration Options

| Option | Default | Effect on output | Effect on speed or memory | Upstream tests that build it |
|---|---|---|---|---|
| `CMAKE_BUILD_TYPE` | `release` | None (except `-ffp-contract` / optimization level) | `-O3 -DNDEBUG` vs `-g` | CI tests `Debug` (Linux/macOS/MSVC) and `Release` (MSVC static, MinGW); default user build is `release` |
| `BUILD_SHARED_LIBS` | `OFF` | None | PIC + symbol visibility (`check-exported-symbols.py`) | CI tests both `ON` and `OFF` |
| `CHFL_BUILD_TESTS` | `OFF` | None | Builds 295 CTest targets | CI sets `ON` |
| `CHFL_USE_WARNINGS` | `OFF` | None | Adds strict compiler warning flags | Enabled automatically in `Debug` |
| `CHFL_SANITIZER` | `none` | None | Adds ASan/UBSan/MSan/TSan instrumentation | Local sanitizer verification |

No `#ifdef` precision, cache, or SIMD macros exist in `include/chemfiles/types.hpp`.

## 4. Shipped-Build Impact Truth Table

Every shipped build of `chemfiles` (static and shared, C++ and C API, all platforms) compiles and executes `include/chemfiles/types.hpp`:

- `Matrix3D::invert()` is called by:
  - `src/UnitCell.cpp:195` (`UnitCell::UnitCell(Matrix3D)` -> `matrix_.invert().transpose()`, invoked when constructing periodic cells on trajectory frames)
  - `src/formats/CIF.cpp:157`
  - `src/formats/CSSR.cpp:185`
  - `src/formats/MMTF.cpp:398`
  - Public C++ API `chemfiles::Matrix3D::invert()`
- `Vector3D::norm()` and `dot()` are called by `src/Frame.cpp` (`distance`, `angle`, `dihedral`, `out_of_plane`), `src/UnitCell.cpp` (`calc_lengths_from_cell_matrix`, `calc_angles_from_cell_matrix`), and public C++ API.
- No external BLAS/LAPACK backend bypasses `include/chemfiles/types.hpp`.

## 5. Numerical & Cross-Backend API Contract

- **Two references:**
  1. **Previous implementation (compatibility oracle):** unmodified `upstream/master` (`7c2403d`) `include/chemfiles/types.hpp`.
  2. **Independent reference (accuracy):** Python exact rational arithmetic (`fractions.Fraction`) computing exact cofactors, exact determinants, exact rational inverses `A^{-1}`, exact 3D dot products, and exact squared norms rounded to IEEE-754 binary64.
- **Native `Matrix3D::invert()` contract — Regime B (`0 ULP` bit-exact):**
  - Preserves exact IEEE-754 operation order of `Matrix3D::determinant()` and every cofactor expression `(a*b - c*d) * invdet`, reusing the three row-0 cofactors (`c00`, `c01`, `c02`) instead of recomputing them.
  - Verified `0 ULP` (zero differing bits) vs unmodified upstream under GCC `-O3`, Clang `-O3`, `-ffp-contract=off`, `-march=native`, and ARM64 (`qemu-aarch64-static`) both default and `-ffp-contract=off`.
- **Rattle `rattle_opt/` kernels contract — Regime B + Regime C:**
  - `dot3_scalar` / `dot3_batch_scalar` / `dot3_batch_f64x4`: Regime B `0 ULP` bit-exact with `dsp_core::specs::dot3_fma64`, plus Regime C forward-error bound `Near (whole 3 * (s * t)) (whole 6 * ulp binary64 * (s * t))` via `dsp_core::lemmas::{Near, Estimate, ErrorExamples::dot3_fma64_near}`.
  - `norm3_scalar` / `norm3_batch_scalar` / `norm3_batch_f64x4`: Regime B `0 ULP` bit-exact with `sqrt binary64 (dot3_fma64 x y z x y z)`.
  - `norm3_safe_scalar` / `norm3_safe_batch_scalar`: Regime B `0 ULP` bit-exact with `hypot64_spec (hypot64_spec x y) z` reusing `@rattle_dsp_proofs//math_f64::hypot_f64_scalar` (overflow/underflow-safe across full finite binary64 range).

## 6. Stack Frame Budget

- Baseline `gcc -O3 -fstack-usage` on `src/UnitCell.cpp`:
  - `UnitCell::UnitCell(Matrix3D)`: `320` bytes static
  - `UnitCell::set_lengths` / `set_angles`: `272` bytes
- Budget: Hard fail `> 32 KB` growth or wrapper `> 4 KB`; warn `> 8 KB` growth. Expected outcome for `Matrix3D::invert()` cold-throw outline: **net stack reduction** on callers.

## 7. Role of Rattle on Each Target

- **x86-64 Linux (`rattle-opt` branch only):** Proved `#![total]`, `proved = True`, 0-axiom Rattle crates (`//base:chemfiles_base`, `//opt:chemfiles_opt`, `//:chemfiles_bridge`, `//:libchemfiles_rattle.so`) providing verified scalar and 4-lane AVX2 `f64x4` reference ceilings and direct C++ FFI parity.
- **All shipped targets (`perf/vector3d-norm-dot` branch):** Pure, idiomatic C++17 in `include/chemfiles/types.hpp` with zero Rattle headers, Bazel files, or shared-object dependencies.
