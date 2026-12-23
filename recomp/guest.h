/* Support code for the translated game: registers, memory, and the few operations C has no direct form for. */
#pragma once
#include <immintrin.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef signed char s8; typedef short s16; typedef int s32; typedef long long s64;

/* The game's 32-bit addresses live in a 4 GB block at this fixed host address. */
#define GBASE 0x100000000ULL
#define G(a) ((void *)(GBASE + (u32)(a)))

typedef struct CPU {
    u32 r[16];
    union { float f[64]; double d[32]; u32 w[64]; s32 i[64]; u64 q[32]; u16 h[128]; s16 sh[128]; u8 b[256]; } v;
    u32 tls, exaddr; u64 exval;
    void *host;
} CPU;
typedef void (*GFN)(CPU *);
#define GFUNC(x) void x(CPU *__restrict c)

void call_ind(CPU *c, u32 target);                 /* call through a pointer */
void trap(CPU *c, u32 addr, const char *why);      /* code that must never run */

#define SI static inline __attribute__((always_inline))
#define DEFMEM(n, t) typedef t __attribute__((aligned(1), may_alias)) m_##n; \
    SI t ld_##n(u32 a) { return *(volatile m_##n *)G(a); } SI void st_##n(u32 a, t x) { *(volatile m_##n *)G(a) = x; }
#undef DEFMEM
#ifdef GWATCH      /* build.ps1 -Watch: every store checks one watched range (watch.txt), each hit is logged with the writing function */
extern volatile u32 g_wlo, g_wlen; void watch_hit(u32 a, u64 x, int n, u32 lr, u32 sp);
#define WCHK(a, x, n) do { } while (0)
#define WST(n, t) SI void st_w_##n(CPU *c, u32 a, t x) { if (__builtin_expect(a - g_wlo < g_wlen, 0)) watch_hit(a, (u64)x, sizeof(t), c->r[14], c->r[13]); *(t __attribute__((aligned(1), may_alias)) *)G(a) = x; }
#else
#define WCHK(a, x, n) do { } while (0)
#endif
#define DEFMEM(n, t) typedef t __attribute__((aligned(1), may_alias)) m_##n; \
    SI t ld_##n(u32 a) { return *(m_##n *)G(a); } SI void st_##n(u32 a, t x) { WCHK(a, x, sizeof(t)); *(m_##n *)G(a) = x; }
DEFMEM(u8, u8) DEFMEM(s8, s8) DEFMEM(u16, u16) DEFMEM(s16, s16) DEFMEM(u32, u32) DEFMEM(u64, u64)
#ifdef GWATCH      /* gen code always has c: each store passes the guest return address (c->r[14], set by the caller before the call) and stack */
WST(u8, u8) WST(s8, s8) WST(u16, u16) WST(s16, s16) WST(u32, u32) WST(u64, u64)
#define st_u8(a, x) st_w_u8(c, a, x)
#define st_s8(a, x) st_w_s8(c, a, x)
#define st_u16(a, x) st_w_u16(c, a, x)
#define st_s16(a, x) st_w_s16(c, a, x)
#define st_u32(a, x) st_w_u32(c, a, x)
#define st_u64(a, x) st_w_u64(c, a, x)
#endif

SI u32 LSL(u32 x, u32 n) { n &= 255; return n < 32 ? x << n : 0; }
SI u32 LSR(u32 x, u32 n) { n &= 255; return n < 32 ? x >> n : 0; }
SI u32 ASR(u32 x, u32 n) { n &= 255; return (u32)((s32)x >> (n < 32 ? n : 31)); }
SI u32 ROR(u32 x, u32 n) { n &= 31; return n ? x >> n | x << (32 - n) : x; }
SI u32 LSLC(u32 x, u32 n, u32 c) { n &= 255; return !n ? c : n <= 32 ? (u32)((u64)x << n >> 32) & 1 : 0; }
SI u32 LSRC(u32 x, u32 n, u32 c) { n &= 255; return !n ? c : n <= 32 ? (u32)((u64)x >> (n - 1)) & 1 : 0; }
SI u32 ASRC(u32 x, u32 n, u32 c) { n &= 255; return !n ? c : (u32)((s32)x >> (n <= 32 ? n - 1 : 31)) & 1; }
SI u32 RORC(u32 x, u32 n, u32 c) { n &= 255; return !n ? c : ROR(x, n) >> 31; }

#define NZ(x) (fN = (x) >> 31, fZ = (x) == 0)
#define ADDS(d, a, b) do { u32 _a = (a), _b = (b), _r = _a + _b; NZ(_r); fC = _r < _a; fV = ((_a ^ _r) & (_b ^ _r)) >> 31; d = _r; } while (0)
#define SUBS(d, a, b) do { u32 _a = (a), _b = (b), _r = _a - _b; NZ(_r); fC = _a >= _b; fV = ((_a ^ _b) & (_a ^ _r)) >> 31; d = _r; } while (0)
#define ADCS(d, a, b) do { u32 _a = (a), _b = (b); u64 _t = (u64)_a + _b + fC; u32 _r = (u32)_t; NZ(_r); fC = (u32)(_t >> 32); fV = ((_a ^ _r) & (_b ^ _r)) >> 31; d = _r; } while (0)
#define CMPF(a, b) do { __typeof__(a) _a = (a), _b = (b); if (_a == _b) { pN = 0; pZ = 1; pC = 1; pV = 0; } else if (_a < _b) { pN = 1; pZ = 0; pC = 0; pV = 0; } \
    else if (_a > _b) { pN = 0; pZ = 0; pC = 1; pV = 0; } else { pN = 0; pZ = 0; pC = 1; pV = 1; } } while (0)

typedef union { u32 u; s32 i; float f; } U32; typedef union { u64 u; double d; u32 w[2]; float f[2]; } U64;
SI float ffrom(u32 x) { U32 t; t.u = x; return t.f; } SI u32 fbits(float x) { U32 t; t.f = x; return t.u; }
SI float fneg(float x) { return ffrom(fbits(x) ^ 0x80000000u); } SI float fabs_(float x) { return ffrom(fbits(x) & 0x7FFFFFFFu); }
SI double dneg(double x) { U64 t; t.d = x; t.u ^= 1ULL << 63; return t.d; } SI double dabs(double x) { U64 t; t.d = x; t.u &= ~0ULL >> 1; return t.d; }
SI s32 d2s(double x) { return x != x ? 0 : x >= 2147483647.0 ? 2147483647 : x <= -2147483648.0 ? (s32)0x80000000 : (s32)x; }
SI u32 d2u(double x) { return x != x || x <= 0 ? 0 : x >= 4294967295.0 ? 0xFFFFFFFFu : (u32)(s64)x; }
SI float fsqrt(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
SI double dsqrt(double x) { __m128d t = _mm_set_sd(x); return _mm_cvtsd_f64(_mm_sqrt_sd(t, t)); }
SI float fmax_(float a, float b) { return a != a || b != b ? ffrom(0x7FC00000) : a > b ? a : b > a ? b : ffrom(fbits(a) & fbits(b)); }
SI float fmin_(float a, float b) { return a != a || b != b ? ffrom(0x7FC00000) : a < b ? a : b < a ? b : ffrom(fbits(a) | fbits(b)); }
SI u32 f2h(float x) { return (u32)_mm_extract_epi16(_mm_cvtps_ph(_mm_set_ss(x), 0), 0); }
SI float h2f(u32 h) { return _mm_cvtss_f32(_mm_cvtph_ps(_mm_cvtsi32_si128((int)(h & 0xFFFF)))); }
SI u32 vshlu(u32 x, u32 n) { s32 k = (s8)n; return k >= 32 || k <= -32 ? 0 : k >= 0 ? x << k : x >> -k; }

/* The ARM reciprocal estimates are defined bit for bit in the architecture manual. */
static inline float vrecpe(float x) {
    u32 u = fbits(x), s = u & 0x80000000u, e = u >> 23 & 255, m = u & 0x7FFFFF;
    if (e == 255) return m ? ffrom(0x7FC00000) : ffrom(s);
    if (!e) return ffrom(s | 0x7F800000);
    if (e >= 253) return ffrom(s);
    u32 q = 256 + (m >> 15);                             /* a * 512 for a in 0.5..1 */
    u32 t = (u32)(256.0 * (1.0 / ((q + 0.5) / 512.0)) + 0.5);
    return ffrom(s | (253 - e) << 23 | (t & 255) << 15);
}
static inline float vrsqrte(float x) {
    u32 u = fbits(x), s = u & 0x80000000u, e = u >> 23 & 255, m = u & 0x7FFFFF;
    if (e == 255 && m) return ffrom(0x7FC00000);
    if (!e) return ffrom(s | 0x7F800000);
    if (s) return ffrom(0x7FC00000);
    if (e == 255) return 0;
    double r = e & 1 ? (128 + (m >> 16) + 0.5) / 512.0 : (128 + (m >> 16) + 0.5) / 256.0;
    u32 t = (u32)(256.0 / dsqrt(r) + 0.5);
    return ffrom((380 - e) / 2 << 23 | (t & 255) << 15);
}
SI float vrecps(float a, float b) { return (fabs_(a) == ffrom(0x7F800000) && b == 0) || (fabs_(b) == ffrom(0x7F800000) && a == 0) ? 2.0f : 2.0f - a * b; }
SI float vrsqrts(float a, float b) { return (fabs_(a) == ffrom(0x7F800000) && b == 0) || (fabs_(b) == ffrom(0x7F800000) && a == 0) ? 1.5f : (3.0f - a * b) * 0.5f; }

SI u32 strex(CPU *c, u32 a, u32 x) {
    if (c->exaddr != a) return 1;
    c->exaddr = 0; u32 want = (u32)c->exval;
    return !__atomic_compare_exchange_n((u32 *)G(a), &want, x, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}
SI u32 strexd(CPU *c, u32 a, u64 x) {
    if (c->exaddr != a) return 1;
    c->exaddr = 0; u64 want = c->exval;
    return !__atomic_compare_exchange_n((u64 *)G(a), &want, x, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}
