/* Test aid for the tracing build (build.ps1 -Trace): counts the calls of every game function.
   calls.txt = frame number F: calls.log lists what ran in the 60 frames before F: address, calls, last caller, frame of the first call. */
#include "rt.h"
#define NO __attribute__((no_instrument_function))
extern const char __ImageBase[]; extern const struct { u32 a; GFN f; } g_funcs[]; extern const u32 g_nfuncs; extern u32 g_frames;
typedef struct { u32 n, first; u32 site, pad; } CALL_; static CALL_ *ct; static u32 tid;
/* watch.txt: addresses of game functions, one per line: each call is logged with its arguments and the text they point to */
static u32 wb[64]; static volatile u32 burst; static u32 nw, wa[64], left = 4000; static u64 wf[64];
static NO u32 owner(u64 s) { u32 best = 0; u64 bd = 0x40000; for (u32 j = 0; j < g_nfuncs; j++) { u64 f = (u64)g_funcs[j].f; if (f <= s && s - f < bd) { bd = s - f; best = g_funcs[j].a; } } return best; }
static NO void text(char *o, u32 a) { u32 n = 0; o[0] = 0; if (a < 0x60000000 || a > 0xC0000000 || !(gmem_ok(a, 60) || (a >= 0x81000000 && a < 0x82000000))) return; const u8 *p = G(a); while (n < 70 && p[n] >= 32 && p[n] < 127) n++; if (n < 3) { n = 0; const u16 *w = G(a); while (n < 70 && w[n] >= 32 && w[n] < 127) { o[n + 1] = (char)w[n]; n++; } if (n < 3) { o[0] = 0; return; } } else for (u32 i = 0; i < n; i++) o[i + 1] = p[i]; o[0] = ' '; o[n + 1] = 0; }
static NO void watched(u32 a, void *site) {
    CPU *c; __asm__ volatile("movq %%gs:0x28, %0" : "=r"(c)); if (!c || !left) return; left--; char t[6][80]; for (int i = 0; i < 6; i++) text(t[i], i < 4 ? c->r[i] : ld_u32(c->r[13] + (i - 4) * 4));
    for (int i = 0; i < 3; i++) if (gmem_ok(c->r[i], 16) && c->r[i] >= 0x84000000u && !t[i][0]) { u32 *w = G(c->r[i]), k = 1, x = 0; t[i][0] = '['; for (; x < 4; x++) { for (int d = 28; d >= 0; d -= 4) t[i][k++] = "0123456789abcdef"[w[x] >> d & 15]; t[i][k++] = x == 3 ? ']' : ' '; } t[i][k] = 0; }
    lg("CALL %x frame %u from %x: %x%s, %x%s, %x%s, %x%s, stack %x%s %x%s", a, g_frames, owner((u64)site), c->r[0], t[0], c->r[1], t[1], c->r[2], t[2], c->r[3], t[3], ld_u32(c->r[13]), t[4], ld_u32(c->r[13] + 4), t[5]);
}
/* "address+" in watch.txt: after that call, the next 200,000 calls that are given text are listed too */
static NO void texts(void *f, void *site) {
    CPU *c; __asm__ volatile("movq %%gs:0x28, %0" : "=r"(c)); if (!c) return; static char seen[16][80]; static u32 k; char t[80];
    for (int i = 0; i < 8; i++) { u32 a = i < 4 ? c->r[i] : ld_u32(c->r[i < 8 ? i - 4 : 0] & 0x80000000u && c->r[i - 4] < 0xC0000000u && gmem_ok(c->r[i - 4], 4) ? c->r[i - 4] : 0x81000000u); text(t, a); if (slen(t) < 5) continue; int dup = 0; for (int j = 0; j < 16; j++) dup |= streq(seen[j], t); if (dup) continue; scopy(seen[k++ % 16], t, 80); lg("   text in %x <- %x: %s", owner((u64)f), owner((u64)site), t); }
}
NO void __cyg_profile_func_enter(void *f, void *site) { if (!ct) return; if (nw) { for (u32 i = 0; i < nw; i++) if (wf[i] == (u64)f) { watched(wa[i], site); if (wb[i] && !burst) burst = wb[i]; } if (burst) { burst--; texts(f, site); } } CALL_ *c = ct + (((u64)f - (u64)__ImageBase) >> 4); if (!c->n++) { c->site = (u32)((u64)site - (u64)__ImageBase); } if (!c->first) c->first = g_frames + 1; }
NO void __cyg_profile_func_exit(void *f, void *site) { }
extern const u32 g_tracebuild;
void calls_frame(void) {
    static u32 at = ~0u, last; if (at == ~0u) { at = 0; char p[400], b[16] = { 0 }; u32 n; scopy(p, g_root, 300); scopy(p + slen(p), "calls.txt", 40); HANDLE h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (h != (HANDLE)-1) { ReadFile(h, b, 15, &n, 0); CloseHandle(h); for (char *q = b; *q >= '0' && *q <= '9'; q++) at = at * 10 + *q - '0'; } }
    if (!ct || g_frames == last) return; last = g_frames; u32 N = 1u << 22; if (at > 60 && g_frames == at - 60) for (u32 i = 0; i < N; i++) ct[i].n = 0;
    if (!at || g_frames != at) return; char p[400]; scopy(p, g_root, 300); scopy(p + slen(p), "calls.log", 40); HANDLE h = CreateFileA(p, 0x40000000u, 1, 0, 2, 0, 0); static char o[1 << 22]; u32 k = 0, w;
    for (u32 i = 0; i < g_nfuncs; i++) {
        CALL_ *c = ct + (((u64)g_funcs[i].f - (u64)__ImageBase) >> 4); if (!c->first || k > sizeof o - 100) continue; u32 best = 0; u64 s = (u64)__ImageBase + c->site, bd = 0x40000;
        if (c->n) for (u32 j = 0; j < g_nfuncs; j++) { u64 f = (u64)g_funcs[j].f; if (f <= s && s - f < bd) { bd = s - f; best = g_funcs[j].a; } }
        u32 v[4] = { g_funcs[i].a, c->n, best, c->first - 1 }; for (int q = 0; q < 4; q++) { for (int d = 28; d >= 0; d -= 4) o[k++] = "0123456789abcdef"[v[q] >> d & 15]; o[k++] = q == 3 ? '\n' : ' '; }
    }
    WriteFile(h, o, k, &w, 0); CloseHandle(h); lg("calls.log written, %u bytes", k);
}
void calls_init(void) {
    char p[400]; static char b[2048]; u32 n = 0, k = 0; scopy(p, g_root, 300); scopy(p + slen(p), "watch.txt", 40); HANDLE h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (h != (HANDLE)-1) { ReadFile(h, b, 2000, &n, 0); CloseHandle(h); }
    while (k < n && nw < 64) { u32 v = 0, d = 0; for (; k < n; k++) { int x = b[k] >= '0' && b[k] <= '9' ? b[k] - '0' : b[k] >= 'a' && b[k] <= 'f' ? b[k] - 'a' + 10 : -1; if (x < 0) break; v = v * 16 + x; d++; } u32 plus = k < n && b[k] == '+' ? 200000 : 0; k++; if (d < 8) continue; for (u32 i = 0; i < g_nfuncs; i++) if (g_funcs[i].a == v) { wa[nw] = v; wb[nw] = plus; wf[nw++] = (u64)g_funcs[i].f; } }
    ct = VirtualAlloc(0, (u64)sizeof(CALL_) << 22, 0x3000, 4); }
