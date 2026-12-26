#ifndef CHEMFILES_RATTLE_H
#define CHEMFILES_RATTLE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Scalar proved 3D fused dot product: fma(az, bz, fma(ay, by, ax * bx)). */
double chemfiles_rattle_dot3_scalar(
    double ax, double ay, double az,
    double bx, double by, double bz);

/* Scalar proved 3D Euclidean norm: sqrt(dot3_fma64(x, y, z, x, y, z)). */
double chemfiles_rattle_norm3_scalar(double x, double y, double z);

/* Scalar proved overflow/underflow-safe 3D norm: hypot(hypot(x, y), z). */
double chemfiles_rattle_norm3_safe_scalar(double x, double y, double z);

/*
 * Baseline scalar SoA batch 3D dot product.
 * Preconditions:
 *   - All pointers are non-NULL and `out_ptr` does not alias any input slice.
 *   - ax_len == ay_len == az_len == bx_len == by_len == bz_len == out_len.
 */
void chemfiles_rattle_dot3_base(
    const double *ax_ptr, size_t ax_len,
    const double *ay_ptr, size_t ay_len,
    const double *az_ptr, size_t az_len,
    const double *bx_ptr, size_t bx_len,
    const double *by_ptr, size_t by_len,
    const double *bz_ptr, size_t bz_len,
    double *out_ptr, size_t out_len);

/*
 * AVX2 f64x4 SoA batch 3D dot product (proved 0 ULP with chemfiles_rattle_dot3_base).
 * Preconditions:
 *   - All pointers are non-NULL and `out_ptr` does not alias any input slice.
 *   - ax_len == ay_len == az_len == bx_len == by_len == bz_len == out_len.
 */
void chemfiles_rattle_dot3_opt(
    const double *ax_ptr, size_t ax_len,
    const double *ay_ptr, size_t ay_len,
    const double *az_ptr, size_t az_len,
    const double *bx_ptr, size_t bx_len,
    const double *by_ptr, size_t by_len,
    const double *bz_ptr, size_t bz_len,
    double *out_ptr, size_t out_len);

/*
 * Baseline scalar SoA batch 3D Euclidean norm.
 * Preconditions:
 *   - All pointers are non-NULL and `out_ptr` does not alias any input slice.
 *   - x_len == y_len == z_len == out_len.
 */
void chemfiles_rattle_norm3_base(
    const double *x_ptr, size_t x_len,
    const double *y_ptr, size_t y_len,
    const double *z_ptr, size_t z_len,
    double *out_ptr, size_t out_len);

/*
 * AVX2 f64x4 SoA batch 3D Euclidean norm (proved 0 ULP with chemfiles_rattle_norm3_base).
 * Preconditions:
 *   - All pointers are non-NULL and `out_ptr` does not alias any input slice.
 *   - x_len == y_len == z_len == out_len.
 */
void chemfiles_rattle_norm3_opt(
    const double *x_ptr, size_t x_len,
    const double *y_ptr, size_t y_len,
    const double *z_ptr, size_t z_len,
    double *out_ptr, size_t out_len);

/*
 * Baseline scalar SoA batch overflow/underflow-safe 3D Euclidean norm.
 * Preconditions:
 *   - All pointers are non-NULL and `out_ptr` does not alias any input slice.
 *   - x_len == y_len == z_len == out_len.
 */
void chemfiles_rattle_norm3_safe_base(
    const double *x_ptr, size_t x_len,
    const double *y_ptr, size_t y_len,
    const double *z_ptr, size_t z_len,
    double *out_ptr, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif /* CHEMFILES_RATTLE_H */
