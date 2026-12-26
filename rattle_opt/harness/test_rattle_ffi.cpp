#include "chemfiles/types.hpp"
#include "chemfiles_rattle.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

using chemfiles::Vector3D;

static uint64_t f64_bits(double x) {
    uint64_t b = 0;
    std::memcpy(&b, &x, sizeof(b));
    return b;
}

static bool bits_eq_or_both_nan(double a, double b) {
    if (std::isnan(a) && std::isnan(b)) {
        return true;
    }
    return f64_bits(a) == f64_bits(b);
}

static uint64_t ulp_diff(double a, double b) {
    if (std::isnan(a) && std::isnan(b)) {
        return 0;
    }
    if (a == b) {
        return 0;
    }
    int64_t ia = static_cast<int64_t>(f64_bits(a));
    int64_t ib = static_cast<int64_t>(f64_bits(b));
    if (ia < 0) ia = static_cast<int64_t>(0x8000000000000000ULL) - ia;
    if (ib < 0) ib = static_cast<int64_t>(0x8000000000000000ULL) - ib;
    return static_cast<uint64_t>(ia > ib ? ia - ib : ib - ia);
}

int main() {
    constexpr size_t N = 10003; // non-multiple of 4 to cover vec4 + scalar tail
    std::vector<double> ax(N), ay(N), az(N), bx(N), by(N), bz(N);
    std::vector<Vector3D> va(N), vb(N);

    uint64_t rng = 0x123456789abcdef0ULL;
    auto next_f64 = [&]() -> double {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        double u = static_cast<double>(rng & 0x1fffffffffffffULL) / static_cast<double>(1ULL << 53);
        return (u - 0.5) * 200.0; // [-100, 100] Angstroms
    };

    for (size_t i = 0; i < N; ++i) {
        ax[i] = next_f64();
        ay[i] = next_f64();
        az[i] = next_f64();
        bx[i] = next_f64();
        by[i] = next_f64();
        bz[i] = next_f64();
        va[i] = Vector3D(ax[i], ay[i], az[i]);
        vb[i] = Vector3D(bx[i], by[i], bz[i]);
    }

    // Edge cases in tail/front
    ax[0] = 0.0; ay[0] = 0.0; az[0] = 0.0;
    bx[0] = 0.0; by[0] = 0.0; bz[0] = 0.0;
    va[0] = Vector3D(0.0, 0.0, 0.0);
    vb[0] = Vector3D(0.0, 0.0, 0.0);

    ax[1] = 3.0; ay[1] = 4.0; az[1] = 12.0;
    bx[1] = 1.0; by[1] = -2.0; bz[1] = 0.5;
    va[1] = Vector3D(3.0, 4.0, 12.0);
    vb[1] = Vector3D(1.0, -2.0, 0.5);

    std::vector<double> dot_base(N), dot_opt(N);
    std::vector<double> norm_base(N), norm_opt(N), norm_safe(N);

    chemfiles_rattle_dot3_base(
        ax.data(), N, ay.data(), N, az.data(), N,
        bx.data(), N, by.data(), N, bz.data(), N,
        dot_base.data(), N);
    chemfiles_rattle_dot3_opt(
        ax.data(), N, ay.data(), N, az.data(), N,
        bx.data(), N, by.data(), N, bz.data(), N,
        dot_opt.data(), N);

    chemfiles_rattle_norm3_base(ax.data(), N, ay.data(), N, az.data(), N, norm_base.data(), N);
    chemfiles_rattle_norm3_opt(ax.data(), N, ay.data(), N, az.data(), N, norm_opt.data(), N);
    chemfiles_rattle_norm3_safe_base(ax.data(), N, ay.data(), N, az.data(), N, norm_safe.data(), N);

    size_t dot_opt_diffs = 0;
    size_t norm_opt_diffs = 0;
    size_t dot_fma_ref_diffs = 0;
    size_t norm_fma_ref_diffs = 0;
    uint64_t max_ulp_native_dot = 0;
    uint64_t max_ulp_native_norm = 0;
    uint64_t max_ulp_safe_norm = 0;

    for (size_t i = 0; i < N; ++i) {
        if (!bits_eq_or_both_nan(dot_base[i], dot_opt[i])) dot_opt_diffs++;
        if (!bits_eq_or_both_nan(norm_base[i], norm_opt[i])) norm_opt_diffs++;

        double ref_dot = std::fma(az[i], bz[i], std::fma(ay[i], by[i], ax[i] * bx[i]));
        double ref_norm = std::sqrt(std::fma(az[i], az[i], std::fma(ay[i], ay[i], ax[i] * ax[i])));
        if (!bits_eq_or_both_nan(dot_base[i], ref_dot)) dot_fma_ref_diffs++;
        if (!bits_eq_or_both_nan(norm_base[i], ref_norm)) norm_fma_ref_diffs++;

        double nat_dot = chemfiles::dot(va[i], vb[i]);
        double nat_norm = va[i].norm();
        uint64_t udot = ulp_diff(dot_opt[i], nat_dot);
        uint64_t unorm = ulp_diff(norm_opt[i], nat_norm);
        uint64_t usafe = ulp_diff(norm_safe[i], nat_norm);
        if (udot > max_ulp_native_dot) max_ulp_native_dot = udot;
        if (unorm > max_ulp_native_norm) max_ulp_native_norm = unorm;
        if (usafe > max_ulp_safe_norm) max_ulp_safe_norm = usafe;
    }

    // Extreme magnitude checks on proved safe norm vs naive norm
    double big = chemfiles_rattle_norm3_safe_scalar(1e160, 1e160, 1e160);
    double expected_big = 1e160 * std::sqrt(3.0);
    double small = chemfiles_rattle_norm3_safe_scalar(1e-170, 1e-170, 1e-170);
    double expected_small = 1e-170 * std::sqrt(3.0);
    double inf_norm = chemfiles_rattle_norm3_safe_scalar(std::numeric_limits<double>::infinity(), 1.0, 2.0);
    double zero_norm = chemfiles_rattle_norm3_safe_scalar(0.0, -0.0, 0.0);

    bool ok = true;
    if (dot_opt_diffs != 0 || norm_opt_diffs != 0) ok = false;
    if (dot_fma_ref_diffs != 0 || norm_fma_ref_diffs != 0) ok = false;
    if (ulp_diff(big, expected_big) > 2) ok = false;
    if (ulp_diff(small, expected_small) > 2) ok = false;
    if (!std::isinf(inf_norm) || zero_norm != 0.0) ok = false;
    if (max_ulp_safe_norm > 4) ok = false;

    std::printf(
        "FFI parity (N=%zu): dot_base_vs_opt_diffs=%zu norm_base_vs_opt_diffs=%zu "
        "dot_vs_std_fma_diffs=%zu norm_vs_std_fma_diffs=%zu "
        "max_ulp_safe_vs_norm=%llu max_ulp_native_norm=%llu "
        "extreme_big_ulp=%llu extreme_small_ulp=%llu\n",
        N, dot_opt_diffs, norm_opt_diffs, dot_fma_ref_diffs, norm_fma_ref_diffs,
        static_cast<unsigned long long>(max_ulp_safe_norm),
        static_cast<unsigned long long>(max_ulp_native_norm),
        static_cast<unsigned long long>(ulp_diff(big, expected_big)),
        static_cast<unsigned long long>(ulp_diff(small, expected_small)));

    if (!ok) {
        std::fprintf(stderr, "FAIL: FFI parity check failed\n");
        return 1;
    }
    std::printf("PASS: all FFI parity checks succeeded (0 ULP rattle-base == rattle-opt == std::fma)\n");
    return 0;
}
