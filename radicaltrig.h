/* radicaltrig.h — Radical Angle Unit (RAU) trigonometry
 * (cello-phane@github)  |  Unlicense / Public Domain
 * Desmos: https://www.desmos.com/calculator/gkellct2v2
 *
 * 1 RAU = pi/2 rad, full circle = 4 RAU, integer part = quadrant.
 * degrees -> RAU: deg / 90.0f     radians -> RAU: rad * (2.0f / M_PI)
 *
 * Compile-time options:
 *   RAU_ATAN_QUALITY  0 f16 (~1.2e-4), 1 hsp (~1.7e-5), 2 precise (~3.6e-7, default)
 *   RAU_WARP_QUALITY  2 v3 (default), 1 v2, 0 original; all callable directly below
 *   NON_UNIFORM_VEL   0 arc-uniform (default), 1 raw diagonal
 *
 * Accuracy (float32, absolute): sincos ~1.5e-7, atan2 ~3.6e-7, tan ~7.7e-6.
 * Inverse functions take int *err (non-zero on invalid input; NULL to ignore).
 */

#ifndef RADICALTRIG_H
#define RADICALTRIG_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifndef M_2_PI
#define M_2_PI 0.6366197723675813430
#endif

/* ── §1 Forward ───────────────────────────────────────────────────────────── */

/* Warp: t in [0,1] -> arc-uniform w. rau_warpf follows RAU_WARP_QUALITY. */
float rau_warpf(float t);
float rau_warpf_orig(float t);
float rau_warpf_v2(float t);
float rau_warpf_v3(float t);

void  rau_sincosf(float phi, float *sin_out, float *cos_out);
float rau_sinf(float phi);
float rau_cosf(float phi);

/* Pole clamped at +-1e6; sign unreliable near the pole. */
float rau_tanf(float phi);

/* M is currently unused. */
void  rau_sincos_mf(float phi, float M, float *sin_out, float *cos_out);

/* Relative accuracy (~3e-7) next to zeros; ~1.4x the cost. rau_tanf_rel has a true pole. */
void  rau_sincosf_rel(float phi, float *sin_out, float *cos_out);
float rau_tanf_rel(float phi);

/* Exact RAU reduction + libc sinf/cosf: relative accuracy (~1.4e-7), libc speed and bits.
 * Not for SIMD/FPGA/WASM or bit-reproducible code. NaN/inf in -> NaN out. */
void  rau_sincosf_libm(float phi, float *sin_out, float *cos_out);

/* ── §2 Inverse ───────────────────────────────────────────────────────────── */

float rau_invdiagonal_from_ratio(float ry, float rx);
float rau_invdiagonal_from_ratio_quotient(float ry_over_rx);

/* w = |ry/rx| / (1 + |ry/rx|) in [0,1]. Exact. */
float rau_r_arctanf(float ry, float rx, int *err);

/* First-quadrant w from sin / cos; returns 0.5 at +-1/sqrt(2). */
float rau_r_arcsinf(float s, int *err);
float rau_r_arccosf(float c, int *err);

/* Approximate inverse of rau_warpf: w in [0,1] -> t in [0,1]. */
float rau_invpolyf(float w, int *err);

float rau_arcsinf(float ry);   /* [-1,1] */
float rau_arccosf(float rx);   /* [0,2]  */

/* Four-quadrant: RAU in [0,4); 0=+x, 1=+y, 2=-x, 3=-y. */
float rau_atan2f(float y, float x, int *err);

/* RAU in [-1,1]; +-inf -> +-1; preserves signed zero. */
float rau_atanf(float x, int *err);

/* ── §3 Conversion ────────────────────────────────────────────────────────── */

float rau_atan2_signed_radians(float phi_rau);   /* [0,4) -> (-pi, pi] */
float rau_atan2_signed_degs(float phi_rau);      /* [0,4) -> [0, 360)  */

#ifdef __cplusplus
}
#endif

#endif /* RADICALTRIG_H */

/* Unlicense / Public Domain — <https://unlicense.org> */
