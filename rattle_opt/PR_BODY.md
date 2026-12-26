> **AI disclosure:** AI agents wrote this patch, its tests and this description, working under my direction.

Callers constructing periodic `UnitCell` objects from 3x3 cell matrices see 1.10x to 1.21x faster construction at default CMake Release (`-O3`). Direct `Matrix3D::invert()` callers see 1.11x to 2.00x speedups, smaller linked binaries, and smaller caller stack frames.

## What users get

Measurements on Linux x86-64 (AMD Ryzen 9 7900X3D, pinned `taskset -c 0`, 31 rounds after 5 warm-up rounds, default CMake Release `-O3` on header-only `include/chemfiles/types.hpp`):

- **`UnitCell(Matrix3D)` construction (`N = 16,384` triclinic cells):**
  - GCC 16.2.1 `-O3`: `966.11 us` -> `800.56 us` (`1.21x`).
  - Clang 23.1.5 `-O3`: `706.20 us` -> `643.99 us` (`1.10x`).
- **`Matrix3D::invert()` microbenchmark (batch / reduce / single-call):**
  - GCC 16.2.1 `-O3`, `N = 256`: `1.53 -> 1.05 us` (`1.46x`), `0.93 -> 0.60 us` (`1.55x`), `1.21 -> 1.08 us` (`1.12x`).
  - GCC 16.2.1 `-O3`, `N = 65,536`: `290.91 -> 283.56 us` (`1.03x`), `171.44 -> 170.60 us` (`1.00x`), `323.77 -> 291.27 us` (`1.11x`).
  - Clang 23.1.5 `-O3`, `N = 256`: `1.85 -> 1.08 us` (`1.71x`), `1.58 -> 0.79 us` (`2.00x`), `1.49 -> 1.18 us` (`1.26x`).
  - Clang 23.1.5 `-O3`, `N = 65,536`: `474.80 -> 288.94 us` (`1.64x`), `408.03 -> 204.75 us` (`1.99x`), `369.33 -> 305.44 us` (`1.21x`).
  - Clang 23.1.5 `-O3 -march=native`, `N = 65,536`: `545.69 -> 227.94 us` (`2.39x`), `557.05 -> 143.98 us` (`3.87x`), `537.37 -> 248.86 us` (`2.16x`).
  - GCC 16.2.1 `-O3 -ffp-contract=off`, `N = 65,536`: batch `289.72 -> 300.35 us` (`0.96x`), single-call `321.90 -> 298.12 us` (`1.08x`).
  - GCC 16.2.1 `-O3 -march=native`, `N = 65,536`: reduce `137.96 -> 140.46 us` (`0.98x`), batch `1.03x`, single-call `1.05x`.

Callers that do not invert `Matrix3D` values (orthorhombic or infinite unit cells, `Vector3D` operations) see no change.

Complete cost at `-O3`:
- **Linked `.text` size** (minimal binary calling `Matrix3D::invert()`): `-48` bytes on GCC (`4,474 -> 4,426 B`) and `-128` bytes on Clang (`4,919 -> 4,791 B`).
- **Runtime helpers (`nm -u`):** 0 new symbols.
- **Stack frame (`gcc -O3 -fstack-usage`):** `UnitCell::UnitCell(Matrix3D)` shrinks from `320` to `272` bytes (`-48 B`). `CIF.cpp` and `CSSR.cpp` caller frames stay unchanged.
- **Added code:** +29 net lines in `include/chemfiles/types.hpp` and +84 test lines in `tests/types.cpp`, with no new build options.

## What changed

- `include/chemfiles/types.hpp`:
  - `Matrix3D::invert()` previously called `this->determinant()` and then recomputed all three row-0 cofactors (`xx`, `yx`, `zx`). It now computes `c00`, `c10`, and `c20` once and reuses them for both the determinant and column 0.
  - Moved the singular-matrix `throw Error("this matrix is not invertible")` out of the inline hot path into `chemfiles::detail::throw_matrix_not_invertible()` (`[[noreturn]]`, with `__attribute__((noinline, cold))` on GCC and Clang). This lets Clang inline `Matrix3D::invert()` into callers and removes stack-canary overhead on the non-throwing path.
  - Reached by `UnitCell::UnitCell(Matrix3D)` (`src/UnitCell.cpp`), `src/formats/CIF.cpp`, `src/formats/CSSR.cpp`, `src/formats/MMTF.cpp`, and public C++ callers of `Matrix3D::invert()`.
- `tests/types.cpp`:
  - Added exact rational reference tests for `Matrix3D::invert()` covering identity, diagonal, unimodular, general, and triclinic matrices.
  - Added boundary tests near `DBL_EPSILON`, singular and negative-determinant throw tests, and exact rational checks for `Vector3D::norm()` and `dot()`.

## Testing

> **Parity scope:** "bit-exact", "0 ULP", "0 LSB" and similar wording here means our tests found no differences on x86-64 Linux (AMD Ryzen 9 7900X3D) and ARM64 Linux under `qemu-aarch64-static`, with the compilers and flags we used. We have not tested other architectures.

- **Linux x86-64 (run):**
  - GCC 16.2.1 Release + shared library + warnings (`cmake -DCMAKE_BUILD_TYPE=Release -DCHFL_BUILD_TESTS=ON -DBUILD_SHARED_LIBS=ON -DCHFL_USE_WARNINGS=ON`): `295/295` CTest passed, `0` warnings in `types.hpp`/`types.cpp`, `scripts/ci/check-exported-symbols.py` passed.
  - Clang 23.1.5 Release + warnings (`cmake -DCMAKE_BUILD_TYPE=Release -DCHFL_BUILD_TESTS=ON -DCHFL_USE_WARNINGS=ON`): `295/295` CTest passed, `0` warnings in `types.hpp`/`types.cpp`.
  - Clang 23.1.5 ASan + UBSan (`-fsanitize=address,undefined -Wall -Wextra -Wconversion -Wpedantic`): `72/72` assertions in `tests/types.cpp` passed.
  - Compatibility over `65,536` matrices (`589,824` doubles): `0` differing bits at default `-O3` and `-O3 -ffp-contract=off` on GCC 16.2.1 and Clang 23.1.5.
  - With `-O3 -march=native` (FMA contraction enabled), `3,880` entries (GCC) and `961` entries (Clang) differed by at most 1 ULP (`4.163e-17`) due to `fmsub` operand order on `c10`.
  - Independent exact rational (`fractions.Fraction`) reference over `505` matrices (`4,545` entries): maximum absolute error `3.925e-17`, matching the previous implementation.
- **ARM64 Linux (run under `qemu-aarch64-static`, correctness only):**
  - `zig c++ -target aarch64-linux-musl -O3 -fno-fast-math -ffp-contract=off`: `0` differing bits across `4,101` matrices (`36,909` doubles).
  - `zig c++ -target aarch64-linux-musl -O3 -fno-fast-math` (default FP contraction on): `120` entries differed by at most `2.776e-17` (1 ULP) from `fmsub` operand order on `c10`.
- **macOS / Windows:** not tested.

## Proof

> **Proof scope:** no Rattle proof covers this change.
