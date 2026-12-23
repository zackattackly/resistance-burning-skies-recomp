/* UPDATE NOW in the menus (part of render.c). An installed copy has update.txt (line 1 = server, line 2 = path) and version.txt two folders above
   the program. A thread asks that server for "latest.txt" ("0.2.0 ...") at the start and once an hour; only when that is newer than version.txt the
   button is shown, and only in the menus. Nothing about the player or the PC is sent. A click on it (or U) starts the updater and closes the game.
   The number of this version always stands there, bottom right, with "You are on the current version" above it once the server has said so.
   Without update.txt (the folder the port is made in) nothing is asked. noupdate.txt = off; updatetest.txt = test aid: always show the button. */
volatile u64 r_level_at; static volatile u32 upd_new, upd_cur; static char upd_ver[16]; static volatile int upd_press; static s32 upd_box[4];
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
    for (;;) { u32 wait = 600; if (upd_ask(h, w, a, sizeof a) && a[0] >= '0' && a[0] <= '9') { u32 j = 0; while (a[j] > ' ' && j < 15) { upd_ver[j] = a[j]; j++; } upd_ver[j] = 0; upd_new = (u32)upd_newer(upd_ver, own); upd_cur = !upd_new; lg("[update] newest version %s, this is %s: %s", upd_ver, own, upd_new ? "UPDATE NOW is shown" : "up to date"); wait = 3600; }
        if (upd_new) return 0; Sleep(wait * 1000); } }
volatile u64 r_menu_at;      /* the menu's script said that the main menu or the Single Player page is shown (kernel.c ngpatch, hooks.c 8101E08E) */
static int upd_menu(void) {      /* on the pages one can click: not in the intros, on the Start screen, in a level or behind the settings */
    extern volatile u64 in_look_at; u64 m = r_menu_at, l = in_look_at, n = now_us(); return m && n - m > 400000 && r_level_at < m && !(l > m + 3000000) && !in_binds_open; }
static int upd_hit(s32 x, s32 y) { return !testing && upd_box[2] && x >= upd_box[0] && x < upd_box[2] && y >= upd_box[1] && y < upd_box[3]; }
static void upd_go(void) {      /* update.bat in the port's folder starts update.ps1, which waits until the game has closed */
    char d[400]; u8 si[104] = { 0 }; HANDLE pi[3] = { 0 }; *(u32 *)si = 104; scopy(d, g_root, 300); u32 n = slen(d); for (int k = 0; k < 3; ) { if (!n) return; if (d[--n] == '\\') k++; } d[n] = 0;      /* <folder>\recomp\run\ -> <folder> */
    /* .\ because with NoDefaultCurrentDirectoryInExePath set, cmd does not look in the current folder */
    char c[] = "cmd.exe /c .\\update.bat"; int ok = CreateProcessA(0, c, 0, 0, 0, 0x08000000, 0, d, si, pi); lg("[update] UPDATE NOW pressed: %s", ok ? "the updater started, the game closes" : "the updater could not be started"); if (ok) closing = 1;
}
/* Bottom right of the menus: this version's number, and above it the button when there is a newer one */
static void upd_draw(s32 W, s32 H) {
    static int st; static char own[24]; if (!st) { st = 1; char v[32]; u32 n = upd_read("..\\..\\version.txt", v, sizeof v), i = 0; own[0] = 'v'; while (i < n && v[i] > ' ' && i < 15) { own[i + 1] = v[i]; i++; } own[i ? i + 1 : 0] = 0;
        if (exists("noupdate.txt")) st = 2; else if (exists("updatetest.txt")) { upd_new = 1; scopy(upd_ver, "9.9", 8); } else CreateThread(0, 0, upd_thread, 0, 0, 0); }
    static u64 seen; u64 ku = r_keyt['U']; int key = ku != seen; seen = ku; int nw = upd_new != 0, cu = !nw && upd_cur;      /* cu: the server answered and there is nothing newer */
    if (!upd_menu()) { upd_box[2] = 0; upd_press = 0; return; }
    if (nw && (upd_press || key)) { upd_press = 0; upd_go(); }
    if (view[2] < 64) return; float k = view[2] / 960.0f; s32 w = (s32)(190 * k), bh = (s32)(40 * k), h = (s32)(60 * k), right = view[0] + view[2], bottom = view[1] + view[3]; if (right > W) right = W; if (bottom > H) bottom = H;
    s32 x = right - w - (s32)(14 * k), y = bottom - h - (s32)(8 * k); int over = nw && g_mx >= x && g_mx < x + w && g_my >= y && g_my < y + bh;
    if (nw) { upd_box[0] = x; upd_box[1] = y; upd_box[3] = y + bh; upd_box[2] = x + w; } else upd_box[2] = 0;
    static u32 tex, vs, fs, pipe, vao, *pix, *mask; static s32 tw, th, was = -1; if (!pipe) { gf_load();
        vs = mk(0x8B31, "#version 450 core\nout gl_PerVertex{vec4 gl_Position;};layout(location=0) out vec2 uv;void main(){vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1);uv=vec2(q.x,1-q.y);gl_Position=vec4(q.x*2-1,1-q.y*2,0,1);}");
        fs = mk(0x8B30, "#version 450 core\nlayout(binding=0) uniform sampler2D T;layout(location=0) in vec2 uv;layout(location=0) out vec4 c;void main(){c=texelFetch(T,ivec2(uv*textureSize(T,0)),0);}");
        glGenProgramPipelines(1, &pipe); glUseProgramStages(pipe, 1, vs); glUseProgramStages(pipe, 2, fs); glGenVertexArrays(1, &vao); }
    if (tw != w || th != h) { if (tex) glDeleteTextures(1, &tex); if (pix) VirtualFree(pix, 0, 0x8000); tw = w; th = h; was = -1; pix = VirtualAlloc(0, (u64)w * h * 8, 0x3000, 4); mask = pix + w * h; glCreateTextures(0x0DE1, 1, &tex); glTextureStorage2D(tex, 1, 0x8058, w, h); }
    if (!pix) return;
    if (was != cu * 4 + nw * 2 + over) { was = cu * 4 + nw * 2 + over; memset(pix, 0, (u64)w * h * 8); u32 cream = 0xE8D8AE; float e = 15 * k;
        gf_text(mask, w, h, GF_DIN, e, w - gf_width(GF_DIN, e, own) - 2 * k, (s32)(42 * k), 0xFFFFFF, own);
        for (s32 i = 0; i < w * h; i++) pix[i] = cream;      /* the number: cream, as see-through as the letters' edges */
        if (cu) { const char *c = "You are on the current version"; float ce = 13 * k, cw = gf_width(GF_DIN, ce, c), x0 = w - cw - 12 * k; s32 tx = (s32)(x0 + 6 * k), ty = (s32)(23 * k);      /* on a dark plate: the menu's picture is bright there */
            for (s32 i = (s32)(20 * k) * w; i < (s32)(41 * k) * w; i++) pix[i] = 0x17120D; rrect(mask, w, h, x0, 20 * k, w - k, 40 * k, 5 * k, k, 0xC8C8C8, 1.0f);
            gf_text(pix, w, h, GF_DIN, ce, tx, ty, cream, c); gf_text(mask, w, h, GF_DIN, ce, tx, ty, 0xFFFFFF, c); }
        if (nw) { s32 n = w * bh; for (s32 i = 0; i < n; i++) pix[i] = 0x17120D; rrect(mask, w, h, k, k, w - k, bh - k, 7 * k, k, 0xFFFFFF, 1.0f); rrect(pix, w, h, k, k, w - k, bh - k, 7 * k, 1.8f * k, cream, over ? 1.0f : 0.10f);
            u32 col = over ? 0x4A1610 : cream; e = 15 * k; gf_text(pix, w, h, GF_DIN, e, (w - gf_width(GF_DIN, e, "UPDATE NOW")) / 2, (s32)(5 * k), col, "UPDATE NOW");
            char s[60]; scopy(s, "Version ", 20); scopy(s + slen(s), upd_ver, 16); scopy(s + slen(s), " is ready (U)", 20); e = 11 * k; gf_text(pix, w, h, GF_DIN, e, (w - gf_width(GF_DIN, e, s)) / 2, (s32)(23 * k), col, s); }
        for (s32 i = 0; i < w * h; i++) pix[i] = (pix[i] & 0xFFFFFF) | (mask[i] & 255) << 24;
        glPixelStorei(0x0CF2, 0); glPixelStorei(0x0CF5, 4); glTextureSubImage2D(tex, 0, 0, 0, w, h, 0x80E1, 0x1401, pix); }
    glBindFramebuffer(0x8D40, 0); glViewport(x, H - y - h, w, h); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0C11); glDisable(0x0B44); glColorMask(1, 1, 1, 1); glEnable(0x0BE2); glBlendEquationSeparate(0x8006, 0x8006); glBlendFuncSeparate(0x0302, 0x0303, 1, 0x0303);
    glBindProgramPipeline(pipe); glBindVertexArray(vao); glBindTextureUnit(0, tex); glBindSampler(0, 0); glDrawArrays(5, 0, 4); glDisable(0x0BE2);
}
