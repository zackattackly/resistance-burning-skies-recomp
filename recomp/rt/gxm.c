/* SceGxm (the Vita's graphics library) and SceDisplay. The GPU side finishes every scene at once; drawing comes later (draw()).
   Objects the game only holds pointers to have our own layouts; textures and shader programs keep the Vita's (they are in the game's files). */
#include "rt.h"
#include "gxm.h"
void cap_frame(void); void calls_frame(void); u32 gxp_hash(u32 p); GXM gx; static SRW small_lock;

/* Small objects in the game's memory: sizes are rounded to a power of two, freed ones are reused. */
static u32 chunk, chunk_left, freelist[16];
u32 galloc(u32 n) {
    u32 k = 5; while ((1u << k) < n) k++; u32 r; AcquireSRWLockExclusive(&small_lock);
    if (freelist[k]) { r = freelist[k]; freelist[k] = ld_u32(r); }
    else { if (chunk_left < 1u << k) { chunk = gmem(0x40000, 0, 0); chunk_left = 0x40000; } r = chunk; chunk += 1u << k; chunk_left -= 1u << k; }
    ReleaseSRWLockExclusive(&small_lock); memset(G(r), 0, 1u << k); return r;
}
void gfree(u32 a, u32 n) { u32 k = 5; while ((1u << k) < n) k++; AcquireSRWLockExclusive(&small_lock); st_u32(a, freelist[k]); freelist[k] = a; ReleaseSRWLockExclusive(&small_lock); }
#define BAD 0x805B0000u                            /* error base: the exact codes are only compared with 0 by the game */

/* ---- display: frames are shown by a queue thread that calls the game's own callback */
static u32 q_cb, q_size, q_max, q_data, q_rd, q_wr, q_sync[64], q_cur, q_showed, map_s[8], map_a[8]; static SRW q_lock; static CV q_cv; u32 g_frames; static u64 fb_set_at;
#define VBL 16683u                                 /* one refresh of the Vita's screen: 59.94 Hz */
static void wait_vbl(CPU *c, u64 from, u32 n) { u64 t = (from / VBL + n) * VBL, now; SELF->waiting = "vblank"; while ((now = now_us()) < t) Sleep(t - now > 2000 ? 1 : 0); SELF->waiting = 0; }
static void queue_thread(CPU *c) {
    for (;;) {
        AcquireSRWLockExclusive(&q_lock); SELF->waiting = "display queue"; while (q_rd == q_wr) SleepConditionVariableSRW(&q_cv, &q_lock, 0xFFFFFFFF, 0); SELF->waiting = 0; ReleaseSRWLockExclusive(&q_lock);
        q_cur = q_rd; c->r[0] = q_data + q_rd % q_max * q_size; guest_call(c, q_cb);
        AcquireSRWLockExclusive(&q_lock); if (q_showed < q_rd + 1) q_showed = q_rd + 1; ReleaseSRWLockExclusive(&q_lock);
        AcquireSRWLockExclusive(&q_lock); q_rd++; WakeAllConditionVariable(&q_cv); ReleaseSRWLockExclusive(&q_lock);
    }
}
I(sceGxmDisplayQueueAddEntry) {
    cap_frame(); calls_frame(); if (!q_cb) RET(BAD | 1);
    { void r_snap(u32); static int off = -1; if (off < 0) { int have(const char *); off = have("nodispwait.txt") || have("dispwaitold.txt"); }      /* keep the finished picture now, in order with its drawing: its show comes later from the queue thread */
      if (!off) for (u32 i = 0; i < 8; i++) if (map_s[i] == A(1) && A(1)) { r_snap(map_a[i]); break; } } AcquireSRWLockExclusive(&q_lock); SELF->waiting = "display queue full";
    /* Entries go in in the order the threads asked (a ticket each): with the main thread refilling the queue every frame, the loading thread "LoadScr"
       lost every race for a free place and waited for ever (F7, Dec 19: game data stopped loading at 5 min, objects missing). oldqueue.txt = no tickets. */
    static u32 tk_next, tk_serve; static int old = -1; if (old < 0) { int have(const char *); old = have("oldqueue.txt"); } u32 my = tk_next++; u64 w0 = now_us(); int said = 0;
    while (q_wr - q_rd >= q_max || (!old && my != tk_serve)) { SleepConditionVariableSRW(&q_cv, &q_lock, 100, 0); if (!said && now_us() - w0 > 1000000) { said = 1; lg("[queue] %s has waited 1 s to add a picture (ticket %u, serving %u, %u queued of %u)", SELF->name, my, tk_serve, q_wr - q_rd, q_max); } }
    if (!old) tk_serve++; else tk_serve = tk_next;
    SELF->waiting = 0; memcpy(G(q_data + q_wr % q_max * q_size), G(A(2)), q_size); q_sync[q_wr % 64] = A(1); q_wr++; WakeAllConditionVariable(&q_cv); ReleaseSRWLockExclusive(&q_lock); RET(0);
}
I(sceDisplaySetFrameBuf) {
    u32 p = A(0); if (!p) RET(0);
    gx.fb.base = ld_u32(p + 4); gx.fb.pitch = ld_u32(p + 8); gx.fb.format = ld_u32(p + 12); gx.fb.w = ld_u32(p + 16); gx.fb.h = ld_u32(p + 20); fb_set_at = now_us(); r_show(); { u32 s = q_sync[q_cur % 64], i; for (i = 0; i < 8 && map_s[i] && map_s[i] != s; i++); if (i < 8 && s) map_s[i] = s, map_a[i] = gx.fb.base; } AcquireSRWLockExclusive(&q_lock); if (q_showed < q_cur + 1) q_showed = q_cur + 1; WakeAllConditionVariable(&q_cv); ReleaseSRWLockExclusive(&q_lock); u32 n = ++g_frames;
    { int have(const char *); static int on = -1; static u32 ps, pd; if (on < 0) on = have("showlog.txt"); if (on && n < 700) lg("[frame] %u: %u scenes, %u draws, buffer %x", n, gx.scenes - ps, gx.draws - pd, gx.fb.base); ps = gx.scenes; pd = gx.draws; }
    if (n == 1) lg("FIRST FRAME shown: %ux%u, pitch %u, format %x at %x", gx.fb.w, gx.fb.h, gx.fb.pitch, gx.fb.format, gx.fb.base);
    static u64 last; static u32 lastn, ls, ld; if (fb_set_at - last > 5000000) { if (last) lg("%u frames shown, %u per second; %u scenes and %u draws per frame", n, (n - lastn) / 5, (gx.scenes - ls) / (n - lastn), (gx.draws - ld) / (n - lastn)); last = fb_set_at; lastn = n; ls = gx.scenes; ld = gx.draws; }
    RET(0);
}
/* (Dec 27, the friend's 50 Hz screen: walking shook, 10 times a second) The game's callback waits here for the Vita's clock (59.94) and the game thread waits for the screen: at 50 Hz the two drifted
   against each other (steps of 16 16 16 16 33 ms). Where the screen sets the pace (render.c r_paced) this wait only keeps pictures at least 15 ms apart. gridwait.txt = as before. */
volatile int g_on60; extern volatile int r_paced;
I(sceDisplayWaitSetFrameBuf) { static int old = -1; if (old < 0) { int have(const char *); old = have("gridwait.txt"); } static u64 last; if (!old && g_on60 && r_paced) { u64 now; SELF->waiting = "vblank"; while ((now = now_us()) < last + 15000) Sleep(last + 15000 - now > 2000 ? 1 : 0); SELF->waiting = 0; last = now; } else { wait_vbl(c, fb_set_at, 1); last = now_us(); } RET(0); }
volatile u32 g_halves;
int have(const char *); I(sceDisplayWaitSetFrameBufMulti) { { void no_slowmo(void); no_slowmo(); } { void ng_frame(CPU *); ng_frame(c); } { void watch_poll(void); watch_poll(); } { static int sl = -1; static u32 q; extern u32 number(const char *); if (sl < 0) sl = have("timelimit.txt") && have("slowpc.txt") ? (int)number("slowpc.txt") : 0; if (sl) { q = q * 1103515245u + 12345u; u64 e = now_us() + (u64)(q >> 16) % (u32)sl; while (now_us() < e) Sleep(0); } }      /* test aid: slowpc.txt N = up to N us more work in every step */ static int said; if (!said) { said = 1; lg("[vbl] the game waits %u refreshes per picture", A(0)); } static int f60 = -1; static u64 f60t; if (f60 < 0 || now_us() - f60t > 1000000) { f60t = now_us(); int nf = have("fps60.txt"); if (f60 >= 0 && nf != f60) lg("[vbl] 60 fps %s (fps60.txt, read every second)", nf ? "on" : "off"); f60 = nf; } int in_playing(void); static int m60 = -1; if (m60 < 0) m60 = have("fps60menus.txt");
    int on60 = f60 && (m60 || in_playing()); extern volatile u32 g_halves; g_halves += on60 ? 1 : 2;      /* pictures counted in 60ths of a second */      /* 60 only in play: the logos and menus (Flash, 30 pictures a second) left out their top layer every other picture at 60 (flame flashes) */ int r_wait_shown(u32); static int vs = -1; if (vs < 0) vs = !have("fps60timer.txt"); { extern void *volatile g_step_thread; extern volatile u64 g_step_time; static int real = -1; if (real < 0) real = have("fps60realclock.txt");      /* the even clock (kernel.c game_clock) */
      g_on60 = on60; if (!on60) g_step_thread = 0; else if (!real) { g_step_thread = c->host; u64 now = now_us(), t = g_step_time; static int oldc = -1; if (oldc < 0) oldc = have("oldevenclock.txt");
        if (oldc) { if (!t || now > t + 100000 || t > now + 100000) t = now; else { t += 16667; t += ((s64)(now - t)) / 32; } }
        else { u64 goal = now + 8000; if (!t || t + 100000 < goal || t > goal + 100000) t = goal; else { t += 16667; t += ((s64)(goal - t)) / 32; } if (t < now) t = now; }      /* (Dec 20) 8 ms ahead of real time and never behind it: the loading threads read real time, and the level stopped streaming at 60 with this clock up to 100 ms behind */
        g_step_time = t; } }
    if (on60 && vs) { SELF->waiting = "screen"; int ok = r_wait_shown(50000); SELF->waiting = 0; if (ok) RET(0); }      /* fps60timer.txt = the game's own clock */
    wait_vbl(c, fb_set_at, on60 ? 1 : A(0) ? A(0) : 1); RET(0); }

/* ---- start-up */
I(sceGxmInitialize) {
    u32 p = A(0); q_max = ld_u32(p + 4); q_cb = ld_u32(p + 8); q_size = (ld_u32(p + 12) + 15) & ~15u; lg("graphics start: queue of %u, callback %x", q_max, q_cb);
    r_start(); gx.notify = gmem(0x10000, 0, 0); if (q_cb) { q_data = galloc(q_max * q_size); THREAD *t = thread_new("display queue", 0, 64, 0x20000); t->hostfn = queue_thread; thread_run(t, 0, 0); } RET(0);
}
I(sceGxmGetNotificationRegion) { RET(gx.notify); }
I(sceGxmMapMemory) { RET(0); }
I(sceGxmUnmapMemory) { RET(0); }
I(sceGxmMapVertexUsseMemory) { st_u32(A(2), A(0) & 0xFFFFFF); RET(0); }
I(sceGxmMapFragmentUsseMemory) { st_u32(A(2), A(0) & 0xFFFFFF); RET(0); }
I(sceGxmSyncObjectCreate) { st_u32(A(0), galloc(32)); RET(0); }
I(sceGxmCreateContext) { u32 p = A(0), x = galloc(32); gx.vring = ld_u32(p + 16); gx.vsize = ld_u32(p + 20); gx.fring = ld_u32(p + 24); gx.fsize = ld_u32(p + 28); lg("graphics context: vertex ring %x bytes, pixel ring %x bytes", gx.vsize, gx.fsize); st_u32(A(1), x); RET(0); }
I(sceGxmGetRenderTargetMemSize) { st_u32(A(1), 0x40000); RET(0); }
I(sceGxmCreateRenderTarget) { u32 p = A(0), x = galloc(32); memcpy(G(x), G(p), 16); lg("render target %ux%u", ld_u16(p + 4), ld_u16(p + 6)); st_u32(A(1), x); RET(0); }
I(sceGxmDestroyRenderTarget) { gfree(A(0), 32); RET(0); }

/* ---- surfaces (our layout: format, type, width | height << 16, stride in pixels, address, gamma, scale mode) */
I(sceGxmColorSurfaceInit) { u32 s = A(0); st_u32(s, A(1)); st_u32(s + 4, A(2)); st_u32(s + 8, A(5) | A(6) << 16); st_u32(s + 12, A(7)); st_u32(s + 16, A(8)); st_u32(s + 20, 0); st_u32(s + 24, A(3)); RET(0); }
I(sceGxmColorSurfaceGetFormat) { RET(ld_u32(A(0))); }
I(sceGxmColorSurfaceSetGammaMode) { st_u32(A(0) + 20, A(1)); RET(0); }
/* depth: format | type | stride, depth address, stencil address, background depth, flags */
I(sceGxmDepthStencilSurfaceInit) { u32 s = A(0); st_u32(s, A(1) | A(2) | A(3)); st_u32(s + 4, A(4)); st_u32(s + 8, A(5)); st_u32(s + 12, 0x3F800000); st_u32(s + 16, 0x100); RET(0); }
I(sceGxmDepthStencilSurfaceSetBackgroundDepth) { st_u32(A(0) + 12, c->v.w[0]); }
I(sceGxmDepthStencilSurfaceSetForceLoadMode) { u32 s = A(0) + 16; st_u32(s, (ld_u32(s) & ~0x200u) | (A(1) ? 0x200 : 0)); }
I(sceGxmDepthStencilSurfaceSetForceStoreMode) { u32 s = A(0) + 16; st_u32(s, (ld_u32(s) & ~0x400u) | (A(1) ? 0x400 : 0)); }

/* ---- textures: the Vita's four control words */
#define T_SWIZ 0u
#define T_CUBE 0x40000000u
#define T_TILED 0x80000000u
#define T_LIN 0x60000000u
#define T_STRIDED 0xC0000000u
#define T_SWIZARB 0xA0000000u
#define T_CUBEARB 0xE0000000u
static u32 lg2(u32 x) { return x ? 31 - (u32)__builtin_clz(x) : 0; }
static void bits(u32 a, u32 sh, u32 n, u32 v) { u32 m = ((1u << n) - 1) << sh; st_u32(a, (ld_u32(a) & ~m) | (v << sh & m)); }
static void tex_init(CPU *c, u32 type) {
    u32 t = A(0), data = A(1), f = A(2), w = A(3), h = A(4), m = A(5), w0, w1;
    if (type == T_STRIDED) { u32 s = (m >> 2) - 1; w0 = (s & 1) << 9 | (s >> 1 & 3) << 10 | (s >> 3 & 15) << 17 | (s >> 7 & 63) << 21 | s >> 13 << 1; } else w0 = (m - 1 > 15 ? 15 : m - 1) << 17 | 31u << 21;
    w0 |= 2u << 3 | 2u << 6 | f >> 31 << 31; w1 = type == T_SWIZ || type == T_CUBE ? lg2(h) | lg2(w) << 16 : (h - 1) | (w - 1) << 12;
    st_u32(t, w0); st_u32(t + 4, (w1 & 0xFFFFFF) | (f & 0x1F000000) | type); st_u32(t + 8, data & ~3u); st_u32(t + 12, (f >> 12 & 7) << 28 | 1u << 31); RET(0);
}
I(sceGxmTextureInitSwizzled) { tex_init(c, T_SWIZ); }
I(sceGxmTextureInitSwizzledArbitrary) { tex_init(c, T_SWIZARB); }
I(sceGxmTextureInitLinear) { tex_init(c, T_LIN); }
I(sceGxmTextureInitLinearStrided) { tex_init(c, T_STRIDED); }
I(sceGxmTextureInitTiled) { tex_init(c, T_TILED); }
I(sceGxmTextureInitCube) { tex_init(c, T_CUBE); }
I(sceGxmTextureInitCubeArbitrary) { tex_init(c, T_CUBEARB); }
static u32 ttype(u32 t) { return ld_u32(t + 4) & 0xE0000000u; }
I(sceGxmTextureSetUAddrModeSafe) { bits(A(0), 6, 3, A(1)); RET(0); }
I(sceGxmTextureSetVAddrModeSafe) { bits(A(0), 3, 3, A(1)); RET(0); }
I(sceGxmTextureSetMagFilter) { bits(A(0), 12, 2, A(1)); RET(0); }
I(sceGxmTextureSetMinFilter) { if (ttype(A(0)) == T_STRIDED) RET(BAD | 2); bits(A(0), 10, 2, A(1)); RET(0); }
I(sceGxmTextureSetMipFilter) { if (ttype(A(0)) == T_STRIDED) RET(BAD | 2); bits(A(0), 9, 1, A(1) != 0); RET(0); }
I(sceGxmTextureSetGammaMode) { bits(A(0), 27, 2, A(1) >> 27); RET(0); }
I(sceGxmTextureSetPalette) { bits(A(0) + 12, 0, 26, A(1) >> 6); RET(0); }
I(sceGxmTextureGetData) { RET(ld_u32(A(0) + 8) & ~3u); }
I(sceGxmTextureGetFormat) { u32 t = A(0); RET((ld_u32(t + 4) & 0x1F000000) | (ld_u32(t) & 0x80000000u) | (ld_u32(t + 12) >> 28 & 7) << 12); }
I(sceGxmTextureGetMipmapCount) { RET(ttype(A(0)) == T_STRIDED ? 0 : ((ld_u32(A(0)) >> 17 & 15) + 1) & 15); }
u32 tex_w(u32 t) { u32 w = ld_u32(t + 4), y = w & 0xE0000000u; return y == T_SWIZ || y == T_CUBE ? 1u << (w >> 16 & 15) : (w >> 12 & 0xFFF) + 1; }
u32 tex_h(u32 t) { u32 w = ld_u32(t + 4), y = w & 0xE0000000u; return y == T_SWIZ || y == T_CUBE ? 1u << (w & 15) : (w & 0xFFF) + 1; }
I(sceGxmTextureGetWidth) { RET(tex_w(A(0))); }
I(sceGxmTextureGetHeight) { RET(tex_h(A(0))); }

/* ---- shader programs ("GXP" files in the game's data) */
I(sceGxmProgramFindParameterByName) {
    u32 p = A(0), n = ld_u32(p + 0x24), a = p + 0x28 + ld_u32(p + 0x28); if (!p || !A(1)) RET(0);
    for (u32 i = 0; i < n; i++, a += 16) if (streq(STR(a + ld_u32(a)), STR(A(1)))) RET(a);
    RET(0);
}
I(sceGxmProgramGetDefaultUniformBufferSize) { RET(ld_u32(A(0) + 0x64) * 4); }
I(sceGxmProgramParameterGetResourceIndex) { RET(ld_u32(A(0) + 12)); }
static u32 samplers(u32 p) { u32 n = ld_u32(p + 0x24), a = p + 0x28 + ld_u32(p + 0x28), m = 0; for (u32 i = 0; i < n; i++, a += 16) if ((ld_u16(a + 4) & 15) == 2 && ld_u32(a + 12) + 1 > m) m = ld_u32(a + 12) + 1; return m > 16 ? 16 : m; }
I(sceGxmSetUniformDataF) {                                 /* buffer, parameter, first component, components, floats */
    u32 p = A(1), off = A(2), n = A(3), src = A(4), b = ld_u16(p + 4), type = b >> 4 & 15, cc = b >> 8 & 15, arr = ld_u32(p + 8), base = A(0) + ld_u32(p + 12) * 4;
    static const u8 sz[] = { 4, 2, 4, 4, 4, 2, 2, 1, 1 }; u32 z = type < 9 ? sz[type] : 4, step; if (!cc) cc = 1;
    if (cc == 1) step = arr > 1 ? 4 : z; else { u32 al = type < 2 ? 8 : 4; step = arr > 1 ? (cc * z + al - 1) & ~(al - 1) : cc * z; }
    for (u32 i = 0; i < n; i++) {
        u32 k = off + i, d = base + k / cc * step + k % cc * z; float x = ffrom(ld_u32(src + 4 * i));
        switch (type) { case 0: st_u32(d, fbits(x)); break; case 1: st_u16(d, (u16)f2h(x)); break; case 3: st_u32(d, d2u(x)); break; case 4: st_u32(d, (u32)d2s(x)); break; case 5: case 6: st_u16(d, (u16)d2s(x)); break; case 7: case 8: st_u8(d, (u8)d2s(x)); break; default: st_u32(d, fbits(x)); }
    }
    RET(0);
}
I(sceGxmShaderPatcherCreate) { st_u32(A(1), galloc(64)); RET(0); }
I(sceGxmShaderPatcherDestroy) { gfree(A(0), 64); RET(0); }
I(sceGxmShaderPatcherRegisterProgram) { u32 id = galloc(32), p = A(1); st_u32(id, p); { u32 h = gxp_hash(p); s32 k = r_shader(h); st_u32(id + 4, (u32)k); if (k < 0) lg("shader program %08x has no translation", h); } st_u32(A(2), id); __atomic_fetch_add(&gx.programs, 1, 5); if (ld_u32(p) != 0x505847) lg("shader program at %x has a strange start %x", p, ld_u32(p)); RET(0); }
I(sceGxmShaderPatcherUnregisterProgram) { gfree(A(1), 32); RET(0); }
I(sceGxmShaderPatcherGetProgramFromId) { RET(A(0) ? ld_u32(A(0)) : 0); }
I(sceGxmShaderPatcherCreateVertexProgram) {
    u32 at = A(2), na = A(3), st = A(4), ns = A(5), v = galloc(sizeof(VPROG)); VPROG *q = G(v); q->refs = 1; q->program = ld_u32(A(1)); q->nattr = na > 16 ? 16 : na; q->nstream = ns > 16 ? 16 : ns; q->samplers = samplers(q->program);
    q->shader = (s32)ld_u32(A(1) + 4); if (at) memcpy(q->attr, G(at), q->nattr * 8); if (st) memcpy(q->stream, G(st), q->nstream * 4); st_u32(A(6), v); RET(0);
}
I(sceGxmShaderPatcherCreateFragmentProgram) { u32 v = galloc(sizeof(FPROG)); FPROG *q = G(v); q->refs = 1; q->program = ld_u32(A(1)); q->outfmt = A(2); q->msaa = A(3); q->blended = A(4) != 0; q->blend = A(4) ? ld_u32(A(4)) : 0; q->vprog = A(5); q->samplers = samplers(q->program); q->shader = (s32)ld_u32(A(1) + 4); st_u32(A(6), v); RET(0); }
I(sceGxmShaderPatcherReleaseVertexProgram) { gfree(A(1), sizeof(VPROG)); RET(0); }
I(sceGxmShaderPatcherReleaseFragmentProgram) { gfree(A(1), sizeof(FPROG)); RET(0); }

/* ---- state prepared in advance: {program, extra memory, texture count}; the extra memory holds the textures, then the uniform buffer */
I(sceGxmGetPrecomputedVertexStateSize) { RET(((VPROG *)G(A(0)))->samplers * 16 + 16); }
I(sceGxmGetPrecomputedFragmentStateSize) { RET(((FPROG *)G(A(0)))->samplers * 16 + 16); }
I(sceGxmGetPrecomputedDrawSize) { RET(64); }
static void pre(CPU *c, u32 ns) { u32 s = A(0); st_u32(s, A(1)); st_u32(s + 4, A(2)); st_u32(s + 8, ns); st_u32(A(2) + ns * 16, 0); RET(0); }
I(sceGxmPrecomputedVertexStateInit) { pre(c, ((VPROG *)G(A(1)))->samplers); }
I(sceGxmPrecomputedFragmentStateInit) { pre(c, ((FPROG *)G(A(1)))->samplers); }
static void pre_ub(CPU *c) { u32 s = A(0); st_u32(ld_u32(s + 4) + ld_u32(s + 8) * 16, A(1)); RET(0); }
I(sceGxmPrecomputedVertexStateSetDefaultUniformBuffer) { pre_ub(c); }
I(sceGxmPrecomputedFragmentStateSetDefaultUniformBuffer) { pre_ub(c); }
I(sceGxmPrecomputedFragmentStateSetTexture) { u32 s = A(0); if (A(1) < ld_u32(s + 8)) memcpy(G(ld_u32(s + 4) + A(1) * 16), G(A(2)), 16); RET(0); }
/* a prepared draw: program, stream memory, primitive, index format, indices, count */
I(sceGxmPrecomputedDrawInit) { u32 s = A(0); st_u32(s, A(1)); st_u32(s + 4, A(2)); RET(0); }
I(sceGxmPrecomputedDrawSetParams) { u32 s = A(0); st_u32(s + 8, A(1)); st_u32(s + 12, A(2)); st_u32(s + 16, A(3)); st_u32(s + 20, A(4)); RET(0); }
I(sceGxmPrecomputedDrawSetVertexStream) { if (A(1) < 16) st_u32(ld_u32(A(0) + 4) + 4 * A(1), A(2)); RET(0); }

/* ---- drawing state */
#define SET1(n, f) I(n) { gx.s.f = A(1); RET(0); }
SET1(sceGxmSetCullMode, cull) SET1(sceGxmSetTwoSidedEnable, twosided) SET1(sceGxmSetFrontDepthFunc, f.dfunc) SET1(sceGxmSetBackDepthFunc, b.dfunc) SET1(sceGxmSetFrontDepthWriteEnable, f.dwrite) SET1(sceGxmSetBackDepthWriteEnable, b.dwrite)
SET1(sceGxmSetFrontFragmentProgramEnable, f.fpoff) SET1(sceGxmSetBackFragmentProgramEnable, b.fpoff) SET1(sceGxmSetFrontPolygonMode, f.poly) SET1(sceGxmSetBackPolygonMode, b.poly) SET1(sceGxmSetFrontStencilRef, f.sref) SET1(sceGxmSetBackStencilRef, b.sref)
SET1(sceGxmSetFrontVisibilityTestEnable, vistest) SET1(sceGxmSetViewportEnable, vpoff) SET1(sceGxmSetVertexProgram, vprog) SET1(sceGxmSetFragmentProgram, fprog)
static void stencil(CPU *c, SIDE *s) { s->sfunc = A(1); s->sfail = A(2); s->zfail = A(3); s->pass = A(4); s->cmask = A(5); s->wmask = A(6); RET(0); }
I(sceGxmSetFrontStencilFunc) { stencil(c, &gx.s.f); }
I(sceGxmSetBackStencilFunc) { stencil(c, &gx.s.b); }
I(sceGxmSetFrontDepthBias) { gx.s.f.bias = (s32)A(1); gx.s.f.units = (s32)A(2); RET(0); }
I(sceGxmSetViewport) { for (int i = 0; i < 6; i++) gx.s.vp[i] = c->v.f[i]; RET(0); }
I(sceGxmSetRegionClip) { gx.s.clip = A(1); for (int i = 0; i < 4; i++) gx.s.rect[i] = A(2 + i); RET(0); }
I(sceGxmSetVertexStream) { if (A(1) < 16) gx.s.stream[A(1)] = A(2); RET(0); }
I(sceGxmSetFragmentTexture) { if (A(1) < 16) memcpy(gx.s.tex[A(1)], G(A(2)), 16); RET(0); }
I(sceGxmSetPrecomputedVertexState) { gx.s.pvert = A(1); RET(0); }
I(sceGxmSetPrecomputedFragmentState) { gx.s.pfrag = A(1); RET(0); }
static u32 ring(u32 base, u32 size, u32 *pos, u32 n) { n = (n + 15) & ~15u; if (*pos + n > size) *pos = 0; u32 r = base + *pos; *pos += n; return r; }
I(sceGxmReserveVertexDefaultUniformBuffer) { u32 p = gx.s.vprog ? ((VPROG *)G(gx.s.vprog))->program : 0; if (!p) RET(BAD | 3); gx.s.vub = ring(gx.vring, gx.vsize, &gx.vpos, ld_u32(p + 0x64) * 4); st_u32(A(1), gx.s.vub); RET(0); }
I(sceGxmReserveFragmentDefaultUniformBuffer) { u32 p = gx.s.fprog ? ((FPROG *)G(gx.s.fprog))->program : 0; if (!p) RET(BAD | 3); gx.s.fub = ring(gx.fring, gx.fsize, &gx.fpos, ld_u32(p + 0x64) * 4); st_u32(A(1), gx.s.fub); RET(0); }

/* ---- test aid: capture.txt holds a frame number; that frame's scenes and draws go to the log, its shader programs to shaders\\ */
int g_cap; static u32 cap_at;
u32 gxp_hash(u32 p) { u32 h = 2166136261u, n = ld_u32(p + 8); for (u32 i = 0; i < n; i++) h = (h ^ ld_u8(p + i)) * 16777619u; return h; }
static void dump_gxp(u32 p) { char b[360]; u32 h = gxp_hash(p), n = 0; extern int fmtv(char *, int, const char *, ...); fmtv(b, 360, "%sshaders", g_root); CreateDirectoryA(b, 0); fmtv(b, 360, "%sshaders\\%08x.gxp", g_root, h); HANDLE f = CreateFileA(b, 0x40000000u, 0, 0, 2, 0, 0); WriteFile(f, G(p), ld_u32(p + 8), &n, 0); CloseHandle(f); }
void cap_frame(void) {
    if (!cap_at) { char b[360], t[16] = { 0 }; u32 n; scopy(b, g_root, 300); scopy(b + slen(b), "capture.txt", 20); HANDLE f = CreateFileA(b, 0x80000000u, 3, 0, 3, 0, 0); cap_at = 0xFFFFFFFF; if (f != (HANDLE)-1) { ReadFile(f, t, 15, &n, 0); CloseHandle(f); cap_at = 0; for (char *q = t; *q >= '0' && *q <= '9'; q++) cap_at = cap_at * 10 + *q - '0'; } }
    static u32 fr; g_cap = ++fr == cap_at; { extern volatile u8 r_keys[256]; static int was; int k = r_keys[0x78] != 0; if (k && !was) g_cap = 1; was = k; }      /* F9: capture this frame */ { extern volatile int g_cap_req; if (g_cap_req) { g_cap_req = 0; g_cap = 1; } }
    if (g_cap) lg("---- captured frame %u", fr);
}
static void cap_draw(u32 prim, u32 ifmt, u32 idx, u32 count, u32 streams) {
    u32 vp = gx.s.vprog, fp = gx.s.fprog, pv = gx.s.pvert, pf = gx.s.pfrag; if (pv) vp = ld_u32(pv); if (pf) fp = ld_u32(pf); VPROG *v = G(vp); FPROG *f = G(fp);
    lg(" draw prim %x index %x %x count %u vs %08x fs %08x blend %x %08x outfmt %x ub %x %x pre %x %x cull %x depth %x %x clip %x %u %u %u %u", prim, ifmt, idx, count, gxp_hash(v->program), gxp_hash(f->program), f->blended, f->blend, f->outfmt, gx.s.vub, gx.s.fub, pv, pf, gx.s.cull, gx.s.f.dfunc, gx.s.f.dwrite, gx.s.clip, gx.s.rect[0], gx.s.rect[1], gx.s.rect[2], gx.s.rect[3]);
    lg("   viewport off %x %f %f %f %f %f %f  front fp %x stencil %x", gx.s.vpoff, gx.s.vp[0], gx.s.vp[1], gx.s.vp[2], gx.s.vp[3], gx.s.vp[4], gx.s.vp[5], gx.s.f.fpoff, gx.s.f.sfunc);
    for (u32 i = 0; i < v->nattr; i++) lg("   attr stream %u offset %u format %u x%u reg %u stride %u source %u", v->attr[i].stream, v->attr[i].offset, v->attr[i].format, v->attr[i].count, v->attr[i].reg, v->stream[v->attr[i].stream].stride, v->stream[v->attr[i].stream].source);
    for (u32 i = 0; i < f->samplers; i++) { u32 t[4]; if (pf) memcpy(t, G(ld_u32(pf + 4) + i * 16), 16); else memcpy(t, gx.s.tex[i], 16); lg("   tex %u: %08x %08x %08x %08x", i, t[0], t[1], t[2], t[3]); }
    if (count <= 4) { float z[4]; for (u32 i = 0; i < 12; i++) { u32 q = gx.s.fub + i * 16; if (gx.s.fub && gmem_ok(q, 16)) { memcpy(z, G(q), 16); lg("   fs uniform %u: %f %f %f %f", i, z[0], z[1], z[2], z[3]); } }
        for (u32 i = 0; i < count; i++) { u32 k = ifmt ? ld_u32(idx + 4 * i) : ld_u16(idx + 2 * i), q = gx.s.stream[0] + k * v->stream[0].stride; memcpy(z, G(q), 16); float w[2]; memcpy(w, G(q + 16), 8); lg("   vertex %u: %f %f %f %f | %f %f", k, z[0], z[1], z[2], z[3], w[0], w[1]); } }
    dump_gxp(v->program); dump_gxp(f->program);
}
/* ---- scenes */
static void note(u32 n) { if (n && ld_u32(n)) st_u32(ld_u32(n), ld_u32(n + 4)); }
/* A scene may not draw into a buffer the display queue has not shown yet (the Vita holds it with the scene's fragment sync object, A(5), the display
   entry's new-buffer sync). Without the wait, at 60 the game began the next picture in a buffer whose show was still queued, and the window showed it
   half drawn: world without HUD (the whole HUD blinked out). Waiting made the steps uneven (standing vibration), so instead the finished picture is
   copied (render.c r_snap) and the queued show uses the copy; dispwaitold.txt = wait. Log "[dispwait]". nodispwait.txt = off. */
void r_snap(u32);
static void disp_wait(CPU *c, u32 s, u32 cs) {
    static int off = -1; if (off < 0) { int have(const char *); off = have("nodispwait.txt"); } if (off || !s) return;
    static int wait = -1; if (wait < 0) { int have(const char *); wait = have("dispwaitold.txt"); }
    if (!wait) return;      /* the picture is kept at sceGxmDisplayQueueAddEntry instead */
    static u32 nl; u64 t0 = 0; AcquireSRWLockExclusive(&q_lock);
    for (;;) { int busy = 0; for (u32 i = q_showed > q_rd ? q_showed : q_rd; i != q_wr; i++) busy |= q_sync[i % 64] == s; if (!busy) break; if (!t0) t0 = now_us(); else if (now_us() - t0 > 100000) break;
        SELF->waiting = "buffer still to be shown"; SleepConditionVariableSRW(&q_cv, &q_lock, 5, 0); SELF->waiting = 0; }
    ReleaseSRWLockExclusive(&q_lock); if (t0 && nl < 40) { nl++; lg("[dispwait] the next picture waited %u us for its buffer to be shown", (u32)(now_us() - t0)); }
}
I(sceGxmBeginScene) { disp_wait(c, A(5), A(6)); u32 cs = A(6), ds = A(7); gx.target = A(2); if (cs) memcpy(gx.color, G(cs), 32); else memset(gx.color, 0, 32); if (ds) memcpy(gx.depth, G(ds), 20); else memset(gx.depth, 0, 20); gx.inscene = 1; gx.scenes++; r_begin(); if (g_cap) lg("scene: target %ux%u colour format %x type %x %ux%u stride %u at %x gamma %x scale %x, depth %x at %x stencil %x clear %x flags %x", ld_u16(gx.target + 4), ld_u16(gx.target + 6), gx.color[0], gx.color[1], gx.color[2] & 0xFFFF, gx.color[2] >> 16, gx.color[3], gx.color[4], gx.color[5], gx.color[6], gx.depth[0], gx.depth[1], gx.depth[2], gx.depth[3], gx.depth[4]); RET(0); }
I(sceGxmEndScene) { gx.inscene = 0; r_end(); note(A(1)); note(A(2)); RET(0); }
I(sceGxmMidSceneFlush) { note(A(3)); RET(0); }
/* copies by the graphics chip (a block of pixels from one picture to another), done at once */
static u32 tr_at(u32 type, u32 base, s32 stride, u32 by, u32 x, u32 y) {
    if (type == 0x00400000u) return base + ((y / 32 * ((u32)stride / by / 32) + x / 32) * 1024 + (y % 32) * 32 + x % 32) * by;
    if (type == 0x00800000u) { u32 m = 0; for (u32 b = 0; b < 12; b++) m |= (y >> b & 1) << 2 * b | (x >> b & 1) << (2 * b + 1); return base + m * by; }
    return base + (u32)((s32)y * stride) + x * by;
}
I(sceGxmTransferCopy) {
    static const u8 size[32] = { 1, 2, 2, 2, 2, 3, 4, 2, 2, 2, 2, 0, 0, 4, 0, 2, 0, 4, 8, 16 };
    u32 w = A(0), h = A(1), key = A(2), mask = A(3), mode = A(4), sf = A(5), st = A(6), s = A(7), sx = A(8), sy = A(9), df = A(11), dt = A(12), d = A(13), dx = A(14), dy = A(15), nt = A(19); s32 ss = (s32)A(10), ds = (s32)A(16); u32 by = size[sf >> 16 & 31];
    if (!by || df != sf) { static int said; if (said < 5) said++, lg("transfer copy %08x -> %08x is not handled", sf, df); }
    else if (w && h && gmem_ok(s, 1) && gmem_ok(d, 1)) for (u32 y = 0; y < h; y++) {
        if (!st && !dt && !mode) { memmove(G(tr_at(0, d, ds, by, dx, dy + y)), G(tr_at(0, s, ss, by, sx, sy + y)), w * by); continue; }
        for (u32 x = 0; x < w; x++) { const u8 *p = G(tr_at(st, s, ss, by, sx + x, sy + y)); if (mode) { u32 v = 0; memcpy(&v, p, by < 4 ? by : 4); int hit = (v & mask) == key; if (hit != (mode == 1)) continue; } memcpy(G(tr_at(dt, d, ds, by, dx + x, dy + y)), p, by); }
    }
    if (nt) st_u32(ld_u32(nt), ld_u32(nt + 4)); RET(0);
}
I(sceGxmNotificationWait) { u32 n = A(0); u64 t = now_us(); while (ld_u32(ld_u32(n)) != ld_u32(n + 4)) { Sleep(1); if (now_us() - t > 2000000) { lg("graphics notification %x never came", ld_u32(n)); st_u32(ld_u32(n), ld_u32(n + 4)); } } RET(0); }
I(sceGxmFinish) { RET(0); }
I(sceGxmPadHeartbeat) { RET(0); }
/* The orange tint while a second fire aims: the last colour pass (fragment program dc39c163, 48 bytes of half-float settings: a colour matrix and
   its tone values) gets other settings from the game during the aim. Then the settings it had just before the aim are put in. keeptint.txt = the game's. */
static float half_abs(u16 h) { u32 e = h >> 10 & 31, m = h & 1023, u; float f; if (e == 31) return 0; if (!e) return m / 16777216.0f; u = (e + 112) << 23 | m << 13; memcpy(&f, &u, 4); return f; }
static void tint_fix(void) {
    static u32 lastfp, istint; static u8 saved[48]; static int have_saved, keep = -1; extern volatile int g_aim_snd;
    if (keep < 0) { char b[400]; extern char g_root[]; int n = 0; while (g_root[n]) { b[n] = g_root[n]; n++; } memcpy(b + n, "keeptint.txt", 13); keep = GetFileAttributesA(b) != 0xFFFFFFFF; } if (keep) return;
    u32 fp = gx.s.fprog, pf = gx.s.pfrag; if (pf) fp = ld_u32(pf); if (!fp) return;
    if (fp != lastfp) { lastfp = fp; istint = gxp_hash(((FPROG *)G(fp))->program) == 0xdc39c163; }
    if (!istint || !gx.s.fub || !gmem_ok(gx.s.fub, 48)) return;
    /* after the aim the game fades its tint out: the usual settings stay in until the game's are back to them (at most 4 s) */
    static u64 off_at; static int was; u64 tn = now_us(); if (!g_aim_snd && was) off_at = tn; was = g_aim_snd;
    if (!g_aim_snd && (!have_saved || !off_at || tn - off_at > 4000000 || !memcmp(saved, G(gx.s.fub), 48))) { off_at = 0; memcpy(saved, G(gx.s.fub), 48); have_saved = 1; return; }
    /* settings kept from a fade out of or into black (their sum is near 0; usual ones 4.5 and up) are not put in (Dec 23). Not a comparison with the game's: the aim's own are far larger */
    { float a = 0, b = 0; for (int i = 0; i < 24; i++) a += half_abs(((u16 *)saved)[i]), b += half_abs(((u16 *)G(gx.s.fub))[i]); static int n; if (n < 6 && have_saved && memcmp(saved, G(gx.s.fub), 48)) n++, lg("[tint] kept settings %.3f, the game's %.3f", a, b); int old_aimsnd(void); if (!old_aimsnd() && a < 1.5f && b > a) { have_saved = 0; return; } }
    if (have_saved && memcmp(saved, G(gx.s.fub), 48)) { static int n; if (n < 3) n++, lg("[tint] the aim's colour settings replaced by the usual ones"); memcpy(G(gx.s.fub), saved, 48); }
}
static void draw(CPU *c, u32 prim, u32 ifmt, u32 idx, u32 count, u32 streams) { gx.draws++; tint_fix(); r_draw(prim, ifmt, idx, count, streams); if (g_cap) cap_draw(prim, ifmt, idx, count, streams); }
I(sceGxmDraw) { draw(c, A(1), A(2), A(3), A(4), 0); RET(0); }
I(sceGxmDrawPrecomputed) { u32 d = A(1); draw(c, ld_u32(d + 8), ld_u32(d + 12), ld_u32(d + 16), ld_u32(d + 20), ld_u32(d + 4)); RET(0); }
