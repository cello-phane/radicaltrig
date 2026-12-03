#include "radicaltrig.h"
#include <math.h>
#include <immintrin.h>
#include <stdint.h>
#include <string.h>

// RAU trig. 1 RAU = pi/2 rad, full circle = 4 RAU. Build with -mfma for the fused path.
// NON_UNIFORM_VEL 1 = raw diagonal projection (no warp); 0 = arc-uniform.
#define NON_UNIFORM_VEL 0

#ifndef RAU_ATAN_QUALITY
#define RAU_ATAN_QUALITY 2   // 0 f16 (1.18e-4), 1 hsp (2.92e-5), 2 precise (7.32e-7)
#endif

#ifndef RAU_WARP_QUALITY
#define RAU_WARP_QUALITY 2   // 2 v3 (default), 1 v2, 0 original
#endif

#ifdef __FMA__
#define RT_FMAF(a, b, c) fmaf((a), (b), (c))
#else
#define RT_FMAF(a, b, c) ((a) * (b) + (c))
#endif

#ifndef Uint32
#define Uint32 uint32_t
#endif

// ── Helpers ────────────────────────────────────────────────────────────────

static float mod4(float a) {
    float r = fmodf(a, 4.0f);
    if (r < 0.0f) r += 4.0f;
    return r;
}

static Uint32 float_to_bits(float x) {
    Uint32 u;
    memcpy(&u, &x, sizeof u);
    return u;
}

static float bits_to_float(Uint32 u) {
    float x;
    memcpy(&x, &u, sizeof x);
    return x;
}

static inline int   rau_isfinitef(float x)     { return isfinite(x); }
static inline int   rau_isnanf(float x)         { return isnan(x); }
static inline float rau_clampf(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

// ── Conversion ─────────────────────────────────────────────────────────────

float rau_atan2_signed_radians(float phi_rau) {
    float wrapped = fmodf(phi_rau + 2.0f, 4.0f);
    if (wrapped < 0.0f) wrapped += 4.0f;
    wrapped -= 2.0f;
    return wrapped * (float)M_PI_2;
}

float rau_atan2_signed_degs(float phi_rau) {
    float deg = fmodf(phi_rau * 90.0f, 360.0f);
    if (deg < 0.0f) deg += 360.0f;
    return deg;
}

// ── Warp: t in [0,1] -> w = sin(t*pi/2) / (sin(t*pi/2) + cos(t*pi/2)) ──────
// End-to-end sin/cos max err: tier 0 5.5e-7, tier 1 1.2e-7 (double) / 2.4e-7 (f32),
// tier 2 6.9e-9 (double) / ~1.5e-7 (f32).

static inline float rau_warpf_tier0(float t) {
    float v = t - 0.5f, v2 = v * v;
    float p = 1.51901679307446258196f;
    p = RT_FMAF(p, v2, 0.32501622369042378935f);
    p = RT_FMAF(p, v2, 0.68515350354689586789f);
    p = RT_FMAF(p, v2, 0.63401589172451679138f);
    p = RT_FMAF(p, v2, 0.64607158024987317298f);
    p = RT_FMAF(p, v2, 0.78539816339744830962f);
    return RT_FMAF(v, p, 0.5f);
}

static inline float rau_warpf_tier1(float t) {
    float v = t - 0.5f, v2 = v * v;
    float p = 1.5121252251949524f;
    p = RT_FMAF(p, v2, 0.33448057938003534f);
    p = RT_FMAF(p, v2, 0.6812793876895539f);
    p = RT_FMAF(p, v2, 0.6346711435786873f);
    p = RT_FMAF(p, v2, 0.6460261721112686f);
    p = RT_FMAF(p, v2, 0.78539816339744830962f);
    return RT_FMAF(v, p, 0.5f);
}

static inline float rau_warpf_tier2(float t) {
    float x = t - 0.5f, y = x * x, y2 = y * y, y4 = y2 * y2;
    float b0 = RT_FMAF(RT_FMAF(0.62357916420830480f, y, 0.63827326697947083f), y2,
                       RT_FMAF(0.64594625770051587f, y, 0.78539828866558314f));
    float b1 = RT_FMAF(1.8429558690126906f, y2,
                       RT_FMAF(0.079951715963356818f, y, 0.75561600946878778f));
    return RT_FMAF(x, RT_FMAF(b1, y4, b0), 0.5f);
}

float rau_warpf_v3(float t)   { return rau_warpf_tier2(t); }
float rau_warpf_orig(float t) { return rau_warpf_tier0(t); }
float rau_warpf_v2(float t)   { return rau_warpf_tier1(t); }

#if RAU_WARP_QUALITY == 2
float rau_warpf(float t) { return rau_warpf_tier2(t); }
#elif RAU_WARP_QUALITY == 1
float rau_warpf(float t) { return rau_warpf_tier1(t); }
#else
float rau_warpf(float t) { return rau_warpf_tier0(t); }
#endif

// Reduces |x| (x + 4 for small negative x would round to the ulp of 4); sign returned as a mask.
static inline float rau_reduce_w(float x, int *q, Uint32 *xsign) {
    float a = fabsf(x);
    float m = RT_FMAF(-4.0f, floorf(a * 0.25f), a);    // exact, [0,4)
    int qi = (int)m;
#if NON_UNIFORM_VEL
    float w = m - (float)qi;
#else
    float w = rau_warpf(m - (float)qi);
#endif
    *q = qi;
    *xsign = float_to_bits(x) & 0x80000000u;
    return fabsf(w - (float)(qi & 1));
}

// ── Forward ────────────────────────────────────────────────────────────────

void rau_sincosf(float input_t, float *sin_out, float *cos_out) {
    int qi; Uint32 xs;
    float w   = rau_reduce_w(input_t, &qi, &xs);
    float omw = 1.0f - w;
    float inv = 1.0f / sqrtf(RT_FMAF(omw, omw, w * w));
    Uint32 csign = (Uint32)(((qi + 1) >> 1) & 1) << 31;
    Uint32 ssign = ((Uint32)((qi >> 1) & 1) << 31) ^ xs;
    *cos_out = bits_to_float(float_to_bits(omw * inv) ^ csign);
    *sin_out = bits_to_float(float_to_bits(w   * inv) ^ ssign);
}

float rau_sinf(float x) {
    float s, c;
    rau_sincosf(x, &s, &c);
    return s;
}

float rau_cosf(float x) {
    float s, c;
    rau_sincosf(x, &s, &c);
    return c;
}

// tan = w/(1-w); pole clamped, sign unreliable at the pole.
float rau_tanf(float input_t) {
    int qi; Uint32 xs;
    float w = rau_reduce_w(input_t, &qi, &xs);
    float denom = 1.0f - w;
    if (denom < 1e-6f) denom = 1e-6f;
    float rho = w / denom;
    Uint32 sign = ((Uint32)(qi & 1) << 31) ^ xs;
    return bits_to_float(float_to_bits(rho) ^ sign);
}

// M is unused: both paths share rau_reduce_w, which follows NON_UNIFORM_VEL.
void rau_sincos_mf(float input_t, float M, float *sin_out, float *cos_out) {
    int qi; Uint32 xs;
    float w   = rau_reduce_w(input_t, &qi, &xs);
    float omw = 1.0f - w;
    float inv = 1.0f / sqrtf(RT_FMAF(omw, omw, w * w));
    Uint32 csign = (Uint32)(((qi + 1) >> 1) & 1) << 31;
    Uint32 ssign = ((Uint32)((qi >> 1) & 1) << 31) ^ xs;
    *cos_out = bits_to_float(float_to_bits(omw * inv) ^ csign);
    *sin_out = bits_to_float(float_to_bits(w   * inv) ^ ssign);
}

// ── Relative-precision variants ────────────────────────────────────────────
// u = t*P(t) on [0,0.5] (degree 9), mirrored for t > 0.5. The small side of (w, 1-w) is
// computed directly, so sin/cos/tan keep ~3e-7 relative accuracy next to their zeros.

static inline void rau_warp_pair(float t, float *u, float *v) {
    float s = (t > 0.5f) ? 1.0f - t : t;
    float h = -15.396888207865709f;
    h = RT_FMAF(h, s, 46.010072320026502f);
    h = RT_FMAF(h, s, -63.436411220810179f);
    h = RT_FMAF(h, s, 55.352450810119613f);
    h = RT_FMAF(h, s, -35.977677006863246f);
    h = RT_FMAF(h, s, 19.841786439252036f);
    h = RT_FMAF(h, s, -10.107374318407096f);
    h = RT_FMAF(h, s, 5.1662655889891118f);
    h = RT_FMAF(h, s, -2.4673800811894488f);
    h = RT_FMAF(h, s, 1.5707962756083877f);
    float small = s * h, big = 1.0f - small;
    if (t > 0.5f) { *u = big; *v = small; } else { *u = small; *v = big; }
}

static inline void rau_reduce_pair(float x, int *q, Uint32 *xsign, float *w, float *omw) {
    float a = fabsf(x);
    float m = RT_FMAF(-4.0f, floorf(a * 0.25f), a);
    int qi = (int)m;
    float u, v; rau_warp_pair(m - (float)qi, &u, &v);
    *q = qi; *xsign = float_to_bits(x) & 0x80000000u;
    if (qi & 1) { *w = v; *omw = u; } else { *w = u; *omw = v; }
}

void rau_sincosf_rel(float input_t, float *sin_out, float *cos_out) {
    int qi; Uint32 xs; float w, omw;
    rau_reduce_pair(input_t, &qi, &xs, &w, &omw);
    float inv = 1.0f / sqrtf(RT_FMAF(omw, omw, w * w));
    Uint32 csign = (Uint32)(((qi + 1) >> 1) & 1) << 31;
    Uint32 ssign = ((Uint32)((qi >> 1) & 1) << 31) ^ xs;
    *cos_out = bits_to_float(float_to_bits(omw * inv) ^ csign);
    *sin_out = bits_to_float(float_to_bits(w   * inv) ^ ssign);
}

// True pole: returns +-FLT_MAX where 1-w == 0.
float rau_tanf_rel(float input_t) {
    int qi; Uint32 xs; float w, omw;
    rau_reduce_pair(input_t, &qi, &xs, &w, &omw);
    float rho = (omw > 0.0f) ? w / omw : 3.4028235e38f;
    Uint32 sign = ((Uint32)(qi & 1) << 31) ^ xs;
    return bits_to_float(float_to_bits(rho) ^ sign);
}

// Exact RAU reduction, then libc sinf/cosf on |arg| <= pi/4. Relative accuracy near zeros
// (~1.4e-7), libc speed, libc-dependent bits. NaN/inf in -> NaN out.
void rau_sincosf_libm(float x, float *sin_out, float *cos_out) {
    if (!isfinite(x)) { *sin_out = *cos_out = NAN; return; }
    float n = rintf(x);
    float a = (x - n) * 1.57079632679489661923f;
    float sr = sinf(a), cr = cosf(a);
    switch (((int)fmodf(n, 4.0f) + 4) & 3) {
        case 0:  *sin_out =  sr; *cos_out =  cr; break;
        case 1:  *sin_out =  cr; *cos_out = -sr; break;
        case 2:  *sin_out = -sr; *cos_out = -cr; break;
        default: *sin_out = -cr; *cos_out =  sr; break;
    }
}

// ── Arctan polynomials: arctan(x)/x on [0,1], odd, Horner in x^2 ───────────

static inline float rau_atanf_f16_polyf(float x) {       // max err 1.18e-4
    float x2 = x * x;
    float p = -0.0450371370f;
    p = RT_FMAF(p, x2, 0.1566730269f);
    p = RT_FMAF(p, x2, -0.3262377264f);
    p = RT_FMAF(p, x2, 0.9998142570f);
    return x * p;
}

static inline float rau_atanf_hsp_polyf(float x) {       // max err 2.9156e-5
    float x2 = x * x;
    float p = 0.0236156549f;
    p = RT_FMAF(p, x2, -0.0916479384f);
    p = RT_FMAF(p, x2, 0.1851789314f);
    p = RT_FMAF(p, x2, -0.3317181925f);
    p = RT_FMAF(p, x2, 0.9999697079f);
    return x * p;
}

static inline float rau_atanf_precise_polyf(float x) {   // max err 7.3249e-7
    float x2 = x * x;
    float p = 0.0079436085f;
    p = RT_FMAF(p, x2, -0.0373408246f);
    p = RT_FMAF(p, x2, 0.0843541706f);
    p = RT_FMAF(p, x2, -0.1351964889f);
    p = RT_FMAF(p, x2, 0.1989157444f);
    p = RT_FMAF(p, x2, -0.3332778034f);
    p = RT_FMAF(p, x2, 0.9999997567f);
    return x * p;
}

#if   RAU_ATAN_QUALITY == 0
#  define rau_atanf_polyf rau_atanf_f16_polyf
#elif RAU_ATAN_QUALITY == 1
#  define rau_atanf_polyf rau_atanf_hsp_polyf
#else
#  define rau_atanf_polyf rau_atanf_precise_polyf
#endif

// ── Inverse ────────────────────────────────────────────────────────────────

// Diamond distance k in [0,1] -> arc length.
static inline float rau_kernel_unwarp(float k) {
    float u = k - 0.5f, u2 = u * u;
    float p = -18.8502046660f;
    p = RT_FMAF(p, u2, 19.4799685220f);
    p = RT_FMAF(p, u2, -10.0240706528f);
    p = RT_FMAF(p, u2, 3.9960544827f);
    p = RT_FMAF(p, u2, -1.6962976022f);
    p = RT_FMAF(p, u2, 1.2732550558f);
    return RT_FMAF(u, p, 0.5f);
}

// RAU in [-1,1] from (ry, rx); sign is sign(ry) XOR sign(rx).
float rau_invdiagonal_from_ratio(float ry, float rx) {
    int err;
    float k = rau_r_arctanf(ry, rx, &err);
    if (err) return 0.0f;
    float poly_out = rau_kernel_unwarp(k);
    Uint32 sign = (float_to_bits(ry) ^ float_to_bits(rx)) & 0x80000000u;
    return bits_to_float(float_to_bits(poly_out) ^ sign);
}

// Same from a precomputed ry/rx; infinite slope -> +-1.
float rau_invdiagonal_from_ratio_quotient(float ry_over_rx) {
    if (!rau_isfinitef(ry_over_rx)) return copysignf(1.0f, ry_over_rx);
    float abs_t = fabsf(ry_over_rx);
    float k     = abs_t / (1.0f + abs_t);
    return copysignf(rau_kernel_unwarp(k), ry_over_rx);
}

// |y/x| / (1 + |y/x|) in [0,1].
float rau_r_arctanf(float ry, float rx, int *err) {
    if (err) *err = 0;
    if (rau_isnanf(rx) || rau_isnanf(ry))       { if (err) *err = 1; return NAN; }
    if (ry == 0.0f && rx == 0.0f)    { if (err) *err = 1; return NAN; }
    if (!rau_isfinitef(ry) || !rau_isfinitef(rx)) {
        if (!rau_isfinitef(ry) && !rau_isfinitef(rx))  return 0.5f;
        if (!rau_isfinitef(ry)) return 1.0f;
        return 0.0f;
    }
    if (rx == 0.0f) return 1.0f;
    float t = fabsf(ry / rx);
    return t / (1.0f + t);
}

// First-quadrant w whose sin equals s; returns 0.5 at s = +-1/sqrt(2).
float rau_r_arcsinf(float s, int *err) {
    if (err) *err = 0;
    if (!rau_isfinitef(s) || s < -1.0f || s > 1.0f) {
        if (err) *err = 1;
        return NAN;
    }
    float sy2   = s * s;
    float denom = 2.0f * sy2 - 1.0f;
    if (fabsf(denom) < 1e-10f) return 0.5f;
    float disc = sqrtf(fmax(sy2 * (1.0f - sy2), 0.0f));
    return fabsf((sy2 - disc) / denom);
}

// First-quadrant w whose cos equals c; returns 0.5 at c = +-1/sqrt(2).
float rau_r_arccosf(float c, int *err) {
    if (err) *err = 0;
    if (!rau_isfinitef(c) || c < -1.0f || c > 1.0f) {
        if (err) *err = 1;
        return NAN;
    }
    float cx2   = c * c;
    float denom = 2.0f * cx2 - 1.0f;
    if (fabsf(denom) < 1e-10f) return 0.5f;
    float disc = sqrtf(fmax(cx2 * (1.0f - cx2), 0.0f));
    return fabsf((cx2 - 1.0f + disc) / denom);
}

// w in [0,1] -> RAU angle in [0,1] via arctan polynomial on the ratio w/(1-w) or (1-w)/w.
float rau_invpolyf(float w, int *err) {
    if (err) *err = 0;
    if (!rau_isfinitef(w) || w < 0.0f || w > 1.0f) {
        if (err) *err = 1;
        return NAN;
    }
    if (w == 0.0f) return 0.0f;
    if (w == 1.0f) return 1.0f;

    if (w >= 0.5f) {
        float t = (1.0f - w) / w;
        float a = rau_atanf_polyf(t);
        return ((float)M_PI_2 - a) * (float)M_2_PI;
    } else {
        float t = w / (1.0f - w);
        return rau_atanf_polyf(t) * (float)M_2_PI;
    }
}

float rau_arcsinf(float ry) {
    int err;
    float k = rau_r_arcsinf(ry, &err);
    if (err) return 0.0f;
    return copysignf(rau_kernel_unwarp(k), ry);
}

// Principal range [0,2].
float rau_arccosf(float rx) {
    int err;
    float k = rau_r_arccosf(rx, &err);
    if (err) return 0.0f;
    float poly_out = rau_kernel_unwarp(k);
    if (rx < 0.0f) return 2.0f - poly_out;
    return poly_out;
}

// Four-quadrant arctan2, RAU in [0,4).
float rau_atan2f(float y, float x, int *err) {
    if (err) *err = 0;
    if (rau_isnanf(x) || rau_isnanf(y))  { if (err) *err = 1; return NAN; }
    if (x == 0.0f && y == 0.0f)          { if (err) *err = 1; return NAN; }

    if (!rau_isfinitef(x) || !rau_isfinitef(y)) {
        if (!rau_isfinitef(y) && !rau_isfinitef(x)) {
            if (y > 0.0f && x > 0.0f) return 0.5f;
            if (y > 0.0f && x < 0.0f) return 1.5f;
            if (y < 0.0f && x < 0.0f) return 2.5f;
            return 3.5f;
        }
        if (!rau_isfinitef(y)) return (y > 0.0f) ? 1.0f : 3.0f;
        return (x > 0.0f) ? 0.0f : 2.0f;
    }

    if (x == 0.0f) {
        if (y > 0.0f) return 1.0f;
        if (y < 0.0f) return 3.0f;
        if (err) *err = 1;
        return NAN;
    }

    int q = (x >= 0.0f) ? (y >= 0.0f ? 0 : 3) : (y >= 0.0f ? 1 : 2);
    float t = fabsf(y / x);
    float w = t / (1.0f + t);

    float frac = rau_invpolyf(w, err);
    if (err && *err) return NAN;

    if (q == 0) return        frac;
    if (q == 1) return 1.0f + (1.0f - frac);
    if (q == 2) return 2.0f + frac;
    return             3.0f + (1.0f - frac);
}

// Single-argument arctan, RAU in [-1,1].
float rau_atanf(float x, int *err) {
    if (err) *err = 0;
    if (rau_isnanf(x))     { if (err) *err = 1; return NAN; }
    if (!rau_isfinitef(x)) { return copysignf(1.0f, x); }
    if (x == 0.0f)         { return x; }

    float ax = fabsf(x);
    float a;
    if (ax > 1.0f) {
#ifdef __SSE__
        float inv;
        _mm_store_ss(&inv, _mm_rcp_ss(_mm_set_ss(ax)));
        inv = inv * RT_FMAF(-ax, inv, 2.0f);   // one Newton step
#else
        float inv = 1.0f / ax;
#endif
        a = ((float)M_PI_2 - rau_atanf_polyf(inv)) * (float)M_2_PI;
    } else {
        a = rau_atanf_polyf(ax) * (float)M_2_PI;
    }
    return copysignf(a, x);
}
