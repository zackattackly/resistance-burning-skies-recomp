/* UPDATE NOW in the menus (part of render.c). An installed copy has update.txt (line 1 = server, line 2 = path) and version.txt two folders above
   the program. A thread asks that server for "latest.txt" ("0.2.0 ...") at the start and once an hour; only when that is newer than version.txt the
   button is shown, and only in the menus. Nothing about the player or the PC is sent. A click on it (or U) starts update.ps1 and closes the game.
   Without update.txt (the folder the port is made in) nothing is asked. noupdate.txt = off; updatetest.txt = test aid: always show the button. */
volatile u64 r_level_at; static volatile u32 upd_new; static char upd_ver[16]; static volatile int upd_press; static s32 upd_box[4];
static u32 upd_read(const char *rel, char *o, u32 max) { char b[400]; u32 n = 0; HANDLE f = CreateFileA(path(b, rel), 0x80000000u, 3, 0, 3, 0, 0); if (f == (HANDLE)-1) return 0; ReadFile(f, o, max - 1, &n, 0); CloseHandle(f); o[n] = 0; return n; }
static int upd_newer(const char *a, const char *b) {      /* version a newer than b? numbers with dots */
    for (int i = 0; i < 4; i++) { u32 x = 0, y = 0; while (*a >= '0' && *a <= '9') x = x * 10 + (u32)(*a++ - '0'); while (*b >= '0' && *b <= '9') y = y * 10 + (u32)(*b++ - '0'); if (x != y) return x > y; if (*a == '.') a++; else a = ""; if (*b == '.') b++; else b = ""; }
    return 0;
}
static u32 upd_ask(const u16 *host, const u16 *what, char *o, u32 max) {      /* one page over https; the length, 0 = no answer */
    static void *m; if (!m) m = LoadLibraryExA("winhttp.dll", 0, 0x800); if (!m) return 0; u32 got = 0, n = 0, st = 0, sl = 4;
#define UF(r, n, ...) r (*n)(__VA_ARGS__) = (r (*)(__VA_ARGS__))GetProcAddress(m, "WinHttp" #n); if (!n) return 0
    UF(HANDLE, Open, const u16 *, u32, const u16 *, const u16 *, u32); UF(int, SetTimeouts, HANDLE, s32, s32, s32, s32); UF(HANDLE, Connect, HANDLE, const u16 *, u16, u32); UF(HANDLE, OpenRequest, HANDLE, const u16 *, const u16 *, const u16 *, const u16 *, const u16 **, u32);
    UF(int, SendRequest, HANDLE, const u16 *, u32, void *, u32, u32, u64); UF(int, ReceiveResponse, HANDLE, void *); UF(int, QueryHeaders, HANDLE, u32, const u16 *, void *, u32 *, u32 *); UF(int, ReadData, HANDLE, void *, u32, u32 *); UF(int, CloseHandle, HANDLE);
#undef UF
    static const u16 ag[] = { 'R', 'e', 'c', 'o', 'm', 'p', 0 }; HANDLE s = Open(ag, 4, 0, 0, 0); if (!s) return 0; SetTimeouts(s, 10000, 10000, 10000, 10000); HANDLE c = Connect(s, host, 443, 0), r = c ? OpenRequest(c, 0, what, 0, 0, 0, 0x00800000) : 0;
    if (r && SendRequest(r, 0, 0, 0, 0, 0, 0) && ReceiveResponse(r, 0) && QueryHeaders(r, 19 | 0x20000000, 0, &st, &sl, 0) && st == 200) while (got < max - 1 && ReadData(r, o + got, max - 1 - got, &n) && n) got += n;
    o[got] = 0; if (r) CloseHandle(r); if (c) CloseHandle(c); CloseHandle(s); if (!got) lg("[update] no answer (status %u)", st); return got;
}
static u32 upd_thread(void *p) { (void)p; char t[400], own[32], a[200]; u16 h[120], w[200]; if (!upd_read("..\\..\\update.txt", t, sizeof t) || !upd_read("..\\..\\version.txt", own, sizeof own)) return 0;
    u32 i = 0, k = 0; while (t[i] > ' ' && k < 119) h[k++] = (u8)t[i++]; h[k] = 0; while (t[i] && t[i] <= ' ') i++; k = 0; while (t[i] > ' ' && k < 180) w[k++] = (u8)t[i++]; for (const char *q = "/latest.txt"; *q; q++) w[k++] = (u8)*q; w[k] = 0;
    for (;;) { u32 wait = 600; if (upd_ask(h, w, a, sizeof a) && a[0] >= '0' && a[0] <= '9') { u32 j = 0; while (a[j] > ' ' && j < 15) { upd_ver[j] = a[j]; j++; } upd_ver[j] = 0; upd_new = (u32)upd_newer(upd_ver, own); lg("[update] newest version %s, this is %s: %s", upd_ver, own, upd_new ? "UPDATE NOW is shown" : "up to date"); wait = 3600; }
        if (upd_new) return 0; Sleep(wait * 1000); } }
static int upd_menu(void) {      /* in the front menus: the main menu was loaded after the last look around, and no level has been started since */
    extern volatile u64 in_main_at, in_look_at; u64 m = in_main_at, l = in_look_at, n = now_us(); return m && n - m > 1500000 && !(l > m + 3000000) && !(l && n - l < 1000000) && r_level_at < m && !in_binds_open; }
static int upd_hit(s32 x, s32 y) { return upd_box[2] && x >= upd_box[0] && x < upd_box[2] && y >= upd_box[1] && y < upd_box[3]; }
static void upd_go(void) {
    char c[900], d[400]; u8 si[104] = { 0 }; HANDLE pi[3] = { 0 }; *(u32 *)si = 104; scopy(d, g_root, 300); u32 n = slen(d); for (int k = 0; k < 3; ) { if (!n) return; if (d[--n] == '\\') k++; } d[n] = 0;      /* <folder>\recomp\run\ -> <folder> */
    scopy(c, "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"", 100); scopy(c + slen(c), d, 300); scopy(c + slen(c), "\\update.ps1\"", 20);
    int ok = CreateProcessA(0, c, 0, 0, 0, 0x08000000, 0, d, si, pi); lg("[update] UPDATE NOW pressed: %s", ok ? "update.ps1 started, the game closes" : "update.ps1 could not be started"); if (ok) closing = 1;
}
static void upd_draw(s32 W, s32 H) {
    static int st; if (!st) { st = 1; if (exists("noupdate.txt")) st = 2; else if (exists("updatetest.txt")) { upd_new = 1; scopy(upd_ver, "9.9", 8); } else CreateThread(0, 0, upd_thread, 0, 0, 0); }
    static u64 seen; u64 ku = r_keyt['U']; int key = ku != seen; seen = ku;
    if (!upd_new || !upd_menu()) { upd_box[2] = 0; upd_press = 0; return; }
    if (upd_press || key) { upd_press = 0; upd_go(); }
    s32 vx = view[0], vy = view[1]; float k = view[2] / 960.0f; if (view[2] < 64) return; s32 w = (s32)(236 * k) & ~3, h = (s32)(46 * k), x = vx + (view[2] - w) / 2, y = (vy > 0 ? vy : 0) + (s32)(12 * k); int over = g_mx >= x && g_mx < x + w && g_my >= y && g_my < y + h;
    upd_box[0] = x; upd_box[1] = y; upd_box[3] = y + h; upd_box[2] = x + w;
    static u32 tex, fbo, *pix; static s32 tw, th, was = -1; if (tw != w || th != h) { if (tex) { glDeleteFramebuffers(1, &fbo); glDeleteTextures(1, &tex); } if (pix) VirtualFree(pix, 0, 0x8000); tw = w; th = h; was = -1; pix = VirtualAlloc(0, (u64)w * h * 4, 0x3000, 4);
        glCreateTextures(0x0DE1, 1, &tex); glTextureStorage2D(tex, 1, 0x8058, w, h); glCreateFramebuffers(1, &fbo); glNamedFramebufferTexture(fbo, 0x8CE0, tex, 0); }
    if (!pix) return;
    if (was != over) { was = over; for (s32 i = 0; i < w * h; i++) pix[i] = 0x17120D; rrect(pix, w, h, 2 * k, 2 * k, w - 2 * k, h - 2 * k, 7 * k, 2 * k, 0xE8D8AE, over ? 1.0f : 0.10f);
        u32 col = over ? 0x4A1610 : 0xE8D8AE; float e = 17 * k; gf_text(pix, w, h, GF_DIN, e, (w - gf_width(GF_DIN, e, "UPDATE NOW")) / 2, (s32)(7 * k), col, "UPDATE NOW");
        char s[60]; scopy(s, "Version ", 20); scopy(s + slen(s), upd_ver, 16); scopy(s + slen(s), " is ready  (U)", 20); e = 10.5f * k; gf_text(pix, w, h, GF_DIN, e, (w - gf_width(GF_DIN, e, s)) / 2, (s32)(27 * k), col, s);
        for (s32 a = 0; a < h / 2; a++) for (s32 b = 0; b < w; b++) { u32 t = pix[a * w + b]; pix[a * w + b] = pix[(h - 1 - a) * w + b]; pix[(h - 1 - a) * w + b] = t; }
        glPixelStorei(0x0CF2, 0); glPixelStorei(0x0CF5, 4); glTextureSubImage2D(tex, 0, 0, 0, w, h, 0x80E1, 0x1401, pix); }
    glBlitNamedFramebuffer(fbo, 0, 0, 0, w, h, x, H - y - h, x + w, H - y, 0x4000, 0x2600);
}
