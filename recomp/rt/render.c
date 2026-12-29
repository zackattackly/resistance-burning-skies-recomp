/* The picture: a window and OpenGL. The game's threads put draws in a queue (r_*, called by gxm.c); one thread here owns OpenGL and works through it.
   Vertices, indices and uniforms are copied into mapped buffers at the call, because the game reuses its memory at once.
   Surfaces the game draws to live only on the graphics card, found again by their address when the game uses them as textures.
   Shaders: shaders.bin, made by tools\gxp2glsl.py, looked up by the hash of the original program. */
#include "rt.h"
#include "gxm.h"
#define WU(r) __declspec(dllimport) r __stdcall
#define WG(r) __declspec(dllimport) r __stdcall
#define WO(r) __declspec(dllimport) r __stdcall
typedef struct { u32 style; s64 (__stdcall *proc)(HANDLE, u32, u64, s64); s32 cls, wnd; HANDLE inst, icon, cursor, brush; const char *menu, *name; } WNDCLASS_;
typedef struct { HANDLE wnd; u32 msg; u64 wp; s64 lp; u32 time; s32 x, y; } MSG_;
typedef struct { u16 size, ver; u32 flags; u8 type, bits, x[14], depth, stencil, aux, layer, pad; u32 m[3]; } PFD_;
WU(u16) RegisterClassA(const WNDCLASS_ *); WU(HANDLE) CreateWindowExA(u32, const char *, const char *, u32, s32, s32, s32, s32, HANDLE, HANDLE, HANDLE, void *); WU(s64) DefWindowProcA(HANDLE, u32, u64, s64);
WU(int) PeekMessageA(MSG_ *, HANDLE, u32, u32, u32); WU(s64) DispatchMessageA(const MSG_ *); WU(int) ShowWindow(HANDLE, int); WU(HANDLE) FindWindowA(const char *, const char *); WU(int) SetForegroundWindow(HANDLE); WU(int) IsIconic(HANDLE); WU(HANDLE) GetDC(HANDLE); WU(int) GetClientRect(HANDLE, s32 *); WU(int) AdjustWindowRect(s32 *, u32, int);
WG(int) GetDeviceCaps(HANDLE, int); WU(HANDLE) LoadCursorA(HANDLE, const char *); WU(HANDLE) LoadIconA(HANDLE, const char *); WU(int) SetProcessDPIAware(void); WU(int) GetSystemMetrics(int); WU(int) RegisterRawInputDevices(const void *, u32, u32); WU(u32) GetRawInputData(void *, u32, void *, u32 *, u32); WU(int) ClipCursor(const s32 *); WU(HANDLE) SetCursor(HANDLE); WU(HANDLE) GetForegroundWindow(void); WU(int) ClientToScreen(HANDLE, s32 *); WU(int) SetCursorPos(int, int);
WG(int) ChoosePixelFormat(HANDLE, const PFD_ *); WG(int) SetPixelFormat(HANDLE, int, const PFD_ *); WG(int) SwapBuffers(HANDLE);
WO(HANDLE) wglCreateContext(HANDLE); WO(int) wglMakeCurrent(HANDLE, HANDLE); WO(void *) wglGetProcAddress(const char *);
WO(const char *) glGetString(u32); WO(u32) glGetError(void); WO(u8) glIsEnabled(u32); WO(void) glEnable(u32); WO(void) glDisable(u32); WO(void) glDepthFunc(u32); WO(void) glDepthMask(u8); WO(void) glColorMask(u8, u8, u8, u8); WO(void) glCullFace(u32); WO(void) glFrontFace(u32);
WO(void) glPolygonOffset(float, float); WO(void) glStencilMask(u32); WO(void) glPixelStorei(u32, s32); WO(void) glBindTexture(u32, u32); WO(void) glDeleteTextures(s32, const u32 *); WO(void) glDrawArrays(u32, s32, s32); WO(void) glFlush(void); WO(void) glViewport(s32, s32, s32, s32); WO(void) glScissor(s32, s32, s32, s32); WO(void) glReadPixels(s32, s32, s32, s32, u32, u32, void *); WO(void) glGetIntegerv(u32, s32 *);
WU(s64) SetWindowLongPtrA(HANDLE, int, s64); WU(s64) GetWindowLongPtrA(HANDLE, int); WU(int) SetWindowPos(HANDLE, HANDLE, int, int, int, int, u32); WU(int) GetWindowRect(HANDLE, s32 *); WU(HANDLE) MonitorFromWindow(HANDLE, u32); WU(int) GetMonitorInfoA(HANDLE, void *); WG(HANDLE) CreateBitmap(int, int, u32, u32, const void *); WU(int) ReleaseDC(HANDLE, HANDLE); WU(HANDLE) CreateIconIndirect(void *); WG(HANDLE) CreateCompatibleDC(HANDLE); WG(HANDLE) CreateDIBSection(HANDLE, const void *, u32, void **, HANDLE, u32); WG(HANDLE) SelectObject(HANDLE, HANDLE); WG(int) GdiFlush(void);
WG(HANDLE) CreateFontA(s32, s32, s32, s32, s32, u32, u32, u32, u32, u32, u32, u32, u32, const char *); WG(u32) SetTextColor(HANDLE, u32); WG(int) SetBkMode(HANDLE, int); WG(int) TextOutA(HANDLE, s32, s32, const char *, s32);
#define GLF(X) \
 X(void, glCreateQueries, (u32, s32, u32 *)) X(void, glBeginQuery, (u32, u32)) X(void, glEndQuery, (u32)) X(void, glGetQueryObjectui64v, (u32, u32, u64 *)) X(void, glGetQueryObjectiv, (u32, u32, s32 *)) \
 X(void, glClipControl, (u32, u32)) X(void, glGenBuffers, (s32, u32 *)) X(void, glBindBuffer, (u32, u32)) X(void, glBufferStorage, (u32, s64, const void *, u32)) X(void *, glMapBufferRange, (u32, s64, s64, u32)) \
 X(void *, glFenceSync, (u32, u32)) X(u32, glClientWaitSync, (void *, u32, u64)) X(void, glDeleteSync, (void *)) X(void, glBindBufferRange, (u32, u32, u32, s64, s64)) \
 X(void, glGenVertexArrays, (s32, u32 *)) X(void, glBindVertexArray, (u32)) X(void, glBindVertexBuffer, (u32, u32, s64, s32)) X(void, glVertexAttribFormat, (u32, s32, u32, u8, u32)) X(void, glVertexAttribIFormat, (u32, s32, u32, u32)) X(void, glVertexAttribBinding, (u32, u32)) \
 X(void, glEnableVertexAttribArray, (u32)) X(void, glDisableVertexAttribArray, (u32)) X(void, glDrawElementsBaseVertex, (u32, s32, u32, const void *, s32)) \
 X(u32, glCreateShaderProgramv, (u32, s32, const char *const *)) X(void, glGetProgramiv, (u32, u32, s32 *)) X(void, glGetProgramInfoLog, (u32, s32, s32 *, char *)) X(void, glDeleteProgram, (u32)) X(void, glGenProgramPipelines, (s32, u32 *)) X(void, glBindProgramPipeline, (u32)) X(void, glUseProgramStages, (u32, u32, u32)) \
 X(void, glProgramUniform1uiv, (u32, s32, s32, const u32 *)) X(void, glProgramUniform4fv, (u32, s32, s32, const float *)) X(void, glProgramUniform1i, (u32, s32, s32)) \
 X(void, glCreateTextures, (u32, s32, u32 *)) X(void, glGenTextures, (s32, u32 *)) X(void, glTextureStorage2D, (u32, s32, u32, s32, s32)) X(void, glTextureSubImage2D, (u32, s32, s32, s32, s32, s32, u32, u32, const void *)) X(void, glTextureSubImage3D, (u32, s32, s32, s32, s32, s32, s32, s32, u32, u32, const void *)) \
 X(void, glCompressedTextureSubImage2D, (u32, s32, s32, s32, s32, s32, u32, s32, const void *)) X(void, glCompressedTextureSubImage3D, (u32, s32, s32, s32, s32, s32, s32, s32, u32, s32, const void *)) X(void, glTextureParameteri, (u32, u32, s32)) X(void, glTextureParameteriv, (u32, u32, const s32 *)) X(void, glTextureView, (u32, u32, u32, u32, u32, u32, u32, u32)) \
 X(void, glBindTextureUnit, (u32, u32)) X(void, glGetTextureLevelParameteriv, (u32, s32, u32, s32 *)) X(void, glGenerateTextureMipmap, (u32)) X(void, glCreateSamplers, (s32, u32 *)) X(void, glSamplerParameteri, (u32, u32, s32)) X(void, glSamplerParameterf, (u32, u32, float)) X(void, glBindSampler, (u32, u32)) \
 X(void, glCreateFramebuffers, (s32, u32 *)) X(void, glNamedFramebufferTexture, (u32, u32, u32, s32)) X(void, glBindFramebuffer, (u32, u32)) X(u32, glCheckNamedFramebufferStatus, (u32, u32)) X(void, glDeleteFramebuffers, (s32, const u32 *)) X(void, glNamedFramebufferDrawBuffer, (u32, u32)) X(void, glNamedFramebufferReadBuffer, (u32, u32)) \
 X(void, glBlitNamedFramebuffer, (u32, u32, s32, s32, s32, s32, s32, s32, s32, s32, u32, u32)) X(void, glClearNamedFramebufferfi, (u32, u32, s32, float, s32)) X(void, glClearNamedFramebufferfv, (u32, u32, s32, const float *)) X(void, glClearNamedFramebufferuiv, (u32, u32, s32, const u32 *)) X(void, glTextureBarrier, (void)) \
 X(void, glBlendFuncSeparate, (u32, u32, u32, u32)) X(void, glBlendEquationSeparate, (u32, u32)) X(void, glStencilFuncSeparate, (u32, u32, s32, u32)) X(void, glStencilOpSeparate, (u32, u32, u32, u32)) X(void, glStencilMaskSeparate, (u32, u32)) X(void, glViewportIndexedf, (u32, float, float, float, float)) X(void, glDepthRangef, (float, float)) \
 X(void, glDebugMessageCallback, (void *, void *)) X(void, glDebugMessageControl, (u32, u32, u32, s32, const u32 *, u8)) X(void, glGetTextureImage, (u32, s32, u32, u32, s32, void *)) X(void, glGetTextureParameteriv, (u32, u32, s32 *)) X(void, glCreateBuffers, (s32, u32 *)) X(void, glNamedBufferStorage, (u32, s64, const void *, u32)) X(void, glGetNamedBufferSubData, (u32, s64, s64, void *)) X(void, glGetTextureSubImage, (u32, s32, s32, s32, s32, s32, s32, s32, u32, u32, s32, void *))
#define X(r, n, a) static r (__stdcall *n) a;
GLF(X)
#undef X

static char *path(char *b, const char *name) { scopy(b, g_root, 300); scopy(b + slen(b), name, 90); return b; }
static int exists(const char *name) { char b[400]; return GetFileAttributesA(path(b, name)) != 0xFFFFFFFF; }
u32 number(const char *name) { char b[400], t[16] = { 0 }; u32 n = 0, v = 0; HANDLE f = CreateFileA(path(b, name), 0x80000000u, 3, 0, 3, 0, 0); if (f == (HANDLE)-1) return 0; ReadFile(f, t, 15, &n, 0); CloseHandle(f); for (char *q = t; *q >= '0' && *q <= '9'; q++) v = v * 10 + *q - '0'; return v; }

/* ---- shaders */
typedef struct { u32 hash, flags, umax, smp, cube, nattr, pos, len, attr[16]; } SHREC;
typedef struct { u32 prog[4]; u8 state[4]; } SHGL;       /* one program per meaning of raw output (see OT in the shader text) */
static u8 *sh_file; static SHREC *sh; static u32 nsh; static const char *sh_text; static SHGL *shgl;
s32 r_shader(u32 hash) { s32 lo = 0, hi = (s32)nsh - 1; while (lo <= hi) { s32 m = (lo + hi) / 2; if (sh[m].hash == hash) return m; if (sh[m].hash < hash) lo = m + 1; else hi = m - 1; } return -1; }
static void sh_load(void) {
    char b[400]; HANDLE f = CreateFileA(path(b, "shaders.bin"), 0x80000000u, 3, 0, 3, 0, 0); s64 size = 0; u32 n; if (f == (HANDLE)-1) { lg("shaders.bin is missing"); return; }
    GetFileSizeEx(f, &size); sh_file = VirtualAlloc(0, size, 0x3000, 4); ReadFile(f, sh_file, (u32)size, &n, 0); CloseHandle(f);
    if (*(u32 *)sh_file != 0x52444853) { lg("shaders.bin is damaged"); return; }
    nsh = *(u32 *)(sh_file + 4); sh = (SHREC *)(sh_file + 8); sh_text = (const char *)(sh + nsh); shgl = VirtualAlloc(0, nsh * sizeof(SHGL), 0x3000, 4); lg("%u shader programs", nsh);
}
static u64 hz_sh, hz_tex; static u32 hz_nsh, hz_ntex;      /* hitch log: time this frame in new shaders / textures (show) */
static u32 sh_prog(u32 i, u32 ot) {
    SHGL *g = shgl + i; if (!(sh[i].flags & 8)) ot = 0; if (g->state[ot]) return g->prog[ot];
    const char *t = sh_text + sh[i].pos, *src[3] = { "#version 450 core\n", ot == 0 ? "#define OT 0\n" : ot == 1 ? "#define OT 1\n" : "#define OT 2\n", t + 18 }; s32 ok = 0; u64 t0 = now_us();
    u32 p = glCreateShaderProgramv(sh[i].flags & 1 ? 0x8B30 : 0x8B31, 3, src); glGetProgramiv(p, 0x8B82, &ok); g->state[ot] = 1; g->prog[ot] = p;
    if (!ok) { static char l[1000]; s32 n = 0; l[0] = 0; glGetProgramInfoLog(p, 900, &n, l); lg("shader %08x was refused: %s", sh[i].hash, l); g->prog[ot] = 0; glDeleteProgram(p); }
    hz_sh += now_us() - t0; hz_nsh++;
    if (ok && now_us() - t0 > 100000) lg("shader %08x took %u ms", sh[i].hash, (u32)((now_us() - t0) / 1000));
    return g->prog[ot];
}

/* ---- the queue and the mapped buffers */
#define NQ 4096u
#define RINGB (256ull << 20)
enum { C_BEGIN = 1, C_END, C_DRAW, C_SHOW, C_SNAP };
typedef struct { u64 off; u16 stride, stream; } VS_;
typedef struct {
    u32 op, prim, count, i32, nstream, vub, fub, stencil_ref; float hbox[4]; s32 vs, fs; u64 ioff, uoff[2]; VS_ st[4]; u32 fblend, fblended, mid; float mu[16], fu[8]; struct { u16 stream, offset; u8 format, count; u16 reg; } attr[16]; u32 nattr, tex[16][4], ntex, vtex[4][4], nvtex;
    u32 color[8], depth[5], tw, th, msaa; u32 cull, twosided, vpoff, clip, rect[4]; float vp[6]; SIDE f, b; u32 fb[5], gl_hash[2];
} CMD;
static CMD *q; static SRW q_lk; static volatile u32 q_wr, q_rd, r_on; static u8 *ringp; static u32 ringb; static volatile u64 ring_wr, ring_free; static u32 shown_wr; static volatile u32 shown_rd;
static u64 rput(u64 n, u64 al, u8 **p) {                  /* room in the mapped buffer; returns its offset */
    u64 w = (ring_wr + al - 1) & ~(al - 1); if (w % RINGB + n > RINGB) w = (w / RINGB + 1) * RINGB;
    u64 t = 0; while (w + n - ring_free > RINGB) { Sleep(0); if (!t) t = now_us(); else if (now_us() - t > 5000000) { lg("the mapped buffer stays full (%u MB)", (u32)(n >> 20)); ring_free = w + n; } }
    ring_wr = w + n; *p = ringp + w % RINGB; return w % RINGB;
}
static CMD *cmd(u32 op) { AcquireSRWLockExclusive(&q_lk); while (q_wr - q_rd >= NQ) Sleep(0); CMD *d = q + q_wr % NQ; d->op = op; return d; }
static void go(void) { __atomic_store_n(&q_wr, q_wr + 1, __ATOMIC_RELEASE); ReleaseSRWLockExclusive(&q_lk); }
static float half_f(u32 h) { union { float f; u32 u; } v; u32 e = h >> 10 & 31, m = h & 1023; if (!e) v.f = (float)m / 16777216.0f; else v.u = (e + 112) << 23 | m << 13; return h & 0x8000 ? -v.f : v.f; }
static u32 f_half(float f) { union { float f; u32 u; } v; v.f = f; u32 s = v.u >> 16 & 0x8000; s32 e = (s32)(v.u >> 23 & 255) - 112; return e <= 0 ? s : e >= 31 ? s | 0x7BFF : s | (u32)e << 10 | (v.u >> 13 & 1023); }
static u32 g_scene_w;
static HANDLE g_game_thread; static volatile u64 g_show_wait;      /* for the performance panel: the game's drawing thread, and how long it waited for the renderer (us) */
void r_begin(void) { if (!r_on) return; if (!g_game_thread) g_game_thread = OpenThread(0x0800, 0, GetCurrentThreadId()); g_scene_w = ld_u16(gx.target + 4); CMD *d = cmd(C_BEGIN); memcpy(d->color, gx.color, 32); memcpy(d->depth, gx.depth, 20); d->tw = ld_u16(gx.target + 4); d->th = ld_u16(gx.target + 6); d->msaa = ld_u16(gx.target + 10); go(); }
void r_snap(u32 addr) { if (!r_on) return; CMD *d = cmd(C_SNAP); d->fb[0] = addr; go(); }      /* keep the finished picture in this buffer for its queued show (gxm.c disp_wait) */
void r_end(void) { if (!r_on) return; CMD *d = cmd(C_END); d->uoff[0] = ring_wr; go(); }
volatile int r_paced, r_hz;      /* r_paced: V-Sync on a screen of 60 Hz or less, so waiting for the picture is wait enough */
int r_wait_shown(u32 max_us) {      /* fps60.txt: the game waits until the renderer has put its last picture on the screen (swap with vsync), so pictures follow the monitor */
    if (!r_on) return 0; u64 t = now_us(); while (shown_wr != shown_rd) { if (now_us() - t > max_us) return 0; Sleep(0); } return 1;
}
void r_show(void) { if (!r_on) return; if (shown_wr - shown_rd > 1) { u64 t = now_us(); while (shown_wr - shown_rd > 1) Sleep(0); g_show_wait += now_us() - t; } CMD *d = cmd(C_SHOW); memcpy(d->fb, &gx.fb, 20); d->uoff[0] = ring_wr; shown_wr++; go(); }
static u32 ub(u32 ga, u32 words, u64 *off) { u8 *p; *off = rput((words * 4 + 15) & ~15u, 256, &p); if (ga) memcpy(p, G(ga), words * 4); else memset(p, 0, words * 4); return words; }
/* The HUD without touch: Scaleform draws (vertex programs 1a346d93 / 5d6adcb3: a short pair per corner times a 2x4 matrix in the vertex
   uniforms, quads of 4 corners / 6 indices, several pieces per draw). Each quad that lies in the right column below the top (grenade button,
   weapon buttons) or in the ammo corner is made smaller toward the screen's bottom right corner, in the copy of the vertex data sent to the
   renderer. hudsize.txt = the size in percent (default 100 = as the game draws it; the user wants the ammo display full size). hudlog.txt logs the quads. */
/* Where a HUD draw lands on the 960 x 544 screen (middle of all its points), for the E key: dodraw publishes it when the draw's texture is the touch hand
   (r_eprompt, read by input.c prompt_finger), so E taps any prompt the game draws, wherever the game put it. */
volatile s32 r_eprompt[2]; volatile u64 r_eprompt_t;
/* The aiming ring of a held grenade (and of second fires): the game draws these pictures at the finger. input.c sets r_ring_mode: 1 = a grenade (ring a third
   of its size), 2 = a second fire (no ring). The renderer learns the pictures' addresses by content (ring_hash), r_draw then scales their corners about the
   screen middle before the draw is sent. noringfix.txt = the game's ring. */
volatile u64 r_hedge_t0, r_frag_t0;      /* r_hedge_t0: a hedgehog held: a circle with 12 spikes outward at the hour marks (user). a frag held (input.c): its own small crosshair (frag_draw), the gun crosshair hidden (user) */
volatile int r_ring_mode; static volatile u32 ring_addr[16]; static u8 *hc_p; static u32 hc_nv, hc_str, hc_ao, hc_ok; static float hc_m[8];
static int ring_hash(u32 h) { return h == 0xBC733A94u || h == 0xA95230F6u || h == 0x05C09615u || h == 0x004B28CDu; }
static void ring_learn(u32 a) { for (u32 i = 0; i < 16; i++) { if (ring_addr[i] == a) return; if (!ring_addr[i]) { ring_addr[i] = a; lg("[ring] aiming ring picture at %x", a); return; } } }
volatile u64 r_ring_drawn;
static int keepgring(void) { static int k = -1; if (k < 0) k = exists("keepgrenadering.txt"); return k; }      /* the user: no ring on grenades either */      /* when a ring picture was last drawn (input.c keeps a second fire's ring hidden while the game fades it out) */
static void ring_fix(CMD *d) {
    static int off = -1; if (off < 0) off = exists("noringfix.txt"); int mode = r_ring_mode; if (off || !hc_ok || !d->ntex) return; u32 a = d->tex[0][2] & ~3u, k = 0; for (u32 i = 0; i < 16; i++) k |= ring_addr[i] == a && a; if (!k) return; r_ring_drawn = now_us(); if (!mode) { static int nl; if (nl < 10) nl++, lg("[ring] drawn with no grenade or second fire held: hidden"); mode = 2; }      /* the user: no touch ring except a held grenade's */
    float s = mode == 2 ? 0.0f : 0.35f, *m = hc_m, det = m[0] * m[5] - m[1] * m[4]; if (det > -1e-12f && det < 1e-12f) return;
    for (u32 i = 0; i < hc_nv; i++) { s16 *q = (s16 *)(hc_p + i * hc_str + hc_ao); float X = (m[0] * q[0] + m[1] * q[1] + m[3] + 1) * 480, Y = (1 - (m[4] * q[0] + m[5] * q[1] + m[7])) * 272;
        X = 480 + (X - 480) * s; Y = 272 + (Y - 272) * s; float bx = X / 480 - 1 - m[3], by = 1 - Y / 272 - m[7]; float x = (bx * m[5] - by * m[1]) / det, y = (m[0] * by - m[4] * bx) / det;
        q[0] = (s16)(x < 0 ? x - 0.5f : x + 0.5f); q[1] = (s16)(y < 0 ? y - 0.5f : y + 0.5f); }
}
static void tdim(const u32 *w, u32 *W, u32 *H); static void bmp(const char *name, const u8 *p, u32 w, u32 h); void fmtname(char *b, const char *f, ...);
/* While a second fire aims (0.3-1.3 s after the game first slowed down): every HUD picture, where it is drawn, and the picture as aim_HASH.bmp (once each). Log "[aimhud]". */
static void aim_hud(CMD *d, u32 t, u32 hash) {
    static u32 seen[64], ns; int is = 0; for (u32 i = 0; i < ns; i++) if (seen[i] == hash) is = 1; if (ns >= 64 && !is) return;
    lg("[aimhud] texture %08x (at %x) quad at %d,%d size %dx%d", hash, d->tex[0][2], (int)d->hbox[0], (int)d->hbox[1], (int)d->hbox[2], (int)d->hbox[3]); if (is || !t) return; seen[ns++] = hash;
    u32 W, H; tdim(d->tex[0], &W, &H); if (W > 512 || H > 512 || !W || !H) return; static u8 *p; if (!p) p = VirtualAlloc(0, 512 * 512 * 4, 0x3000, 4);
    char b[90]; glGetTextureImage(t, 0, 0x1908, 0x1401, 512 * 512 * 4, p); for (u32 i = 0; i < W * H; i++) { u8 c = p[i * 4]; p[i * 4] = p[i * 4 + 2]; p[i * 4 + 2] = c; } fmtname(b, "aim_%08x_%ux%u.bmp", hash, W, H); bmp(b, p, W, H);
}
/* Dec 21 (user: "upgrade the resolution of the grenade symbols"): F8 writes each HUD picture of the frame once as hud\HASH_WxH.raw (u32 w, h, then RGBA rows as the
   texture holds them) + .bmp to look at. A picture hd\HASH.raw (same layout, any size) replaces the game's when it is made (hd_load). Upscaled from the player's own
   game on this PC (tools\hd_icons.py); never distribute hud\ or hd\. nohd.txt = the game's pictures. Log "[hd]". */
static void hud_dump(CMD *d, u32 t, u32 hash) {
    static u32 seen[256], ns; for (u32 i = 0; i < ns; i++) if (seen[i] == hash) return; if (ns >= 256 || !t || !hash) return; seen[ns++] = hash;
    u32 W, H; tdim(d->tex[0], &W, &H); if (W > 512 || H > 512 || !W || !H) return; static u8 *p; if (!p) p = VirtualAlloc(0, 512 * 512 * 4 + 8, 0x3000, 4);
    glGetTextureImage(t, 0, 0x1908, 0x1401, 512 * 512 * 4, p + 8); ((u32 *)p)[0] = W; ((u32 *)p)[1] = H; char b[90], c[400]; fmtname(b, "hud\\%08x_%ux%u.raw", hash, W, H); CreateDirectoryA(path(c, "hud"), 0);
    HANDLE f = CreateFileA(path(c, b), 0x40000000u, 0, 0, 2, 0, 0); u32 n; if (f != (HANDLE)-1) { WriteFile(f, p, W * H * 4 + 8, &n, 0); CloseHandle(f); }
    for (u32 i = 0; i < W * H; i++) { u8 *q = p + 8 + i * 4, s = q[0]; q[0] = q[2]; q[2] = s; } fmtname(b, "hud\\%08x_%ux%u.bmp", hash, W, H); bmp(b, p + 8, W, H);
    lg("[hd] F8: HUD picture %08x %ux%u at %d,%d (%dx%d on the screen) written to hud\\", hash, W, H, (int)d->hbox[0], (int)d->hbox[1], (int)d->hbox[2], (int)d->hbox[3]);
}
static void hud_center(s32 vs, u8 *vb, u32 nv, u32 str, VPROG *v, u32 vub, float *out) {
    out[0] = out[1] = out[2] = out[3] = -1; hc_ok = 0; u32 hh = sh[vs].hash; if ((hh != 0x1A346D93u && hh != 0x5D6ADCB3u) || g_scene_w != 960 || !vub || nv > 64) return;
    u32 ao = ~0u; for (u32 i = 0; i < v->nattr; i++) if (v->attr[i].reg == 0 && v->attr[i].stream == 0 && v->attr[i].format == 3) ao = v->attr[i].offset; if (ao == ~0u) return;
    float m[8]; for (int i = 0; i < 8; i++) { u32 w = ld_u32(vub + 4 * i); memcpy(m + i, &w, 4); } float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; memcpy(hc_m, m, 32); hc_p = vb; hc_nv = nv; hc_str = str; hc_ao = ao; hc_ok = 1;
    for (u32 a = 0; a < nv; a++) { s16 *p = (s16 *)(vb + a * str + ao); float X = (m[0] * p[0] + m[1] * p[1] + m[3] + 1) * 480, Y = (1 - (m[4] * p[0] + m[5] * p[1] + m[7])) * 272; if (X < x0) x0 = X; if (X > x1) x1 = X; if (Y < y0) y0 = Y; if (Y > y1) y1 = Y; }
    out[2] = x1 - x0; out[3] = y1 - y0; if (x1 - x0 < 400 && y1 - y0 < 400) { out[0] = (x0 + x1) / 2; out[1] = (y0 + y1) / 2; }
}
static int g_hud_pct = -1;      /* hudsize.txt, also set by the graphics tab */
static void hud_shrink(s32 vs, const u32 *ix, u32 ifmt, u32 count, u8 *vb, u32 lo, u32 nv, u32 str, VPROG *v, u32 vub) {
    static int log = -1; if (g_hud_pct < 0) { int p = (int)number("hudsize.txt"); g_hud_pct = !exists("hudsize.txt") || p <= 0 || p > 100 ? 100 : p; } if (log < 0) log = exists("hudlog.txt"); int pct = g_hud_pct;
    u32 hh = sh[vs].hash; if ((hh != 0x1A346D93u && hh != 0x5D6ADCB3u) || g_scene_w != 960 || pct >= 100 || !vub || count % 6 || count > 6000 || nv > 8000) return;
    u32 ao = ~0u; for (u32 i = 0; i < v->nattr; i++) if (v->attr[i].reg == 0 && v->attr[i].stream == 0 && v->attr[i].format == 3) ao = v->attr[i].offset; if (ao == ~0u) return;
    float m[8]; for (int i = 0; i < 8; i++) { u32 w = ld_u32(vub + 4 * i); memcpy(m + i, &w, 4); }
    float det = m[0] * m[5] - m[1] * m[4]; if (det > -1e-12f && det < 1e-12f) return; float s = pct / 100.0f;
    static u8 seen[8000]; memset(seen, 0, nv);
    for (u32 q = 0; q < count; q += 6) {
        u32 k[6], u[4], nu = 0; for (int j = 0; j < 6; j++) { k[j] = (ifmt ? ix[q + j] : ((const u16 *)ix)[q + j]) - lo; if (k[j] >= nv) goto next; int f = 0; for (u32 a = 0; a < nu; a++) f |= u[a] == k[j]; if (!f) { if (nu == 4) goto next; u[nu++] = k[j]; } }
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, X[4], Y[4];
        for (u32 a = 0; a < nu; a++) { s16 *p = (s16 *)(vb + u[a] * str + ao); float nx = m[0] * p[0] + m[1] * p[1] + m[3], ny = m[4] * p[0] + m[5] * p[1] + m[7]; X[a] = (nx + 1) * 480; Y[a] = (1 - ny) * 272;
            if (X[a] < x0) x0 = X[a]; if (X[a] > x1) x1 = X[a]; if (Y[a] < y0) y0 = Y[a]; if (Y[a] > y1) y1 = Y[a]; }
        float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2; int on = x1 - x0 < 300 && y1 - y0 < 200 && ((cx > 840 && cy > 120) || (cx > 640 && cy > 470));
        if (log) { static u32 n; if (n++ < 4000) lg("[hud] %08x quad %d,%d - %d,%d%s", hh, (int)x0, (int)y0, (int)x1, (int)y1, on ? " smaller" : ""); }
        if (!on) continue;
        for (u32 a = 0; a < nu; a++) { if (seen[u[a]]) continue; seen[u[a]] = 1;
            float sx = 960 + (X[a] - 960) * s, sy = 544 + (Y[a] - 544) * s, nx = sx / 480 - 1 - m[3], ny = 1 - sy / 272 - m[7];
            float lx = (m[5] * nx - m[1] * ny) / det, ly = (m[0] * ny - m[4] * nx) / det; s16 *p = (s16 *)(vb + u[a] * str + ao);
            p[0] = (s16)(lx < -32768 ? -32768 : lx > 32767 ? 32767 : lx + (lx < 0 ? -0.5f : 0.5f)); p[1] = (s16)(ly < -32768 ? -32768 : ly > 32767 ? 32767 : ly + (ly < 0 ? -0.5f : 0.5f)); }
        next:;
    }
}
volatile u32 dz_noprog, dz_noshader, dz_streams, dz_nodepth, dz_skip, dz_clip, dz_link; static u32 dz_vsaddr, dz_fsaddr;      /* draws dropped, by reason (logged by show every 5 s when any) */
void r_draw(u32 prim, u32 ifmt, u32 idx, u32 count, u32 streams) {
    if (!r_on || !count) return; u32 vp = gx.s.vprog, fp = gx.s.fprog, pv = gx.s.pvert, pf = gx.s.pfrag, vub = gx.s.vub, fub = gx.s.fub; if (pv) vp = ld_u32(pv); if (pf) fp = ld_u32(pf); if (!vp || !fp) { dz_noprog++; return; }
    VPROG *v = G(vp); FPROG *f = G(fp); s32 vs = v->shader, fs = f->shader; if (vs < 0 || fs < 0) { dz_noshader++; dz_vsaddr = vs < 0 ? vp : 0; dz_fsaddr = fs < 0 ? fp : 0; return; }
    if (pv) vub = ld_u32(ld_u32(pv + 4) + ld_u32(pv + 8) * 16); if (pf) fub = ld_u32(ld_u32(pf + 4) + ld_u32(pf + 8) * 16);
    CMD *d = cmd(C_DRAW); d->prim = prim; d->count = count; d->i32 = ifmt != 0; d->vs = vs; d->fs = fs; u32 lo = ~0u, hi = 0; u8 *p;
    d->ioff = rput(count * (ifmt ? 4 : 2), 4, &p); memcpy(p, G(idx), count * (ifmt ? 4 : 2));
    if (ifmt) { u32 *x = G(idx); for (u32 i = 0; i < count; i++) { if (x[i] < lo) lo = x[i]; if (x[i] > hi) hi = x[i]; } } else { u16 *x = G(idx); for (u32 i = 0; i < count; i++) { if (x[i] < lo) lo = x[i]; if (x[i] > hi) hi = x[i]; } }
    d->hbox[0] = d->hbox[1] = -1; d->nstream = 0; d->nattr = v->nattr; memcpy(d->attr, v->attr, sizeof d->attr);
    for (u32 s = 0; s < v->nstream && s < 16; s++) {
        u32 end = 0; static const u8 sz[] = { 1, 1, 2, 2, 1, 1, 2, 2, 2, 4, 4 };
        for (u32 i = 0; i < v->nattr; i++) if (v->attr[i].stream == s) { u32 e = v->attr[i].offset + v->attr[i].count * sz[v->attr[i].format > 10 ? 10 : v->attr[i].format]; if (e > end) end = e; }
        u32 a = streams ? ld_u32(streams + 4 * s) : gx.s.stream[s], str = v->stream[s].stride; if (!end || !a || d->nstream == 4) { if (end && a) dz_streams++; continue; }
        u64 n = (u64)(hi - lo) * str + end; VS_ *o = d->st + d->nstream++; o->stream = s; o->stride = str; o->off = rput(n, 16, &p); memcpy(p, G(a + lo * str), n); if (!s && str) { hud_shrink(vs, G(idx), ifmt, count, p, lo, hi - lo + 1, str, v, vub); hud_center(vs, p, hi - lo + 1, str, v, vub, d->hbox); }
    }
    d->stencil_ref = lo;                                    /* first vertex that was copied */
    /* The upgrade screen's cube (Dec 22, user: black): the game sends its ambient light (words 8-19: six directions, RGB as halves) as zero. The cube (B3240B23) is drawn
       before the ambient pass (A5D36D7F) of the same picture: then a steady neutral light goes in. -y is toward the viewer. cubelight.txt = strength in % (100); noambfix.txt = the game's zeros. */
    { static int cube, lit, off = -1; static float k; static int glow = 1; if (off < 0) { glow = !exists("nocubeglow.txt"); off = exists("noambfix.txt"); u32 n = number("cubelight.txt"); k = n ? (float)n / 100 : 1.0f; }
      if (sh[fs].hash == 0xB3240B23u) cube = 1, lit = 0;
      /* Dec 22, user: "illuminate the images on the cube that are unchosen". Their red / blue is at full brightness in the scene, but this screen's exposure pass (83C288E3) turned white into
         about 0.2 of the screen's light. For the cube's picture its three colour rows are scaled so that white becomes 0.85; the body's light is lowered to match (0.75 below). nocubeglow.txt = as before. */
      else if (sh[fs].hash == 0x83C288E3u) { if (lit && glow && fub && gmem_ok(fub, 48)) { float h[24]; for (u32 i = 0; i < 24; i++) h[i] = half_f(ld_u32(fub + 4 * (i / 2)) >> 16 * (i & 1) & 0xFFFF);
          float x = h[0] / h[6], a = x / h[2], o = (a * a + x) / (1 + x * h[4]), w = 0; for (u32 r = 0; r < 3; r++) { float v = o * (h[8 + 4 * r] + h[9 + 4 * r] + h[10 + 4 * r]); if (v > w) w = v; }
          float g = w > 0.02f ? 0.85f / w : 1; static u32 nl; if (g < 1 || g >= 40) g = 1;
          /* user: "the red is illuminating but the blue is dull": its art is darker (0, 110, 170) than the red (200, 32, 32). blue += 0.6 x (blue - red), green += 0.3 x (blue - red) before the rows: greys keep their
             colour, red gets no weaker. cubeblue.txt = strength in % (100). */
          static float bs = -1; if (bs < 0) { u32 n = number("cubeblue.txt"); bs = n ? (float)n / 100 : 1; } for (u32 r = 0; r < 3; r++) { float *m = h + 8 + 4 * r, e = bs * (0.3f * m[1] + 0.6f * m[2]); if (nl < 2) lg("[ambient] upgrade cube: row %u = %.3f %.3f %.3f", r, m[0], m[1], m[2]); m[0] -= e; m[2] += e; }
          if (nl++ < 2) lg("[ambient] upgrade cube: white was %u / 1000 after the exposure pass, brightened to %u %%", (u32)(w * 1000), (u32)(g * 100));
          for (u32 r = 0; r < 3; r++) { u32 q = fub + 16 + 8 * r; st_u32(q, f_half(h[8 + 4 * r] * g) | f_half(h[9 + 4 * r] * g) << 16); st_u32(q + 4, f_half(h[10 + 4 * r] * g) | (ld_u32(q + 4) & 0xFFFF0000u)); } } lit = 0; }
      else if (sh[fs].hash == 0xA5D36D7Fu) { int was = cube, z = 1; cube = 0; if (was && !off && fub && gmem_ok(fub, 80)) { for (u32 i = 8; i < 20; i++) if (ld_u32(fub + 4 * i)) z = 0;
          if (z) { lit = 1; { extern volatile u64 r_cube_at; r_cube_at = now_us(); }      /* input.c cube_finger */ static const float dir[6] = { 0.45f, 0.45f, 0.25f, 0.8f, 0.7f, 0.2f }; static u32 nl; if (nl++ < 2) lg("[ambient] upgrade cube: steady light in place of the game's zero");
              for (u32 i = 0; i < 6; i++) { union { float f; u32 u; } v; v.f = dir[i] * k * (glow ? 0.75f : 1); u32 h = v.f <= 0 ? 0 : ((v.u >> 23) - 112) << 10 | (v.u >> 13 & 1023); st_u32(fub + 32 + 8 * i, h | h << 16); st_u32(fub + 36 + 8 * i, h); } } } } }
    ub(vub, sh[vs].umax ? sh[vs].umax : 4, d->uoff); ub(fub, sh[fs].umax ? sh[fs].umax : 4, d->uoff + 1);
    { extern u32 r_qlog; static u32 ql, nl; if (r_qlog != ql) ql = r_qlog, nl = 0; if (ql && nl < 24 && (sh[fs].hash == 0xA5D36D7Fu || sh[fs].hash == 0x68EB8977u || sh[fs].hash == 0xB3240B23u || sh[fs].hash == 0xE0EC4F79u) && fub) { nl++; char b[400]; u32 k = 0;      /* Dec 21: the ambient light's values (upgrade cube black) */
        for (u32 i = 0; i < 20 && k < 380; i++) { u32 w = ld_u32(fub + 4 * i); static const char hx[] = "0123456789abcdef"; for (int s = 28; s >= 0; s -= 4) b[k++] = hx[w >> s & 15]; b[k++] = ' '; } b[k] = 0;
        lg("[centre] %s program, uniforms at %x (%u words): %s", sh[fs].hash == 0x68EB8977u ? "fill" : sh[fs].hash == 0xB3240B23u ? "cube" : sh[fs].hash == 0xE0EC4F79u ? "cube light" : "ambient", fub, sh[fs].umax, b); } }
    d->fblend = f->blend; d->fblended = f->blended; d->ntex = f->samplers;
    if (pf) memcpy(d->tex, G(ld_u32(pf + 4)), f->samplers * 16); else memcpy(d->tex, gx.s.tex, f->samplers * 16);
    ring_fix(d); hc_ok = 0;
    d->mid = 0; if (sh[vs].hash == 0xCC5D3B21u && vub) { float x, y; u32 a1 = ld_u32(vub + 44), a2 = ld_u32(vub + 60); memcpy(&x, &a1, 4); memcpy(&y, &a2, 4); d->mid = x > -0.2f && x < 0.2f && y > -0.35f && y < 0.15f; for (int i = 0; i < 16; i++) { u32 w = ld_u32(vub + 4 * i); memcpy(d->mu + i, &w, 4); } for (int i = 0; i < 8; i++) { u32 w = fub ? ld_u32(fub + 4 * i) : 0; memcpy(d->fu + i, &w, 4); } }      /* a round HUD mesh at the middle (its place: uniforms 11, 15): the crosshair */
    { extern int fmtv(char *, int, const char *, ...); static int on = -1, nl; if (on < 0) on = exists("crosslog.txt"); static u32 seen[64]; u32 key = count * 2654435761u ^ (vub ? ld_u32(vub + 12) * 40503u ^ ld_u32(vub + 28) : 0) ^ d->tex[0][2]; int dup = 0; for (int i = 0; i < 64; i++) dup |= seen[i] == key; if (on && sh[vs].hash == 0xCC5D3B21u && nl < 60 && v->nstream && !dup) { seen[nl] = key; nl++; char b[900]; int k = 0;      /* test aid: the round HUD meshes (crosshair, special) */
        k += fmtv(b + k, 900 - k, "[cross] draw %u: count %u verts %u..%u stride %u attrs", nl, count, lo, hi, v->stream[0].stride); for (u32 i = 0; i < v->nattr; i++) k += fmtv(b + k, 900 - k, " r%u s%u o%u f%u c%u", v->attr[i].reg, v->attr[i].stream, v->attr[i].offset, v->attr[i].format, v->attr[i].count);
        u32 a0 = streams ? ld_u32(streams) : gx.s.stream[0]; k += fmtv(b + k, 900 - k, " | v0:"); for (u32 i = 0; i < 6 && a0; i++) { u32 w = ld_u32(a0 + lo * v->stream[0].stride + 4 * i); float x; memcpy(&x, &w, 4); k += fmtv(b + k, 900 - k, " %08x(%.3f)", w, x); }
        k += fmtv(b + k, 900 - k, " | tex %x | u:", d->tex[0][2]); for (u32 i = 0; i < 16 && vub; i++) { u32 w = ld_u32(vub + 4 * i); float x; memcpy(&x, &w, 4); k += fmtv(b + k, 900 - k, " %.4f", x); } lg("%s", b); } }
    d->cull = gx.s.cull; d->twosided = gx.s.twosided; d->vpoff = gx.s.vpoff; d->clip = gx.s.clip; memcpy(d->rect, gx.s.rect, 16); memcpy(d->vp, gx.s.vp, 24); d->f = gx.s.f; d->b = gx.s.b; go();
}

/* ---- surfaces: what the game draws to */
typedef struct { u32 addr, w, h, stride, fmt, gl, tex, raw, conv, convver, convgl, convsw, ver, mem, srgb, used, sc, half[2], halfver[2]; u8 order[4]; } SURF;      /* w, h in the game's pixels; the GL picture is sc times as big */
static SURF cs[96], ds[48]; static u32 ncs, nds, ver, frame;
typedef struct { u32 fbo, c, d, raw; } FBO; static FBO fbos[256]; static u32 nfbo;
static u32 probe(u32 a, u32 bytes) { if (!gmem_ok(a, bytes)) return 1; u32 h = 2166136261u; for (u32 i = 0; i < 64; i++) { u32 p = a + (u32)((u64)bytes * i / 64 & ~3u); h = (h ^ ld_u32(p)) * 16777619u; } return h; }      /* tells whether the game has written there itself */
static void drop(SURF *s) {
    for (u32 i = 0; i < nfbo;) if (fbos[i].c == s->tex || fbos[i].d == s->tex) { glDeleteFramebuffers(1, &fbos[i].fbo); fbos[i] = fbos[--nfbo]; } else i++;
    if (s->tex) glDeleteTextures(1, &s->tex); if (s->raw) glDeleteTextures(1, &s->raw); if (s->conv) glDeleteTextures(1, &s->conv); for (int k = 0; k < 2; k++) if (s->half[k]) glDeleteTextures(1, &s->half[k]); memset(s, 0, sizeof *s);
}
static const struct { u32 base; u32 gl; u8 bytes, srgb; } cfmt[] = { { 0, 0x8C43, 4, 1 }, { 0x01000000, 0x881A, 8 }, { 0xF0000000, 0x822D, 2 }, { 0x00800000, 0x822F, 4 }, { 0x10800000, 0x822E, 4 }, { 0x11000000, 0x8230, 8 }, { 0x80800000, 0x8229, 1 }, { 0xB0800000, 0x822B, 2 }, { 0x60800000, 0x8059, 4 }, { 0x21000000, 0x8C3A, 4 }, { 0x40800000, 0x822A, 2 }, { 0x50800000, 0x822C, 4 }, { 0x30000000, 0x8058, 2 }, { 0x40000000, 0x8058, 2 }, { 0x50000000, 0x8058, 2 } };
#define CBASE(f) ((f) & ~0x00300000u)
static void order4(u32 m, u8 *o) { static const u8 t[8][4] = { { 0, 1, 2, 3 }, { 2, 1, 0, 3 }, { 3, 2, 1, 0 }, { 1, 2, 3, 0 }, { 0, 1, 2, 5 }, { 2, 1, 0, 5 }, { 3, 2, 1, 5 }, { 1, 2, 3, 5 } }; memcpy(o, t[m & 7], 4); }   /* which memory component r, g, b, a come from (4 = zero, 5 = one) */
static u32 depthgl(u32 f) { f &= 0x3FEE000u; return f == 0x44000 || f == 0x66000 || f == 0xCC000 || f == 0xEE000 ? 0x8CAD : 0x88F0; }
/* Higher resolution: every surface the game draws to is made g_scale times as wide and high (viewport, scissor, sizes follow), except the
   1024x256 picture whose rows the game reads back for its light adaptation (light()). scale.txt = the factor (1-4); without it, the screen's
   height / 544 rounded (at least 2). */
static u32 g_scale;
static u32 scale_for(u32 w, u32 h) { return w == 1024 && h == 256 ? 1 : g_scale; }
static SURF *surface(int depth, u32 addr, u32 w, u32 h, u32 stride, u32 fmt, u32 sc) {
    SURF *t = depth ? ds : cs; u32 *n = depth ? &nds : &ncs, max = depth ? 48 : 96, gl = 0, by = 4, srgb = 0; SURF *s = 0;
    if (depth) gl = depthgl(fmt); else { u32 k = 0; while (k < sizeof cfmt / sizeof *cfmt && cfmt[k].base != CBASE(fmt)) k++; if (k == sizeof cfmt / sizeof *cfmt) { static u32 said; if (said != fmt) lg("surface format %x is not known", said = fmt); k = 0; } gl = cfmt[k].gl; by = cfmt[k].bytes; srgb = cfmt[k].srgb; }
    for (u32 i = 0; i < *n; i++) if (t[i].tex && t[i].addr == addr && t[i].gl == gl && t[i].sc == sc && (depth ? t[i].w >= w && t[i].h >= h : t[i].w == w && t[i].h == h)) { s = t + i; break; }
    if (!s) {
        if (depth && addr) for (u32 i = 0; i < *n; i++) if (t[i].tex && t[i].addr == addr) { drop(t + i); s = t + i; break; }
        if (!s) for (u32 i = 0; i < *n; i++) if (!t[i].tex) { s = t + i; break; }
        if (!s) { if (*n < max) s = t + (*n)++; else { s = t; for (u32 i = 1; i < max; i++) if (t[i].used < s->used) s = t + i; drop(s); } }
        s->addr = addr; s->w = w; s->h = h; s->sc = sc; s->gl = gl; s->srgb = srgb; s->mem = addr ? probe(addr, stride * by * h) : 0;
        glCreateTextures(0x0DE1, 1, &s->tex); glTextureStorage2D(s->tex, 1, gl, w * sc, h * sc); static const float z[4]; static const u32 zu[4];
        if (!depth) { if (gl == 0x881A) { glGenTextures(1, &s->raw); glTextureView(s->raw, 0x0DE1, s->tex, 0x8D76, 0, 1, 0, 1); } u32 f; glCreateFramebuffers(1, &f); glNamedFramebufferTexture(f, 0x8CE0, s->tex, 0); glClearNamedFramebufferfv(f, 0x1800, 0, z); glDeleteFramebuffers(1, &f); }
        lg("%s surface at %x: %ux%u, stride %u, format %x, drawn %u times as big", depth ? "depth" : "colour", addr, w, h, stride, fmt, sc);
    }
    s->stride = stride; s->fmt = fmt; s->used = frame; order4(depth ? 0 : fmt >> 20 & 3, s->order); return s;
}
static u32 fbo_get(SURF *c, SURF *d, u32 raw) {
    u32 ct = c ? c->tex : 0, dt = d ? d->tex : 0; for (u32 i = 0; i < nfbo; i++) if (fbos[i].c == ct && fbos[i].d == dt && fbos[i].raw == raw) return fbos[i].fbo;
    if (nfbo == 256) { glDeleteFramebuffers(1, &fbos[0].fbo); fbos[0] = fbos[--nfbo]; } FBO *f = fbos + nfbo++; f->c = ct; f->d = dt; f->raw = raw; glCreateFramebuffers(1, &f->fbo);
    if (c) glNamedFramebufferTexture(f->fbo, 0x8CE0, raw ? c->raw : ct, 0); else { glNamedFramebufferDrawBuffer(f->fbo, 0); glNamedFramebufferReadBuffer(f->fbo, 0); } if (d) glNamedFramebufferTexture(f->fbo, 0x821A, dt, 0);
    u32 st = glCheckNamedFramebufferStatus(f->fbo, 0x8D40); if (st != 0x8CD5) lg("frame buffer not complete: %x", st); return f->fbo;
}

/* ---- textures */
typedef struct { u32 w[3], tex, hash, checked, bytes, frame, next, fail, cost, made; } TEX;      /* cost: last making in us; made: its frame */
#define NT 8192u
static TEX *tx; static u32 ntx, thead[4096]; static u8 *tmp, *tmp2; static u32 tmpsize;
static const struct { u8 f; u32 gl, fmt, type; u8 bytes, block, comps; } tfmt[] = {     /* memory order = component order: the first component is in the lowest bits */
    { 0x00, 0x8229, 0x1903, 0x1401, 1, 0, 1 }, { 0x01, 0x8F94, 0x1903, 0x1400, 1, 0, 1 }, { 0x02, 0x8058, 0x1908, 0x8365, 2, 0, 4 }, { 0x04, 0x8058, 0x1908, 0x8366, 2, 0, 4 }, { 0x05, 0x8058, 0x1907, 0x8364, 2, 0, 3 }, { 0x07, 0x822B, 0x8227, 0x1401, 2, 0, 2 }, { 0x08, 0x8F95, 0x8227, 0x1400, 2, 0, 2 },
    { 0x09, 0x822A, 0x1903, 0x1403, 2, 0, 1 }, { 0x0A, 0x8F98, 0x1903, 0x1402, 2, 0, 1 }, { 0x0B, 0x822D, 0x1903, 0x140B, 2, 0, 1 }, { 0x0C, 0x8C43, 0x1908, 0x1401, 4, 0, 4 }, { 0x0D, 0x8F97, 0x1908, 0x1400, 4, 0, 4 }, { 0x0E, 0x8059, 0x1908, 0x8368, 4, 0, 4 }, { 0x0F, 0x822C, 0x8227, 0x1403, 4, 0, 2 },
    { 0x10, 0x8F99, 0x8227, 0x1402, 4, 0, 2 }, { 0x11, 0x822F, 0x8227, 0x140B, 4, 0, 2 }, { 0x12, 0x822E, 0x1903, 0x1406, 4, 0, 1 }, { 0x13, 0x822E, 0x1903, 0x1406, 4, 0, 1 }, { 0x19, 0x8C3D, 0x1907, 0x8C3E, 4, 0, 3 }, { 0x1A, 0x8C3A, 0x1907, 0x8C3B, 4, 0, 3 }, { 0x1B, 0x881A, 0x1908, 0x140B, 8, 0, 4 }, { 0x1C, 0x805B, 0x1908, 0x1403, 8, 0, 4 },
    { 0x1D, 0x8F9B, 0x1908, 0x1402, 8, 0, 4 }, { 0x1E, 0x8230, 0x8227, 0x1406, 8, 0, 2 }, { 0x85, 0x8C4D, 0, 0, 8, 1, 4 }, { 0x86, 0x8C4E, 0, 0, 16, 1, 4 }, { 0x87, 0x8C4F, 0, 0, 16, 1, 4 }, { 0x88, 0x8DBB, 0, 0, 8, 1, 1 }, { 0x89, 0x8DBC, 0, 0, 8, 1, 1 }, { 0x8A, 0x8DBD, 0, 0, 16, 1, 2 }, { 0x8B, 0x8DBE, 0, 0, 16, 1, 2 }, { 0x98, 0x8C41, 0x1907, 0x1401, 3, 0, 3 },
    { 0x80, 0x8C43, 0x1908, 0x1401, 8, 2, 4 }, { 0x81, 0x8C43, 0x1908, 0x1401, 8, 2, 4 }, { 0x82, 0x8C43, 0x1908, 0x1401, 8, 2, 4 }, { 0x83, 0x8C43, 0x1908, 0x1401, 8, 2, 4 } };
static u32 fkey(const u32 *w) { return w[0] >> 31 << 7 | (w[1] >> 24 & 31); }
static int tindex(u32 f) { for (u32 i = 0; i < sizeof tfmt / sizeof *tfmt; i++) if (tfmt[i].f == f) return (int)i; return -1; }
static void order(u32 comps, u32 m, u8 *o) {              /* the game's component order -> sources of r, g, b, a (4 = zero, 5 = one) */
    static const u8 o2[8][4] = { { 0, 1, 4, 5 }, { 0, 1, 4, 4 }, { 0, 0, 0, 1 }, { 1, 1, 1, 0 }, { 0, 1, 0, 1 }, { 1, 0, 4, 4 }, { 0, 1, 4, 5 }, { 0, 1, 4, 5 } }, o1[8][4] = { { 0, 4, 4, 5 }, { 0, 4, 4, 4 }, { 0, 5, 5, 5 }, { 0, 0, 0, 0 }, { 0, 0, 0, 4 }, { 0, 0, 0, 5 }, { 4, 4, 4, 0 }, { 5, 5, 5, 0 } };
    if (comps == 4) order4(m, o); else if (comps == 3) { o[0] = m & 1 ? 2 : 0; o[1] = 1; o[2] = m & 1 ? 0 : 2; o[3] = 5; } else memcpy(o, comps == 2 ? o2[m & 7] : o1[m & 7], 4);
}
static void setorder(u32 t, const u8 *o) { s32 v[4]; for (int i = 0; i < 4; i++) v[i] = o[i] == 4 ? 0 : o[i] == 5 ? 1 : 0x1903 + o[i]; glTextureParameteriv(t, 0x8E46, v); }
static u32 chans(u32 comps, u32 m) { return comps == 4 || comps == 3 ? comps : comps == 2 ? (m == 0 || m > 5 ? 2 : 4) : m == 0 ? 1 : 4; }
static u32 unzip(u32 x, u32 y, u32 lw, u32 lh) {          /* position in the interleaved order: y in the even bits, x in the odd ones, the longer side's rest on top */
    u32 r = 0, n = lw < lh ? lw : lh; for (u32 i = 0; i < n; i++) r |= (y >> i & 1) << 2 * i | (x >> i & 1) << (2 * i + 1); return r | (lw > lh ? x >> n : y >> n) << 2 * n;
}
static u32 l2up(u32 x) { u32 k = 0; while ((1u << k) < x) k++; return k; }
static void gather(u8 *d, const u8 *s, u32 w, u32 h, u32 by, u32 type, u32 stride) {      /* one picture in plain rows (w, h in pixels, or in blocks) */
    if (type == 0xC0000000u || type == 0x60000000u) { for (u32 y = 0; y < h; y++) memcpy(d + y * w * by, s + (u64)y * stride, w * by); return; }
    if (type == 0x80000000u) { u32 tw = (w + 31) / 32; for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) memcpy(d + (y * w + x) * by, s + (((y / 32 * tw + x / 32) * 1024) + (y & 31) * 32 + (x & 31)) * (u64)by, by); return; }
    static u32 xt[4096], yt[4096]; u32 lw = l2up(w), lh = l2up(h); for (u32 x = 0; x < w; x++) xt[x] = unzip(x, 0, lw, lh); for (u32 y = 0; y < h; y++) yt[y] = unzip(0, y, lw, lh);
    if (by == 16) { for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { ((u64 *)d)[(y * w + x) * 2] = ((const u64 *)s)[(yt[y] | xt[x]) * 2]; ((u64 *)d)[(y * w + x) * 2 + 1] = ((const u64 *)s)[(yt[y] | xt[x]) * 2 + 1]; } }
    else if (by == 8) { for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) ((u64 *)d)[y * w + x] = ((const u64 *)s)[yt[y] | xt[x]]; }
    else if (by == 4) { for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) ((u32 *)d)[y * w + x] = ((const u32 *)s)[yt[y] | xt[x]]; }
    else for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) for (u32 b = 0; b < by; b++) d[(y * w + x) * by + b] = s[(yt[y] | xt[x]) * by + b];
}
/* PVRTC 1 and 2 (4 and 2 bits per pixel): each 8-byte word holds two colours and the mix per pixel; the colours are blended between word centres */
static void pv_col(u32 c, int b, int v2, s32 *o) {
    u32 x = b ? c >> 16 & 0x7FFF : c & 0x7FFE; int op = v2 ? c >> 31 : b ? c >> 31 : c >> 15 & 1;
    if (op) { o[0] = x >> 10 & 31; o[1] = x >> 5 & 31; o[2] = x & 31; if (!b) o[2] = (o[2] & 30) | o[2] >> 4; o[3] = 15; }
    else { u32 a = x >> 12 & 7, r = x >> 8 & 15, g = x >> 4 & 15, l = x & 15; o[0] = r << 1 | r >> 3; o[1] = g << 1 | g >> 3; o[2] = b ? l << 1 | l >> 3 : (l & 14) << 1 | l >> 2; o[3] = a << 1 | (v2 && b); }
}
typedef struct { u8 *out; const u64 *s; const u8 *md; const u32 *ux, *uy; const s32 *wc; u32 W, H, w, h, bw, nx, ny; int two, v2; } PVJOB; static PVJOB pvj;
static int pv_slow_now; static int pv_fast(void) { static int f = -1; if (f < 0) f = !exists("slowpvrtc.txt"); return f && !pv_slow_now; }
static void pv_rows_fast(u32 y0, u32 y1) {      /* the same as pv_rows with sizes that are powers of two: masks and shifts instead of ~10 divisions a pixel (frame drops, Dec 19) */
    u8 *out = pvj.out; const u64 *s = pvj.s; const u8 *md = pvj.md; const u32 *ux = pvj.ux, *uy = pvj.uy; const s32 *wc = pvj.wc; u32 W = pvj.W, w = pvj.w, h = pvj.h, bw = pvj.bw, nx = pvj.nx, ny = pvj.ny; int two = pvj.two, v2 = pvj.v2;
    u32 sh = bw == 8 ? 3 : 2, mw = w - 1, mh = h - 1, mx = nx - 1, my = ny - 1, hb = bw / 2;
    for (u32 y = y0; y < y1; y++) {
        u32 py = (y + h - 2) & mh, v = py & 3, wy0 = py >> 2, wy1 = (wy0 + 1) & my; const s32 *r0 = wc + wy0 * nx * 8, *r1 = wc + wy1 * nx * 8; const u8 *mr = md + y * w; u8 *o = out + y * W * 4;
        for (u32 x = 0; x < W; x++, o += 4) {
            u32 px = (x + w - hb) & mw, u = px & (bw - 1), wx0 = px >> sh, wx1 = (wx0 + 1) & mx; const s32 *c[4] = { r0 + wx0 * 8, r0 + wx1 * 8, r1 + wx0 * 8, r1 + wx1 * 8 };
            u32 mm = mr[x], m = mm & 15; int hole = !two && mm & 0x80, hard = v2 && ((u32)(s[ux[wx0] | uy[wy0]] >> 32) >> 15 & 1); u32 nr = (u >= hb) | (v >= 2) << 1;
            s32 a0 = (s32)((bw - u) * (4 - v)), a1 = (s32)(u * (4 - v)), a2 = (s32)((bw - u) * v), a3 = (s32)(u * v);
            for (u32 i = 0; i < 4; i++) { s32 e[2]; for (u32 k = 0; k < 2; k++) { u32 j = k * 4 + i; s32 t = hard ? c[nr][j] * (s32)(bw * 4) : c[0][j] * a0 + c[1][j] * a1 + c[2][j] * a2 + c[3][j] * a3;
                    e[k] = i == 3 ? (two ? (t >> 1) + (t >> 5) : t + (t >> 4)) : two ? (t >> 2) + (t >> 7) : (t >> 1) + (t >> 6); }
                o[i] = (u8)((e[0] * (8 - (s32)m) + e[1] * (s32)m) / 8); }
            if (hole) o[3] = 0;
        }
    }
}
static void pv_rows(u32 y0, u32 y1) {      /* pvrtc's last step for rows y0..y1 (run on several cores) */
    u8 *out = pvj.out; const u64 *s = pvj.s; const u8 *md = pvj.md; const u32 *ux = pvj.ux, *uy = pvj.uy; const s32 *wc = pvj.wc; u32 W = pvj.W, w = pvj.w, h = pvj.h, bw = pvj.bw, nx = pvj.nx, ny = pvj.ny; int two = pvj.two, v2 = pvj.v2; (void)W;
    for (u32 y = y0; y < y1; y++) for (u32 x = 0; x < W; x++) {
        u32 px = (x + w - bw / 2) % w, py = (y + h - 2) % h, u = px % bw, v = py % 4; px /= bw; py /= 4; s32 c[4][2][4]; u32 f = 0;
        for (u32 k = 0; k < 4; k++) { u32 wx = (px + (k & 1)) % nx, wy = (py + (k >> 1)) % ny; if (!k) f = (u32)(s[ux[wx] | uy[wy]] >> 32); memcpy(c[k], wc + (wy * nx + wx) * 8, 32); }
        u32 m = md[y * w + x] & 15; int hole = !two && md[y * w + x] & 0x80, hard = v2 && f >> 15 & 1; u32 nr = (u >= bw / 2) | (v >= 2) << 1;
        for (u32 i = 0; i < 4; i++) {
            s32 e[2]; for (u32 k = 0; k < 2; k++) { s32 t = hard ? c[nr][k][i] * (s32)(bw * 4) : (s32)((c[0][k][i] * (bw - u) + c[1][k][i] * u) * (4 - v) + (c[2][k][i] * (bw - u) + c[3][k][i] * u) * v); e[k] = i == 3 ? (two ? (t >> 1) + (t >> 5) : t + (t >> 4)) : two ? (t >> 2) + (t >> 7) : (t >> 1) + (t >> 6); }
            out[(y * W + x) * 4 + i] = (u8)((e[0] * (8 - (s32)m) + e[1] * (s32)m) / 8);
        }
        if (hole) out[(y * W + x) * 4 + 3] = 0;
    }
}
static volatile int pv_phase, pv_p2;      /* 1: each block's colours and the modulation bits (block rows), 2: the pixels (rows) */
static void pv_prep(u32 b0, u32 b1) {
    const u64 *s = pvj.s; u8 *md = (u8 *)pvj.md; const u32 *ux = pvj.ux, *uy = pvj.uy; s32 *wc = (s32 *)pvj.wc; u32 w = pvj.w, bw = pvj.bw, nx = pvj.nx, ny = pvj.ny; int two = pvj.two, v2 = pvj.v2; static const u8 m0[4] = { 0, 3, 5, 8 }, m1[4] = { 0, 4, 0x84, 8 };
    for (u32 y = b0; y < b1; y++) for (u32 x = 0; x < nx; x++) {
        u64 q = s[ux[x % nx] | uy[y % ny]]; u32 m = (u32)q, f = (u32)(q >> 32) & 1; s32 *oc = wc + (y * nx + x) * 8; pv_col((u32)(q >> 32), 0, v2, oc); pv_col((u32)(q >> 32), 1, v2, oc + 4);
        for (u32 j = 0; j < 4; j++) for (u32 i = 0; i < bw; i++) {
            u8 *o = md + (y * 4 + j) * w + x * bw + i; if (!two) { u32 k = m >> 2 * (j * 4 + i) & 3; *o = f ? m1[k] : m0[k]; continue; }
            if (!f) { *o = m >> (j * 8 + i) & 1 ? 8 : 0; continue; } if ((i ^ j) & 1) { *o = 0x40 | (!(m & 1) ? 0 : m >> 20 & 1 ? 1 : 2); continue; }
            u32 at = 2 * (j * 4 + i / 2), k = m >> at & 3; if (!at || (at == 20 && m & 1)) k = k & 2 | k >> 1; *o = m0[k];
        }
    }
}
static void pv_part(u32 k, u32 parts) { u32 n = pv_phase == 1 ? pvj.ny : pvj.H, a = n * k / parts, b = n * (k + 1) / parts; if (pv_phase == 1) pv_prep(a, b); else if (pv_p2) pv_rows_fast(a, b); else pv_rows(a, b); }
static HANDLE pv_go[8], pv_done[8]; static u32 pv_n;
static u32 pv_worker(void *a) { u32 k = (u32)(u64)a; for (;;) { WaitForSingleObject(pv_go[k], 0xFFFFFFFF); pv_part(k + 1, pv_n + 1); SetEvent(pv_done[k]); } }
static void pv_all(void) {      /* all rows: this thread does the first share, up to 7 helpers the rest (onecore.txt = one thread) */
    static int init; if (!init) { init = 1; pv_n = exists("onecore.txt") ? 0 : 7; for (u32 k = 0; k < pv_n; k++) { pv_go[k] = CreateEventA(0, 0, 0, 0); pv_done[k] = CreateEventA(0, 0, 0, 0); CreateThread(0, 0x10000, pv_worker, (void *)(u64)k, 0, 0); } }
    u32 n = pvj.H >= 64 ? pv_n : 0; if (!n) { pv_part(0, 1); return; } for (u32 k = 0; k < n; k++) SetEvent(pv_go[k]); pv_part(0, pv_n + 1); for (u32 k = 0; k < n; k++) WaitForSingleObject(pv_done[k], 0xFFFFFFFF);
}
static void pvrtc1(u8 *out, const u8 *src, u32 W, u32 H, int two, int v2);
static void pvrtc(u8 *out, const u8 *src, u32 W, u32 H, int two, int v2) {      /* the first big picture is made both ways and compared (log "[pvrtc]") */
    static int tested; if (tested < 3 && W >= 256 && H >= 256 && W * H <= 2048 * 2048 && pv_fast()) { tested++; static u8 *b; if (!b) b = VirtualAlloc(0, 2048 * 2048 * 4, 0x3000, 4); u64 a0 = now_us(); pvrtc1(out, src, W, H, two, v2); u64 a1 = now_us(); pv_slow_now = 1; pvrtc1(b, src, W, H, two, v2); pv_slow_now = 0; u64 a2 = now_us();
        u32 d = 0; for (u32 i = 0; i < W * H * 4; i++) d += out[i] != b[i]; lg("[pvrtc] %ux%u %s: new way %u us, old way %u us, %u bytes differ", W, H, two ? "2 bit" : "4 bit", (u32)(a1 - a0), (u32)(a2 - a1), d); return; }
    pvrtc1(out, src, W, H, two, v2);
}
static void pvrtc1(u8 *out, const u8 *src, u32 W, u32 H, int two, int v2) {
    u32 bw = two ? 8 : 4, nx = (W + bw - 1) / bw, ny = (H + 3) / 4; if (nx < 2) nx = 2; if (ny < 2) ny = 2; u32 lx = l2up(nx), ly = l2up(ny), w = nx * bw, h = ny * 4; const u64 *s = (const u64 *)src;
    static u8 *md; static u32 mn; if (w * h > mn) { mn = w * h; md = VirtualAlloc(0, mn, 0x3000, 4); } static const u8 m0[4] = { 0, 3, 5, 8 }, m1[4] = { 0, 4, 0x84, 8 };
    static u32 *ux, *uy, un; static s32 *wc; static u32 wn; if (nx > un || ny > un) { un = nx > ny ? nx : ny; ux = VirtualAlloc(0, un * 8, 0x3000, 4); uy = ux + un; }      /* speed: word places by table, each word's two colours once */
    for (u32 x = 0; x < nx; x++) ux[x] = unzip(x, 0, lx, ly); for (u32 y = 0; y < ny; y++) uy[y] = unzip(0, y, lx, ly);
    if (nx * ny > wn) { wn = nx * ny; wc = VirtualAlloc(0, wn * 8 * 4, 0x3000, 4); }
#define PW(x, y) s[ux[(x) % nx] | uy[(y) % ny]]
    pvj = (PVJOB){ out, s, md, ux, uy, wc, W, H, w, h, bw, nx, ny, two, v2 }; pv_p2 = pv_fast() && !(w & (w - 1)) && !(h & (h - 1)) && !(nx & (nx - 1)) && !(ny & (ny - 1));
    if (pv_fast()) { pv_phase = 1; if (ny >= 16) { u32 sv = pvj.H; pvj.H = 64; pv_all(); pvj.H = sv; } else pv_prep(0, ny); }      /* the block step on every core too (pv_all splits when H >= 64) */
    else { for (u32 y = 0; y < ny; y++) for (u32 x = 0; x < nx; x++) { u32 q = (u32)(PW(x, y) >> 32); s32 *o = wc + (y * nx + x) * 8; pv_col(q, 0, v2, o); pv_col(q, 1, v2, o + 4); }
    for (u32 y = 0; y < ny; y++) for (u32 x = 0; x < nx; x++) {
        u64 q = PW(x, y); u32 m = (u32)q, f = (u32)(q >> 32) & 1;
        for (u32 j = 0; j < 4; j++) for (u32 i = 0; i < bw; i++) {
            u8 *o = md + (y * 4 + j) * w + x * bw + i; if (!two) { u32 k = m >> 2 * (j * 4 + i) & 3; *o = f ? m1[k] : m0[k]; continue; }
            if (!f) { *o = m >> (j * 8 + i) & 1 ? 8 : 0; continue; } if ((i ^ j) & 1) { *o = 0x40 | (!(m & 1) ? 0 : m >> 20 & 1 ? 1 : 2); continue; }
            u32 at = 2 * (j * 4 + i / 2), k = m >> at & 3; if (!at || (at == 20 && m & 1)) k = k & 2 | k >> 1; *o = m0[k];
        }
    }
    }
    if (two) for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { u8 *o = md + y * w + x; if (!(*o & 0x40)) continue; u32 u = md[(y + h - 1) % h * w + x] & 15, d = md[(y + 1) % h * w + x] & 15, l = md[y * w + (x + w - 1) % w] & 15, r = md[y * w + (x + 1) % w] & 15; *o = 0x20 | ((*o & 3) == 0 ? (u + d + l + r + 2) / 4 : (*o & 3) == 1 ? (u + d + 1) / 2 : (l + r + 1) / 2); }
    pvj = (PVJOB){ out, s, md, ux, uy, wc, W, H, w, h, bw, nx, ny, two, v2 }; pv_phase = 2; pv_all();
}
static u32 tstride(const u32 *w) { return ((w[0] >> 9 & 1) | (w[0] >> 10 & 3) << 1 | (w[0] >> 17 & 15) << 3 | (w[0] >> 21 & 63) << 7 | (w[0] >> 1 & 1) << 13) * 4 + 4; }
static void tdim(const u32 *w, u32 *x, u32 *y) { u32 k = w[1], t = k & 0xE0000000u; if (t == 0 || t == 0x40000000u) *x = 1u << (k >> 16 & 15), *y = 1u << (k & 15); else *x = (k >> 12 & 0xFFF) + 1, *y = (k & 0xFFF) + 1; }
static u32 levelsize(u32 w, u32 h, u32 t, u32 type, u32 stride, u32 *row) {
    if (tfmt[t].block == 2) { u32 a = (w + (tfmt[t].f & 1 ? 3 : 7)) / (tfmt[t].f & 1 ? 4 : 8), b = (h + 3) / 4; if (a < 2) a = 2; if (b < 2) b = 2; *row = 0; return (1u << l2up(a)) * (1u << l2up(b)) * 8; }
    u32 by = tfmt[t].bytes, bw = tfmt[t].block ? (w + 3) / 4 : w, bh = tfmt[t].block ? (h + 3) / 4 : h; *row = bw * by;
    if (type == 0xC0000000u) { *row = stride; return stride * bh; } if (type == 0x60000000u) { *row = (tfmt[t].block ? bw : (w + 7) & ~7u) * by; return *row * bh; }
    if (type == 0x80000000u) return ((bw + 31) & ~31u) * ((bh + 31) & ~31u) * by; return (1u << l2up(bw)) * (1u << l2up(bh)) * by;
}
static u32 sumup(u32 a, u32 n) {                          /* all of a texture up to 1 MB, spots of a bigger one */
    u64 h = 1469598103934665603ull; const u8 *p = G(a); if (n > 16384 && n <= 1u << 20) {      /* four lanes at once; the texts' letters arrive one by one in textures of this size */
        u64 v[4] = { h, h ^ 1, h ^ 2, h ^ 3 }; for (u32 i = 0; i + 32 <= n; i += 32) { const u64 *q = (const u64 *)(p + i); for (u32 k = 0; k < 4; k++) { v[k] = (v[k] ^ q[k]) * 0x9E3779B97F4A7C15ull; v[k] ^= v[k] >> 29; } } for (u32 k = 0; k < 4; k++) h = (h ^ v[k]) * 0x9E3779B97F4A7C15ull, h ^= h >> 29;
    } else if (n <= 16384) { for (u32 i = 0; i + 8 <= n; i += 8) h = (h ^ *(const u64 *)(p + i)) * 0x9E3779B97F4A7C15ull, h ^= h >> 29; } else for (u32 i = 0; i < 1024; i++) h = (h ^ *(const u64 *)(p + ((u64)(n - 8) * i / 1023 & ~7ull))) * 0x9E3779B97F4A7C15ull, h ^= h >> 29;
    return (u32)(h ^ h >> 32);
}
static void said_fmt(u32 f, const u32 *w) { static u32 said[8]; if (said[f >> 5] >> (f & 31) & 1) return; said[f >> 5] |= 1u << (f & 31); lg("texture format %02x is not known (%08x %08x %08x %08x)", f, w[0], w[1], w[2], w[3]); }
static void bmp(const char *name, const u8 *p, u32 w, u32 h); void fmtname(char *b, const char *f, ...);
/* The touch hand is shown as the key that does it, E (input.c: E touches the thing). Two pictures of the HUD, known by their contents (sumup):
   the round button on the thing (128x128, ring around a dark face, gold hand) and the white hand at the screen's edge (64x64; its arrow is a picture of its own).
   They are redrawn here from the game's own picture when it is made; nothing is stored. noekey.txt = the hands. */
enum { HASH_TOUCH_BUTTON = 0xB4D08019u, HASH_TOUCH_EDGE = 0x0C2424B0u, HASH_AXE_BUTTON = 0x0E07C64Bu };      /* the axe button (melee by touch) is not drawn: V / RB does it. axebutton.txt = drawn */
/* Dec 22: multiplayer has knife buttons of its own (HUD_MP.gfx VirtualButton_Melee_Human / _Chimera) in the axe button's place (900,357 of 960x544):
   known by the place, in both teams' versions. Nothing else of the HUD is that big there (the campaign's layout is the same file). */
static int axe_place(const float *b) { return b[0] > 885 && b[0] < 915 && b[1] > 342 && b[1] < 372 && b[2] > 56 && b[2] < 144 && b[3] > 56 && b[3] < 144; }
static int keep_axe(void) { static int k = -1; if (k < 0) k = exists("axebutton.txt"); return k; }
/* Dec 23 (user: "i want the e prompt to be square"): with the controller in use the sign is its button (input.c in_pad[B_TOUCH]): the PlayStation's four signs drawn here, other names in the game's font.
   sg_now = what is shown (0 = E); a change makes the two pictures again (sg_check, once a frame). */
static u32 sg_now; static u8 sg_mask[128 * 128];
static float sg_seg(float x, float y, float ax, float ay, float bx, float by) { float px = x - ax, py = y - ay, dx = bx - ax, dy = by - ay, h = (px * dx + py * dy) / (dx * dx + dy * dy); h = h < 0 ? 0 : h > 1 ? 1 : h; px -= dx * h; py -= dy * h; return px * px + py * py; }
static void sg_make(void);
static float e_cover(float x, float y, float cx, float cy, float s) {
    if (sg_now) { float a = 0, k = 128 / (s * 1.25f); for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { s32 u = (s32)((x + (i + 0.5f) / 4 - cx) * k + 64), v = (s32)((y + (j + 0.5f) / 4 - cy) * k + 64); if (u >= 0 && v >= 0 && u < 128 && v < 128) a += sg_mask[v * 128 + u]; } return a / (16 * 255.0f); }          /* 0..1: how much of the pixel (x, y) the letter E covers; s = its height */
    float a = 0; for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
        float u = (x + (i + 0.5f) / 4 - cx) / s + 0.36f, v = (y + (j + 0.5f) / 4 - cy) / s + 0.5f, k = 0.2f;      /* u 0..0.72 wide, v 0..1 high, k = stroke */
        int in = u >= 0 && u <= 0.72f && v >= 0 && v <= 1 && (u <= k || v <= k || v >= 1 - k || (v >= 0.5f - k / 2 && v <= 0.5f + k / 2 && u <= 0.64f));
        a += in; }
    return a / 16;
}
static float e_sqrt(float v) { if (v <= 0) return 0; float r = v > 1 ? v / 2 : 1; for (int i = 0; i < 20; i++) r = (r + v / r) / 2; return r; }
static void hd_load(TEX *x) {
    static int off = -1; if (off < 0) off = exists("nohd.txt"); if (off || !x->hash) return; char b[60], c[400]; fmtname(b, "hd\\%08x.raw", x->hash);
    HANDLE f = CreateFileA(path(c, b), 0x80000000u, 3, 0, 3, 0, 0); if (f == (HANDLE)-1) return; u32 wh[2] = { 0 }, n = 0; ReadFile(f, wh, 8, &n, 0);
    if (n != 8 || !wh[0] || !wh[1] || wh[0] > 4096 || wh[1] > 4096) { CloseHandle(f); return; } u32 sz = wh[0] * wh[1] * 4; u8 *p = VirtualAlloc(0, sz, 0x3000, 4); ReadFile(f, p, sz, &n, 0); CloseHandle(f);
    if (n == sz) { s32 sw[4]; glGetTextureParameteriv(x->tex, 0x8E46, sw); u32 lv = 1; while ((wh[0] | wh[1]) >> lv) lv++; u32 t2; glCreateTextures(0x0DE1, 1, &t2); glTextureStorage2D(t2, lv, 0x8058, wh[0], wh[1]);
        glTextureSubImage2D(t2, 0, 0, 0, wh[0], wh[1], 0x1908, 0x1401, p); glGenerateTextureMipmap(t2); glTextureParameteriv(t2, 0x8E46, sw); glDeleteTextures(1, &x->tex); x->tex = t2;
        static int nl; if (nl < 60) nl++, lg("[hd] picture %08x replaced by hd\\%08x.raw (%ux%u)", x->hash, x->hash, wh[0], wh[1]); }
    VirtualFree(p, 0, 0x8000);
}
static void e_icon(TEX *x, u32 W, u32 H) {
    static int on = -1; if (on < 0) on = !exists("noekey.txt"); int btn = x->hash == HASH_TOUCH_BUTTON, edge = x->hash == HASH_TOUCH_EDGE; if (!on || !(btn && W == 128 && H == 128) && !(edge && W == 64 && H == 64)) return;
    static u8 p[128 * 128 * 4]; glGetTextureImage(x->tex, 0, 0x1908, 0x1401, sizeof p, p); float c = (W - 1) / 2.0f;
    if (btn) for (u32 y = 0; y < H; y++) for (u32 i = 0; i < W; i++) {
        u8 *o = p + (y * W + i) * 4; float dx = i - c, dy = y - c, d = e_sqrt(dx * dx + dy * dy); if (d > 34.5f) continue;      /* the ring starts at 35 */
        float lit = -(dx + dy) / 48; if (lit < 0) lit = 0; float g = 18 + 50 * lit; o[0] = o[1] = o[2] = (u8)g; o[3] = (u8)(160 + 48 * d / 34.5f);      /* the face: dark, lighter to the top left */
        float sh = e_cover(i - 1.5f, y - 2.0f, c, c, 38), e = e_cover(i, y, c, c, 38); if (sh > 0) { float k = 1 - 0.6f * sh; o[0] = (u8)(o[0] * k); o[1] = (u8)(o[1] * k); o[2] = (u8)(o[2] * k); o[3] = (u8)(o[3] + (255 - o[3]) * sh * 0.5f); }
        if (e > 0) { float v = (y - (c - 19)) / 38; if (v < 0) v = 0; if (v > 1) v = 1; float gr[3] = { 206 + 24 * v, 186 + 33 * v, 123 + 58 * v };      /* gold, lighter downward as the hand was */
            for (int k = 0; k < 3; k++) o[k] = (u8)(o[k] * (1 - e) + gr[k] * e); o[3] = (u8)(o[3] * (1 - e) + 245 * e); }
    }
    if (edge) for (u32 y = 0; y < H; y++) for (u32 i = 0; i < W; i++) {
        u8 *o = p + (y * W + i) * 4; float s = 0; for (int j = -2; j <= 2; j++) for (int k = -2; k <= 2; k++) s += e_cover(i + k - 1.0f, y + j - 1.5f, c, c, 26); s /= 25;      /* soft shadow */
        float e = e_cover(i, y, c, c, 26), a = 110 * s; o[0] = o[1] = o[2] = (u8)(255 * e); o[3] = (u8)(a * (1 - e) + 255 * e);
    }
    u32 lv = l2up(W) + 1; glDeleteTextures(1, &x->tex); glCreateTextures(0x0DE1, 1, &x->tex); glTextureStorage2D(x->tex, lv, 0x8058, W, H); glTextureSubImage2D(x->tex, 0, 0, 0, W, H, 0x1908, 0x1401, p); glGenerateTextureMipmap(x->tex);
    x->checked = 1; static u32 n; if (n++ < 4) lg("touch hand drawn as the E key (%ux%u)", W, H);
}
static u32 g_f8tex = ~0u;      /* F8: the pictures of this frame are made again and written to tex\ */
static void texdump(TEX *x, u32 W, u32 H, u32 addr) {           /* test aid: texdump.txt writes every picture of up to 512x512 the first time it is made, as tex_ADDRESS_WxH.bmp */
    static int on = -1; static u8 *p; static u32 n; static u32 at; if (on < 0) { on = exists("texdump.txt"); at = on ? number("texdump.txt") : 0; } int f8 = frame == g_f8tex; if (!f8 && at > 1 && frame != at) return; if ((!on && !f8) || W > 512 || H > 512 || n >= 4000) return; if (!p) p = VirtualAlloc(0, 512 * 512 * 4, 0x3000, 4);
    char b[90]; glGetTextureImage(x->tex, 0, 0x1908, 0x1401, 512 * 512 * 4, p); for (u32 i = 0; i < W * H; i++) { u8 c = p[i * 4]; p[i * 4] = p[i * 4 + 2]; p[i * 4 + 2] = c; } fmtname(b, "tex\\tex_%x_%ux%u.bmp", addr, W, H); bmp(b, p, W, H); n++; lg("texdump: %s hash %x words %x %x", b, x->hash, x->w[0], x->w[1]);
}
/* Texture reuse (frame drops, Dec 19): the game swaps pictures in and out of the same memory, and each swap was unpacked again (a 1024x1024 PVRTC
   picture ~22 ms, [hitch] lines). A picture that took 3 ms or more to make is kept on the graphics card when its memory changes, keyed by its texture words
   and contents, and taken back when the same contents return. At most 192 pictures / 1 GB, the least recently used go first. notexcache.txt = off. Log "[texcache]". */
typedef struct { u32 k0, k1, h, tex, chk, mb; u64 used; } TCE; static TCE tce[192]; static u32 tc_mb, tc_hit, tc_miss, tc_put_n;
static int tc_on(void) { static int on = -1; if (on < 0) on = !exists("notexcache.txt"); return on; }
static u32 tc_take(u32 k0, u32 k1, u32 h, u32 *chk) { for (u32 i = 0; i < 192; i++) if (tce[i].tex && tce[i].h == h && tce[i].k0 == k0 && tce[i].k1 == k1) { u32 t = tce[i].tex; *chk = tce[i].chk; tc_mb -= tce[i].mb; tce[i].tex = 0; return t; } return 0; }
static void tc_put(u32 k0, u32 k1, u32 h, u32 tex, u32 chk, u32 mb) {
    while (tc_mb + mb > 1024) { u32 o = ~0u; for (u32 i = 0; i < 192; i++) if (tce[i].tex && (o == ~0u || tce[i].used < tce[o].used)) o = i; if (o == ~0u) break; glDeleteTextures(1, &tce[o].tex); tc_mb -= tce[o].mb; tce[o].tex = 0; }
    u32 v = ~0u; for (u32 i = 0; i < 192; i++) { if (!tce[i].tex) { v = i; break; } if (v == ~0u || tce[i].used < tce[v].used) v = i; }
    if (tce[v].tex) { glDeleteTextures(1, &tce[v].tex); tc_mb -= tce[v].mb; } tce[v] = (TCE){ k0, k1, h, tex, chk, mb, now_us() }; tc_mb += mb; tc_put_n++;
}
/* (Dec 20) texture uploads through a staging ring: glTextureSubImage2D from program memory took 11-35 ms for 0.25-4 MB (the driver copied while the GPU was busy: the
   last hitches). Now the unpacked picture is copied into a 64 MB persistently mapped pixel-unpack buffer and the upload reads from it, so the copy runs on the GPU side.
   Regions are reused only after their fence has passed. oldtexupload.txt = straight from memory. */
#define STG_MB 64
static u8 *stg_mem; static u32 stg_buf; static u64 stg_used; static struct { void *f; u64 end; } stg_fe[512]; static u32 stg_a, stg_b; static int stg_off = -1;
static u32 stg_put(const void *src, u32 n) {      /* returns the offset in the ring, ~0u when not usable */
    const u64 R = (u64)STG_MB << 20; if (stg_off < 0) { stg_off = exists("oldtexupload.txt"); if (!stg_off) { glGenBuffers(1, &stg_buf); glBindBuffer(0x88EC, stg_buf); glBufferStorage(0x88EC, (s64)R, 0, 0x0002 | 0x0040 | 0x0080); stg_mem = glMapBufferRange(0x88EC, 0, (s64)R, 0x0002 | 0x0040 | 0x0080); glBindBuffer(0x88EC, 0); if (!stg_mem) stg_off = 1; lg("[texup] staging ring %s", stg_mem ? "on (64 MB)" : "could not be made: straight uploads"); } }
    if (stg_off || n > R / 4) return ~0u; u64 p = stg_used % R; if (p + n > R) stg_used += R - p; p = stg_used % R; u64 end = stg_used + n;
    while (stg_a != stg_b && stg_fe[stg_a % 512].end + R < end + 256) { glClientWaitSync(stg_fe[stg_a % 512].f, 1, ~0ull); glDeleteSync(stg_fe[stg_a % 512].f); stg_a++; }
    memcpy(stg_mem + p, src, n); stg_used = (end + 255) & ~255ull; return (u32)p;
}
static void stg_fence(void) { if (stg_off || !stg_mem) return; if (stg_b - stg_a == 512) { glClientWaitSync(stg_fe[stg_a % 512].f, 1, ~0ull); glDeleteSync(stg_fe[stg_a % 512].f); stg_a++; } stg_fe[stg_b % 512].f = glFenceSync(0x9117, 0); stg_fe[stg_b % 512].end = stg_used; stg_b++; }
static int testing;      /* timelimit.txt: a test window takes no keys and no mouse from the player */
static u32 g_lasthash;      /* the content hash of the memory picture texture() returned last (0: none) */
static void sg_check(void) {
    static u32 last = ~0u; if (frame == last) return; last = frame; u32 s = in_dev && in_pad[B_TOUCH] ? in_pad[B_TOUCH] | (u32)in_pad_ps() << 16 : 0; if (s == sg_now) return; sg_now = s; sg_make(); lg("[prompt] the touch sign is now %x", s);
    for (u32 i = 1; i <= ntx; i++) if (tx[i].hash == HASH_TOUCH_BUTTON || tx[i].hash == HASH_TOUCH_EDGE) tx[i].hash ^= 1; for (u32 i = 0; i < 192; i++) if (tce[i].h == HASH_TOUCH_BUTTON || tce[i].h == HASH_TOUCH_EDGE) tce[i].h ^= 1;
}
static u32 texture(const u32 *w, int *nc) {
    sg_check();
    u32 k[3] = { w[0] & 0x801E0000u, w[1], w[2] & ~3u }, type = w[1] & 0xE0000000u, f = fkey(w); int t = tindex(f); if (type == 0xC0000000u) k[0] = w[0] & 0x87FE0E02u;
    *nc = 4; if (t < 0) { said_fmt(f, w); return 0; } *nc = (int)chans(tfmt[t].comps, w[3] >> 28 & 7);
    u32 sw = w[3] >> 28 & 7; k[0] |= sw; u32 hh = (k[0] * 31 ^ k[1] * 7 ^ k[2] >> 4) * 0x9E3779B1u >> 20; TEX *x = 0; for (u32 i = thead[hh]; i; i = tx[i].next) if (tx[i].w[0] == k[0] && tx[i].w[1] == k[1] && tx[i].w[2] == k[2]) { x = tx + i; break; }
    if (x && x->frame == frame) { g_lasthash = x->hash; return x->tex; }
    { static u32 dumpat = ~0u; if (dumpat == ~0u) dumpat = number("texdump.txt"); if (x && ((dumpat > 1 && frame == dumpat) || frame == g_f8tex)) x->hash ^= 1; }      /* texdump.txt with a frame number: that frame's pictures are made again, so they are written */
    u32 W, H, stride = 0; tdim(w, &W, &H); if (type == 0xC0000000u) stride = tstride(w); u32 faces = type == 0x40000000u || type == 0xE0000000u ? 6 : 1, lv = type == 0xC0000000u ? 1 : ((w[0] >> 17 & 15) + 1) & 15, total = 0, row; if (!lv) lv = 1; u32 ml = l2up(W > H ? W : H) + 1; if (W & (W - 1) || H & (H - 1)) ml = 32 - (u32)__builtin_clz(W > H ? W : H); if (lv > ml) lv = ml;
    for (u32 l = 0; l < lv; l++) total += levelsize(W >> l ? W >> l : 1, H >> l ? H >> l : 1, t, type, stride, &row); u32 facesz = faces == 6 && lv > 1 && W >= 32 ? (total + 2047) & ~2047u : total;
    if (!gmem_ok(k[2], facesz * (faces - 1) + total)) return 0;
    u64 tk_hash = now_us(); if (x) { x->frame = frame; u32 h = sumup(k[2], x->bytes); tk_hash = now_us() - tk_hash; if (h == x->hash) { g_lasthash = h; return x->tex; }
        static int every = -1; if (every < 0) every = exists("texevery.txt"); if (!every && x->cost > 40000 && frame - x->made < 10) { g_lasthash = x->hash; return x->tex; }      /* slow to make and changing: at most every 10th frame, the old picture meanwhile (texevery.txt = every change) */
        if (tc_on()) { u32 mb = (u32)((u64)W * H * 4 * faces * 4 / 3 >> 20) + 1, chk = 0, old = x->hash; if (x->cost >= 3000) { tc_put(k[0], k[1], old, x->tex, x->checked, mb); x->tex = 0; }
            u32 got = tc_take(k[0], k[1], h, &chk); { static u64 rep; if (now_us() - rep > 30000000) { rep = now_us(); lg("[texcache] last 30 s: %u pictures reused, %u made, %u kept; %u MB kept", tc_hit, tc_miss, tc_put_n, tc_mb); tc_hit = tc_miss = tc_put_n = 0; } }
            if (got) { if (x->tex) glDeleteTextures(1, &x->tex); x->tex = got; x->checked = chk; x->hash = h; x->made = frame; tc_hit++; g_lasthash = h; return got; }
            tc_miss++; if (!x->tex) { glCreateTextures(faces == 6 ? 0x8513 : 0x0DE1, 1, &x->tex); glTextureStorage2D(x->tex, lv, tfmt[t].gl, W, H); u8 o[4]; order(tfmt[t].comps, sw, o); setorder(x->tex, o); x->checked = 0; } }
        x->hash = h;
        if (x->checked) { x->checked = 0; glDeleteTextures(1, &x->tex); glCreateTextures(0x0DE1, 1, &x->tex); glTextureStorage2D(x->tex, lv, tfmt[t].gl, W, H); u8 o[4]; order(tfmt[t].comps, sw, o); setorder(x->tex, o); } }
    else {
        if (ntx + 1 >= NT) { lg("texture table full, starting over"); for (u32 i = 1; i <= ntx; i++) if (tx[i].tex) glDeleteTextures(1, &tx[i].tex); ntx = 0; memset(thead, 0, sizeof thead); }
        tk_hash = 0; x = tx + ++ntx; memset(x, 0, sizeof *x); memcpy(x->w, k, 12); x->next = thead[hh]; thead[hh] = ntx; x->bytes = facesz * (faces - 1) + total; x->frame = frame; x->hash = sumup(k[2], x->bytes);
        u32 gl = tfmt[t].gl; glCreateTextures(faces == 6 ? 0x8513 : 0x0DE1, 1, &x->tex); glTextureStorage2D(x->tex, lv, gl, W, H); u8 o[4]; order(tfmt[t].comps, sw, o); setorder(x->tex, o);
    }
    u64 tmk0 = now_us(), tk_dec = 0, tk_up = 0, tk_ext = 0; if (total * 16 + 65536 > tmpsize) { tmpsize = total * 16 + 65536; tmp = VirtualAlloc(0, tmpsize, 0x3000, 4); }
    for (u32 fc = 0; fc < faces; fc++) {
        u32 a = k[2] + fc * facesz;
        for (u32 l = 0; l < lv; l++) {
            u32 lw = W >> l ? W >> l : 1, lh = H >> l ? H >> l : 1, n = levelsize(lw, lh, t, type, stride, &row), bw = tfmt[t].block ? (lw + 3) / 4 : lw, bh = tfmt[t].block ? (lh + 3) / 4 : lh; u64 td0 = now_us(); if (tfmt[t].block == 2) pvrtc(tmp, G(a), lw, lh, !(tfmt[t].f & 1), tfmt[t].f > 0x81); else gather(tmp, G(a), bw, bh, tfmt[t].bytes, type, row); a += n; tk_dec += now_us() - td0; td0 = now_us();
            u32 upn = tfmt[t].block == 1 ? bw * bh * tfmt[t].bytes : tfmt[t].block == 2 ? lw * lh * 4 : bw * bh * tfmt[t].bytes, so = stg_put(tmp, upn); const void *src = tmp; if (so != ~0u) { glBindBuffer(0x88EC, stg_buf); src = (const void *)(u64)so; }
            if (tfmt[t].block == 1) { if (faces == 6) glCompressedTextureSubImage3D(x->tex, l, 0, 0, fc, lw, lh, 1, tfmt[t].gl, bw * bh * tfmt[t].bytes, src); else glCompressedTextureSubImage2D(x->tex, l, 0, 0, lw, lh, tfmt[t].gl, bw * bh * tfmt[t].bytes, src); }
            else if (faces == 6) glTextureSubImage3D(x->tex, l, 0, 0, fc, lw, lh, 1, tfmt[t].fmt, tfmt[t].type, src); else glTextureSubImage2D(x->tex, l, 0, 0, lw, lh, tfmt[t].fmt, tfmt[t].type, src);
            if (so != ~0u) glBindBuffer(0x88EC, 0);
            tk_up += now_us() - td0;
        }
    }
    stg_fence(); u64 te0 = now_us(); if (faces == 1) { texdump(x, W, H, k[2]); e_icon(x, W, H); hd_load(x); } tk_ext = now_us() - te0;
    if (now_us() - tmk0 > 12000) lg("[hitch] texture %ux%u fmt %x (block %d): unpack %u ms, upload %u ms, after %u ms, hash before %u ms", W, H, f, tfmt[t].block, (u32)(tk_dec / 1000), (u32)(tk_up / 1000), (u32)(tk_ext / 1000), (u32)(tk_hash / 1000));
    x->cost = (u32)(now_us() - tmk0); x->made = frame; g_lasthash = x->hash; return x->tex;
}
static struct { u32 key, id; } smp[512]; static u32 nsmp; static float g_aniso = 1;      /* texture filtering (graphics tab) */
static u32 sampler(const u32 *w, int linear_ok) {
    u32 strided = (w[1] & 0xE0000000u) == 0xC0000000u, u = w[0] >> 6 & 7, v = w[0] >> 3 & 7, mag = w[0] >> 12 & 3, mn = strided ? mag : w[0] >> 10 & 3, mip = strided ? 0 : w[0] >> 9 & 1, bias = strided ? 31 : w[0] >> 21 & 63, srgb = (w[0] >> 27 & 3) != 0, nomip = strided || (w[0] >> 17 & 15) == 0;
    u32 key = u | v << 3 | mag << 6 | mn << 8 | mip << 10 | bias << 11 | srgb << 17 | nomip << 18 | 1u << 31; for (u32 i = 0; i < nsmp; i++) if (smp[i].key == key) return smp[i].id;
    if (nsmp == 512) return smp[0].id; u32 s; glCreateSamplers(1, &s); smp[nsmp].key = key; smp[nsmp++].id = s; static const u16 ad[8] = { 0x2901, 0x8370, 0x812F, 0x8743, 0x2901, 0x812D, 0x812F, 0x812D };
    glSamplerParameteri(s, 0x2802, ad[u]); glSamplerParameteri(s, 0x2803, ad[v]); glSamplerParameteri(s, 0x2800, mag ? 0x2601 : 0x2600); glSamplerParameteri(s, 0x2801, nomip ? (mn ? 0x2601 : 0x2600) : (mn ? (mip ? 0x2703 : 0x2701) : (mip ? 0x2702 : 0x2700)));
    glSamplerParameterf(s, 0x8501, ((float)bias - 31) / 8); if (!nomip && mn && g_aniso > 1) glSamplerParameterf(s, 0x84FE, g_aniso); glSamplerParameteri(s, 0x8A48, srgb ? 0x8A49 : 0x8A4A); return s;
}

/* a surface read with another pixel format than it was drawn with: its bytes are turned into the new format by a small shader */
static u32 cvs, cfs[3], cpipe, vao0;
static u32 mk(u32 type, const char *s) { s32 ok; u32 p = glCreateShaderProgramv(type, 1, &s); glGetProgramiv(p, 0x8B82, &ok); if (!ok) { static char l[600]; s32 n; glGetProgramInfoLog(p, 500, &n, l); lg("own shader refused: %s", l); } return p; }
static void conv_init(void) {
    cvs = mk(0x8B31, "#version 450 core\nout gl_PerVertex{vec4 gl_Position;};void main(){gl_Position=vec4(gl_VertexID==1?3:-1,gl_VertexID==2?3:-1,0,1);}");
    cfs[0] = mk(0x8B30, "#version 450 core\nlayout(binding=0) uniform usampler2D T;layout(location=0) out vec4 c;void main(){ivec2 p=ivec2(gl_FragCoord.xy);uvec4 v=texelFetch(T,ivec2(p.x>>1,p.y),0);c=unpackUnorm4x8((p.x&1)==0?v.x|v.y<<16:v.z|v.w<<16);}");      /* four halves -> two pixels of four bytes */
    cfs[2] = mk(0x8B30, "#version 450 core\nlayout(binding=0) uniform usampler2D T;layout(location=0) uniform int h;layout(location=1) uniform int o;layout(location=0) out vec4 c;void main(){ivec2 q=ivec2(gl_FragCoord.xy);if(o!=99)q.x=clamp((q.x-o+4)/2-2,0,textureSize(T,0).x-1);uvec4 v=texelFetch(T,q,0);c=unpackUnorm4x8(h==0?v.x|v.y<<16:v.z|v.w<<16);}");      /* one of the two packed pixels, at full size */
    cfs[1] = mk(0x8B30, "#version 450 core\nlayout(binding=0) uniform sampler2D T;layout(location=0) out vec4 c;void main(){c=vec4(unpackHalf2x16(packUnorm4x8(texelFetch(T,ivec2(gl_FragCoord.xy),0))),0,1);}");                                       /* four bytes -> two halves */
    glGenProgramPipelines(1, &cpipe); glUseProgramStages(cpipe, 1, cvs); glGenVertexArrays(1, &vao0);
}
static u32 convert(SURF *s, u32 kind, u32 gl, u32 w, u32 h) {
    if (s->conv && s->convgl != gl) { glDeleteTextures(1, &s->conv); s->conv = 0; }
    if (!s->conv) { glCreateTextures(0x0DE1, 1, &s->conv); glTextureStorage2D(s->conv, 1, gl, w, h); s->convgl = gl; s->convver = s->ver - 1; }
    if (s->convver != s->ver) {
        s->convver = s->ver; u32 f; glCreateFramebuffers(1, &f); glNamedFramebufferTexture(f, 0x8CE0, s->conv, 0); glBindFramebuffer(0x8D40, f); glViewport(0, 0, w, h); glDisable(0x0C11); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0B44); glDisable(0x0BE2); glDisable(0x8DB9); glColorMask(1, 1, 1, 1);
        glUseProgramStages(cpipe, 2, cfs[kind]); glBindProgramPipeline(cpipe);  glBindTextureUnit(0, kind ? s->tex : s->raw); glBindSampler(0, 0); glBindVertexArray(vao0); glDrawArrays(4, 0, 3); glDeleteFramebuffers(1, &f);
    }
    return s->conv;
}
/* The game draws some pictures as four halves per pixel and reads them as two pixels of four bytes side by side (its G-buffer: colour and
   normal of one pixel). It picks the one it wants by a quarter-pixel shift of the read, which only works at the Vita's own size. Drawn bigger, the
   two are split into two pictures of full size, and a read takes the colour one (h 1) when it decodes sRGB, the other (h 0) when not: so this
   game's reads do (9d6e2882, 202531b4, e0ec4f79 and the lights). oldpacked.txt = the side-by-side way at any size. */
static u32 halfconv(SURF *s, u32 h) {
    static int old = -1; if (old < 0) old = exists("oldhalf.txt"); u32 w = s->w * s->sc * (old ? 1 : 2), hh = s->h * s->sc;
    /* The game picks a half by a shift of a quarter of ITS pixel: half 1 to the right, half 0 to the left. At 2x that is half of our pixel, exactly on the border of two:
       rounding sometimes took the neighbour (white dots and lines where the upgrade icon's plate, alpha 255, meets the cube, whose light pass takes alpha x 25 as glow; Dec 22).
       So the picture is twice as wide and moved by the shift: both sides of that border are the right pixel. oldhalf.txt = as before. */
    if (!s->half[h]) { glCreateTextures(0x0DE1, 1, &s->half[h]); glTextureStorage2D(s->half[h], 1, 0x8C43, w, hh); s->halfver[h] = s->ver - 1; }
    if (s->halfver[h] != s->ver) {
        s->halfver[h] = s->ver; u32 f; glCreateFramebuffers(1, &f); glNamedFramebufferTexture(f, 0x8CE0, s->half[h], 0); glBindFramebuffer(0x8D40, f); glViewport(0, 0, w, hh); glDisable(0x0C11); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0B44); glDisable(0x0BE2); glDisable(0x8DB9); glColorMask(1, 1, 1, 1);
        glUseProgramStages(cpipe, 2, cfs[2]); glBindProgramPipeline(cpipe); glProgramUniform1i(cfs[2], 0, (s32)h); glProgramUniform1i(cfs[2], 1, old ? 99 : h ? (s32)(s->sc / 2) : -(s32)(s->sc / 2)); glBindTextureUnit(0, s->raw); glBindSampler(0, 0); glBindVertexArray(vao0); glDrawArrays(4, 0, 3); glDeleteFramebuffers(1, &f);
    }
    return s->half[h];
}
/* texture words -> what to bind: a surface that was drawn, or a picture from memory */
static u32 resolve(const u32 *w, int *nc, u32 *depthkind) {
    u32 a = w[2] & ~3u, f = fkey(w), sw = w[3] >> 28 & 7, W, H; SURF *s = 0; int isd = 0; *depthkind = 0; tdim(w, &W, &H);
    for (u32 i = 0; i < ncs; i++) if (cs[i].tex && cs[i].addr == a && cs[i].ver && (!s || cs[i].ver > s->ver)) s = cs + i;
    for (u32 i = 0; i < nds; i++) if (ds[i].tex && ds[i].addr == a && a && ds[i].ver && (!s || ds[i].ver > s->ver)) { s = ds + i; isd = 1; }
    if (s) {
        u32 by = 4; if (!isd) for (u32 k = 0; k < sizeof cfmt / sizeof *cfmt; k++) if (cfmt[k].base == CBASE(s->fmt)) by = cfmt[k].bytes;
        if (probe(a, s->stride * by * s->h) != s->mem) { static u32 n; if (n++ < 20) lg("surface at %x: the game has written over it", a); drop(s); s = 0; }
    }
    if (!s) return texture(w, nc); g_lasthash = 0;
    s->used = frame; *depthkind = (u32)isd + 1;
    if (isd) { *nc = 1; return s->tex; }
    int t = tindex(f); u8 o[4], r[4]; u32 comps = t < 0 ? 4 : tfmt[t].comps; *nc = (int)chans(comps, sw); order(comps, sw, o); u32 tex = s->tex, gl = t < 0 ? 0 : tfmt[t].gl;
    if (gl != s->gl) {
        if (s->gl == 0x881A && gl == 0x8C43 && s->raw) { static int old = -1; if (old < 0) old = exists("oldpacked.txt"); { extern u32 r_qlog; if (r_qlog && frame == r_qlog - 1) lg("[centre] G-buffer %x read as half %u (texture words %x %x)", a, (w[0] >> 27 & 3) != 0, w[0], w[1]); } tex = s->sc > 1 && !old ? halfconv(s, (w[0] >> 27 & 3) != 0) : convert(s, 0, 0x8C43, s->w * 2 * s->sc, s->h * s->sc); setorder(tex, o); return tex; }
        if (s->gl == 0x8C43 && gl == 0x822F) { tex = convert(s, 1, 0x822F, s->w * s->sc, s->h * s->sc); setorder(tex, o); return tex; }
        static u32 said[8]; if (!(said[f >> 5] >> (f & 31) & 1)) { said[f >> 5] |= 1u << (f & 31); lg("surface at %x, format %x, is read as texture format %02x: not handled", a, s->fmt, f); }
    }
    for (int i = 0; i < 4; i++) { r[i] = o[i]; if (o[i] < 4) for (int c = 0; c < 4; c++) if (s->order[c] == o[i]) r[i] = (u8)c; }
    if (s->convsw != ((u32)r[0] | r[1] << 4 | r[2] << 8 | r[3] << 12 | 1 << 16)) { s->convsw = r[0] | r[1] << 4 | r[2] << 8 | r[3] << 12 | 1 << 16; setorder(tex, r); }
    return tex;
}

/* ---- scenes and draws */
static SURF *cur, *curd; static u32 sx = 1, sy = 1, tw, th, vao, pipe; static u64 stat_draw;
static void scene(CMD *d) {
    u32 c = d->color[4]; u32 w = d->color[2] & 0xFFFF, h = d->color[2] >> 16, down = d->color[6]; sx = d->msaa >= 2 && !down ? 2 : 1; sy = d->msaa >= 1 && !down ? 2 : 1; tw = d->tw * sx; th = d->th * sy;
    if (c && (tw > w || th > h)) { tw = w; th = h; } u32 sc = scale_for(c ? w : tw, c ? h : th), lw = tw, lh = th; sx *= sc; sy *= sc; tw *= sc; th *= sc; ver++; cur = curd = 0; if (d->color[1] & 0x0C000000) { static u32 n; if (n++ < 4) lg("surface at %x is tiled or interleaved (%x): its bytes are not laid out that way here", c, d->color[1]); }
    u32 f = d->depth[0]; curd = surface(1, d->depth[1], lw, lh, f & 0xFFF, f, sc); curd->ver = ver; if (c) { cur = surface(0, c, w, h, d->color[3], d->color[0], sc); cur->ver = ver; }
    if (!d->depth[1] || !(d->depth[4] & 0x200)) { glDisable(0x0C11); glDepthMask(1); glStencilMask(255); float z = d->depth[1] ? *(float *)&d->depth[3] : 1.0f; glClearNamedFramebufferfi(fbo_get(cur, curd, 0), 0x84F9, 0, z, 0); }
}
static u32 cmpf(u32 k) { return 0x200 + (k & 7); }
static void side(u32 face, SIDE *s) {
    static const u16 op[8] = { 0x1E00, 0, 0x1E01, 0x1E02, 0x1E03, 0x150A, 0x8507, 0x8508 };
    glStencilFuncSeparate(face, cmpf(s->sfunc >> 25), s->sref, s->cmask); glStencilOpSeparate(face, op[s->sfail & 7], op[s->zfail & 7], op[s->pass & 7]); glStencilMaskSeparate(face, s->wmask);
}
static void toggle(u32 cap, int on) { if (on) glEnable(cap); else glDisable(cap); }
static int shotdraws;
/* Test aid: skipcycle.txt = "FIRST_FRAME hash hash ...": from that frame on, the picture of every 10th frame leaves out the draws of one fragment
   program after the other (0 = none), with shots.txt 10 the shots show what each one draws. The log says which shot left out which. */
static u32 sk_from, sk_n, sk_h[64];
static int skipped(u32 hash) {
    static int init; if (!init) { init = 1; char b[400], s[1200] = { 0 }; u32 n; HANDLE f = CreateFileA(path(b, "skipcycle.txt"), 0x80000000u, 3, 0, 3, 0, 0); if (f == (HANDLE)-1) return 0; ReadFile(f, s, 1199, &n, 0); CloseHandle(f);
        u32 v = 0, k = 0, any = 0; for (char *q = s;; q++) { int c = *q, d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d >= 0) { v = k == 0 ? v * 10 + d : v * 16 + d; any = 1; continue; } if (any) { if (k == 0) sk_from = v; else if (sk_n < 64) sk_h[sk_n++] = v; k++; } v = 0; any = 0; if (!c) break; }
        for (u32 i = 0; i < sk_n; i++) lg("skipcycle: shot %u leaves out fragment program %08x", sk_from + 10 * i + 10, sk_h[i]); }
    if (!sk_n || frame < sk_from || (frame + 1) % 10) return 0; u32 i = (frame + 1 - sk_from) / 10 - 1; return i < sk_n && sk_h[i] && sk_h[i] == hash;
}
#include "spec_reticle.h"
static float sym_dx, sym_dy;  static float gr_s, gr_cx, gr_cy;      /* Dec 21: a grenade icon (and its count) drawn smaller about the icon's middle (user); grenadesize.txt = percent, default 80 */      /* a second fire's symbol moved onto the crosshair (dodraw) */
static int keepcross2(void) { static int k = -1; if (k < 0) k = exists("crosswith2.txt"); return k; }      /* the normal crosshair hides while a second fire is held (the user); crosswith2.txt = kept */
static void dodraw(CMD *d) {
    sym_dx = sym_dy = 0;
    if (!curd) { dz_nodepth++; return; } SHREC *v = sh + d->vs, *f = sh + d->fs; if (skipped(f->hash)) { dz_skip++; return; } u32 ot = !cur ? 2 : cur->gl == 0x881A ? 0 : cur->gl == 0x8230 || cur->gl == 0x822E ? 1 : 2, raw = (f->flags & 8) && ot == 0 && cur; u32 vp = sh_prog(d->vs, 0), fp = sh_prog(d->fs, ot); if (!vp || !fp) return;
    u32 nc[2] = { 0, 0 }, bt[16];
    for (u32 u = 0; u < 16; u++) if (f->smp >> u & 1) { int n = 4; u32 dk; g_lasthash = 0; u64 rt0 = now_us(); u32 t = u < d->ntex ? resolve(d->tex[u], &n, &dk) : 0; { u64 e = now_us() - rt0; hz_tex += e; hz_ntex += e > 1000; static u32 nl; if (e > 20000 && nl < 60) { nl++; u32 W, H; tdim(d->tex[u], &W, &H); lg("[hitch] texture at %x, %ux%u, format word %08x %08x took %u ms (surface: %d)", d->tex[u][2], W, H, d->tex[u][0], d->tex[u][1], (u32)(e / 1000), dk); } } nc[u >> 3] |= (u32)n << (u & 7) * 4; bt[u] = t; { static int hl = -1; if (hl < 0) hl = exists("hudquads.txt"); static u32 nh; { extern volatile u64 g_slow_first; u64 h0 = g_slow_first, nw = now_us(); if (h0 && nw - h0 > 300000 && nw - h0 < 1300000 && !u && d->hbox[0] >= 0) aim_hud(d, t, g_lasthash); } { extern u32 r_qlog; if (r_qlog && frame <= r_qlog && !u && d->hbox[0] >= 0) hud_dump(d, t, g_lasthash); }
      if (hl && !u && d->hbox[0] >= 0 && nh < 3000) { nh++; lg("[hudquad] frame %u texture %08x at %d,%d size %dx%d", frame, g_lasthash, (int)d->hbox[0], (int)d->hbox[1], (int)d->hbox[2], (int)d->hbox[3]); } }
        if (!u && ring_hash(g_lasthash)) ring_learn(d->tex[0][2] & ~3u);
        /* Second fires' touch symbols (the user: gone): the crossed circle near the top (35f642dd, the drag-here-to-cancel spot) and the shell above the
           crosshair (180af7de there; the same picture at the ammo counter stays). The shell at the middle means the carbine's launcher aims: r_launch_t.
           keepaimsymbols.txt = the game's. */
        extern volatile u64 r_launch_t;
        /* Second fires' weapon symbols (the bullseye's target, the others'): the game draws them above the crosshair (e.g. 480,162); the user wants them as the
           reticle, so a symbol drawn there (x 400-560, y 90-240, at most 100 px) is moved onto the crosshair (480,272) through the viewport, only while a second fire is held (r_ring_mode 2; the objective marker ba92e979 sits there too). The carbine's shell
           (180af7de) stays out: it has the user's crosshair. aimsymbolsup.txt = where the game draws them. Log "[aimsym]". */
        if (!u && r_ring_mode == 2 && d->hbox[0] > 400 && d->hbox[0] < 560 && d->hbox[1] > 90 && d->hbox[1] < 240 && d->hbox[2] <= 100 && d->hbox[3] <= 100 && g_lasthash != 0x180AF7DEu && g_lasthash != 0x35F642DDu && g_lasthash != 0x42E369A0u && g_lasthash != 0x8E66644Cu && !ring_hash(g_lasthash)) {
            static int off = -1, nl; static u32 seen[16]; if (off < 0) off = exists("aimsymbolsup.txt");
            if (!off && spec_gun(g_lasthash) && d->hbox[2] > 50 && d->hbox[3] > 50 && (spec_of(g_lasthash) || (d->hbox[0] > 477 && d->hbox[0] < 483 && d->hbox[1] > 159 && d->hbox[1] < 165))) { if (!spec_of(g_lasthash)) hud_dump(d, t, g_lasthash); spec_note(g_lasthash); return; }      /* Dec 22: the line crosshairs */
            if (!off && g_lasthash != 0xBA92E979u) {      /* not the objective marker */ sym_dx = 480 - d->hbox[0]; sym_dy = 272 - d->hbox[1]; int k = 0; for (int i = 0; i < 16; i++) { if (seen[i] == g_lasthash) k = 1; if (!seen[i] && !k) { seen[i] = g_lasthash; break; } } if (!k && nl < 30) nl++, lg("[aimsym] symbol %08x at %d,%d (%dx%d) moved to the crosshair", g_lasthash, (int)d->hbox[0], (int)d->hbox[1], (int)d->hbox[2], (int)d->hbox[3]); } }
        if (!u && d->hbox[0] >= 0) { static float icx[4], icy[4]; static u32 ifr, ni; static int pct = -1; static u64 pt; if (now_us() - pt > 1000000) { pt = now_us(); pct = exists("grenadesize.txt") ? (int)number("grenadesize.txt") : 80; if (pct < 30 || pct > 150) pct = 80; }
            if (ifr != frame) ifr = frame, ni = 0;
            if (d->hbox[2] > 112 && d->hbox[2] < 144 && d->hbox[3] > 112 && d->hbox[3] < 144 && d->hbox[0] > 860 && d->hbox[0] < 940 && g_lasthash != HASH_AXE_BUTTON && !axe_place(d->hbox) && ni < 4) { icx[ni] = d->hbox[0]; icy[ni] = d->hbox[1]; ni++; gr_s = pct / 100.0f; gr_cx = d->hbox[0]; gr_cy = d->hbox[1]; }
            else if (d->hbox[2] <= 32 && d->hbox[3] <= 32) for (u32 i = 0; i < ni; i++) { float dx = d->hbox[0] - icx[i], dy = d->hbox[1] - icy[i]; if (dx * dx + dy * dy < 45 * 45) { gr_s = pct / 100.0f; gr_cx = icx[i]; gr_cy = icy[i]; break; } } }
        { extern u32 r_qlog; if (u && r_qlog && frame == r_qlog - 1 && (f->hash == 0xB3240B23u || f->hash == 0xE32BF268u)) lg("[F8] cube program %08x unit %u: texture %08x at %x", f->hash, u, g_lasthash, d->tex[u][2]); } { extern u32 r_qlog; if (!u && r_qlog && frame <= r_qlog) lg("[F8] frame %u texture %08x at %x quad %d,%d %dx%d vs %08x fs %08x", frame, g_lasthash, d->tex[0][2], (int)d->hbox[0], (int)d->hbox[1], (int)d->hbox[2], (int)d->hbox[3], sh[d->vs].hash, f->hash); }      /* F8 also lists the frame's pictures */
        if (!u && g_lasthash == 0xFC533C32u) { extern volatile u64 r_wcube_at; r_wcube_at = now_us(); }      /* the wheel's cube */
        if (!u && g_lasthash == 0x7B19EAB3u) { extern volatile u64 r_burr_at; r_burr_at = now_us(); }      /* the red icon while a Burr charge is out (input.c) */
        if (!u && (g_lasthash == 0x35F642DDu || (g_lasthash == 0x180AF7DEu && d->hbox[0] > 380 && d->hbox[0] < 580 && d->hbox[1] < 300))) { static int keep = -1; if (keep < 0) keep = exists("keepaimsymbols.txt");
            if (g_lasthash == 0x180AF7DEu) { r_launch_t = now_us(); if (!keep && !spec_old()) spec_note(g_lasthash); } if (!keep) return; }
        /* The crosshair is drawn from 8e66644c too, at the middle (d->mid, [cross] log Dec 19): kept.
           The special's touch button: a dark circle (42e369a0) with the special's symbol (8e66644c) above the crosshair, drawn as round meshes
           (vertex program cc5d3b21) at all times, and for one frame after a release by another program (521a75bf). Left out (the user). keepspecialbutton.txt = the game's. */
        { extern volatile u64 r_frag_t0, r_hedge_t0; if (!u && (r_frag_t0 || r_hedge_t0) && ((g_lasthash == 0x967DDFE3u) || (g_lasthash == 0x180AF7DEu && d->hbox[1] < 200))) { static int k = -1; if (k < 0) k = exists("keepgrenicon.txt"); if (!k) return; } }      /* a held grenade: its button's icon that slides in from the top right (user: gone; [grenhud] test, Dec 19) */
        if (!u && (g_lasthash == 0x42E369A0u || (g_lasthash == 0x8E66644Cu && (!d->mid || (r_ring_mode == 2 && !keepcross2()) || r_ring_mode == 1 || r_frag_t0)))) { static int keep = -1; if (keep < 0) keep = exists("keepspecialbutton.txt"); if (!keep) return; }
        /* The touch ring (the user: only a held grenade keeps it): any draw of a ring picture is left out unless a grenade is held. It also comes for a few
           frames after a second fire ends, not by the usual HUD path. noringfix.txt = the game's ring. */
        if (!u && (r_ring_mode != 1 || !keepgring())) { static int off = -1, nl; if (off < 0) off = exists("noringfix.txt"); u32 a0 = d->tex[0][2] & ~3u, k = ring_hash(g_lasthash); { int at = 0; for (u32 i = 0; i < 16; i++) at |= ring_addr[i] == a0 && a0;      /* a ring's address only counts while no other picture is known there */
              if (at && !k) { if (!g_lasthash) k = 1; else { static int nn; if (nn < 20) nn++, lg("[ring] picture %08x now at a ring's address %x: drawn", g_lasthash, a0); } } }
            if (k && !off) { if (nl < 20) nl++, lg("[ring] frame %u: ring picture %08x left out (mode %d, quad %d,%d %dx%d, fs %08x)", frame, g_lasthash, r_ring_mode, (int)d->hbox[0], (int)d->hbox[1], (int)d->hbox[2], (int)d->hbox[3], f->hash); return; } }
        if (!u && g_lasthash == HASH_TOUCH_BUTTON && d->hbox[0] >= 0 && d->hbox[2] < 200) { r_eprompt[0] = (s32)(d->hbox[0] * 2); r_eprompt[1] = (s32)(d->hbox[1] * 2); r_eprompt_t = now_us(); }      /* the E key's target */
        if (!u && (g_lasthash == HASH_AXE_BUTTON || axe_place(d->hbox)) && !keep_axe()) { static u32 said[4], ns; int k = 0; for (u32 i = 0; i < ns; i++) k |= said[i] == g_lasthash; if (!k && ns < 4) said[ns++] = g_lasthash, lg("[melee] button %08x at %d,%d (%dx%d) left out", g_lasthash, (int)d->hbox[0], (int)d->hbox[1], (int)d->hbox[2], (int)d->hbox[3]); return; } }
    /* Dec 21 (user: red vertical lines while hurt): the damage overlay 01b1e330 is drawn in pieces; its sampler repeats, so the column at each piece's edge took texels
       from the far side (red). Clamped to the edge; [seam] log (F8) found the draw. seamwrap.txt = the game's mode. */
    { static int keep = -1; static u64 kt; if (now_us() - kt > 1000000) kt = now_us(), keep = exists("seamwrap.txt"); static int nl;
      for (u32 u = 0; u < 16; u++) if (f->smp >> u & 1) { glBindTextureUnit(u, bt[u]); u32 w[4]; memcpy(w, d->tex[u], 16);
        if (u == 0 && g_lasthash == 0x01B1E330u && !keep) { if (nl < 3) nl++, lg("[seam] damage overlay: sampler modes u %u v %u -> clamp", w[0] >> 6 & 7, w[0] >> 3 & 7); w[0] = (w[0] & ~(0x3Fu << 3)) | 2u << 6 | 2u << 3; }
        glBindSampler(u, sampler(w, 1)); } }
    u32 fb = fbo_get(cur, curd, raw); glBindFramebuffer(0x8D40, fb);
    if (f->flags & 4 && cur) { glTextureBarrier(); glBindTextureUnit(15, raw ? cur->raw : cur->tex); static const u32 fw[4] = { 2 << 3 | 2 << 6, 0xC0000000u }; u32 k[4]; memcpy(k, fw, 16); glBindSampler(15, sampler(k, 0)); u8 id[4] = { 0, 1, 2, 3 }; if (!raw && cur->convsw != 0x13210) { cur->convsw = 0x13210; setorder(cur->tex, id); } }
    glUseProgramStages(pipe, 1, vp); glUseProgramStages(pipe, 2, fp); glBindProgramPipeline(pipe); if (f->flags & 64) glProgramUniform1uiv(fp, 0, 2, nc);
    glBindBufferRange(v->flags & 2 ? 0x90D2 : 0x8A11, 0, ringb, d->uoff[0], (v->umax ? v->umax * 4 + 15 : 16) & ~15u); glBindBufferRange(f->flags & 2 ? 0x90D2 : 0x8A11, 1, ringb, d->uoff[1], (f->umax ? f->umax * 4 + 15 : 16) & ~15u);
    /* the viewport */
    float xo = d->vp[0] * sx, xs = d->vp[1] * sx, yo = d->vp[2] * sy, ys = d->vp[3] * sy, zo = d->vp[4], zs = d->vp[5], V[4] = { 1, 1, 0, 0 };
    if (d->vpoff) { V[0] = 2.0f * sx / tw; V[1] = -2.0f * sy / th; V[2] = -1; V[3] = 1; xo = tw * .5f; xs = xo; yo = th * .5f; ys = -yo; zo = zs = .5f; }
    if (xs < 0) { V[0] = -1; xs = -xs; } if (ys > 0) V[1] = -V[1]; else ys = -ys;
    xo += sym_dx * sx; yo += sym_dy * sy; sym_dx = sym_dy = 0; if (gr_s > 0) { static int gl_; if (gl_ < 6) gl_++, lg("[grenade] picture %08x at %.1f,%.1f size %.1fx%.1f drawn at %.0f%% about %.0f,%.0f (viewport %.0f %.0f %.0f %.0f)", g_lasthash, d->hbox[0], d->hbox[1], d->hbox[2], d->hbox[3], gr_s * 100, gr_cx, gr_cy, xo, yo, xs, ys); if (gr_s != 1) { float px = gr_cx * sx, py = gr_cy * sy; xo = px + (xo - px) * gr_s; yo = py + (yo - py) * gr_s; xs *= gr_s; ys *= gr_s; } gr_s = 0; } glProgramUniform4fv(vp, 3, 1, V); glViewportIndexedf(0, xo - xs, yo - ys, xs * 2, ys * 2); glDepthRangef(zo - zs, zo + zs);
    u32 r[4] = { 0, 0, tw - 1, th - 1 }; if (d->clip == 0x80000000u) { r[0] = d->rect[0] * sx; r[1] = d->rect[1] * sy; if ((d->rect[2] + 1) * sx - 1 < r[2]) r[2] = (d->rect[2] + 1) * sx - 1; if ((d->rect[3] + 1) * sy - 1 < r[3]) r[3] = (d->rect[3] + 1) * sy - 1; }
    if (d->clip == 0x40000000u || (s32)(r[2] - r[0]) < 0 || (s32)(r[3] - r[1]) < 0) { dz_clip++; return; } glEnable(0x0C11); glScissor(r[0], r[1], r[2] - r[0] + 1, r[3] - r[1] + 1);
    /* fixed state */
    glEnable(0x0B71); glDepthFunc(cmpf(d->f.dfunc >> 22)); glDepthMask(!d->f.dwrite); toggle(0x0B44, d->cull != 0); if (d->cull) { glFrontFace(0x901); glCullFace(d->cull == 1 ? 0x405 : 0x404); }
    toggle(0x8037, d->f.bias || d->f.units); if (d->f.bias || d->f.units) glPolygonOffset((float)d->f.bias, (float)d->f.units);
    int st = d->f.sfunc != 0x0E000000 || d->f.sfail || d->f.zfail || d->f.pass || (d->twosided && (d->b.sfunc != 0x0E000000 || d->b.sfail || d->b.zfail || d->b.pass)); if (!d->f.sfunc && !d->f.cmask && !d->f.wmask) st = 0;
    toggle(0x0B90, st); if (st) { if (d->twosided) { side(0x404 + (0), &d->f); side(0x405, &d->b); glFrontFace(0x901); } else side(0x408, &d->f); }
    u32 bl = d->fblend, off = d->f.fpoff != 0 || !cur, m = d->fblended ? bl & 255 : 15; glColorMask(!off && m & 2, !off && m & 4, !off && m & 8, !off && m & 1);
    int blend = d->fblended && (bl >> 8 & 15 || bl >> 12 & 15) && !raw; toggle(0x0BE2, blend); toggle(0x8DB9, cur && cur->srgb && d->color[5] != 0);
    if (blend) {
        static const u16 eq[8] = { 0x8006, 0x8006, 0x800A, 0x800B, 0x8007, 0x8008, 0x8006, 0x8006 }, fa[16] = { 0, 1, 0x300, 0x301, 0x302, 0x303, 0x306, 0x307, 0x304, 0x305, 0x308, 0x304, 1, 1, 1, 1 }; u32 cf = bl >> 8 & 15, af = bl >> 12 & 15;
        glBlendEquationSeparate(eq[cf & 7], eq[af & 7]); glBlendFuncSeparate(cf ? fa[bl >> 16 & 15] : 1, cf ? fa[bl >> 20 & 15] : 0, af ? fa[bl >> 24 & 15] : 1, af ? fa[bl >> 28] : 0);
    }
    /* vertices */
    glBindVertexArray(vao); static u32 on; u32 now = 0;
    for (u32 i = 0; i < d->nstream; i++) glBindVertexBuffer(i, ringb, d->st[i].off, d->st[i].stride);
    for (u32 l = 0; l < v->nattr; l++) {
        u32 reg = v->attr[l] & 255, ty = v->attr[l] >> 8 & 15, rf = v->attr[l] >> 16 & 1, k = 0; while (k < d->nattr && d->attr[k].reg != reg) k++; if (k == d->nattr) continue; u32 b = 0; while (b < d->nstream && d->st[b].stream != d->attr[k].stream) b++; if (b == d->nstream) continue;
        static const u16 gt[11] = { 0x1401, 0x1400, 0x1403, 0x1402, 0x1401, 0x1400, 0x1403, 0x1402, 0x140B, 0x1406, 0x1405 }; static const u8 sz[11] = { 1, 1, 2, 2, 1, 1, 2, 2, 2, 4, 4 }; u32 fm = d->attr[k].format > 10 ? 10 : d->attr[k].format, n = d->attr[k].count;
        if (rf) glVertexAttribIFormat(l, (sz[fm] * n + 3) / 4, 0x1405, d->attr[k].offset); else if (ty == 7) glVertexAttribIFormat(l, n, fm < 8 ? gt[fm] : 0x1405, d->attr[k].offset); else glVertexAttribFormat(l, n, gt[fm], fm >= 4 && fm < 8, d->attr[k].offset);
        glVertexAttribBinding(l, b); now |= 1u << l;
    }
    for (u32 l = 0; l < 16; l++) if ((now ^ on) >> l & 1) { if (now >> l & 1) glEnableVertexAttribArray(l); else glDisableVertexAttribArray(l); } on = now;
    toggle(0x8642, (v->flags & 32) != 0); static const u8 pr[8] = { 4, 1, 0, 5, 6, 4, 4, 4 };
    glBindBuffer(0x8893, ringb); u32 gm = pr[d->prim >> 26 & 7], isz = d->i32 ? 4 : 2;
    /* A program that blends by reading the picture (flag 4) sees what earlier draws left, but within one draw OpenGL does not promise that a triangle
       sees the ones before it: smoke puffs drawn as many overlapping quads in one draw came out as squares (the card's tiles). Such draws of triangles go
       one quad (6 indices) at a time with a barrier in between. nofbsplit.txt = in one go. */
    static int split = -1; if (split < 0) split = !exists("nofbsplit.txt");
    if (split && f->flags & 4 && cur && gm == 4 && d->count > 6 && d->count <= 3072) { for (u32 i = 0; i < d->count; i += 6) { if (i) glTextureBarrier(); glDrawElementsBaseVertex(4, d->count - i < 6 ? d->count - i : 6, d->i32 ? 0x1405 : 0x1403, (void *)(d->ioff + i * isz), -(s32)d->stencil_ref); } stat_draw++; return; }
    glDrawElementsBaseVertex(gm, d->count, d->i32 ? 0x1405 : 0x1403, (void *)d->ioff, -(s32)d->stencil_ref); stat_draw++;
    { extern u32 r_qlog; static u32 pf, pn; if (r_qlog && frame == r_qlog - 1) { if (pf != frame) pf = frame, pn = 0; pn++; s32 vp[4]; glGetIntegerv(0x0BA2, vp); s32 fb = 0; glGetIntegerv(0x8CA6, &fb);      /* Dec 21: which draw makes the red lines at 30% / 70% of the width (F8) */
        if (vp[2] >= 400) { u8 px[2][3][4]; s32 xs[2] = { vp[0] + (s32)(vp[2] * 0.2995f), vp[0] + (s32)(vp[2] * 0.7f) }, yy = vp[1] + vp[3] * 2 / 5; glBindFramebuffer(0x8CA8, (u32)fb); for (int k = 0; k < 2; k++) glReadPixels(xs[k] - 1, yy, 3, 1, 0x1908, 0x1401, px[k]);
            lg("[seam] draw %u fb %d %dx%d vs %08x fs %08x: red at %d: %u %u %u, at %d: %u %u %u", pn, fb, vp[2], vp[3], sh[d->vs].hash, f->hash, xs[0], px[0][0][0], px[0][1][0], px[0][2][0], xs[1], px[1][0][0], px[1][1][0], px[1][2][0]);
            if (vp[2] >= 1200 && vp[2] < 1800 && fb) { static u8 *sp; if (!sp) sp = VirtualAlloc(0, 2048 * 1200 * 8, 0x3000, 4); int g = f->hash == 0xE32BF268u || f->hash == 0xB3240B23u; char nm[90], full[400]; u32 wr;      /* step_NN_PROGRAM_WxH.raw: RGBA8 after each pass (Dec 22, white dots on the cube); the cube's own draws: the packed words, and depth + stencil */
                for (int k = 0; k < 2; k++) { if (g) fmtname(nm, k ? "tex\\step_gbuf_ds.raw" : "tex\\step_gbuf.raw"); else if (k) fmtname(nm, "tex\\step_%u_%x_ds.raw", pn, f->hash); else fmtname(nm, "tex\\step_%u_%x.raw", pn, f->hash);
                    while (glGetError()) {} if (k) glReadPixels(vp[0], vp[1], vp[2], vp[3], 0x84F9, 0x84FA, sp); else if (g) glReadPixels(vp[0], vp[1], vp[2], vp[3], 0x8D99, 0x1403, sp); else glReadPixels(vp[0], vp[1], vp[2], vp[3], 0x1908, 0x1401, sp);
                    if (glGetError()) continue; HANDLE o = CreateFileA(path(full, nm), 0x40000000u, 0, 0, 2, 0, 0); if (o != (HANDLE)-1) { WriteFile(o, sp, (u32)(vp[2] * vp[3] * (g && !k ? 8 : 4)), &wr, 0); CloseHandle(o); } } }
            { float cf[4] = { -1, -1, -1, -1 }; u32 cu[4] = { 0 }; while (glGetError()) {} glReadPixels(vp[0] + vp[2] / 2, vp[1] + vp[3] / 2, 1, 1, 0x1908, 0x1406, cf); u32 e1 = glGetError();      /* Dec 21: the picture's centre (the upgrade cube) after each draw */
              if (e1) { while (glGetError()) {} glReadPixels(vp[0] + vp[2] / 2, vp[1] + vp[3] / 2, 1, 1, 0x8D99, 0x1405, cu); }
              { s32 dt = glIsEnabled(0x0B71), st = glIsEnabled(0x0B90), bl = glIsEnabled(0x0BE2), df = 0, sf = 0, sr = 0, cf = 0, bs = 0, bd = 0, dm = 0; glGetIntegerv(0x0B74, &df); glGetIntegerv(0x0B92, &sf); glGetIntegerv(0x0B97, &sr); glGetIntegerv(0x0B44, &cf); glGetIntegerv(0x80C9, &bs); glGetIntegerv(0x80C8, &bd); glGetIntegerv(0x0B72, &dm);
                if (fb != 0 && vp[2] == 1440) lg("[centre] draw %u state: depth test %d func %x write %d, stencil %d func %x ref %d, cull %d, blend %d %x %x, count %u", pn, dt, df, dm, st, sf, sr, cf, bl, bs, bd, d->count); }
              lg("[centre] draw %u fb %d: %s %.3f %.3f %.3f %.3f | raw %x %x %x %x", pn, fb, e1 ? "integer" : "float", cf[0], cf[1], cf[2], cf[3], cu[0], cu[1], cu[2], cu[3]); while (glGetError()) {} } } } }
}

/* ---- the window */
static HANDLE wnd, dc; static volatile u32 closing; static s32 view[4]; volatile s32 r_mouse[3]; volatile u8 r_keys[256];      /* mouse in touch units, left button; keys by Windows key code */
volatile s32 r_move[2]; volatile u64 r_keyt[256]; volatile u32 r_wheel_n, r_wheel_up; int in_playing(void); static int caught; volatile int r_caught; static HANDLE arrow;      /* r_keys 1, 2, 4, 5, 6: mouse buttons; r_keyt: when it went down; 0E, 0F: the wheel; r_move: mouse movement while it is caught */

volatile u32 r_keyn[256];      /* presses of each key (menus count every tap) */
static void down(u32 k, int on) { if (testing) return; if (on) in_dev_key(); if (on && !r_keys[k]) r_keyt[k] = now_us(), r_keyn[k]++; r_keys[k] = (u8)on; }
/* Outside play the arrow hides itself after 1.5 s without the mouse moving (the user: no mouse in game scenes); any movement brings it back. alwayscursor.txt = always shown. */
extern volatile int in_cursor_off, in_mpwheel; static volatile u64 cur_moved; static int cur_idle(void) { static int keep = -1; if (keep < 0) keep = exists("alwayscursor.txt"); return !keep && (in_dev || now_us() - cur_moved > 1500000); }      /* in_dev: the controller was used last */
static void catch(void) {                                 /* the mouse belongs to the game while the player can look around */
    int want = !testing && GetForegroundWindow() == wnd && in_playing() && !r_keys[0x12] && !in_binds_open && !in_mpwheel; static s32 was[4]; if (!want) { r_caught = 0; if (caught) { caught = 0; if (in_mpwheel) cur_moved = now_us();      /* the wheel online: the arrow at once */
        ClipCursor(0); SetCursor(cur_idle() ? 0 : arrow); } else { static int hid, nl; int h = cur_idle() || (in_cursor_off && !in_binds_open); if (h) SetCursor(0); else if (hid) SetCursor(arrow); if (h != hid && nl < 40) nl++, lg("[cursor] %s (foreground %d)", h ? (cur_idle() ? "hidden: mouse still 1.5 s" : "hidden: in a level, no pause since play") : "shown", GetForegroundWindow() == wnd); hid = h; } return; }      /* hidden again every 10 ms while still */
    s32 r[4], o[2] = { 0, 0 }; GetClientRect(wnd, r); ClientToScreen(wnd, o); s32 b[4] = { o[0] + r[2] / 2, o[1] + r[3] / 2, o[0] + r[2] / 2 + 1, o[1] + r[3] / 2 + 1 }; if (caught && !memcmp(b, was, 16)) return;
    memcpy(was, b, 16); ClipCursor(b); SetCursor(0); if (!caught) r_move[0] = r_move[1] = 0, r_mouse[2] = 0; caught = 1; r_caught = 1;
}
static volatile s32 g_mx, g_my;      /* the mouse in the window's own pixels */
/* Full screen (the user): F11 or Alt+Enter; a borderless window over the whole monitor. fullscreen.txt = start that way (written / removed by the toggle). */
static int fs_on; static s64 fs_style; static s32 fs_rect[4];
static void fullscreen(int on) {
    if (on == fs_on || !wnd) return; fs_on = on;
    if (on) { fs_style = GetWindowLongPtrA(wnd, -16); GetWindowRect(wnd, fs_rect); struct { u32 size; s32 mon[4], work[4]; u32 flags; } mi = { 40 }; GetMonitorInfoA(MonitorFromWindow(wnd, 2), &mi);
        SetWindowLongPtrA(wnd, -16, 0x90000000ll); SetWindowPos(wnd, (HANDLE)0, mi.mon[0], mi.mon[1], mi.mon[2] - mi.mon[0], mi.mon[3] - mi.mon[1], 0x0020 | 0x0040); }
    else { SetWindowLongPtrA(wnd, -16, fs_style ? fs_style : 0x10CF0000ll); SetWindowPos(wnd, (HANDLE)0, fs_rect[0], fs_rect[1], fs_rect[2] - fs_rect[0], fs_rect[3] - fs_rect[1], 0x0020 | 0x0040); }
    char b[400]; if (on) { HANDLE f = CreateFileA(path(b, "fullscreen.txt"), 0x40000000u, 0, 0, 2, 0x80, 0); if (f != (HANDLE)-1) CloseHandle(f); } else DeleteFileA(path(b, "fullscreen.txt"));
    lg("full screen %s", on ? "on" : "off");
}
static int upd_hit(s32 x, s32 y); static volatile int upd_press;
static s64 __stdcall proc(HANDLE w, u32 m, u64 a, s64 b) { if (m == 0x10) { closing = 1; return 0; }
    if ((m == 0x201 || m == 0x203) && !caught && upd_hit((s16)b, (s16)(b >> 16))) { upd_press = 1; return 0; }      /* UPDATE NOW (update.h): the game does not see this click */
    if (m == 0xFF) { struct { u32 type, size; void *dev; u64 wp; u16 flags, pad; u32 btn, raw; s32 x, y; u32 extra; } d; u32 n = sizeof d; if (caught && GetRawInputData((void *)b, 0x10000003, &d, &n, 24) != ~0u && !d.type && !(d.flags & 1)) { __atomic_fetch_add(&r_move[0], d.x, 5); __atomic_fetch_add(&r_move[1], d.y, 5); in_dev_mouse(d.x, d.y); } return DefWindowProcA(w, m, a, b); }
    if (m == 0x20 && (caught || ((u16)b == 1 && (cur_idle() || (in_cursor_off && !in_binds_open))))) { SetCursor(0); return 1; }
    if (m == 0x200) { static s64 lb = -1; if (b != lb) { if (lb != -1 && !testing) in_dev_mouse((s16)b - (s16)lb, (s16)(b >> 16) - (s16)(lb >> 16)); lb = b; cur_moved = now_us(); } }
    if (m == 0x200 || m == 0x201) g_mx = (s16)b, g_my = (s16)(b >> 16);
    if (!testing && (m == 0x200 || m == 0x201 || m == 0x202)) { s32 x = (s16)b, y = (s16)(b >> 16); if (!caught && view[2] && view[3]) { r_mouse[0] = (x - view[0]) * 1920 / view[2]; r_mouse[1] = (y - view[1]) * 1088 / view[3]; } if (m == 0x201) r_mouse[2] = !caught; if (m == 0x202) r_mouse[2] = 0; }
    switch (m) { case 0x201: down(1, 1); break; case 0x202: down(1, 0); break; case 0x204: down(2, 1); break; case 0x205: down(2, 0); break; case 0x207: down(4, 1); break; case 0x208: down(4, 0); break; case 0x20B: case 0x20C: down(a >> 16 == 2 ? 6 : 5, m == 0x20B); return 1; case 0x20A: r_keyt[(s16)(a >> 16) > 0 ? 14 : 15] = now_us(); { s32 dz = (s16)(a >> 16); r_wheel_n += (u32)((dz < 0 ? -dz : dz) + 60) / 120; if (dz > 0) r_wheel_up += (u32)(dz + 60) / 120; } break;
        case 0x104: if (a == 0x0D) { fullscreen(!fs_on); return 0; } /* fall through */
        case 0x100: if (m == 0x100 && a == 0x7A) { fullscreen(!fs_on); return 0; } down(a & 255, 1); if (m == 0x104 && a != 0x12) break; return 0; case 0x101: case 0x105: down(a & 255, 0); return 0; case 8: memset((void *)r_keys, 0, 256); r_mouse[2] = 0; break; }
    return DefWindowProcA(w, m, a, b); }
static void __stdcall glsay(u32 src, u32 type, u32 id, u32 sev, s32 len, const char *msg, void *u) { static u32 n; if (n++ < 60) lg("OpenGL: %s", msg); }
static void bmp(const char *name, const u8 *p, u32 w, u32 h) {      /* rows from the top, four bytes per pixel */
    char b[400]; u8 hd[54] = { 'B', 'M' }; u32 n; *(u32 *)(hd + 2) = 54 + w * h * 4; *(u32 *)(hd + 10) = 54; *(u32 *)(hd + 14) = 40; *(s32 *)(hd + 18) = w; *(s32 *)(hd + 22) = -(s32)h; *(u32 *)(hd + 26) = 1 | 32 << 16;
    HANDLE f = CreateFileA(path(b, name), 0x40000000u, 0, 0, 2, 0, 0); WriteFile(f, hd, 54, &n, 0); WriteFile(f, p, w * h * 4, &n, 0); CloseHandle(f);
}
void fmtname(char *b, const char *f, ...) { __builtin_va_list a; __builtin_va_start(a, f); fmt(b, 90, f, a); __builtin_va_end(a); }
static void dump_surfaces(void) {                        /* test aid: every surface as a picture */
    u8 *p = VirtualAlloc(0, 4096 * 4096 * 4, 0x3000, 4); char n[90];
    for (u32 i = 0; i < ncs; i++) if (cs[i].tex && cs[i].used + 3 > frame) { glGetTextureImage(cs[i].tex, 0, 0x80E1, 0x1401, 4096 * 4096 * 4, p); u32 W = cs[i].w * cs[i].sc, H = cs[i].h * cs[i].sc; if (W > 4096 || H > 4096) continue; for (u32 k = 3; k < W * H * 4; k += 4) p[k] = 255; fmtname(n, "surf_%x_%ux%u.bmp", cs[i].addr, W, H); bmp(n, p, W, H); }
    for (u32 i = 0; i < ncs; i++) if (cs[i].tex && cs[i].used + 3 > frame) for (u32 h = 0; h < 2; h++) if (cs[i].half[h]) {      /* the two packed halves of a G-buffer (halfconv) */
        s32 tw_ = 0; glGetTextureLevelParameteriv(cs[i].half[h], 0, 0x1000, &tw_); u32 W = (u32)tw_, H = cs[i].h * cs[i].sc; if (!W || W > 4096 || H > 4096) continue; glGetTextureImage(cs[i].half[h], 0, 0x80E1, 0x1401, 4096 * 4096 * 4, p); for (u32 k = 3; k < W * H * 4; k += 4) p[k] = 255; fmtname(n, "surf_%x_half%u.bmp", cs[i].addr, h); bmp(n, p, W, H); }
    VirtualFree(p, 0, 0x8000);
}
static void fence(u64 pos); static u64 fenced;
/* The game measures the picture's brightness (its light adaptation, 810E9406): it reads 256 values from rows 128-191 of its 1024x256 picture. They are copied back into its memory. */
static void light(void) {
    static struct { u32 buf, addr, stride; void *f; } q[4]; static u32 n;
    for (u32 i = 0; i < 4; i++) if (q[i].f) {
        u32 r = glClientWaitSync(q[i].f, 0, 0); if (r != 0x911A && r != 0x911C) continue; glDeleteSync(q[i].f); q[i].f = 0; static u8 t[65536]; glGetNamedBufferSubData(q[i].buf, 0, 65536, t); u32 a = q[i].addr, by = q[i].stride * 8; if (!gmem_ok(a, by * 256)) continue;
        SURF *s = 0; for (u32 k = 0; k < ncs; k++) if (cs[k].tex && cs[k].addr == a && cs[k].gl == 0x881A) s = cs + k; int same = s && probe(a, by * s->h) == s->mem;
        for (u32 y = 0; y < 64; y++) memcpy(G(a + (128 + y) * by), t + y * 1024, 1024); if (same) s->mem = probe(a, by * s->h);
    }
    for (u32 k = 0; k < ncs; k++) if (cs[k].tex && cs[k].w == 1024 && cs[k].h == 256 && cs[k].gl == 0x881A && cs[k].addr && cs[k].used == frame) {
        u32 i = n & 3; if (q[i].f) return; n++; if (!q[i].buf) { glCreateBuffers(1, &q[i].buf); glNamedBufferStorage(q[i].buf, 65536, 0, 0x100); }
        glBindBuffer(0x88EB, q[i].buf); glGetTextureSubImage(cs[k].tex, 0, 0, 128, 0, 128, 64, 1, 0x1908, 0x140B, 65536, 0); glBindBuffer(0x88EB, 0); q[i].addr = cs[k].addr; q[i].stride = cs[k].stride; q[i].f = glFenceSync(0x9117, 0); return;
    }
}
/* Performance panel (F3 in the game window; perf.txt = shown from the start): frames per second and frame times, the game's own thread, the
   renderer thread, the whole program's share of the CPU, the graphics card (a timer query over the frame also measured the wait for the next one, so the
   card's own time is not shown), draws, memory, resolution. Numbers are taken over the last second. */
static int perf_on = -1; static u32 perf_tex, perf_fbo, perf_q[4], perf_qn; static u64 perf_gpu_sum; static u32 perf_gpu_n;
static void perf_frame_start(void) { return; if (!perf_q[0]) glCreateQueries(0x88BF, 4, perf_q); glBeginQuery(0x88BF, perf_q[perf_qn % 4]); }
static void perf_frame_end(void) {
    return; glEndQuery(0x88BF); perf_qn++;
    if (perf_qn >= 4) { u32 q = perf_q[perf_qn % 4]; s32 ok = 0; glGetQueryObjectiv(q, 0x8867, &ok); if (ok) { u64 ns = 0; glGetQueryObjectui64v(q, 0x8866, &ns); perf_gpu_sum += ns; perf_gpu_n++; } }
}
static void perf_draw(s32 W, s32 H, u32 sw, u32 sh) {
    static int was; int k = r_keys[0x72] != 0; if (perf_on < 0) perf_on = exists("perf.txt"); if (k && !was) { perf_on = !perf_on; lg("performance panel %s (F3)", perf_on ? "on" : "off"); } was = k;
    static u64 t0, last, worst, sum; static u32 n, dr0, sc0, drops, gf0; static u64 pk, pu, gk, gu, rk, ru, sk, su; static char line[20][96]; static int nl; u64 now = now_us();
    if (last) { u64 d = now - last; sum += d; if (d > worst) worst = d; n++; drops += d > 45000; } last = now; if (!t0) t0 = now;
    if (now - t0 >= 1000000) {
        u64 el = now - t0, a, b, c2, k2, u2, ik, ip, ii; float s = el / 1e6f;
        GetProcessTimes(GetCurrentProcess(), &a, &b, &k2, &u2); u64 dp = (k2 + u2) - (pk + pu); pk = k2; pu = u2;
        GetSystemTimes(&ii, &ik, &ip); u64 ds = (ik + ip) - (sk + su), di = ii; static u64 si; u64 didle = di - si; si = di; sk = ik; su = ip;
        u64 dg = 0; if (g_game_thread && GetThreadTimes(g_game_thread, &a, &b, &k2, &u2)) { dg = (k2 + u2) - (gk + gu); gk = k2; gu = u2; }
        u64 dr = 0; if (GetThreadTimes(GetCurrentThread(), &a, &b, &k2, &u2)) { dr = (k2 + u2) - (rk + ru); rk = k2; ru = u2; } (void)c2;
        struct { u32 cb, faults; u64 peak, ws, a, b, c, d, pagefile, peakpf; } mi = { sizeof mi }; K32GetProcessMemoryInfo(GetCurrentProcess(), &mi, sizeof mi);
        u32 draws = gx.draws - dr0, scenes = gx.scenes - sc0; dr0 = gx.draws; sc0 = gx.scenes; u64 wait = g_show_wait; g_show_wait = 0;
        float fps = n / s, avg = n ? sum / 1000.0f / n : 0, gpu = perf_gpu_n ? perf_gpu_sum / 1e6f / perf_gpu_n : 0; perf_gpu_sum = 0; perf_gpu_n = 0;
        float total = ds ? 100.0f * (float)dp / (float)ds : 0; (void)didle;
        nl = 0;
        extern u32 g_frames; u32 gfr = g_frames - gf0; gf0 = g_frames;
        static int f60 = -1; if (f60 < 0) f60 = exists("fps60.txt"); fmtname(line[nl++], "FPS %d   game %d   drops %u   (%d at most)", (int)(fps + 0.5f), (int)(gfr / s + 0.5f), drops, f60 ? 60 : 30);
        fmtname(line[nl++], "Frame time %d.%d ms average, %d.%d ms slowest", (int)avg, (int)(avg * 10) % 10, (int)(worst / 1000), (int)(worst / 100 % 10));
        fmtname(line[nl++], "Game thread %d%% of one core, waits %u ms/s for the screen", (int)(dg * 10.0f / el + 0.5f), (u32)(wait * 1000 / el));
        fmtname(line[nl++], "Renderer thread %d%% of one core", (int)(dr * 10.0f / el + 0.5f));
        fmtname(line[nl++], "Whole program %d%% of the CPU", (int)(total + 0.5f));
        { const char *g = glGetString(0x1F01); u32 i = 0; for (; g && g[i] && g[i] != '/' && i < 60; i++) line[nl][i] = g[i]; line[nl++][i] = 0; } (void)gpu;
        fmtname(line[nl++], "%u draws, %u scenes per frame", n ? draws / n : 0, n ? scenes / n : 0);
        fmtname(line[nl++], "Memory %u MB   Picture %ux%u (%ux)", (u32)(mi.ws >> 20), sw, sh, g_scale); { extern int on_perf(char (*)[96], int); if (perf_on > 0) nl += on_perf(line + nl, 12); }
        if (perf_on > 0) { static u32 nlog; if (nlog++ % 10 == 0) lg("[perf] %s | %s | %s | %s | %s", line[0], line[1], line[2], line[3], line[4]); }
        t0 = now; n = 0; sum = 0; worst = 0; drops = 0;
        if (perf_on > 0) {
            enum { PW = 540, PH = 20 * 22 + 12 }; static HANDLE mdc, font; static u8 *bits;
            if (!mdc) { mdc = CreateCompatibleDC(0); struct { u32 size; s32 w, h; u16 planes, bpp; u32 comp, isz, xp, yp, used, imp; } bi = { 40, PW, -PH, 1, 32 }; HANDLE bm = CreateDIBSection(mdc, &bi, 0, (void **)&bits, 0, 0); SelectObject(mdc, bm);
                font = CreateFontA(-17, 0, 0, 0, 600, 0, 0, 0, 0, 0, 0, 5, 0, "Segoe UI"); SelectObject(mdc, font); SetBkMode(mdc, 1); glCreateTextures(0x0DE1, 1, &perf_tex); glTextureStorage2D(perf_tex, 1, 0x8058, PW, PH); glCreateFramebuffers(1, &perf_fbo); glNamedFramebufferTexture(perf_fbo, 0x8CE0, perf_tex, 0); }
            for (u32 i = 0; i < PW * PH; i++) ((u32 *)bits)[i] = 0x00141414;
            for (int i = 0; i < nl; i++) { SetTextColor(mdc, i == 0 ? 0x0040E0FF : i >= 8 ? 0x0090E890 : 0x00E8E8E8); TextOutA(mdc, 10, 6 + 22 * i, line[i], (s32)slen(line[i])); }
            GdiFlush(); glPixelStorei(0x0CF2, 0); glTextureSubImage2D(perf_tex, 0, 0, 0, PW, PH, 0x80E1, 0x1401, bits);
        }
    }
    if (perf_on > 0 && perf_fbo) { s32 PW = 540, PH = 20 * 22 + 12, x = 12, y = H - 12; PH = nl * 22 + 12; glBlitNamedFramebuffer(perf_fbo, 0, 0, 0, PW, PH, x, y, x + PW, y - PH, 0x4000, 0x2600); }
    (void)W;
}
/* Key binding panel (F1 in the game window; input.c keeps the bindings): one row per action, two keys each. Click a box (or pick it with the
   arrows and Enter), then press the key or mouse button to use; Delete clears a box, F5 puts every key back to the defaults, Esc or F1 closes.
   Opening it during play pauses the game (START once). A key taken from another action is removed there. Saved at once (keybinds.txt);
   the game's texts name the new keys after a restart. */
/* The key binding page (F1 in play, or Options > Key Bindings in the menus). Drawn into the game's own picture so it looks like part of the game:
   the picture is read back, the game's fonts (gamefont.h) and its cream outline boxes are drawn on it, and it is put back. From the menus the game
   shows its own empty "Key Bindings" page (header, back arrow, footer; kernel.c removes the page's two Flip rows) and this fills it. In play the
   paused picture is dimmed. Layout in the game's 960 x 544 units; 25 actions in two columns of 13. */
#include "gamefont.h"
static void sg_make(void) {
    u32 m = sg_now & 0xFFFF; memset(sg_mask, 0, sizeof sg_mask); if (!m) return; int ps = sg_now >> 16 & 1;
    if (ps && m >= 0x1000) { for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) { float X = x + 0.5f, Y = y + 0.5f, d = 1e9f, e; const float w = 8.5f;
            #define SEG(a, b, c, d_) if ((e = sg_seg(X, Y, a, b, c, d_)) < d) d = e
            if (m == 0x1000) { SEG(26, 26, 102, 102); SEG(102, 26, 26, 102); } else if (m == 0x4000) { SEG(27, 27, 101, 27); SEG(101, 27, 101, 101); SEG(101, 101, 27, 101); SEG(27, 101, 27, 27); } else if (m == 0x8000) { SEG(64, 20, 108, 96); SEG(108, 96, 20, 96); SEG(20, 96, 64, 20); }
            else { float r = 0, q = (X - 64) * (X - 64) + (Y - 64) * (Y - 64); r = q > 1 ? 40 : 1; for (int i = 0; i < 12; i++) r = 0.5f * (r + q / r); r -= 41; d = r * r; }
            #undef SEG
            float r = d > 1 ? w : 1; for (int i = 0; i < 12; i++) r = 0.5f * (r + d / r); float c = w + 0.5f - r; sg_mask[y * 128 + x] = (u8)(255 * (c < 0 ? 0 : c > 1 ? 1 : c)); } return; }
    static u32 pix[128 * 128]; memset(pix, 0, sizeof pix); if (!gf_load()) return; char n[24]; in_padname(m, n); if (m & 0xC0) scopy(n, m & 0x40 ? "L3" : "R3", 4); if (m & 15) scopy(n, m & 1 ? "UP" : m & 2 ? "DN" : m & 4 ? "LT" : "RT", 4);
    float em = 128, w = gf_width(GF_DIN, em, n); if (w > 120) em *= 120 / w, w = 120; gf_text(pix, 128, 128, GF_DIN, em, (128 - w) / 2, (s32)(64 - em * 0.6f), 0xFFFFFF, n); for (u32 i = 0; i < 128 * 128; i++) sg_mask[i] = (u8)pix[i];
}
static void rrect(u32 *px, s32 W, s32 H, float x0, float y0, float x1, float y1, float rad, float th, u32 col, float fill) {
    u32 cr = col >> 16 & 255, cg = col >> 8 & 255, cb = col & 255;
    for (s32 y = (s32)y0 - 1; y <= (s32)y1 + 1; y++) { if (y < 0 || y >= H) continue; for (s32 x = (s32)x0 - 1; x <= (s32)x1 + 1; x++) { if (x < 0 || x >= W) continue;
        float fx = x + 0.5f, fy = y + 0.5f, cx = fx < x0 + rad ? x0 + rad : fx > x1 - rad ? x1 - rad : fx, cy = fy < y0 + rad ? y0 + rad : fy > y1 - rad ? y1 - rad : fy, dx = fx - cx, dy = fy - cy;
        float q = dx * dx + dy * dy, dd = 0; if (q > 0) { dd = q; float r = q; for (int i = 0; i < 4; i++) r = 0.5f * (r + q / r); dd = r; } float d = dd - rad;      /* signed distance to the rounded edge */
        float in = 0.5f - d; in = in < 0 ? 0 : in > 1 ? 1 : in; float ol = th * 0.5f - (d < -th * 0.5f ? -d - th * 0.5f : d + th * 0.5f) + 0.5f; ol = ol < 0 ? 0 : ol > 1 ? 1 : ol; if (d > 0.5f) ol = in > 0 ? ol : ol;
        float a = ol + (1 - ol) * in * fill; if (a <= 0) continue; if (a > 1) a = 1; u32 *p = px + y * W + x, v = *p;
        *p = (u32)((v >> 16 & 255) * (1 - a) + cr * a) << 16 | (u32)((v >> 8 & 255) * (1 - a) + cg * a) << 8 | (u32)((v & 255) * (1 - a) + cb * a); } }
}
/* A held frag grenade (input.c r_frag_t0): a small version of the guns' crosshair (four white ticks with a dark edge, the guns' at 50 game pixels
   from the middle; here 22) that pulses faster as the fuse runs down (fuse ms in fragfuse.txt, default 3150 = measured: the game stopped drawing the held frag's ring 3.15 s after the press); gone once the game stops drawing the ring. nofragcross.txt = off. */
static void frag_draw(s32 vx, s32 vy, s32 pw, s32 ph, s32 H) {
    static int off = -1; static float fuse; if (off < 0) { off = exists("nofragcross.txt"); u32 f = number("fragfuse.txt"); fuse = (f > 200 && f < 20000 ? f : 3150) / 1000.0f; }
    u64 hg = r_hedge_t0, t0 = r_frag_t0 ? r_frag_t0 : hg; int hedge = !r_frag_t0 && hg; if (off || !t0) return; float t = (now_us() - t0) / 1e6f; if (!hedge && t > 0.6f && now_us() - r_ring_drawn > 300000) return;      /* the frag went off (the hedgehog has no such check) */
    { static u64 lt; static u32 n; if (hedge && lt != t0 && n < 20) { lt = t0; n++; lg("[hedge] crosshair drawn (ring last drawn %d ms ago)", (int)((now_us() - r_ring_drawn) / 1000)); } }
    static u32 vs, fs, pipe, vao; if (!vs) {
        vs = mk(0x8B31, "#version 450 core\nout gl_PerVertex{vec4 gl_Position;};layout(location=0) out vec2 p;void main(){vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1);p=q*2-1;gl_Position=vec4(p,0,1);}");
        fs = mk(0x8B30, "#version 450 core\nlayout(location=0) uniform vec4 U;layout(location=1) uniform vec4 C;layout(location=0) in vec2 p;layout(location=0) out vec4 c;"
            "float tick(vec2 q,vec2 a,vec2 h){vec2 d=abs(q-a)-h;return length(max(d,0.))+min(max(d.x,d.y),0.);}"
            "float seg(vec2 q,vec2 a,vec2 b,float w0,float w1){vec2 pa=q-a,ba=b-a;float h=clamp(dot(pa,ba)/dot(ba,ba),0.,1.);return length(pa-ba*h)-mix(w0,w1,h);}"
            "layout(location=2) uniform vec4 M;"
            "void main(){vec2 q=p*U.w;float r=U.x,l=U.y*0.5,w=U.z*0.5;float d;if(M.x>0.5){d=abs(length(q)-r)-w;for(int i=0;i<12;i++){float a=float(i)*0.5235988;vec2 v=vec2(sin(a),cos(a));d=min(d,seg(q,v*(r+w*0.5),v*(r+U.y),w*1.1,0.35));}}else d=min(min(tick(q,vec2(0,r),vec2(w,l)),tick(q,vec2(0,-r),vec2(w,l))),min(tick(q,vec2(r,0),vec2(l,w)),tick(q,vec2(-r,0),vec2(l,w))));"
            "float fill=clamp(0.5-d,0.,1.),edge=clamp(1.8-d,0.,1.);if(edge<=0.)discard;c=vec4(mix(vec3(0.08),C.rgb,fill/max(edge,1e-3)),edge*C.a);}");
        glGenProgramPipelines(1, &pipe); glUseProgramStages(pipe, 1, vs); glUseProgramStages(pipe, 2, fs); glGenVertexArrays(1, &vao); }
    float k = pw / 960.0f, left = 1 - t / fuse; if (left < 0) left = 0;
    float rate = 1.5f + 6.5f * (1 - left), ph2 = 0; { static float acc; static u64 last; u64 n = now_us(); if (last && n - last < 200000) acc += (n - last) / 1e6f * rate; last = n; ph2 = acc; }      /* beats speed up as the fuse runs down */
    float s = ph2 - (s32)ph2, beat = s < 0.5f ? 1 - s * 2 : 0;      /* each beat: out and back */
    float r = (22 + 5 * beat) * k, len = 7 * k, th = 2.5f * k, half = (r + len) + 4 * k; s32 sz = (s32)(half * 2);
    float col[4] = { 1, 1 - 0.75f * (1 - left), 1 - 0.85f * (1 - left), 0.75f + 0.25f * beat }, u[4] = { r, len, th, half }; if (left <= 0) col[0] = 1, col[1] = 0.2f, col[2] = 0.15f, col[3] = 1;
    if (hedge) { r = 13 * k; len = 8 * k; th = 2.2f * k; half = r + len + 4 * k; sz = (s32)(half * 2); u[0] = r; u[1] = len; u[2] = th; u[3] = half; col[0] = col[1] = col[2] = 1; col[3] = 0.9f; }      /* the hedgehog: steady (its fuse is not measured) */
    { float m[4] = { hedge ? 1.0f : 0, 0, 0, 0 }; glProgramUniform4fv(fs, 2, 1, m); }
    glProgramUniform4fv(fs, 0, 1, u); glProgramUniform4fv(fs, 1, 1, col);
    glBindFramebuffer(0x8D40, 0); glViewport(vx + pw / 2 - sz / 2, H - (vy + ph / 2) - sz / 2, sz, sz); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0C11); glDisable(0x0B44); glColorMask(1, 1, 1, 1); glEnable(0x0BE2); glBlendEquationSeparate(0x8006, 0x8006); glBlendFuncSeparate(0x0302, 0x0303, 1, 0x0303);
    glBindProgramPipeline(pipe); glBindVertexArray(vao); glDrawArrays(5, 0, 4); glDisable(0x0BE2);
}
#include "launcher_reticle.h"
u32 r_qlog;
/* The carbine launcher's crosshair (the user's picture) while its second fire aims (r_launch_t: the game drew its shell symbol at the middle in the last
   0.15 s). Drawn over the game's picture, the cross's middle (127, 96 of the 256 x 256 picture) on the screen middle, 160 of the game's 960 pixels wide.
   nolaunchreticle.txt = off. */
volatile u64 r_launch_t;
static void launch_draw(s32 vx, s32 vy, s32 pw, s32 ph, s32 H) {
    static int off = -1; if (off < 0) off = exists("nolaunchreticle.txt") || !spec_old(); u64 l = r_launch_t; if (off || !l || now_us() - l > 150000) return;
    static u32 tex, vs, fs, pipe, vao; if (!tex) { glCreateTextures(0x0DE1, 1, &tex); glTextureStorage2D(tex, 1, 0x8229, 256, 256); glPixelStorei(0x0CF5, 1); glTextureSubImage2D(tex, 0, 0, 0, 256, 256, 0x1903, 0x1401, launcher_reticle); glPixelStorei(0x0CF5, 4);
        vs = mk(0x8B31, "#version 450 core\nout gl_PerVertex{vec4 gl_Position;};layout(location=0) out vec2 uv;void main(){vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1);uv=vec2(q.x,1-q.y);gl_Position=vec4(q.x*2-1,1-q.y*2,0,1);}");
        fs = mk(0x8B30, "#version 450 core\nlayout(binding=0) uniform sampler2D T;layout(location=0) in vec2 uv;layout(location=0) out vec4 c;void main(){float a=texture(T,uv).r;c=vec4(1,1,1,a*0.9);}");
        glGenProgramPipelines(1, &pipe); glUseProgramStages(pipe, 1, vs); glUseProgramStages(pipe, 2, fs); glGenVertexArrays(1, &vao); }
    float k = pw / 960.0f; s32 sz = (s32)(160 * k), cx = vx + pw / 2 - (s32)(127.0f / 256 * sz), top = vy + ph / 2 - (s32)(96.0f / 256 * sz);       /* top in window rows from the top */
    glBindFramebuffer(0x8D40, 0); glViewport(cx, H - top - sz, sz, sz); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0C11); glDisable(0x0B44); glColorMask(1, 1, 1, 1); glEnable(0x0BE2); glBlendEquationSeparate(0x8006, 0x8006); glBlendFuncSeparate(0x0302, 0x0303, 1, 0x0303);
    glBindProgramPipeline(pipe); glBindVertexArray(vao); glBindTextureUnit(0, tex); glBindSampler(0, 0); glDrawArrays(5, 0, 4); glDisable(0x0BE2);
}
/* On the weapon wheel: which button opens Grey Tech (Dec 23, the user), "L3  Grey Tech" by controller, the key otherwise; on a dark plate right of the wheel. Not without the cube
   (before the first upgrades there is none; r_wcube_at: its picture was drawn), nor once the Grey Tech screen is there. nowheelhint.txt = off. */
volatile u64 r_wcube_at, r_burr_at;
static void wheel_hint(s32 H) {
    extern volatile u64 in_wheel_at, r_cube_at; static int off = -1; if (off < 0) off = exists("nowheelhint.txt"); u64 now = now_us(); if (off || !in_wheel_at || now - in_wheel_at > 100000 || (r_cube_at && now - r_cube_at < 300000) || !r_wcube_at || now - r_wcube_at > 300000 || view[2] < 64) return;
    float k = view[2] / 960.0f; s32 w = (s32)(200 * k), h = (s32)(34 * k), x = view[0] + (s32)(740 * k), y = view[1] + (s32)(255 * k); u32 now_k = in_dev ? 0x10000u + (u32)in_pad_ps() : in_bind[B_TAB][0] ? in_bind[B_TAB][0] : in_bind[B_TAB][1]; if (!now_k) return;
    static u32 tex, vs, fs, pipe, vao, *pix, *mask, was; static s32 tw, th; if (!pipe) { gf_load();
        vs = mk(0x8B31, "#version 450 core\nout gl_PerVertex{vec4 gl_Position;};layout(location=0) out vec2 uv;void main(){vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1);uv=vec2(q.x,1-q.y);gl_Position=vec4(q.x*2-1,1-q.y*2,0,1);}");
        fs = mk(0x8B30, "#version 450 core\nlayout(binding=0) uniform sampler2D T;layout(location=0) in vec2 uv;layout(location=0) out vec4 c;void main(){c=texelFetch(T,ivec2(uv*textureSize(T,0)),0);}");
        glGenProgramPipelines(1, &pipe); glUseProgramStages(pipe, 1, vs); glUseProgramStages(pipe, 2, fs); glGenVertexArrays(1, &vao); }
    if (tw != w || th != h) { if (tex) glDeleteTextures(1, &tex); if (pix) VirtualFree(pix, 0, 0x8000); tw = w; th = h; was = 0; pix = VirtualAlloc(0, (u64)w * h * 8, 0x3000, 4); mask = pix + w * h; glCreateTextures(0x0DE1, 1, &tex); glTextureStorage2D(tex, 1, 0x8058, w, h); } if (!pix) return;
    if (was != now_k) { was = now_k; memset(pix, 0, (u64)w * h * 8); u32 cream = 0xE8D8AE; char n[24]; if (in_dev) scopy(n, in_pad_ps() ? "L3" : "LS", 4); else in_keyname(now_k, n); const char *t = in_dev ? "Click for Grey Tech" : "Grey Tech";
        float e = 15 * k, a = gf_width(GF_DIN, e, n), b = gf_width(GF_DIN, e, t), cap = a + 14 * k, all = cap + 8 * k + b, x0 = (w - all) / 2; s32 ty = (s32)(h / 2.0f - e * 0.6f); for (s32 i = 0; i < w * h; i++) pix[i] = 0x17120D;
        rrect(mask, w, h, x0 - 8 * k, k, x0 + all + 8 * k, h - k, 7 * k, k, 0xC8C8C8, 1.0f); rrect(pix, w, h, x0, 6 * k, x0 + cap, h - 6 * k, 5 * k, 1.5f * k, cream, 1.0f); rrect(mask, w, h, x0, 6 * k, x0 + cap, h - 6 * k, 5 * k, k, 0xFFFFFF, 1.0f);
        gf_text(pix, w, h, GF_DIN, e, x0 + 7 * k, ty, 0x17120D, n); gf_text(pix, w, h, GF_DIN, e, x0 + cap + 8 * k, ty, cream, t); gf_text(mask, w, h, GF_DIN, e, x0 + cap + 8 * k, ty, 0xFFFFFF, t);
        for (s32 i = 0; i < w * h; i++) pix[i] = (pix[i] & 0xFFFFFF) | (mask[i] & 255) << 24; glPixelStorei(0x0CF2, 0); glPixelStorei(0x0CF5, 4); glTextureSubImage2D(tex, 0, 0, 0, w, h, 0x80E1, 0x1401, pix); static u32 nl; if (nl++ < 10) lg("[wheel] hint: %s %s", n, t); }
    glBindFramebuffer(0x8D40, 0); glViewport(x, H - y - h, w, h); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0C11); glDisable(0x0B44); glColorMask(1, 1, 1, 1); glEnable(0x0BE2); glBlendEquationSeparate(0x8006, 0x8006); glBlendFuncSeparate(0x0302, 0x0303, 1, 0x0303);
    glBindProgramPipeline(pipe); glBindVertexArray(vao); glBindTextureUnit(0, tex); glBindSampler(0, 0); glDrawArrays(5, 0, 4); glDisable(0x0BE2);
}
#include "gfxset.h"
#include "padpage.h"
static void binds_draw(s32 W, s32 H) {
    static u64 seen[256]; static int tab, open, sel_r, sel_c, wait, waitup, from_menu; static u32 tex, fbo, tw, th; static u32 *pix; u64 now = now_us();
    enum { ROWS = 15, NB = B_N, NR = NB + OPT_N, CX0 = 45, CX1 = 495, NAMEW = 205, B1 = 215, B2 = 325, BW = 100, RY = 74, RH = 28 };      /* rows past NB: the Hold / Toggle options */
    int ev[256] = { 0 }; for (u32 k = 1; k < 256; k++) { u64 t = r_keyt[k]; if (t && t != seen[k]) { if (seen[k] || now - t < 300000) ev[k] = 1; seen[k] = t; } }
    if (testing && !open && exists("bindstest.txt") && frame == 300) ev[0x70] = 1;
    if (testing && open && frame == number("bindsclose.txt")) ev[0x1B] = 1;
    if (testing && exists("gfxtest.txt")) { if (!open && frame == 300) ev[0x71] = 1; if (open && tab && frame == 400) gs_set(GS_RES, 0); if (open && tab && frame == 480) gs_set(GS_RES, gs_auto_scale() - 1); }      /* test aid: the graphics tab, resolution down and back */
    int just = 0; pp_keys(ev, open, wait || pp_wait); if (testing) pp_test(open, ev); if (!open) { extern volatile int in_gfx_req; if (ev[0x70] || ev[0x71] || in_binds_req || in_gfx_req) { just = 1; tab = ev[0x71] || in_gfx_req ? 1 : 0; from_menu = in_binds_req || in_gfx_req; in_binds_req = in_gfx_req = 0; open = 1; in_bind_load(); gf_load(); sel_r = 0; sel_c = 0; wait = 0; pp_on = !tab && in_dev; pp_wait = 0; pp_sel = 0; if (in_playing()) in_pause_tap = now_us(); in_binds_open = 1; lg("key binding page opened%s", from_menu ? " from the menu" : ""); } else return; }
    s32 vx = view[0], vy = view[1], pw = view[2], ph = view[3]; if (pw < 64 || ph < 64) return; float k = pw / 960.0f;
    s32 gx = (s32)((g_mx - vx) / k), gy = (s32)((g_my - vy) / k), hr = -1, hc = -1;      /* the mouse in game units, the box under it */
    for (int col = 0; col < 2; col++) { s32 cx = col ? CX1 : CX0; if (gy >= RY && gy < RY + ROWS * RH && (gy - RY) % RH < 26) { s32 r = col * ROWS + (gy - RY) / RH; if (r < NR) { if (gx >= cx + B1 && gx < cx + B1 + BW) hr = r, hc = 0; else if (gx >= cx + B2 && gx < cx + B2 + BW) hr = r, hc = 1; } } }
    int back = ev[1] && !wait && !pp_wait && gx >= 870 && gy < 70;      /* the game's back arrow */
    if (!wait && !just && !from_menu) { if (ev[0x70] && tab) tab = 0, ev[0x70] = 0; else if (ev[0x71] && !tab) tab = 1, ev[0x71] = 0; }      /* in play F1 / F2 switch pages */
    if (!wait && !just && !tab && pp_tabs(ev, gx, gy, sel_r + ROWS >= NR && sel_c, pp_on ? pp_wait : 0)) ev[1] = ev[0x25] = ev[0x27] = 0;
    if (!wait && !pp_wait && !just && (ev[0x70] || ev[0x71] || ev[0x1B] || ev[0x08] || back)) { open = 0; in_binds_open = 0; in_binds_closed = now; if (from_menu) in_back_tap = now; lg("key binding page closed"); return; }
    if (tab) { gs_v[GS_PERF] = perf_on > 0; gs_input(ev, gx, gy); }
    else if (pp_on) { if (!just) pp_input(ev, gx, gy); }
    else if (wait) {
        if (waitup) { if (!r_keys[1] && !r_keys[2] && !r_keys[4]) waitup = 0; for (int q = 1; q <= 6; q++) ev[q] = 0; }
        int got = -1; for (u32 q = 1; q < 256; q++) if (ev[q] && q != 0x70 && q != 0x74 && q != 0x12) { got = (int)q; break; }
        if (got == 0x1B) wait = 0; else if (got == 0x2E) { in_bind[sel_r][sel_c] = 0; wait = 0; in_bind_save(); }
        else if (got > 0) { u8 c = (u8)(got == 0x0F ? 0x0E : got == 0xA0 || got == 0xA1 ? 0x10 : got == 0xA2 || got == 0xA3 ? 0x11 : got);
            for (u32 a = 0; a < B_N; a++) for (int q = 0; q < 2; q++) { u32 x = a, y = (u32)sel_r; if (x > y) { u32 z = x; x = y; y = z; } int share = (x == B_USE && y == B_DET) || (x == B_LLEFT && y == B_DRONEL) || (x == B_LRIGHT && y == B_DRONER) || (x == B_LLEFT && y == B_DRONER) || (x == B_LRIGHT && y == B_DRONEL); if (in_bind[a][q] == c && !(a == (u32)sel_r && q == sel_c) && !share) in_bind[a][q] = 0; }      /* the drone's keys may also lean (never both at once) */
            in_bind[sel_r][sel_c] = c; wait = 0; in_bind_save(); char n[24]; in_keyname(c, n); lg("bound %s to %s", n, in_bind_name[sel_r]); }
    } else {
        if (ev[0x26] && sel_r > 0) sel_r--; if (ev[0x28] && sel_r < NR - 1) sel_r++;
        if (ev[0x25]) { if (sel_c) sel_c = 0; else if (sel_r >= ROWS) sel_r -= ROWS, sel_c = 1; } if (ev[0x27]) { if (!sel_c) sel_c = 1; else if (sel_r + ROWS < NR) sel_r += ROWS, sel_c = 0; }
        if (hr >= 0) { static s32 lx, ly; if (g_mx != lx || g_my != ly) sel_r = hr, sel_c = hc; lx = g_mx; ly = g_my; }
        if (sel_r >= NB) { if ((ev[1] && hr >= 0) || ev[0x0D]) { if (ev[1] && hr >= 0) sel_r = hr, sel_c = hc; if (sel_r >= NB) { in_opt[sel_r - NB] = (u8)sel_c; in_bind_save(); lg("%s: %s", in_opt_name[sel_r - NB], sel_c ? "toggle" : "hold"); } else if (ev[1]) { wait = 1; waitup = 1; } } }      /* an option: click or Enter picks Hold / Toggle */
        else { if (ev[1] && hr >= 0) { sel_r = hr; sel_c = hc; if (sel_r < NB) wait = 1, waitup = 1; else { in_opt[sel_r - NB] = (u8)sel_c; in_bind_save(); } } if (ev[0x0D]) { wait = 1; waitup = 0; }
            if (ev[0x2E]) { in_bind[sel_r][sel_c] = 0; in_bind_save(); } }
        if (ev[0x74]) { memcpy(in_bind, in_bind_def, sizeof in_bind); memset(in_opt, 0, sizeof in_opt); in_bind_save(); lg("key bindings back to the defaults"); }
    }
    if (tw != (u32)pw || th != (u32)ph) { if (tex) { glDeleteFramebuffers(1, &fbo); glDeleteTextures(1, &tex); } if (pix) VirtualFree(pix, 0, 0x8000); tw = (u32)pw; th = (u32)ph; pix = VirtualAlloc(0, (u64)pw * ph * 4, 0x3000, 4);
        glCreateTextures(0x0DE1, 1, &tex); glTextureStorage2D(tex, 1, 0x8058, pw, ph); glCreateFramebuffers(1, &fbo); glNamedFramebufferTexture(fbo, 0x8CE0, tex, 0); }
    if (!pix) return;
    /* the game's picture, top row first */
    glBindFramebuffer(0x8CA8, 0); glPixelStorei(0x0D05, 4); glReadPixels(vx, H - vy - ph, pw, ph, 0x80E1, 0x1401, pix);
    for (s32 y = 0; y < ph / 2; y++) { u32 *a = pix + y * pw, *b = pix + (ph - 1 - y) * pw; for (s32 x = 0; x < pw; x++) { u32 t = a[x]; a[x] = b[x]; b[x] = t; } }
    if (!from_menu && !tab) { u32 m = 30; for (s32 i = 0; i < pw * ph; i++) { u32 v = pix[i]; pix[i] = (v >> 16 & 255) * m / 100 << 16 | (v >> 8 & 255) * m / 100 << 8 | (v & 255) * m / 100; } }      /* from the menu the graphics page covers the game's controls popup */
    enum { CREAM = 0xE8D8AE, DIM = 0xBBA77E, DARK = 0x4A1610 };
    if (!from_menu) gf_text(pix, pw, ph, GF_DIN, 17 * k, 28 * k, (s32)(7 * k), CREAM, tab ? "Graphics" : pp_on ? "Button Layout" : "Key Bindings");
    if (!tab) for (int q = 0; q < 2; q++) { float x0 = (q ? PP_T1 : PP_T0) * k, x1 = x0 + PP_TW * k, y0 = 28 * k, y1 = 56 * k; const char *n = q ? "Controller  >" : "<  Keyboard"; int pick = q == pp_on;
        rrect(pix, pw, ph, x0, y0, x1, y1, 6 * k, 1.6f * k, CREAM, pick ? 1.0f : 0); float ke = 13 * k, kw = gf_width(GF_DIN, ke, n); gf_text(pix, pw, ph, GF_DIN, ke, (x0 + x1 - kw) / 2, (s32)((y0 + y1) / 2 - ke * 0.6f), pick ? DARK : CREAM, n); }
    if (tab) gs_draw(pix, pw, ph, k, !from_menu); else if (pp_on) pp_draw(pix, pw, ph, k); else for (u32 a = 0; a < NR; a++) {
        const char *nm = a < NB ? in_bind_name[a] : in_opt_name[a - NB]; s32 col = a >= ROWS, row = (s32)a - col * ROWS; float cx = (col ? CX1 : CX0) * k, y = (RY + row * RH) * k;
        float em = 17 * k, nw = gf_width(GF_TYPE, em, nm); if (nw > NAMEW * k) em *= NAMEW * k / nw;
        gf_text(pix, pw, ph, GF_TYPE, em, cx, (s32)(y + 13 * k - em * 0.62f), CREAM, nm);
        for (int q = 0; q < 2; q++) { float x0 = cx + (q ? B2 : B1) * k, x1 = x0 + BW * k, y1 = y + 25 * k; int on = (s32)a == sel_r && q == sel_c, w8 = on && wait;
            int pick = a >= NB && in_opt[a - NB] == (u8)q;      /* an option's chosen box is filled */
            rrect(pix, pw, ph, x0, y, x1, y1, 5 * k, (on ? 2.2f : 1.4f) * k, CREAM, w8 || pick ? 1.0f : on ? 0.22f : 0);
            char n[24]; if (a >= NB) scopy(n, q ? "Toggle" : "Hold", 10); else if (w8) scopy(n, "Press a key", 20); else { in_keyname(in_bind[a][q], n); if (!in_bind[a][q]) scopy(n, "-", 4); }
            float ke = 12.5f * k, kw = gf_width(GF_DIN, ke, n); if (kw > (BW - 10) * k) { ke *= (BW - 10) * k / kw; kw = gf_width(GF_DIN, ke, n); }
            gf_text(pix, pw, ph, GF_DIN, ke, (x0 + x1 - kw) / 2, (s32)(y + 12.5f * k - ke * 0.6f), w8 || pick ? DARK : on ? 0xFFF4D8 : CREAM, n); }
    }
    if (!tab && !pp_on) { static const char h1[] = "Click a box and press a key or mouse button.   Delete clears it.   F5 puts back the defaults.   Right: the controller's buttons.   Esc goes back.";
      float he = 11 * k, hw = gf_width(GF_DIN, he, h1); if (hw > 920 * k) { he *= 920 * k / hw; hw = gf_width(GF_DIN, he, h1); } gf_text(pix, pw, ph, GF_DIN, he, (960 * k - hw) / 2, (s32)(498 * k), DIM, h1); }
    for (s32 y = 0; y < ph / 2; y++) { u32 *a = pix + y * pw, *b = pix + (ph - 1 - y) * pw; for (s32 x = 0; x < pw; x++) { u32 t = a[x]; a[x] = b[x]; b[x] = t; } }
    glPixelStorei(0x0CF2, 0); glPixelStorei(0x0CF5, 4); glTextureSubImage2D(tex, 0, 0, 0, pw, ph, 0x80E1, 0x1401, pix);
    glBlitNamedFramebuffer(fbo, 0, 0, 0, pw, ph, vx, H - vy - ph, vx + pw, H - vy, 0x4000, 0x2600);
}
typedef struct { u32 fbo, tex, w, h, addr, ok; } SNAP; static SNAP sn[4]; static u32 sn_dw, sn_dh;      /* one kept picture per buffer; sn_dw/dh: the size of the last surface shown */
static SNAP *sn_find(u32 addr, int make) { SNAP *f = 0; for (int i = 0; i < 4; i++) if (sn[i].addr == addr) return sn + i; else if (!f && (!sn[i].addr || !sn[i].ok)) f = sn + i; if (!make) return 0; if (!f) f = sn; f->addr = addr; f->ok = 0; return f; }
static void snap(CMD *d) {      /* copy the drawn surface at this buffer's address; the next show of that address uses the copy */
    SURF *s = 0; for (u32 i = 0; i < ncs; i++) if (cs[i].tex && cs[i].addr == d->fb[0] && cs[i].ver && (!s || cs[i].ver > s->ver)) s = cs + i;
    SNAP *k = sn_find(d->fb[0], 1); k->ok = 0;
    { static u32 nl; if (nl < 10) { nl++; lg("[snap] buffer %x: %s", d->fb[0], s ? "screen-size picture kept" : "no screen-size picture there, nothing kept"); } } if (!s) return;
    u32 w = s->w * s->sc, h = s->h * s->sc; if (w != k->w || h != k->h) { if (k->tex) { glDeleteTextures(1, &k->tex); glDeleteFramebuffers(1, &k->fbo); } glCreateTextures(0x0DE1, 1, &k->tex); glTextureStorage2D(k->tex, 1, 0x8058, w, h); glCreateFramebuffers(1, &k->fbo); glNamedFramebufferTexture(k->fbo, 0x8CE0, k->tex, 0); k->w = w; k->h = h; }
    glBlitNamedFramebuffer(fbo_get(s, 0, 0), k->fbo, 0, 0, w, h, 0, 0, w, h, 0x4000, 0x2600); k->ok = 1;
}
#include "update.h"
#include "gamertag.h"
static void show(CMD *d) {
    { static u64 l; u64 n = now_us(); if (n - l > 5000000) { l = n; if (dz_noprog | dz_noshader | dz_streams | dz_nodepth | dz_skip | dz_clip) lg("[dropped draws] no program %u, unknown shader %u (vertex %x fragment %x), over 4 streams %u, no depth buffer %u, skipped %u, clipped away %u", dz_noprog, dz_noshader, dz_vsaddr, dz_fsaddr, dz_streams, dz_nodepth, dz_skip, dz_clip); dz_noprog = dz_noshader = dz_streams = dz_nodepth = dz_skip = dz_clip = 0; } }
    { static u64 last, t0; static u32 nlog; u64 now = now_us(), el = last ? now - last : 0; last = now;                     /* hitch log: a frame over 50 ms and where the renderer's time went */
      if (el > 50000 && nlog < 300) { nlog++; lg("[hitch] %u ms between pictures: new shaders %u (%u ms), textures %u ms (%u slow), drawing %u ms, game waited %u ms", (u32)(el / 1000), hz_nsh, (u32)(hz_sh / 1000), (u32)(hz_tex / 1000), hz_ntex, (u32)((now - t0) / 1000), (u32)(g_show_wait / 1000)); }
      hz_sh = hz_tex = 0; hz_nsh = hz_ntex = 0; t0 = now; }
    light();
    static u32 every = ~0u, at; if (every == ~0u) every = number("shots.txt"), at = number("surfaces.txt"); frame++; SURF *s = 0; u32 tmpf = 0, w = d->fb[3], h = d->fb[4]; if (!w || !h) { shown_rd++; return; }
    for (u32 i = 0; i < ncs; i++) if (cs[i].tex && cs[i].addr == d->fb[0] && cs[i].ver && (!s || cs[i].ver > s->ver)) s = cs + i;
    if (s && probe(s->addr, s->stride * 4 * s->h) != s->mem) { drop(s); s = 0; }
    u32 kept = 0; { SNAP *k = sn_find(d->fb[0], 0); if (k && k->ok) { k->ok = 0; if (s && k->w == s->w * s->sc && k->h == s->h * s->sc) kept = k->fbo; } }      /* the picture kept when it was queued (snap): the HUD flicker fix */
    { static u32 n, nk; static u64 l; n++; nk += kept != 0; u64 t = now_us(); if (!l) l = t; if (t - l > 30000000) { lg("[snap] last 30 s: %u pictures shown, %u from the kept copy", n, nk); n = nk = 0; l = t; } }
    static u32 cpu, cw, ch; u32 src;
    { static int on = -1; if (on < 0) on = exists("showlog.txt"); if (on && frame < 700) lg("[show] frame %u fb %x %ux%u: %s ver %u, scenes this frame", frame, d->fb[0], w, h, s ? "drawn surface" : "memory", s ? s->ver : 0); }
    u32 sw = w, sh2 = h; if (s) { src = kept ? kept : fbo_get(s, 0, 0); s->used = frame; if (s->w < w) w = s->w; if (s->h < h) h = s->h; sw = w * s->sc; sh2 = h * s->sc; }
    else { if (cw != w || ch != h) { if (cpu) glDeleteTextures(1, &cpu); glCreateTextures(0x0DE1, 1, &cpu); glTextureStorage2D(cpu, 1, 0x8058, w, h); cw = w; ch = h; } glPixelStorei(0x0CF2, d->fb[1]); glTextureSubImage2D(cpu, 0, 0, 0, w, h, 0x1908, 0x1401, G(d->fb[0])); glPixelStorei(0x0CF2, 0); glCreateFramebuffers(1, &tmpf); glNamedFramebufferTexture(tmpf, 0x8CE0, cpu, 0); src = tmpf; }
    s32 r[4]; GetClientRect(wnd, r); s32 W = r[2], H = r[3], pw = W, ph = (s32)((s64)W * h / w); int bars = gs_loaded ? gs_v[GS_SHAPE] == 1 : exists("sidebars.txt"); if (gs_loaded && gs_v[GS_SHAPE] == 2) { pw = W; ph = H; } else if (ph > H && (bars || ph - H > H / 40)) { ph = H; pw = (s32)((s64)H * w / h); }      /* the Vita's 960 x 544 is a little taller than 16:9: up to 2.5% is cut off top and bottom (4 rows each at 1080) instead of black bars at the sides (the user); sidebars.txt = bars */ s32 x = (W - pw) / 2, y = (H - ph) / 2; static const float z[4]; view[0] = x; view[1] = y; view[2] = pw; view[3] = ph;
    u32 show = src;
    glDisable(0x0C11); glDisable(0x8DB9); glColorMask(1, 1, 1, 1); glBindFramebuffer(0x8D40, 0); glClearNamedFramebufferfv(0, 0x1800, 0, z); if (!gs_post(show, sw, sh2, x, y, pw, ph, H)) glBlitNamedFramebuffer(show, 0, 0, 0, sw, sh2, x, y + ph, x + pw, y, 0x4000, pw == (s32)sw ? 0x2600 : 0x2601);
    static u32 sfrom = ~0u, sat = ~0u; if (sat == ~0u) { sat = number("shotfrom.txt"); sfrom = 0; } { extern volatile u32 g_halves; if (sat && g_halves / 2 >= sat) { sfrom = frame; sat = 0; } }      /* shotfrom.txt counts in script frames (30ths of a second) */      /* test aid: shotfrom.txt N = also every frame from N to N+7 */
    { static int was; int k = r_keys[0x76] != 0; if (k && !was) { void where_now(void); where_now(); } was = k; }
    { static int was; int k = r_keys[0x77] != 0; if (testing) { static u32 at = ~0u; extern volatile u32 g_halves; if (at == ~0u) at = exists("f8at.txt") ? number("f8at.txt") : 0; if (at && g_halves / 2 >= at) k = 1, at = 0; }      /* test aid: F8 at a script frame */ if (k && !was) { sfrom = frame + 1; r_qlog = frame + 2; g_f8tex = frame + 2; CreateDirectoryA(path((char[400]){0}, "tex"), 0); lg("F8: frames %u to %u written as shot_N.bmp", frame + 1, frame + 8); } was = k; }      /* F8: 8 frames in a row from the game */
    if ((every && frame % every == 0) || (sfrom && frame >= sfrom && frame < sfrom + 8)) { static u8 *p; if (!p) p = VirtualAlloc(0, 4096 * 2400 * 4, 0x3000, 4); glBindFramebuffer(0x8CA8, src); glReadPixels(0, 0, sw, sh2, 0x80E1, 0x1401, p); for (u32 k = 3; k < sw * sh2 * 4; k += 4) p[k] = 255; char n[90]; fmtname(n, "shot_%05u.bmp", frame); bmp(n, p, sw, sh2); if (sfrom && (frame == sfrom || frame == sfrom + 4) && pw > 0 && ph > 0 && pw <= 4096 && ph <= 2400) { glBindFramebuffer(0x8CA8, 0); glReadPixels(x, y, pw, ph, 0x80E1, 0x1401, p); for (u32 k = 3; k < (u32)(pw * ph) * 4; k += 4) p[k] = 255; fmtname(n, "seen_%05u.bmp", frame); bmp(n, p, pw, ph); lg("F8: seen_%05u.bmp = the picture on the screen, after the Graphics settings", frame); } }      /* Dec 21: red lines only on the screen */
    if ((at && frame == at) || frame == g_f8tex) dump_surfaces();      /* F8 (Dec 21): that frame's surfaces too */
    launch_draw(x, y, pw, ph, H); spec_draw(x, y, pw, ph, H); frag_draw(x, y, pw, ph, H);
    if (!tag_page(W, H)) binds_draw(W, H), upd_draw(W, H), wheel_hint(H); perf_draw(W, H, sw, sh2); perf_frame_end();
    static int wsh = -1; if (wsh < 0) wsh = exists("winshot.txt");      /* test aid: win_N.bmp = the whole window, with or without the panel */
    if ((perf_on > 0 || wsh) && every && frame % every == 0) { static u8 *q; if (!q) q = VirtualAlloc(0, 4096 * 2400 * 4, 0x3000, 4); glBindFramebuffer(0x8CA8, 0); glReadPixels(0, 0, W, H, 0x80E1, 0x1401, q); for (s32 k = 3; k < W * H * 4; k += 4) q[k] = 255; for (s32 y = 0; y < H / 2; y++) for (s32 i = 0; i < W * 4; i++) { u8 c = q[y * W * 4 + i]; q[y * W * 4 + i] = q[(H - 1 - y) * W * 4 + i]; q[(H - 1 - y) * W * 4 + i] = c; } char n[90]; fmtname(n, "win_%05u.bmp", frame); bmp(n, q, W, H); }      /* test aid: with shots.txt and the panel on, the whole window too */
    if (tmpf) glDeleteFramebuffers(1, &tmpf);
    { static u64 at; u64 t = now_us(); if (t - at > 1000000) { at = t; int f = testing && exists("screenhz.txt") ? (int)number("screenhz.txt") : GetDeviceCaps(dc, 116), p = gs_v[GS_VSYNC] && f > 20 && f <= 62; if (p != r_paced || f != r_hz) lg("[screen] %d Hz, V-Sync %s: %s", f, gs_v[GS_VSYNC] ? "on" : "off", p ? "the screen sets the pace" : "the 60 a second clock sets the pace"); r_hz = f; r_paced = p; } }
    { static int hz = -1; static u64 nx; if (hz < 0) hz = testing && exists("screenhz.txt") ? (int)number("screenhz.txt") : 0; if (hz && g_swapint) g_swapint(0); if (!hz) SwapBuffers(dc); else { static u64 sw_t, sw_l; static u32 sw_n; u64 s0 = now_us(); if (sw_n % 30) { u32 px; glReadPixels(0, 0, 1, 1, 0x1908, 0x1401, &px); } else SwapBuffers(dc); s0 = now_us() - s0; sw_t += s0; sw_n++; if (now_us() - sw_l > 5000000) { lg("[screenhz] swap itself: %u us on average, %u pictures", (u32)(sw_t / sw_n), sw_n); sw_l = now_us(); sw_t = 0; sw_n = 0; } u64 t = now_us(); if (nx < t) nx = t + 1000000u / hz - (t - nx) % (1000000u / hz); while (now_us() < nx) Sleep(0); nx += 1000000u / hz; } }      /* test aid: screenhz.txt N = as on a screen of N Hz: swap without waiting, then wait here */
    perf_frame_start();
    { static u64 lt, t0; static u32 h[5], nl; u64 t = now_us(); if (lt) { u64 d = t - lt; h[d < 12000 ? 0 : d < 15000 ? 1 : d < 19000 ? 2 : d < 30000 ? 3 : 4]++; } lt = t;      /* (Dec 20) the shake: time between pictures put on the screen */
      if (!t0) t0 = t; if (t - t0 > 5000000) { if (nl < 300) { nl++; lg("[present] last 5 s (mouse %s): gaps under 12 ms %u, 12-15 %u, 15-19 %u, 19-30 %u, over 30 %u", r_caught ? "captured" : "free", h[0], h[1], h[2], h[3], h[4]); } t0 = t; memset(h, 0, sizeof h); } }
    /* room in the mapped buffer: everything up to the last finished frame */
    if (gs_rescale) { gs_rescale = 0; for (u32 i = 0; i < ncs; i++) if (cs[i].tex) drop(cs + i); for (u32 i = 0; i < nds; i++) if (ds[i].tex) drop(ds + i); for (int i = 0; i < 4; i++) sn[i].ok = 0; lg("graphics: drawing at %u times the Vita's resolution from now on", g_scale); }      /* resolution changed: every surface is made again at the new size */
    fence(d->uoff[0]); shown_rd++;
}
static void fence(u64 pos) {
    static struct { void *f; u64 pos; } fe[8]; static u32 a, b; if (b - a == 8) { glClientWaitSync(fe[a % 8].f, 1, ~0ull); } fe[b % 8].f = glFenceSync(0x9117, 0); fe[b++ % 8].pos = fenced = pos;
    while (a != b) { u32 k = glClientWaitSync(fe[a % 8].f, 1, b - a > 3 ? 1000000000ull : 0); if (k == 0x911B) break; glDeleteSync(fe[a % 8].f); ring_free = fe[a++ % 8].pos; }
}
/* The mouse arrow, orange and red like fire (the user): a 32 x 32 arrow, yellow-white at the tip to deep red at the tail, dark outline, made at start.
   oldcursor.txt = Windows' arrow. */
static HANDLE fire_cursor(void) {
    if (exists("oldcursor.txt")) return 0; static const float P[7][2] = { { 1, 1 }, { 1, 23 }, { 6.5f, 18 }, { 10.5f, 27 }, { 14, 25.5f }, { 10, 16.5f }, { 17, 16.5f } };
    u8 in[34][34] = { 0 }; for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) { float px = x + 0.5f, py = y + 0.5f; int c = 0; for (int i = 0, j = 6; i < 7; j = i++) if ((P[i][1] > py) != (P[j][1] > py) && px < (P[j][0] - P[i][0]) * (py - P[i][1]) / (P[j][1] - P[i][1]) + P[i][0]) c = !c; in[y + 1][x + 1] = (u8)c; }
    struct { u32 size; s32 w, h; u16 planes, bpp; u32 comp, isz, xp, yp, used, imp; } bi = { 40, 32, -32, 1, 32 }; u32 *px = 0; HANDLE dc = GetDC(0), col = CreateDIBSection(dc, &bi, 0, (void **)&px, 0, 0); ReleaseDC(0, dc); if (!col || !px) return 0;
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) { u32 v = 0;
        if (in[y + 1][x + 1]) { float t = (x * 0.35f + y) / 28.0f; if (t > 1) t = 1; float r, g, b; if (t < 0.25f) { float k = t / 0.25f; r = 255; g = 245 - 70 * k; b = 170 - 150 * k; } else if (t < 0.6f) { float k = (t - 0.25f) / 0.35f; r = 255; g = 175 - 115 * k; b = 20 - 15 * k; } else { float k = (t - 0.6f) / 0.4f; r = 255 - 90 * k; g = 60 - 50 * k; b = 5; }
            v = 0xFF000000u | (u32)r << 16 | (u32)g << 8 | (u32)b; }
        else if (in[y][x + 1] || in[y + 2][x + 1] || in[y + 1][x] || in[y + 1][x + 2] || in[y][x] || in[y + 2][x + 2] || in[y][x + 2] || in[y + 2][x]) v = 0xFF200800u;
        px[y * 32 + x] = v; }
    static const u8 zero[128]; HANDLE mask = CreateBitmap(32, 32, 1, 1, zero); struct { int icon; u32 hx, hy; HANDLE mask, color; } ii = { 0, 1, 1, mask, col }; HANDLE c = CreateIconIndirect(&ii); lg("mouse arrow: %s", c ? "fire colours" : "Windows' arrow (could not make ours)"); return c;
}
static int start_gl(void) {
    SetProcessDPIAware(); WNDCLASS_ wc = { 0x23, proc }; wc.name = "ResistanceBurningSkies"; { extern const char __ImageBase[]; wc.inst = (HANDLE)__ImageBase; wc.icon = LoadIconA(wc.inst, (const char *)1); } wc.cursor = arrow = fire_cursor(); if (!arrow) wc.cursor = arrow = LoadCursorA(0, (const char *)32512); RegisterClassA(&wc); s32 r[4] = { 0, 0, 1440, 816 }; AdjustWindowRect(r, 0xCF0000, 0); s32 w = r[2] - r[0], h = r[3] - r[1];
    testing = exists("timelimit.txt"); g_scale = number("scale.txt"); if (!g_scale) { g_scale = (u32)((GetSystemMetrics(1) + 272) / 544); if (g_scale < 2) g_scale = 2; } if (g_scale > 4) g_scale = 4; lg("drawing at %u times the Vita's resolution (scale.txt)", g_scale); wnd = CreateWindowExA(0, wc.name, testing ? "TEST RUN (closes by itself)" : "Resistance: Burning Skies", 0xCF0000, (GetSystemMetrics(0) - w) / 2, (GetSystemMetrics(1) - h) / 2, w, h, 0, 0, wc.inst, 0); if (!wnd) { lg("no window"); return 0; } int quiet = exists("timelimit.txt"); ShowWindow(wnd, quiet ? 4 : 5); ShowWindow(wnd, quiet ? 4 : 9); if (!quiet) SetForegroundWindow(wnd);      /* the first call takes the shortcut's wish (older ones say minimized, from the days of the text window): 9 = restore */ if (!quiet && exists("fullscreen.txt")) fullscreen(1); dc = GetDC(wnd); struct { u16 page, use; u32 flags; HANDLE w; } ri = { 1, 2, 0, wnd }; if (!RegisterRawInputDevices(&ri, 1, 16)) lg("no raw mouse input");
    PFD_ p = { sizeof p, 1, 4 | 32 | 1, 0, 32 }; int f = ChoosePixelFormat(dc, &p); if (!f || !SetPixelFormat(dc, f, &p)) { lg("no pixel format"); return 0; } HANDLE c = wglCreateContext(dc); wglMakeCurrent(dc, c);
    HANDLE (__stdcall * cc)(HANDLE, HANDLE, const s32 *) = wglGetProcAddress("wglCreateContextAttribsARB"); int dbg = exists("gldebug.txt"); s32 at[] = { 0x2091, 4, 0x2092, 6, 0x9126, 1, 0x2094, dbg, 0 }; HANDLE c2 = cc ? cc(dc, 0, at) : 0; if (!c2) { lg("OpenGL 4.6 is not available"); return 0; } wglMakeCurrent(dc, c2);
#define X(r, n, a) if (!(n = (void *)wglGetProcAddress(#n))) { lg("OpenGL function missing: " #n); return 0; }
    GLF(X)
#undef X
    g_swapint = wglGetProcAddress("wglSwapIntervalEXT"); gs_load(); if (g_swapint) g_swapint(gs_v[GS_VSYNC] ? 1 : 0); lg("OpenGL %s on %s, screen %d Hz", glGetString(0x1F02), glGetString(0x1F01), GetDeviceCaps(dc, 116));
    if (dbg) { glEnable(0x92E0); glEnable(0x8242); glDebugMessageCallback(glsay, 0); glDebugMessageControl(0x1100, 0x1100, 0x826B, 0, 0, 0); }
    glClipControl(0x8CA2, 0x935E); glPixelStorei(0x0CF5, 1); glPixelStorei(0x0D05, 1); glEnable(0x884F);
    glGenBuffers(1, &ringb); glBindBuffer(0x8892, ringb); glBufferStorage(0x8892, RINGB, 0, 0x2 | 0x40 | 0x80); ringp = glMapBufferRange(0x8892, 0, RINGB, 0x2 | 0x40 | 0x80); if (!ringp) { lg("no mapped buffer"); return 0; }
    glGenVertexArrays(1, &vao); glGenProgramPipelines(1, &pipe); conv_init(); tx = VirtualAlloc(0, NT * sizeof(TEX), 0x3000, 4); q = VirtualAlloc(0, NQ * sizeof(CMD), 0x3000, 4); return 1;
}
/* Dec 23 (user: "its oppening two"): a second start while the game runs brings that game to the front and ends (main.c, before the log is touched). Test runs are not counted (their window has another title). */
int r_already(void) { for (int i = 0; i < 20; i++) { HANDLE w = FindWindowA("ResistanceBurningSkies", "Resistance: Burning Skies"); if (!w) return 0; if (IsIconic(w)) ShowWindow(w, 9); SetForegroundWindow(w); if (i) return 1; Sleep(1500); } return 1; }      /* asked twice: an update starts the new game while the old one closes */
static void pump(void) { MSG_ m; while (PeekMessageA(&m, 0, 0, 0, 1)) DispatchMessageA(&m); catch(); if (closing) { lg("window closed"); ExitProcess(0); } }
static u32 thread(void *p) {
    int ok = start_gl(); r_on = ok ? 1 : 0; __atomic_store_n((u32 *)p, 1, __ATOMIC_RELEASE); if (!ok) return 0;
    if (exists("shadertest.txt")) { u32 bad = 0; u64 t = now_us(); for (u32 i = 0; i < nsh; i++) { for (u32 o = 0; o < (sh[i].flags & 8 ? 3 : 1); o++) bad += !sh_prog(i, o); pump(); } lg("all shader programs compiled in %u s, %u refused", (u32)((now_us() - t) / 1000000), bad); }
    u64 lastpump = 0;
    for (;;) {
        u32 n = __atomic_load_n(&q_wr, __ATOMIC_ACQUIRE); if (now_us() - lastpump > 10000) { pump(); lastpump = now_us(); } if (q_rd == n) { Sleep(now_us() & 1 ? 0 : 1); continue; }
        while (q_rd != n) {
            CMD *d = q + q_rd % NQ; static CMD *sc; static CMD keep;
            if (d->op == C_BEGIN) { keep = *d; sc = &keep; scene(d); } else if (d->op == C_DRAW) { memcpy(d->color, sc ? sc->color : d->color, 32); dodraw(d); } else if (d->op == C_END) { if (d->uoff[0] - fenced > 32u << 20) fence(d->uoff[0]); } else if (d->op == C_SHOW) show(d); else if (d->op == C_SNAP) snap(d);
            __atomic_store_n(&q_rd, q_rd + 1, __ATOMIC_RELEASE);
        }
    }
}
void r_start(void) { static u32 ready; sh_load(); if (!nsh) return; CreateThread(0, 0, thread, &ready, 0, 0); while (!__atomic_load_n(&ready, __ATOMIC_ACQUIRE)) Sleep(1); }

/* (Dec 20) Store watch, for build.ps1 -Watch (resistance_watch.exe): watch.txt = "<guest address hex> <length hex>", read every second. Every game store
   into that range is counted per writing place (host address in the game code: look it up in run\resistance_watch.exe.map); every 5 s a "[watch]" line
   per place: stores, offsets, the last values as floats. In the normal build nothing calls watch_hit. */
volatile u32 g_wlo = 0xFFFFFFFFu, g_wlen;
static struct { u64 ra, up[3]; u32 n, offs; u32 last[4]; } g_wt[48]; static volatile int g_wn;
__attribute__((noinline)) void watch_hit(u32 a, u64 x, int n, u32 lr, u32 sp) {
    /* place = the guest return address (lr: in the caller of the writing function); up = the first 3 return-address-like words on the guest stack */
    u64 ra = lr; u32 up[3] = { 0, 0, 0 }; int k = 0; for (u32 p = sp; p < sp + 0x200 && k < 3; p += 4) { if (!gmem_ok(p, 4)) break; u32 w = *(u32 *)G(p); if ((w & 1) && w >= 0x81000000u && w < 0x81800000u) up[k++] = w; }
    int i; for (i = 0; i < g_wn && (g_wt[i].ra != ra || g_wt[i].up[0] != up[0] || g_wt[i].up[1] != up[1]); i++) ; if (i == g_wn) { if (g_wn >= 48) return; g_wt[i].ra = ra; g_wt[i].up[0] = up[0]; g_wt[i].up[1] = up[1]; g_wt[i].up[2] = up[2]; g_wt[i].n = 0; g_wt[i].offs = 0; g_wn++; }
    u32 o = a - g_wlo; g_wt[i].n++; if (o < 32) g_wt[i].offs |= 1u << o; if (o / 4 < 4) g_wt[i].last[o / 4] = (u32)x; if (n == 8 && o / 4 + 1 < 4) g_wt[i].last[o / 4 + 1] = (u32)(x >> 32);
}
void watch_poll(void) {
    static u64 t1, t5; u64 now = now_us(); if (now - t1 < 1000000) return; t1 = now;
    char b[400], s[64] = { 0 }; u32 n = 0; HANDLE f = CreateFileA(path(b, "watch.txt"), 0x80000000u, 3, 0, 3, 0, 0);
    if (f == (HANDLE)-1) { if (g_wlen) { g_wlen = 0; lg("[watch] off"); } return; } ReadFile(f, s, 63, &n, 0); CloseHandle(f);
    u32 v[2] = { 0, 0 }; char *q = s; for (int k = 0; k < 2; k++) { while (*q == ' ' || *q == '\r' || *q == '\n') q++; if (q[0] == '0' && (q[1] | 32) == 'x') q += 2; for (;; q++) { int d = *q >= '0' && *q <= '9' ? *q - '0' : (*q | 32) >= 'a' && (*q | 32) <= 'f' ? (*q | 32) - 'a' + 10 : -1; if (d < 0) break; v[k] = v[k] * 16 + d; } }
    if (v[0] != g_wlo || v[1] != g_wlen) { g_wlen = 0; g_wn = 0; g_wlo = v[0]; g_wlen = v[1]; t5 = now; lg("[watch] watching %08x, %x bytes", v[0], v[1]); return; }
    if (now - t5 < 5000000) return; t5 = now; int m = g_wn;
    for (int i = 0; i < m; i++) { U32 a0 = { g_wt[i].last[0] }, a1 = { g_wt[i].last[1] }, a2 = { g_wt[i].last[2] }, a3 = { g_wt[i].last[3] }; lg("[watch] place %llx <- %llx <- %llx <- %llx: %u stores, offsets mask %x, last %.3f %.3f %.3f %.3f", g_wt[i].ra, g_wt[i].up[0], g_wt[i].up[1], g_wt[i].up[2], g_wt[i].n, g_wt[i].offs, a0.f, a1.f, a2.f, a3.f); g_wt[i].n = 0; }
    if (!m) lg("[watch] no stores in the last 5 s");
}
