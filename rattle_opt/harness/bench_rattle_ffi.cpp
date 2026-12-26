#include "chemfiles/types.hpp"
#include "chemfiles_rattle.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

using chemfiles::Matrix3D;
using chemfiles::Vector3D;

__attribute__((noinline))
static void native_dot_batch(const Vector3D* a, const Vector3D* b, double* out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        out[i] = chemfiles::dot(a[i], b[i]);
    }
}

__attribute__((noinline))
static void native_norm_batch(const Vector3D* a, double* out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        out[i] = a[i].norm();
    }
}

__attribute__((noinline))
static void native_invert_batch(const Matrix3D* m, Matrix3D* out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        out[i] = m[i].invert();
    }
}

__attribute__((noinline))
static double native_invert_reduce(const Matrix3D* m, size_t n) {
    double acc = 0.0;
    for (size_t i = 0; i < n; ++i) {
        auto inv = m[i].invert();
        acc += inv[0][0] + inv[1][1] + inv[2][2];
    }
    return acc;
}

__attribute__((noinline))
static Matrix3D native_invert_single(const Matrix3D& m) {
    return m.invert();
}

template <class F>
static double median_us(F&& fn, int rounds = 31) {
    std::vector<double> samples;
    samples.reserve(static_cast<size_t>(rounds));
    for (int r = 0; r < 5; ++r) {
        fn();
    }
    for (int r = 0; r < rounds; ++r) {
        auto t0 = std::chrono::steady_clock::now();
        fn();
        auto t1 = std::chrono::steady_clock::now();
        samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

static void run_suite(const char* label, size_t N, int reps) {
    std::vector<double> ax(N), ay(N), az(N), bx(N), by(N), bz(N), out(N);
    std::vector<Vector3D> va(N), vb(N);
    std::vector<Matrix3D> ms, mout;
    ms.reserve(N);
    mout.reserve(N);

    for (size_t i = 0; i < N; ++i) {
        double d = 1.0 + 0.001 * static_cast<double>(i % 997);
        ax[i] = d; ay[i] = -0.5 * d; az[i] = 0.25 * d + 0.1;
        bx[i] = 0.7 * d; by[i] = 1.3 * d; bz[i] = -0.9 * d;
        va[i] = Vector3D(ax[i], ay[i], az[i]);
        vb[i] = Vector3D(bx[i], by[i], bz[i]);
        ms.emplace_back(
            10.0 + d * 0.01, 2.0, 5.0,
            -1.0, 12.0 + d * 0.02, 8.0,
            0.2, 8.0, 16.0 + d * 0.03);
        mout.emplace_back(Matrix3D::zero());
    }

    double t_dot_native = median_us([&]() {
        for (int r = 0; r < reps; ++r) native_dot_batch(va.data(), vb.data(), out.data(), N);
    }) / reps;
    double t_dot_rbase = median_us([&]() {
        for (int r = 0; r < reps; ++r)
            chemfiles_rattle_dot3_base(ax.data(), N, ay.data(), N, az.data(), N,
                                       bx.data(), N, by.data(), N, bz.data(), N,
                                       out.data(), N);
    }) / reps;
    double t_dot_ropt = median_us([&]() {
        for (int r = 0; r < reps; ++r)
            chemfiles_rattle_dot3_opt(ax.data(), N, ay.data(), N, az.data(), N,
                                      bx.data(), N, by.data(), N, bz.data(), N,
                                      out.data(), N);
    }) / reps;

    double t_norm_native = median_us([&]() {
        for (int r = 0; r < reps; ++r) native_norm_batch(va.data(), out.data(), N);
    }) / reps;
    double t_norm_rbase = median_us([&]() {
        for (int r = 0; r < reps; ++r)
            chemfiles_rattle_norm3_base(ax.data(), N, ay.data(), N, az.data(), N, out.data(), N);
    }) / reps;
    double t_norm_ropt = median_us([&]() {
        for (int r = 0; r < reps; ++r)
            chemfiles_rattle_norm3_opt(ax.data(), N, ay.data(), N, az.data(), N, out.data(), N);
    }) / reps;
    double t_norm_rsafe = median_us([&]() {
        for (int r = 0; r < reps; ++r)
            chemfiles_rattle_norm3_safe_base(ax.data(), N, ay.data(), N, az.data(), N, out.data(), N);
    }) / reps;

    volatile double sink = 0.0;
    double t_inv_batch = median_us([&]() {
        for (int r = 0; r < reps; ++r) native_invert_batch(ms.data(), mout.data(), N);
    }) / reps;
    double t_inv_reduce = median_us([&]() {
        double s = 0.0;
        for (int r = 0; r < reps; ++r) s += native_invert_reduce(ms.data(), N);
        sink = s;
    }) / reps;
    double t_inv_single = median_us([&]() {
        double s = 0.0;
        for (int r = 0; r < reps; ++r) {
            for (size_t i = 0; i < N; ++i) {
                auto inv = native_invert_single(ms[i]);
                s += inv[0][0];
            }
        }
        sink = s;
    }) / reps;
    (void)sink;

    std::printf("[%s N=%zu]\n", label, N);
    std::printf("  dot3   : native=%.2f us | rattle_base=%.2f us | rattle_opt=%.2f us (%.2fx vs native, %.2fx vs rbase)\n",
                t_dot_native, t_dot_rbase, t_dot_ropt, t_dot_native / t_dot_ropt, t_dot_rbase / t_dot_ropt);
    std::printf("  norm3  : native=%.2f us | rattle_base=%.2f us | rattle_opt=%.2f us (%.2fx vs native, %.2fx vs rbase) | rattle_safe=%.2f us\n",
                t_norm_native, t_norm_rbase, t_norm_ropt, t_norm_native / t_norm_ropt, t_norm_rbase / t_norm_ropt, t_norm_rsafe);
    std::printf("  invert : batch=%.2f us | reduce=%.2f us | single=%.2f us\n",
                t_inv_batch, t_inv_reduce, t_inv_single);
}

int main() {
    run_suite("L1-hot", 256, 200);
    run_suite("Large", 65536, 1);
    return 0;
}
