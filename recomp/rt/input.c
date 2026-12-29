/* Controls: keyboard and mouse, and a controller (Xbox through XInput, DualShock 4 / DualSense through their own reports; the PlayStation part comes
   from our Brute Force port). While the player can look around (the game's look code ran in the last 0.2 s: "playing") the mouse is caught and turns the
   view itself, see HOOK(8118AF3E) in hooks.c; everywhere else it is a finger on the touch screen. Alt sets it free while playing.
   clicks.txt (test aid): lines "frame x y" (touch, 1920 x 1088), "frame k CODE" (key), "frame h CODE" (key held for 60 frames), "frame m DX DY" (mouse, each frame, 5 frames; 1000 = 0),
   "frame b BITS" / "frame c BITS" (controller buttons, short / held 60 frames; decimal, bits as in in_pad), "frame l X Y" / "frame r X Y" (left / right stick, 60 frames, per mille + 1000). */
#include "rt.h"
extern volatile s32 r_mouse[3], r_move[2]; extern volatile u8 r_keys[256]; extern volatile u64 r_keyt[256]; extern volatile u32 r_wheel_n, r_wheel_up; extern u32 g_frames; volatile u64 in_look_at; volatile float in_sens = 0.5f;
int have(const char *n) { char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), n, 60); return GetFileAttributesA(b) != 0xFFFFFFFF; }
extern volatile int in_mpmenu; int in_playing(void) { return !in_mpmenu && in_look_at && now_us() - in_look_at < 200000; }
typedef struct { u32 f, x, y, kind; } STEP; static STEP st[500]; static int nst = -1;
static STEP *script(u32 kind, u32 from) {                     /* the next step of this kind that is active now */
    if (nst < 0) { nst = 0; char p[400]; static char b[12000]; u32 l = 0; scopy(p, g_root, 300); scopy(p + slen(p), "clicks.txt", 40); HANDLE h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (h != (HANDLE)-1) { ReadFile(h, b, 11999, &l, 0); CloseHandle(h); }
        u32 v[3] = { 0 }, k = 0, dig = 0, kk = 't'; for (char *q = b; l; q++) { if (*q >= '0' && *q <= '9') { v[k] = v[k] * 10 + *q - '0'; dig = 1; } else { if (dig) { dig = 0; if (k < 2) k++; } if (*q == 'k' || *q == 'm' || *q == 'h' || *q == 'w' || *q == 'b' || *q == 'c' || *q == 'l' || *q == 'r' || *q == 'p') kk = *q; if (*q == '\n' || !*q) { if (v[0] && nst < 500) st[nst++] = (STEP){ v[0], v[1], v[2], kk }; v[0] = v[1] = v[2] = k = 0; kk = 't'; } if (!*q) break; } } }
    extern volatile u32 g_halves; u32 gf = g_halves / 2;      /* the script counts in 30ths of a second */
    for (int i = from; i < nst; i++) if (st[i].kind == kind && gf >= st[i].f && gf < st[i].f + (kind == 'h' || kind == 'c' || kind == 'l' || kind == 'r' || kind == 'p' ? 60 : 5)) return &st[i]; return 0;
}
/* ---- key bindings (F1 in the game window opens the panel, render.c binds_*): two keys or mouse buttons for each action, kept in keybinds.txt
   as lines "name code code" (Windows key codes in hex; 1 2 4 5 6 = left, right, middle, 4th, 5th mouse button; 0E = the mouse wheel either way).
   The menus keep their fixed keys (arrows, Enter, Backspace, Esc). The texts of the game name the bound keys (keytext.h, read at start). */
const char *const in_bind_name[B_N] = { "Move forward", "Move back", "Move left", "Move right", "Fire", "Zoom / aim", "Weapon ability", "Jump",
    "Crouch / cover", "Reload", "Use", "Switch weapon", "Sprint", "Axe attack", "Grenade", "Hedgehog grenade", "Touch prompt",
    "Pause menu", "Gray Tech / scoreboard", "Look over cover", "Lean left", "Lean right", "Down", "Steer drone left", "Steer drone right", "Switch to axe", "Detonate Burr charge" };
const char *const in_bind_id[B_N] = { "forward", "back", "left", "right", "fire", "zoom", "fire2", "jump", "crouch", "reload", "use", "weapon", "sprint", "axe", "grenade", "hedgehog",
    "touch", "pause", "graytech", "up", "leanleft", "leanright", "down", "droneleft", "droneright", "axeswitch", "detonate" };
const char *const in_opt_name[OPT_N] = { "Weapon ability", "Sprint" }; static const char *const opt_id[OPT_N] = { "fire2mode", "sprintmode" }; u8 in_opt[OPT_N];
const u8 in_bind_def[B_N][2] = { { 'W', 0 }, { 'S', 0 }, { 'A', 0 }, { 'D', 0 }, { 1, 0 }, { 2, 0 }, { 4, 'X' }, { 0x20, 0x0D }, { 'C', 0x11 }, { 'R', 0 }, { 'F', 0 }, { '1', 0x0E },
    { 0x10, 0 }, { 'V', 0 }, { 'G', 5 }, { 'H', 6 }, { 'E', 0 }, { 0x1B, 0 }, { 0x09, 0 }, { 0x26, 0 }, { 0x25, 0 }, { 0x27, 0 }, { 0x28, 0 }, { 0x25, 0 }, { 0x27, 0 }, { '2', 0 }, { 'F', 0 } };
u8 in_bind[B_N][2]; volatile int in_binds_open; volatile u64 in_pause_tap, in_back_tap, in_binds_closed; static int bind_loaded;
static void pad_load(void);
void in_bind_load(void) {
    memcpy(in_bind, in_bind_def, sizeof in_bind); memset(in_opt, 0, sizeof in_opt); bind_loaded = 1; pad_load(); char p[400], b[4000]; u32 l = 0; scopy(p, g_root, 300); scopy(p + slen(p), "keybinds.txt", 40); HANDLE h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) return; ReadFile(h, b, 3999, &l, 0); CloseHandle(h); b[l] = 0;
    for (char *s = b; *s;) { char *e = s; while (*e && *e != '\n') e++; char *w = s; while (w < e && *w != ' ') w++; for (u32 a = 0; a < B_N; a++) { u32 n = slen(in_bind_id[a]); if ((u32)(w - s) != n || memcmp(s, in_bind_id[a], n)) continue;
            u32 v[2] = { 0, 0 }, k = 0; for (char *q = w; q < e && k < 2; q++) { if (*q == ' ') { if (q > w) k++; continue; } int d = *q >= '0' && *q <= '9' ? *q - '0' : (*q | 32) >= 'a' && (*q | 32) <= 'f' ? (*q | 32) - 'a' + 10 : -1; if (d >= 0) v[k] = v[k] * 16 + d; }
            in_bind[a][0] = (u8)v[0]; in_bind[a][1] = (u8)v[1]; }
        for (u32 a = 0; a < OPT_N; a++) { u32 n = slen(opt_id[a]); if ((u32)(w - s) == n && !memcmp(s, opt_id[a], n)) { const char *q = w; while (q < e && (*q == ' ' || *q == '0')) q++; in_opt[a] = q < e && *q == '1'; } }
        s = *e ? e + 1 : e; }
}
void in_bind_save(void) {
    char p[400], b[4000]; u32 n = 0, w; static const char hx[] = "0123456789ABCDEF"; scopy(p, g_root, 300); scopy(p + slen(p), "keybinds.txt", 40);
    for (u32 a = 0; a < B_N; a++) { scopy(b + n, in_bind_id[a], 30); n += slen(in_bind_id[a]); for (int k = 0; k < 2; k++) { b[n++] = ' '; b[n++] = hx[in_bind[a][k] >> 4]; b[n++] = hx[in_bind[a][k] & 15]; } b[n++] = '\r'; b[n++] = '\n'; }
    for (u32 a = 0; a < OPT_N; a++) { scopy(b + n, opt_id[a], 30); n += slen(opt_id[a]); b[n++] = ' '; b[n++] = in_opt[a] ? '1' : '0'; b[n++] = '\r'; b[n++] = '\n'; }
    HANDLE h = CreateFileA(p, 0x40000000u, 0, 0, 2, 0x80, 0); if (h != (HANDLE)-1) { WriteFile(h, b, n, &w, 0); CloseHandle(h); } { extern volatile u32 in_bind_gen; in_bind_gen++; } lg("key bindings saved");
}
void in_keyname(u32 c, char *o) {
    static const struct { u8 c; const char *n; } t[] = { { 1, "Left mouse" }, { 2, "Right mouse" }, { 4, "Middle mouse" }, { 5, "Mouse 4" }, { 6, "Mouse 5" }, { 0x0E, "Mouse wheel" }, { 0x0F, "Mouse wheel" },
        { 0x08, "Backspace" }, { 0x09, "Tab" }, { 0x0D, "Enter" }, { 0x10, "Shift" }, { 0x11, "Ctrl" }, { 0x12, "Alt" }, { 0x14, "Caps Lock" }, { 0x1B, "Esc" }, { 0x20, "Space" }, { 0x21, "Page Up" }, { 0x22, "Page Down" },
        { 0x23, "End" }, { 0x24, "Home" }, { 0x25, "Left arrow" }, { 0x26, "Up arrow" }, { 0x27, "Right arrow" }, { 0x28, "Down arrow" }, { 0x2D, "Insert" }, { 0x2E, "Delete" }, { 0xBA, ";" }, { 0xBB, "=" }, { 0xBC, "," },
        { 0xBD, "-" }, { 0xBE, "." }, { 0xBF, "/" }, { 0xC0, "`" }, { 0xDB, "[" }, { 0xDC, "\\" }, { 0xDD, "]" }, { 0xDE, "'" }, { 0xA0, "Left Shift" }, { 0xA1, "Right Shift" }, { 0xA2, "Left Ctrl" }, { 0xA3, "Right Ctrl" } };
    if (!c) { scopy(o, "-", 4); return; } for (u32 i = 0; i < sizeof t / sizeof *t; i++) if (t[i].c == c) { scopy(o, t[i].n, 20); return; }
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) { o[0] = (char)c; o[1] = 0; return; } if (c >= 0x70 && c <= 0x7B) { o[0] = 'F'; c -= 0x6F; if (c >= 10) { o[1] = '1'; o[2] = (char)('0' + c - 10); o[3] = 0; } else { o[1] = (char)('0' + c); o[2] = 0; } return; }
    if (c >= 0x60 && c <= 0x69) { scopy(o, "Num 0", 8); o[4] = (char)('0' + c - 0x60); return; } static const char hx[] = "0123456789ABCDEF"; scopy(o, "Key 00", 8); o[4] = hx[c >> 4]; o[5] = hx[c & 15];
}
/* ---- the controller's buttons for the same actions (padbinds.txt, "name BITS"; the page's Controller side). Bits as XInput's, 400 / 800 = the triggers.
   The sticks are fixed: left moves, right looks. In menus the buttons are fixed too. A button may do several things that never happen together (as at the start). */
const u16 in_pad_def[B_N] = { 0, 0, 0, 0, 0x800, 0x400, 2, 0x1000, 0x2000, 0x4000, 0x4000, 0x8000, 0x40, 0x80, 0x200, 0x100, 0x4000, 0x10, 0x20, 0, 0, 0, 0, 4, 8, 0, 0 };      /* the user's own layout (Dec 23: "make it the default"); no look over / lean on the controller (Dec 23, the user: aiming peeks by itself) */
const u8 in_popt_def[POPT_N] = { 1, 1, 0 }; u8 in_popt[POPT_N]; static const char *const popt_id[POPT_N] = { "fire2mode", "sprintmode", "lookaccel" };      /* the controller's own Hold / Toggle (Dec 23): sprint starts as Toggle, a stick click is hard to hold */
u16 in_pad[B_N]; volatile int in_dev; volatile u32 in_bind_gen;      /* in_dev: 1 = the controller was used last (texts, arrow); in_bind_gen: counts changes (kernel.c writes the texts again) */
void in_pad_save(void) {
    char p[400], b[2000]; u32 n = 0, w; static const char hx[] = "0123456789ABCDEF"; scopy(p, g_root, 300); scopy(p + slen(p), "padbinds.txt", 40);
    for (u32 a = B_FIRE; a < B_N; a++) { scopy(b + n, in_bind_id[a], 30); n += slen(in_bind_id[a]); b[n++] = ' '; for (int k = 12; k >= 0; k -= 4) b[n++] = hx[in_pad[a] >> k & 15]; b[n++] = '\r'; b[n++] = '\n'; }
    for (u32 a = 0; a < POPT_N; a++) { scopy(b + n, popt_id[a], 30); n += slen(popt_id[a]); b[n++] = ' '; b[n++] = in_popt[a] ? '1' : '0'; b[n++] = '\r'; b[n++] = '\n'; }
    HANDLE h = CreateFileA(p, 0x40000000u, 0, 0, 2, 0x80, 0); if (h != (HANDLE)-1) { WriteFile(h, b, n, &w, 0); CloseHandle(h); } in_bind_gen++; lg("controller buttons saved");
}
static void pad_load(void) {
    memcpy(in_pad, in_pad_def, sizeof in_pad); memcpy(in_popt, in_popt_def, sizeof in_popt); char p[400], b[2000]; u32 l = 0; scopy(p, g_root, 300); scopy(p + slen(p), "padbinds.txt", 40); HANDLE h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) return; ReadFile(h, b, 1999, &l, 0); CloseHandle(h); b[l] = 0;
    for (char *s = b; *s;) { char *w = s; while (*w > ' ') w++; for (u32 a = B_FIRE; a < B_N; a++) if (slen(in_bind_id[a]) == (u32)(w - s) && !memcmp(s, in_bind_id[a], (u32)(w - s))) { u32 v = 0; for (char *q = w + (*w == ' '); (*q >= '0' && *q <= '9') || (*q >= 'A' && *q <= 'F'); q++) v = v * 16 + (u32)(*q <= '9' ? *q - '0' : *q - 'A' + 10); in_pad[a] = (u16)v; }
        for (u32 a = 0; a < POPT_N; a++) if (slen(popt_id[a]) == (u32)(w - s) && !memcmp(s, popt_id[a], (u32)(w - s)) && *w == ' ') in_popt[a] = w[1] == '1';
        while (*s && *s != '\n') s++; if (*s) s++; }
    in_pad[B_UP] = in_pad[B_LLEFT] = in_pad[B_LRIGHT] = in_pad[B_AXESW] = in_pad[B_DET] = 0;      /* older files still name them */
}
int in_pad_ps(void);      /* 1 = a PlayStation controller (or the last one was) */
void in_padname(u32 m, char *o) {      /* the button's name on the page */
    static const struct { u16 m; const char *x, *p; } t[] = { { 1, "D-pad up", "D-pad up" }, { 2, "D-pad down", "D-pad down" }, { 4, "D-pad left", "D-pad left" }, { 8, "D-pad right", "D-pad right" }, { 0x10, "Menu", "Options" }, { 0x20, "View", "Share" }, { 0x40, "Left stick click", "L3 (stick click)" }, { 0x80, "Right stick click", "R3 (stick click)" },
        { 0x100, "LB", "L1" }, { 0x200, "RB", "R1" }, { 0x400, "LT", "L2" }, { 0x800, "RT", "R2" }, { 0x1000, "A", "Cross" }, { 0x2000, "B", "Circle" }, { 0x4000, "X", "Square" }, { 0x8000, "Y", "Triangle" } };
    int ps = in_pad_ps(); for (u32 i = 0; i < 16; i++) if (m & t[i].m) { scopy(o, ps ? t[i].p : t[i].x, 24); return; } scopy(o, "-", 4);
}
void in_padglyph(u32 m, u16 *o) {      /* the same for the game's own texts: its fonts have the PlayStation's four signs and the arrows */
    static const u16 dp[4] = { 0x2191, 0x2193, 0x2190, 0x2192 }, fc[4] = { 0x2715, 0x25CB, 0x25A1, 0x25B3 }; for (u32 i = 0; i < 4; i++) if (m & 1u << i) { o[0] = dp[i]; o[1] = 0; return; }
    int ps = in_pad_ps(); if (ps) for (u32 i = 0; i < 4; i++) if (m & 0x1000u << i) { o[0] = fc[i]; o[1] = 0; return; }
    char n[24]; if (m & 0xC0) scopy(n, ps ? (m & 0x40 ? "L3" : "R3") : m & 0x40 ? "left stick click" : "right stick click", 20); else in_padname(m, n); if (!m) scopy(n, "(no button)", 12); u32 i = 0; for (; n[i]; i++) o[i] = (u8)n[i]; o[i] = 0;
}
static int pbound(u32 a);
/* The mouse wheel: one scroll = a tap of the wheel's binding (Switch weapon): the game's own swap between the gun in the hands and the one before it; the others come from the weapon
   wheel (the key held), as on the Vita (Dec 23, the user: "put weapon swapping back to original"). However many notches one scroll has it is one tap; the next after 0.3 s without
   turning. wheelallguns.txt = that way.
   Later that day (the user: "make the scrollwheel work"): in a mission up = the previous gun, down = the next one again (hooks.c next_gun; Dec 19's wish); the key's tap stays the swap. Online as before. */
static u64 wh_pend, wh_bind, wh_axe, wh_quiet; static u32 wh_seen; extern volatile int in_axe_req; extern volatile int in_mp;
static int wh_step;      /* notches while the weapon wheel is open: + clockwise */
static int wm_pend;      /* wheel notches waiting to step a menu: + down, - up */
static void wheel_poll(void) { { static int t = -1, last; extern volatile u32 g_halves; if (t < 0) t = have("wheelat.txt") && have("timelimit.txt"); if (t) { STEP *s = script('w', 0); if (s && !last) { r_wheel_n++; if (s->x == 3) r_wheel_up++; } last = s != 0; } }      /* test aid: "frame w 2" = one notch down, 3 = up; "frame p X Y" = the arrow's place, held 60 frames */
    u64 now = now_us(); u32 n = r_wheel_n, u = r_wheel_up, k = n - wh_seen; static u32 seen_up; u32 ku = u - seen_up; wh_seen = n; seen_up = u; if (!k) return;
    { extern volatile u64 in_wheel_at; if (in_wheel_at && now - in_wheel_at < 150000) { wh_step += (int)(k - ku) - (int)ku; return; } }      /* the weapon wheel is open: one slot a notch (slot_mouse) */
    if (!in_playing()) { wm_pend += (int)(k - ku) - (int)ku; if (wm_pend > 8) wm_pend = 8; if (wm_pend < -8) wm_pend = -8; return; }      /* menus: the notches drag the page (wheel_finger) */
    static int all = -1; if (all < 0) all = have("wheelallguns.txt"); if (now > wh_quiet) { if (!all && !in_mp && (in_bind[B_WEAPON][0] == 0x0E || in_bind[B_WEAPON][1] == 0x0E)) in_axe_req = ku ? 3 : 2; else wh_bind = now + 60000; } wh_quiet = now + 300000;
}
static int wheel_bind(void) { return now_us() < wh_bind; }
static int wheel_axe(void) { return now_us() < wh_axe; }
int in_pressed(u32 k); extern volatile u64 in_drone_at; static int in_drone_now(void) { return in_drone_at && now_us() - in_drone_at < 250000; }
static int det_key(int play, int alt); static int det_finger(int play, int f2);
static int kbound(u32 a, int alt) {      /* keys and mouse */
    if (!bind_loaded) in_bind_load(); for (int k = 0; k < 2; k++) { u32 c = in_bind[a][k]; if (!c || (alt && c <= 2)) continue; if (c == 0x0E || c == 0x0F ? !in_binds_open && wheel_bind() : in_pressed(c)) return 1; } return 0;
}
static int bound(u32 a, int alt) { return kbound(a, alt) || pbound(a); }
int in_pressed(u32 k) {                                       /* a short press lasts at least 50 ms, so that the game sees it */
    if (in_binds_open) return 0;
    if (r_keys[k] || (r_keyt[k] && now_us() - r_keyt[k] < 50000)) return 1;
    STEP *s; for (u32 i = 0; (s = script('k', i)); i = (u32)(s - st) + 1) if (s->x == k) return 1; for (u32 i = 0; (s = script('h', i)); i = (u32)(s - st) + 1) if (s->x == k) return 1; return 0;
}
#define key in_pressed

/* ---- mouse look: the movement since the last call, in counts */
volatile int nb_turn;      /* test aid nearby.txt: keeps looking at the other player */
void in_mouse(float *x, float *y) {      /* fps60.txt: each step turns by the mean of this and the last step's movement (a 125 Hz mouse gives 2, 3, 2, 3 reports per 60 Hz step); the sum stays exact. mouseraw.txt = off */
    s32 a = __atomic_exchange_n(&r_move[0], 0, 5), b = __atomic_exchange_n(&r_move[1], 0, 5); a += nb_turn; STEP *s = script('m', 0); if (s) { a += (s32)s->x - 1000; b += (s32)s->y - 1000; }
    { static u32 n, nz, flips, sum, nl; static s32 la, lb; static u64 t0; n++; if (a || b) { nz++; sum += (u32)(a < 0 ? -a : a) + (u32)(b < 0 ? -b : b); } if ((a > 0 && la < 0) || (a < 0 && la > 0) || (b > 0 && lb < 0) || (b < 0 && lb > 0)) flips++; if (a || b) la = a, lb = b;      /* (Dec 20) the shake stops while the mouse is not captured: what the mouse sends per step */
      if (!t0) t0 = now_us(); if (now_us() - t0 > 5000000) { if (nz && nl < 200) { nl++; lg("[mouse] last 5 s: %u steps, %u with movement, %u counts in all, %u direction flips", n, nz, sum, flips); } t0 = now_us(); n = nz = flips = sum = 0; } }
    static int sm = -1; static u64 smt; if (sm < 0 || now_us() - smt > 1000000) { smt = now_us(); sm = have("fps60.txt") && !have("mouseraw.txt"); } if (!sm) { *x = (float)a; *y = (float)b; return; }
    static float px, py; *x = (a + px) * 0.5f; *y = (b + py) * 0.5f; px = (float)a; py = (float)b;
}
int in_aiming(void) { return in_playing() && bound(B_ZOOM, 0); }

/* ---- the controller, in a thread of its own (asking for one that is not there is slow). pd: buttons as XInput, triggers, sticks */
typedef struct { u16 b; u8 lt, rt; s16 x[4]; } PAD; static volatile PAD pd; static volatile u32 pad_kind; static u32 pad_last = 1; int in_pad_ps(void) { static int t = -1; if (t < 0) t = have("pstest.txt") && have("timelimit.txt"); return t || pad_last == 2; } int in_pad_on(void) { return pad_kind != 0; }
static volatile u64 pad_t[16];
static u32 (__stdcall *rl)(void *, u32 *, u32), (__stdcall *ri)(void *, u32, void *, u32 *); static char ps_path[300]; static u32 ps_pid;
static int ps_find(void) {
    static struct { void *h; u32 type, pad; } l[128]; u32 n = 128, k = rl ? rl(l, &n, 16) : ~0u; if (k == ~0u) return 0;
    for (u32 i = 0; i < k; i++) { if (l[i].type != 2) continue; u32 d[8] = { 32 }, sz = 32; if (ri(l[i].h, 0x2000000B, d, &sz) == ~0u || d[2] != 0x054C || d[5] != 0x00050001) continue; u32 p = d[3]; if (p != 0x05C4 && p != 0x09CC && p != 0x0BA0 && p != 0x0CE6 && p != 0x0DF2) continue; sz = 299; u32 r = ri(l[i].h, 0x20000007, ps_path, &sz); if (r && r != ~0u) { ps_pid = p; return 1; } }
    return 0;
}
static s16 axis(u8 v, int up) { s32 x = ((s32)v - 128) * 258; if (up) x = -x; return (s16)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); }
static int ps_decode(const u8 *r, u32 n, PAD *o) {
    int sense = ps_pid == 0x0CE6 || ps_pid == 0x0DF2, full; const u8 *p; if (r[0] == 1 && n < 10) return 0;
    if (r[0] == 1) p = r + 1, full = sense && n == 64; else if (r[0] == 0x11 && !sense && n > 12) p = r + 3, full = 0; else if (r[0] == 0x31 && sense && n > 13) p = r + 2, full = 1; else return 0;
    u8 a = full ? p[7] : p[4], b = full ? p[8] : p[5]; static const u8 hat[8] = { 1, 9, 8, 10, 2, 6, 4, 5 }; u32 x = (a & 15) < 8 ? hat[a & 15] : 0;
    if (a & 0x20) x |= 0x1000; if (a & 0x40) x |= 0x2000; if (a & 0x10) x |= 0x4000; if (a & 0x80) x |= 0x8000; if (b & 1) x |= 0x100; if (b & 2) x |= 0x200; if (b & 0x10) x |= 0x20; if (b & 0x20) x |= 0x10; if (b & 0x40) x |= 0x40; if (b & 0x80) x |= 0x80;
    o->b = (u16)x; o->lt = full ? p[4] : p[7]; o->rt = full ? p[5] : p[8]; for (u32 i = 0; i < 4; i++) o->x[i] = axis(p[i], i & 1); return 1;
}
/* Where a stick rests: worn sticks (or a pad lying on them) do not rest in the middle; one was found at 45% up, and the view crept upward for ever. A value less than 60% out that does not move
   by more than 3 steps for a second is the new middle (a thumb never holds that still); then 12% around it counts as nothing. */
static void sticks(PAD *p) {
    static struct { s32 rest, at; u64 t; } s[4]; u64 now = now_us();
    for (u32 i = 0; i < 4; i++) {
        s32 x = p->x[i], d = x - s[i].at; if (d > 800 || d < -800 || x > 20000 || x < -20000) s[i].at = x, s[i].t = now;
        else if (now - s[i].t > 1000000) { d = x - s[i].rest; if (d > 1600 || d < -1600) lg("controller: stick %u rests at %d%%", i, x * 100 / 32767); s[i].rest = x; s[i].t = now; }
        s32 v = x - s[i].rest, full = v >= 0 ? 32767 - s[i].rest : 32767 + s[i].rest, m = v < 0 ? -v : v; m = m < 4000 ? 0 : (s32)((s64)(m - 4000) * 32767 / (full - 4000)); if (m > 32767) m = 32767; p->x[i] = (s16)(v < 0 ? -m : m);
    }
}
static u32 pad_bits(const PAD *p) { return (p->b & 0xF3FFu) | (p->lt > 60 ? 0x400u : 0) | (p->rt > 60 ? 0x800u : 0); }
u32 in_pad_now(void) {      /* the buttons held; a short press lasts at least 50 ms, as a key's */
    PAD q = pd; u32 b = pad_bits(&q); u64 n = now_us(); for (u32 i = 0; i < 16; i++) if (pad_t[i] && n - pad_t[i] < 50000) b |= 1u << i;
    STEP *s; for (u32 i = 0; (s = script('b', i)); i = (u32)(s - st) + 1) b |= s->x, in_dev = 1; for (u32 i = 0; (s = script('c', i)); i = (u32)(s - st) + 1) b |= s->x, in_dev = 1; return b;
}
void in_pad_sticks(PAD_ST *s) { s->x = pd.x[0]; s->y = pd.x[1]; }
static int pbound(u32 a) { if (!bind_loaded) in_bind_load(); if (a != B_DRONEL && a != B_DRONER && in_drone_now() && (in_pad[a] & (in_pad[B_DRONEL] | in_pad[B_DRONER]))) return 0; return !in_binds_open && !(in_binds_closed && now_us() - in_binds_closed < 250000) && in_pad[a] && (in_pad_now() & in_pad[a]); }
static void dev_set(int d) { if (in_dev != d) { static u32 n; in_dev = d; if (n++ < 60) lg("[device] %s", d ? "controller" : "keyboard and mouse"); } }
void in_dev_key(void) { dev_set(0); }
void in_dev_mouse(s32 x, s32 y) {      /* 400 counts within half a second: the mouse is used (a bump of the desk is not) */
    static u64 t; static u32 sum; u64 n = now_us(); if (n - t > 500000) t = n, sum = 0; sum += (u32)(x < 0 ? -x : x) + (u32)(y < 0 ? -y : y); if (sum > 400) dev_set(0);
}
static void give(const PAD *p, u32 kind) { if (p) { PAD q = *p; sticks(&q); static u32 was; u32 b = pad_bits(&q), hit = b & ~was; was = b; for (u32 i = 0; hit >> i; i++) if (hit >> i & 1) pad_t[i] = now_us(); pd = q; int far = 0; for (u32 i = 0; i < 4; i++) if (q.x[i] > 12000 || q.x[i] < -12000) far = 1; static u64 since; if (!pad_kind) since = now_us(); if (hit || (far && now_us() - since > 1500000)) dev_set(1); }      /* a worn stick's rest is learned in the first second */ if (kind) { pad_last = kind; if (!pad_kind) { dev_set(1); in_bind_gen++; } }      /* a controller was connected: the prompts are its buttons at once (the user) */ if (kind != pad_kind) lg("controller: %s", kind == 2 ? "PlayStation" : kind ? "Xbox" : "none"); pad_kind = kind; if (!kind) memset((void *)&pd, 0, sizeof pd); }
static u32 pad_thread(void *u) {
    void *us = LoadLibraryExA("user32.dll", 0, 0x800), *x = LoadLibraryExA("xinput1_4.dll", 0, 0x800), *k32 = LoadLibraryExA("kernel32.dll", 0, 0x800); rl = GetProcAddress(us, "GetRawInputDeviceList"); ri = GetProcAddress(us, "GetRawInputDeviceInfoA");
    u32 (__stdcall *get)(u32, void *) = x ? GetProcAddress(x, "XInputGetState") : 0; void *(__stdcall *mkev)(void *, int, int, const char *) = GetProcAddress(k32, "CreateEventA"); int (__stdcall *result)(HANDLE, void *, u32 *, int) = GetProcAddress(k32, "GetOverlappedResult"), (__stdcall *cancel)(HANDLE) = GetProcAddress(k32, "CancelIo"), (__stdcall *reset)(HANDLE) = GetProcAddress(k32, "ResetEvent");
    u32 on = 0, psn = 0, g; u64 look = 0, last = 0; HANDLE h = 0, ev = mkev(0, 1, 0, 0); static struct { u64 a, b, c; void *ev; } ov; static u8 rep[1024]; int pend = 0, heard = 0; PAD ps = { 0 };      /* heard: a report came since it was opened (a paired Bluetooth controller is listed, and opens, even while it is off) */
    for (;;) {
        u64 now = now_us(); int scan = !look || now - look > 2000000, got = 0; if (scan) { look = now; psn = (u32)ps_find(); }
        if (get) for (u32 i = 0; i < 4; i++) if (scan || on >> i & 1) { struct { u32 n; PAD p; } s; if (get(i, &s) == 0) { on |= 1u << i; if (!got) give(&s.p, psn ? 2 : 1); got = 1; } else on &= ~(1u << i); }
        if (got || !psn) { if (h) { cancel(h); if (pend) result(h, &ov, &g, 1); CloseHandle(h); h = 0; pend = 0; } if (!got) give(0, 0); Sleep(got ? 4 : 250); continue; }
        if (!h) { h = CreateFileA(ps_path, 0x80000000u, 3, 0, 3, 0x40000000u, 0); if (h == (HANDLE)-1) { h = 0; Sleep(500); continue; } last = now; heard = 0; memset(&ps, 0, sizeof ps); }
        int bad = 0; g = 0; if (!pend) { memset(&ov, 0, sizeof ov); ov.ev = ev; reset(ev); pend = 1; if (!ReadFile(h, rep, sizeof rep, &g, &ov) && GetLastError() != 997) bad = 1, pend = 0; }
        if (pend && WaitForSingleObject(ev, 20) == 0) { pend = 0; if (result(h, &ov, &g, 0)) { if (ps_decode(rep, g, &ps)) last = now, heard = 1; } else bad = 1; }
        if (bad || now - last > 3000000) { cancel(h); if (pend) result(h, &ov, &g, 1); CloseHandle(h); h = 0; pend = 0; give(0, 0); Sleep(200); continue; } if (heard) give(&ps, 2);
    }
}
static void pad_start(void) { static u32 once; if (!__atomic_exchange_n(&once, 1, 5) && !have("nopad.txt")) CreateThread(0, 0x10000, pad_thread, 0, 0x10000, 0); }
static u8 stick(int neg, int pos, s32 v) { if (neg != pos) return neg ? 0 : 255; s32 x = v / 256 + 128; return (u8)(x < 0 ? 0 : x > 255 ? 255 : x); }

static int have_nofix(void) { static int n = -1; static u64 t; if (n < 0 || now_us() - t > 1000000) t = now_us(), n = have("nosprintfix.txt"); return n; }
/* Hold or toggle (key bindings page, in_opt): toggled, a press turns it on and the next off; off outside play. Sprint toggled also ends after 0.4 s without moving. */
int in_toggle(int which, int down, int play, int moving) {
    static int prev[OPT_N], st[OPT_N]; static u64 still[OPT_N]; if (!bind_loaded) in_bind_load(); if (!in_opt[which]) { prev[which] = down; st[which] = 0; return down; }
    if (!play) { st[which] = 0; prev[which] = down; return 0; } if (down && !prev[which]) st[which] ^= 1; prev[which] = down;
    if (which == OPT_SPRINT && st[which]) { u64 n = now_us(); if (moving) still[which] = 0; else if (!still[which]) still[which] = n; else if (n - still[which] > 400000) st[which] = 0; }
    return st[which];
}
/* Weapon ability toggled (in_opt OPT_FIRE2): only the hold-and-release projectiles (the game enters its aim, hooks.c in_aim_now) stay held after the key
   is let go; then left click (or the ability key again) lets go = fires, and that click does not fire the gun (in_f2_block). Other guns: as held. */
volatile int in_f2_block; volatile u64 in_f2_at;      /* in_f2_at: when the second fire was last down (hooks.c: only then can the game be in its aim) */
static int fire2_mode(int down, int play) {
    static int latched, prev, mprev, pad; static u64 up_at; if (down && !prev) pad = pbound(B_FIRE2) != 0; int opt = pad ? in_popt[OPT_FIRE2] : in_opt[OPT_FIRE2];      /* the device that pressed decides */
    if (!bind_loaded) in_bind_load(); int m = r_keys[1] != 0 || pbound(B_FIRE), click = m && !mprev; if (!m && mprev) up_at = now_us(); mprev = m; int gone = !m && now_us() - up_at > 150000;      /* a short click still counts as pressed for 50 ms */
    if (!opt || !play) { latched = 0; prev = down; if (gone) in_f2_block = 0; return opt ? 0 : down; }
    int press = down && !prev; prev = down; int in_aim_now(void);
    static int rel; if (!m) rel = 1;      /* the firing click was let go */
    if (!latched && in_f2_block && rel && m && !in_aim_now()) { in_f2_block = 0; lg("[fire2] new click after the game's aim ended: the gun fires"); }      /* a click during the aim's last moments fired another tag (user); one held on fires once the aim is over */
    if (latched) { if (click || press) { latched = 0; in_f2_block = 1; rel = 0; lg("[fire2] toggled aim let go: fired"); return 0; } in_f2_block = 1; return 1; }
    if (gone) in_f2_block = 0;
    static int held; if (down) { held = 1; return 1; }
    if (held) { held = 0; if (in_aim_now()) { latched = 1; in_f2_block = 1; lg("[fire2] aim held by toggle; left click fires"); return 1; } }
    return 0;
}
/* (Dec 26) held grenades too: the same slow-down, tint and quieter sound as a second fire */
static int f2_note(int on, int play) { if (on && play) in_f2_at = now_us(); return on; }
/* Finding the sprint state each session (it is not in the player object; in one session it sat at player -94): at a sprint press the 256 KB around the
   player are kept; 0.3 s later every word that went 4 -> 3 with the word 8 bytes before it changed too is a candidate ("[sprintfind]"). With watchsprint.txt
   the first candidate gets write watches (it and the word before; "[watch]" lines show who ends the sprint). */
volatile u32 in_sprint_at;      /* the address found (0: not yet) */
static u32 wsr(void *p) { u32 a = *(u32 *)p; void watch_all(u32, u32, int, int); lg("[watchsprint] watching %x and %x", a, a - 8); watch_all(a, a - 8, 12, 0xD); return 0; }
static void sprint_find(int play, int sent) {
    static int on = -1; if (on < 0) on = have("watchsprint.txt") || have("sprintfind.txt"); if (!on || !play || in_sprint_at) return;
    static u32 *keep, base, steps; static int prev; u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8);
    if (!keep) keep = VirtualAlloc(0, 0x40000, 0x3000, 4);
    if (sent && !prev && pl && gmem_ok(pl - 0x20000, 0x40000)) { base = pl - 0x20000; memcpy(keep, G(base), 0x40000); steps = 1; }
    prev = sent; if (!steps || ++steps < 20) return; steps = 0;
    if (!gmem_ok(base, 0x40000)) return; u32 nf = 0;
    for (u32 i = 2; i < 0x10000; i++) { u32 a = base + 4 * i; if (keep[i] == 4 && ld_u32(a) == 3 && keep[i - 2] != ld_u32(a - 8)) { nf++; lg("[sprintfind] %x: 4 -> 3, word -8 %x -> %x (player %x)", a, keep[i - 2], ld_u32(a - 8), pl); if (nf == 1) in_sprint_at = a; } }
    if (!nf) lg("[sprintfind] no word went 4 -> 3 (player %x)", pl);
    else if (have("watchsprint.txt")) { void watch_all(u32, u32, int, int); static u32 wa; wa = in_sprint_at; CreateThread(0, 0, (void *)wsr, &wa, 0, 0); }
}
/* test aid sprintrec.txt: every pad read in play, sprintrec.bin gets [time us, sprint sent (DO), 0, 0] + the player object's first 4 KB (finding the sprint state) */
static void sprint_rec(int play, int sent) {
    static int on = -1; static HANDLE h; if (on < 0) { on = have("sprintrec.txt"); if (on) { char p[400]; scopy(p, g_root, 300); scopy(p + slen(p), "sprintrec.bin", 20); h = CreateFileA(p, 0x40000000u, 1, 0, 2, 0x80, 0); if (h == (HANDLE)-1) on = 0; } }
    if (!on || !play) return; u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl - 0x4000, 0x10000)) return;
    { float vx, vy; u32 ux = ld_u32(pl + 0x6F0), uy = ld_u32(pl + 0x6F4); memcpy(&vx, &ux, 4); memcpy(&vy, &uy, 4); static u64 last; if (vx * vx + vy * vy > 1 || sent) last = now_us(); if (now_us() - last > 3000000) return; }      /* only while moving, and 3 s after */
    static u32 n, k; if (n > 8000 || (k++ & 3)) return; n++; u32 hd[4] = { (u32)now_us(), (u32)(now_us() >> 32), (u32)sent, pl }, w; WriteFile(h, hd, 16, &w, 0); WriteFile(h, G(pl - 0x4000), 0x10000, &w, 0);      /* 64 KB from 16 KB before the player object, every 4th read */
}
/* Sprint Hold (in_opt OPT_SPRINT = 0): the game's sprint runs ~5 s from one press and a second press does not end it. Test sprintstop.txt: each time the
   sprint key is let go while sprinting (speed over 5.4 m/s), the next way of ending it is tried in turn: 1 movement stick let go for 2 frames, 2 aim (L) for
   3 frames, 3 crouch (CIRCLE) for 2 frames; 0.3 s later "[sprintstop]" logs the speed (run 4.5, sprint 5.85). */
static int ss_method, ss_frames; static u64 ss_at; static float ss_before;
static float pl_speed(void) { u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x700)) return 0; float x, y; u32 a = ld_u32(pl + 0x6F0), b = ld_u32(pl + 0x6F4); memcpy(&x, &a, 4); memcpy(&y, &b, 4); float s = x * x + y * y, r = s; if (s > 0) for (int i = 0; i < 20; i++) r = 0.5f * (r + s / r); return s > 0 ? r : 0; }
/* Dec 21 (user: "the navigation speed in the main menu seems to be capped"): menus run at 30 frames/s and read the keys once a frame, so a tap that went
   down and up between two reads was lost and two taps in one frame were one. In menus every press now reaches the game: one per read, with an "up" read
   between queued presses (at most 3 waiting). menutaps_off.txt = the key's state only. */
static u32 mk_seen[256]; static u8 mk_rep[256];
static void mkey_sync(void) { extern volatile u32 r_keyn[256]; for (u32 k = 0; k < 256; k++) mk_seen[k] = r_keyn[k], mk_rep[k] = 0; }      /* in play: presses there are not menu taps (Dec 21: the pause menu closed again on letting go of Esc) */
static int mkey(u32 k) {
    extern volatile u32 r_keyn[256]; u32 *seen = mk_seen; u8 *rep = mk_rep; static int off = -1; static u64 ot; if (now_us() - ot > 1000000) ot = now_us(), off = have("menutaps_off.txt");
    int cur = key(k); if (k < 3 || off) { seen[k] = r_keyn[k]; return cur; } u32 n = r_keyn[k]; if (n - seen[k] > 3) seen[k] = n - 3;
    if (rep[k]) { if (n != seen[k]) return rep[k] = 0; return rep[k] = (u8)cur; }
    if (n != seen[k]) { seen[k]++; return rep[k] = 1; }
    return rep[k] = (u8)cur;
}
/* Looking with the stick (measured Dec 23, Look Sensitivity 50): the game ignores the first 41 % of the way (the Vita's short sticks), then turns 11 degrees a second at 50 %, 24 at 60, 36 at 70,
   49 at 80, 72 at 90 and 166 at 100. So on a normal controller nothing happened for almost half the way. Here the stick's whole way past its own small dead zone is laid over the
   game's 41 to 100 %, in any direction. nolookcurve.txt = the stick as it is. */
static float root(float v) { float r = v > 1 ? v : 1; for (int i = 0; i < 12; i++) r = 0.5f * (r + v / r); return r; }
static void look_curve(PAD *d) {
    static int off = -1; if (off < 0) off = have("nolookcurve.txt"); if (off) return; float x = d->x[2] / 32767.0f, y = d->x[3] / 32767.0f, m = x * x + y * y; if (m < 0.0004f) { d->x[2] = d->x[3] = 0; return; }
    m = root(m); float w = m / 0.96f; w = w > 1 ? 1 : w; float k = (0.41f + 0.59f * w) / m; x *= k; y *= k;      /* 96 % of the way counts as all of it: sticks do not reach the edge in every direction (Dec 23). Diagonals: hooks.c 8118B02A */
    x = x > 1 ? 1 : x < -1 ? -1 : x; y = y > 1 ? 1 : y < -1 ? -1 : y; d->x[2] = (s16)(x * 32767); d->x[3] = (s16)(y * 32767);
}
extern volatile s32 in_weapon;
/* The swap button (triangle for the game: a tap swaps the two weapon slots, held opens the wheel). Dec 23, the user:
   - After a choice on the wheel a tap gave the axe. Offline (hooks.c in_swap_own; the second slot always read as empty in tests) a tap asks for the gun held
     before instead (in_axe_req 4); to know a tap from the wheel, the game gets the button only after 0.2 s then.
   - Pressed twice within 0.35 s on the controller it takes the axe (in_axe_req 5; the user: "a rapid double tap"; not online, where there is no axe).
   in_wheel_at: the button is held for the wheel and the game stands still for it (render.c wheel_hint). */
extern volatile int in_swap_own, in_mp; volatile u64 in_wheel_at; volatile int in_mpwheel;      /* the wheel is open in an online match, which goes on behind it */ static int wpn_tri(int play, int alt) {
    static u64 at, pat; static int was, pass, pwas, dbl, inplay; u64 now = now_us(); int own = play && in_swap_own && !in_mp, p = pbound(B_WEAPON), raw = kbound(B_WEAPON, alt) || p;
    if (p && !pwas) { if (play && !in_mp && pat && now - pat < 350000) in_axe_req = 5, pat = 0, dbl = 1; else pat = play ? now : 0; } pwas = p;
    if (raw && !was) at = now, pass = !own, inplay = play; if (!dbl) { if (raw && now - at > 200000) pass = 1; if (!raw && was && !pass && play) in_axe_req = 4; } was = raw; if (!raw) dbl = 0;
    if (raw && pass && !dbl && !play && inplay && !in_binds_open) in_wheel_at = now;
    { extern volatile int in_wheel_film; static int off = -1, was_; if (off < 0) off = have("oldmpwheel.txt"); in_mpwheel = !off && in_mp && play && raw && pass && !dbl && in_wheel_film && !in_binds_open; if (in_mpwheel) in_wheel_at = now; if (in_mpwheel != was_) { static u32 n; was_ = in_mpwheel; if (n++ < 60) lg("[wheel] online: %s", was_ ? "open, the mouse is its" : "closed"); } if (!raw) in_wheel_film = 0; }
    return raw && pass && !dbl;
}
I(sceCtrlReadBufferPositive) {
    enum { SEL = 1, STA = 8, UP = 0x10, RI = 0x20, DO = 0x40, LE = 0x80, L = 0x100, R = 0x200, TRI = 0x1000, CIR = 0x2000, CRO = 0x4000, SQU = 0x8000 }; pad_start();
    static const struct { u8 k; u16 play, menu; } m[] = { { 0x26, UP, UP }, { 0x27, RI, RI }, { 0x28, DO, DO }, { 0x25, LE, LE }, { 'W', 0, UP }, { 'A', 0, LE }, { 'S', 0, DO }, { 'D', 0, RI }, { 0x0D, CRO, CRO }, { 0x20, CRO, CRO }, { 0x08, CIR, CIR }, { 'C', CIR, CIR }, { 0x11, CIR, 0 }, { 'R', SQU, SQU }, { 'F', SQU, TRI }, { 'Q', TRI, L }, { 'E', 0, R }, { 0x10, DO, 0 }, { 0x1B, STA, STA }, { 0x09, SEL, SEL }, { 1, R, 0 }, { 2, L, 0 }, { 0x0E, TRI, 0 }, { 0x0F, TRI, 0 } };
    static const struct { u16 p, play, menu; } q[] = { { 1, UP, UP }, { 2, DO, DO }, { 4, LE, LE }, { 8, RI, RI }, { 0x10, STA, STA }, { 0x20, SEL, SEL }, { 0x40, DO, 0 }, { 0x100, 0, L }, { 0x200, 0, R }, { 0x1000, CRO, CRO }, { 0x2000, CIR, CIR }, { 0x4000, SQU, SQU }, { 0x8000, TRI, TRI }, { 0x400, L, L }, { 0x800, R, R } };
    { static int said; if (!said) { said = 1; lg("[ctrl] the game reads the pad: port %u, %u samples asked", A(0), A(2)); } } wheel_poll(); u32 p = A(1), b = 0; int play = in_playing(), alt = key(0x12); PAD d = pd; { STEP *s = script('l', 0); if (s) d.x[0] = (s16)(((s32)s->x - 1000) * 32), d.x[1] = (s16)(((s32)s->y - 1000) * 32), in_dev = 1; s = script('r', 0); if (s) d.x[2] = (s16)(((s32)s->x - 1000) * 32), d.x[3] = (s16)(((s32)s->y - 1000) * 32), in_dev = 1; } if (play) look_curve(&d); u32 pb = in_pad_now(); memset(G(p), 0, 32); { static s32 w = -99; static u32 n; if (play && in_weapon != w && n < 400) n++, lg("[weapon] %d in the hands (was %d)", in_weapon, w), w = in_weapon; } { static int on = -1; static u64 t; if (on < 0) on = have("sticklog.txt"); if (on && play && now_us() - t > 250000) t = now_us(), lg("[walk] %f m/s", pl_speed()); } st_u64(p, now_us());
    static const u16 bb[B_N] = { 0, 0, 0, 0, R, L, 0, CRO, CIR, SQU, SQU, 0 /* weapon: wpn_tri */, 0, 0, 0, 0, 0, STA, SEL, UP, LE, RI, DO, 0, 0, 0, 0 };      /* sprint (DO) below: hold or toggle */ int dr = in_drone_now();
    int dtk = det_key(play, alt); if (play) mkey_sync(); if (play) { for (u32 a = 0; a < B_N; a++) if (bb[a] && !(a == B_USE && dtk) && !(dr && (a == B_LLEFT || a == B_LRIGHT) && (bound(B_DRONEL, alt) || bound(B_DRONER, alt))) && bound(a, alt)) b |= bb[a]; }      /* a flying drone takes the steering keys from leaning */ else for (u32 i = 0; i < sizeof m / sizeof *m; i++) if ((m[i].k > 2 || !alt) && mkey(m[i].k)) b |= m[i].menu; for (u32 i = 0; i < sizeof q / sizeof *q; i++) if (!play && pb & q[i].p) b |= q[i].menu;      /* in play the controller goes through its bindings (bound) */
    { int mv = bound(B_FWD, 0) || bound(B_BACK, 0) || bound(B_LEFT, 0) || bound(B_RIGHT, 0) || d.x[0] * d.x[0] + d.x[1] * d.x[1] > 4000 * 4000;
      int spad = play && pbound(B_SPRINT), fwd = bound(B_FWD, 0) || d.x[1] > 6000;      /* sprint lives only while forward is pushed, key or stick (Dec 23, the user: "immediately stop on both when there is no forward input") */
      /* Controller, Toggle (Dec 23): a short click only gave half a second of sprint, the game wants the button held. So one click holds it until the next click, until forward is let go or the game has ended the sprint itself */
      { static int lat, lp; static u64 at, still, slow; u64 n = now_us(); if (!play || !in_popt[OPT_SPRINT]) lat = 0; else if (spad && !lp) { lat ^= 1; at = n; still = slow = 0; lg("[sprint] controller toggle %s", lat ? "on" : "off"); } lp = spad;
        if (lat) { if (fwd) still = 1; else if (still || n - at > 400000) lat = 0;      /* still: forward was seen since the click */
           if (pl_speed() > 5.4f) slow = 0; else if (n - at > 700000) { if (!slow) slow = n; else if (n - slow > 150000) lat = 0; } if (!lat) lg("[sprint] toggle ended by itself after %u ms", (u32)((n - at) / 1000)); } if (play && in_popt[OPT_SPRINT]) spad = lat; }
      static int glitch; int sdown = ((play && kbound(B_SPRINT, alt)) || spad) && (fwd || glitch || have_nofix()); static int sprev, spd, test = -1; if (sdown && !sprev) spd = spad; if (test < 0) test = have("sprintstop.txt");
      if (!bind_loaded) in_bind_load(); int hold = spd || !in_opt[OPT_SPRINT]; static int nofix = -1; static u64 nft; if (nofix < 0 || now_us() - nft > 1000000) { nft = now_us(); int n = have("nosprintfix.txt"); if (n != nofix) lg("[sprintstop] %s (nosprintfix.txt, read every second)", n ? "OFF: the sprint key goes straight to the game" : "on"); nofix = n; } if (nofix) hold = 0, test = 0;      /* Hold: letting go during a sprint ends it with a short crouch tap (aim tap zoomed the view) (sprintstop.txt = try the 3 ways in turn) */
      static u64 s_down_at, c_at; static int cprev; u64 nw = now_us(); int cdown = bound(B_CROUCH, alt); if (cdown && !cprev && glitch) { glitch = 0; lg("[sprintstop] crouch pressed: the crouch-sprint state is over, sprint stops work again"); } cprev = cdown; if (cdown) c_at = nw;
      if (sdown && !sprev) { s_down_at = nw; if (c_at && nw - c_at < 1500000 && !glitch) { glitch = 1; lg("[sprintstop] sprint after a crouch: no crouch taps until the next crouch press (they ended the user's no-collision state)"); } }      /* a tap (< 0.4 s), or a sprint begun within 1.5 s of a crouch (the user's crouch-sprint trick under low things), keeps the game's own sprint */
      int keep = (nw - s_down_at < 400000 && !spd) || glitch; static int fprev; static u64 lost; if (fwd || !play) lost = 0; else if (fprev && !glitch && !nofix && !test) lost = nw; fprev = fwd;
      if (lost && nw - lost > 300000) lost = 0; if (lost && pl_speed() > 5.4f) { ss_method = 3; ss_frames = 2; ss_at = nw; ss_before = pl_speed(); lost = 0; lg("[sprintstop] forward let go at %.2f m/s: crouch tap", ss_before); sprev = 0; }      /* also when the sprint only gets going just after */
      /* Nothing pushed at all: the game slid on for 0.33 s (5.85 -> 0 m/s); hooks.c halt_step takes the speed away at once. sprintslide.txt = the game's slide */
      { extern volatile u64 in_halt; static int on = -1; if (on < 0) on = !have("sprintslide.txt"); if (ss_at == nw && on && ss_frames == 2) in_halt = nw; if (mv || !play) in_halt = 0; }
      if ((test || hold) && play && sprev && !sdown && keep) { static u32 nk; if (nk < 20) nk++, lg("[sprintstop] key let go: left to the game (%s)", nw - s_down_at < 400000 ? "a tap" : "sprint after a crouch"); }
      if ((test || hold) && play && sprev && !sdown && !keep) { float v = pl_speed(); if (v > 5.4f) { ss_method = test ? ss_method % 3 + 1 : 3; ss_frames = ss_method == 2 ? 3 : ss_method == 1 ? 4 : 2; ss_at = now_us(); ss_before = v; lg("[sprintstop] key let go at %.2f m/s: trying way %d", v, ss_method); } }
      /* Toggle: a press while sprinting ends it the same way (crouch tap); that press is not passed on to the game */
      static int swallow; if (!hold && !test && !nofix && play && sdown && !sprev) { float v = pl_speed(); if (v > 5.4f) { ss_method = 3; ss_frames = 2; ss_at = now_us(); ss_before = v; swallow = 1; lg("[sprintstop] toggle pressed at %.2f m/s: crouch tap", v); } }
      if (!sdown) swallow = 0;
      sprev = sdown;
      if (sdown && !swallow) b |= DO; (void)mv;      /* the game's own sprint: one press runs it ~5 s */
      if (ss_frames > 0) { ss_frames--; if (ss_method == 2) b |= L; else if (ss_method == 3) b |= CIR; }
      { static int on = -1; static u64 t; if (on < 0) on = have("sticklog.txt"); if (on && play && now_us() - t > 30000) { t = now_us(); u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); int ok = pl && gmem_ok(pl, 0x700); float x = 0, y = 0; if (ok) { u32 a = ld_u32(pl + 0x310), e = ld_u32(pl + 0x314); memcpy(&x, &a, 4); memcpy(&y, &e, 4); } lg("[spd] %f stick %d at %f %f", pl_speed(), mv, x, y); } }
      if (ss_at && now_us() - ss_at > 300000) { static u32 nl; if (nl++ < 40) lg("[sprintstop] way %d (%s): speed %.2f -> %.2f after 0.3 s", ss_method, ss_method == 1 ? "stick let go" : ss_method == 2 ? "aim tap" : "crouch tap", ss_before, pl_speed()); ss_at = 0; } sprint_rec(play, (b & DO) != 0); sprint_find(play, (b & DO) != 0); }
    { static int was; int ax = play && bound(B_AXESW, alt); if (ax && !was) { in_axe_req = 1; lg("[axe] Switch to axe pressed"); } was = ax; }
    if (wpn_tri(play, alt) && !in_binds_open) b |= TRI;      /* the weapon key also while the game stands still: the wheel stops the look step, and the Gray Tech tutorial waits, paused, for the wheel */
    if (in_mpwheel) b &= ~(R | L), d.x[2] = d.x[3] = 0;      /* choosing online: no shot, no aiming, the right stick is the wheel's; walking goes on */
    if (in_f2_block && play) b &= ~R;      /* the click that fires a toggled projectile does not fire the gun */
    if (in_binds_open || (in_binds_closed && now_us() - in_binds_closed < 250000) || in_back_tap) b = 0, memset(&d, 0, sizeof d); if (in_pause_tap && now_us() - in_pause_tap < 150000) b |= STA; 
    /* Leaving the game's own page behind our panel: circle until the menu says it has left ("saveprofile", hooks.c): a press while the page still slides in is lost (Dec 23, the user: B 0.6 s after opening) */
    { extern volatile u64 in_left_at; static int held; u64 t0 = in_back_tap, now = now_us(); if (t0) { u64 e = now - t0; held = 1; if (in_left_at > t0 || e > 8000000) { if (now - in_left_at > 300000) { lg("[page] %s after %u ms", in_left_at > t0 ? "left" : "NOT left", (u32)((in_left_at > t0 ? in_left_at - t0 : e) / 1000)); in_back_tap = 0; } } else if (e > 300000 && (e - 300000) % 600000 < 150000) b |= CIR; }
      else if (held) { if (pb & 0x2000 || key(0x08)) b &= ~CIR; else held = 0; } }      /* the binding panel: nothing reaches the game, START once to pause it */
    /* The arrow stays hidden from the first moment of play until START (pause) or the level's HUD goes away: ladders, scenes and the like take
       the mouse from the game without being menus (the user). render.c catch reads in_cursor_off. */
    { extern volatile int in_cursor_off; extern volatile u64 in_main_at;      /* Dec 22: when the main menu was last loaded: quitting lets the game play on for a moment, which hid the arrow for good */ u32 in_hud_now(void); static u32 pb; static u64 st; u32 h = in_hud_now(); u64 now = now_us(); if (((b & STA) && !(pb & STA)) || ((b & SEL) && !(pb & SEL)) || !h || in_binds_open || kbound(B_WEAPON, alt) || (in_mp && !play) /* dead online: its buttons can be clicked */ || (in_main_at && now - in_main_at < 2000000)) in_cursor_off = 0, st = now;      /* the weapon wheel (key held) shows the arrow */ else if (play && now - st > 600000) in_cursor_off = 1; pb = b; }      /* after START the game still reads look for up to 0.2 s: no re-arming for 0.6 s */
    st_u32(p + 8, b); st_u8(p + 12, stick(bound(B_LEFT, 0), bound(B_RIGHT, 0), d.x[0])); st_u8(p + 13, stick(bound(B_FWD, 0), bound(B_BACK, 0), -d.x[1])); if (ss_frames > 0 && ss_method == 1) { st_u8(p + 12, 128); st_u8(p + 13, 128); } st_u8(p + 14, stick(key('J'), key('L'), d.x[2])); st_u8(p + 15, stick(key('I'), key('K'), -d.x[3])); RET(1);
}
/* ---- the touch screen: the mouse in menus, and keys that do the whole gesture where the game only offers touch.
   Icons are looked up in the game's HUD object (in_hud, hooks.c): widget +4 flags (8 = shown, 1 = off), +308 / +30C place on the 960 x 544 screen; a finger uses twice that.
   Grenade, hedgehog: a short press is a tap on the icon (the game's quick throw). Held, the finger slides from the icon to the middle of the screen and stays: the game draws its
   landing reticle under the finger and throws there when the finger lifts (player +5C8 / +5CC), so both are on the crosshair and the mouse aims. */
volatile int in_cursor_off;
volatile u64 in_main_at; u32 in_hud_now(void); static u32 in_hud; typedef struct { int on; s32 x, y; } FINGER;
static int w_shown(u32 off) { if (!in_hud) return 0; u32 f = ld_u32(in_hud + off + 4); return (f & 8) && !(f & 1); }
static int w_place(u32 off, s32 *x, s32 *y) {                /* the icon's place, if the game has one; else what the caller gave (returns 0) */
    if (!w_shown(off)) return 0; float a, b; u32 u = ld_u32(in_hud + off + 0x308), v = ld_u32(in_hud + off + 0x30C); memcpy(&a, &u, 4); memcpy(&b, &v, 4); if (a > 4 && a < 956 && b > 4 && b < 540) { *x = (s32)(a * 2), *y = (s32)(b * 2); return 1; } return 0;
}
enum { W_FRAG = 0x7BA8, W_HEDGE = 0xA22C, W_TOUCH = 0xA0F58, W_LEFT = 0xA15C8, W_RIGHT = 0xA1C38, W_DOWN = 0xA22A8, W_BOTH = 0xA2918, W_AXE = 0xA2F88 };
#define HOLD 140000
#define SLIDE 120000
static s32 mix(s32 a, s32 b, u64 t, u64 d) { return t >= d ? b : a + (s32)((b - a) * (s64)t / (s64)d); }
static FINGER throw_finger(int slot, int down, u32 widget, s32 x, s32 y) {
    static struct { u64 t0, up; s32 x, y; FINGER last; } g[2]; u64 now = now_us(); FINGER r = { 0 };
    if (!down) { if (g[slot].t0) { g[slot].t0 = 0; r = g[slot].last; if (r.x != g[slot].x) r.x = 960, r.y = 544; } return r; }     /* one more picture at the end point, then the finger lifts */
    if (!g[slot].t0 && !w_shown(widget)) { static u64 nl[2]; if (now - nl[slot] > 2000000) { nl[slot] = now; lg("[grenade] %s button not on screen (none left?): no touch", slot ? "hedgehog" : "frag"); } return r; }      /* out of grenades the drag reached the middle and fired the gun's special (user) */
    if (!g[slot].t0) { g[slot].t0 = now; w_place(widget, &x, &y); g[slot].x = x; g[slot].y = y; }
    u64 t = now - g[slot].t0; r.on = 1; r.x = g[slot].x; r.y = g[slot].y; if (t > HOLD) { r.x = mix(r.x, 960, t - HOLD, SLIDE); r.y = mix(r.y, 544, t - HOLD, SLIDE); } g[slot].last = r; return r;
}
/* E (controller: square): does what the prompt on the screen asks for: touches the button or swipes as the arrow says. Returns whether a prompt is there. */
/* The round hand on something in the world that wants a touch (a door's bar, a switch): a finger there. While the thing is out of view the game shows another hand at the edge, with an arrow (BD990). */
enum { W_WORLD = 0xBCCB4 };
extern volatile s32 r_eprompt[2]; extern volatile u64 r_eprompt_t; static int drawn_prompt(void) { return r_eprompt_t && now_us() - r_eprompt_t < 200000; }      /* a touch hand drawn in the last 0.2 s (render.c) */
extern volatile int in_mp; static int prompt(void) { return !in_mp && w_shown(W_WORLD) ? 6      /* only the campaign's HUD has it */ : w_shown(W_TOUCH) ? 1 : w_shown(W_LEFT) ? 2 : w_shown(W_RIGHT) ? 3 : w_shown(W_DOWN) ? 4 : w_shown(W_BOTH) ? 5 : drawn_prompt() ? 7 : 0; }
static void shown_log(void) {                /* E pressed and no prompt known: what does the HUD show now? (looklog.txt) */
    static u64 l; static int on = -1; if (on < 0) on = have("looklog.txt"); if (!on || !in_hud || now_us() - l < 1000000) return; l = now_us(); lg("E: no prompt; shown:");
    for (u32 o = 0; o < 0xC0000; o += 4) { u32 a = in_hud + o, v = ld_u32(a), f = ld_u32(a + 4); if (v < 0x81800000 || v > 0x81860000 || (f & ~0xFEu) || !(f & 8)) continue; float x, y; memcpy(&x, G(a + 0x308), 4); memcpy(&y, G(a + 0x30C), 4); if (x > 1 && x < 960 && y > 1 && y < 544) lg("   widget %x class %x flags %x at %f %f", o, v, f, x, y); }
}
static FINGER prompt_finger(int down, FINGER *second) {
    static u64 t0, up_at; static int kind; static s32 x, y; u64 now = now_us(); FINGER r = { 0 }; *second = r; static const u32 w[8] = { 0, W_TOUCH, W_LEFT, W_RIGHT, W_DOWN, W_BOTH, W_WORLD, 0 };
    if (down && !t0 && !prompt()) shown_log();
    static s32 lx, ly; if (!t0 && up_at && now - up_at < 120000) return r;      /* Dec 21: lifted at least 0.12 s between E touches: quick taps at two places read as a slide down = the gun's second fire (user) */
    if (!t0) { if (!down || !(kind = prompt())) return r; x = 960; y = 544; int got = 1; if (kind == 7) x = r_eprompt[0], y = r_eprompt[1]; else got = w_place(w[kind], &x, &y); static int n;
        if (!got && (kind == 1 || kind == 6)) { static u64 nl; if (now - nl > 500000 && n < 400) { n++; nl = now; lg("prompt %d has no place on the screen (fading out?): no touch", kind); } return r; }      /* Dec 21: E tapped fast hit the middle of the screen = the gun's special (user) */
        { s32 dx = x - lx, dy = y - ly; if (up_at && now - up_at < 400000 && dx * dx + dy * dy > 24 * 24) { static u64 nl2; if (now - nl2 > 300000) { nl2 = now; lg("prompt %d at %d %d: waiting 0.4 s after the last touch at %d %d (would read as a slide)", kind, x, y, lx, ly); } return r; } }      /* Dec 21: 0.12 s was not enough */
        lx = x; ly = y; t0 = now; if (n++ < 400) lg("prompt %d answered at %d %d", kind, x, y); }
    u64 t = now - t0; int tap = kind == 1 || kind == 6 || kind == 7; if (tap ? (!down && t > 80000) : t > 350000) { if (tap || !down) t0 = 0, up_at = now; return r; }
    r.on = 1; r.x = x; r.y = y; s32 d = mix(0, 600, t, 250000);
    if (kind == 2) r.x = 1260 - d; if (kind == 3) r.x = 660 + d; if (kind == 4) r.y = 300 + d; if (kind == 5) { r.x = 900 - d; r.y = 544; *second = (FINGER){ 1, 1020 + d, 544 }; } return r;
}
/* second fire: a finger held on the crosshair, or the slide the gun wants (in_drag, hooks.c) */
extern volatile u32 in_drag; extern volatile u64 in_drag_at;
/* Burr charge (the Sixeye, weapon 8; hooks.c in_weapon): the second fire, held or tapped, shoots a charge when it is let go; its next press sets it off (Dec 23, the user: the same button) and
   is not a second fire; so does the Detonate key (default F, shared with Use: Use when no charge is out). Setting off = touching the round button at the bottom right (960x544: 730, 490; shown all the time the gun is held). A tap while the charge still flies does nothing, so the
   touches repeat, 0.1 s on / 0.1 s off, for 0.55 s at least and until 1.5 s after the shot. Log "[burr]". */
extern volatile s32 in_weapon; static u64 det_tap, det_from, det_placed;      /* the touches: det_from .. det_tap; det_placed: when the last charge was shot */
/* A charge is out while the game shows its red icon (render.c r_burr_at; it comes 50 ms after the shot and goes with the bang), or for 0.4 s after a shot. Before, every press counted as a shot, also without ammunition. */
extern volatile u64 r_burr_at; static int det_is_out(void) { u64 n = now_us(); return (r_burr_at && n - r_burr_at < 100000) || (det_placed && n - det_placed < 400000); }
static void det_go(void) { u64 n = now_us(), ready = det_placed + 1500000; det_from = n; det_tap = n + 550000; if (ready > det_tap) det_tap = ready; lg("[burr] set off: touches the charge button for %u ms (shot %u ms ago)", (u32)((det_tap - n) / 1000), (u32)((n - det_placed) / 1000)); }
static int det_key(int play, int alt) { static int was, take; int k = play && bound(B_DET, alt); if (k && !was && in_weapon == 8 && det_is_out()) take = 1, det_go(); if (!k) take = 0; was = k; return take; }      /* before the buttons: 1 = the key is taken from Use */
static int det_press(int play, int down) {      /* the button itself, before Hold / Toggle: the press that sets the charge off is taken away */
    static int was, take; if (down && !was && play && in_weapon == 8 && det_is_out()) take = 1, det_go();
    was = down; if (!down) take = 0; return down && !take;
}
static int det_finger(int play, int f2) {          /* follows the second fire's down state */
    static int prev; static u64 on; u64 now = now_us(); if (!(play && in_weapon == 8)) { prev = 0; return f2; } if (f2 && !prev) on = now, det_tap = 0;
    if (!f2 && prev && now - on >= 20000) { det_placed = now; lg("[burr] charge shot (second fire held %u ms)", (u32)((now - on) / 1000)); } prev = f2; return f2;
}
static FINGER fire2_finger(int down, FINGER *second) {
    static u64 t0; static u32 way; static int held; u64 now = now_us(); FINGER r = { 0 }; *second = r;
    if (down && !held) { t0 = now; way = now - in_drag_at < 200000 ? in_drag : 0; } held = down; if (!t0) return r; u64 t = now - t0; if (!down && (!way || t > 330000)) { t0 = 0; return r; }
    if (way == 3) { s32 d = mix(0, 600, t, 250000); *second = (FINGER){ 1, 1020 + d, 544 }; return (FINGER){ 1, 900 - d, 544 }; }
    r.on = 1; r.x = 960; r.y = !way ? 544 : way == 1 ? mix(110, 990, t, 250000) : mix(990, 110, t, 250000); return r;
}
/* The wheel in menus (the user: move the page, not the highlight): the notches become a finger drag where the mouse is, 120 px a notch (down = the page moves
   up, as a touch swipe upward), slid over 120 ms, held 40 ms so it does not fling, lifted, then 60 ms before the next. */
static FINGER wheel_finger(int play) {
    static u64 t0; static s32 x, y, dy; u64 now = now_us(); FINGER r = { 0 }; if (play) { t0 = 0; return r; }
    if (t0 && now - t0 > 220000) t0 = 0;
    if (!t0 && wm_pend && !r_mouse[2]) { x = r_mouse[0] > 0 && r_mouse[0] < 1920 ? r_mouse[0] : 960; y = r_mouse[1] > 0 && r_mouse[1] < 1088 ? r_mouse[1] : 544;      /* at the mouse (the screen middle missed mission select's list) */ dy = -wm_pend * 120; wm_pend = 0;
        if (y + dy < 20) dy = 20 - y; if (y + dy > 1068) dy = 1068 - y; t0 = now; }
    if (!t0) return r; u64 t = now - t0; if (t > 160000) return r; r.on = 1; r.x = x; r.y = y + mix(0, dy, t, 120000); return r;
}
static void mel_log(void) {      /* what the game's melee button handler (81015F1E) looks at */
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x1000)) { lg("[melee] no player"); return; } u32 o = ld_u32(pl + 0x544), v = o && gmem_ok(o, 0x1000) ? ld_u32(o + 0x6D4) : 0;
    char t[90]; t[0] = 0; void fmtname(char *b, const char *f, ...); if (v && gmem_ok(v, 0x80)) fmtname(t, "%x %x %x %x %x %x %x %x", ld_u32(v), ld_u32(v + 4), ld_u32(v + 8), ld_u32(v + 12), ld_u32(v + 16), ld_u32(v + 20), ld_u32(v + 24), ld_u32(v + 28)); lg("[melee] player %x weapon %d, body %x, buttons %x: %s", pl, (s32)ld_u32(pl + 0x59C), o, v, t); }
/* The Gray Tech screen (render.c saw its cube in the last 0.3 s) only knows touch: the d-pad, either stick, W A S D or the arrows turn the cube (a swipe over it that way), LB / RB, Q / E
   touch the arrows beside the weapon's name, A / Enter / Space touch the cube (= choose this upgrade). B / Backspace leave, as the game has it. nocubekeys.txt = off. */
volatile u64 r_cube_at;
static FINGER cube_finger(void) {
    static int off = -1; if (off < 0) off = have("nocubekeys.txt"); u64 now = now_us(); static u64 t0; static int act; FINGER r = { 0 }; if (off || in_binds_open || !r_cube_at || now - r_cube_at > 300000) { t0 = 0; return r; }
    if (t0 && now - t0 > (act < 5 ? 420000u : 300000u)) t0 = 0;
    if (!t0) { u32 b = in_pad_now(); PAD d = pd; STEP *s = script('l', 0); if (s) d.x[0] = (s16)(((s32)s->x - 1000) * 32), d.x[1] = (s16)(((s32)s->y - 1000) * 32); s32 x = d.x[0], y = d.x[1]; if (x * x / 4 + y * y / 4 < 9000 * 9000 / 4) x = d.x[2], y = d.x[3]; int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, st = ax > 16000 || ay > 16000; static u32 was; u32 now_b = (b & 0x1300) | (key('Q') ? 0x100 : 0) | (key('E') ? 0x200 : 0) | (key(0x0D) || key(0x20) ? 0x1000 : 0), hit = now_b & ~was; was = now_b;
        act = b & 4 || key('A') || key(0x25) || (st && ax >= ay && x < 0) ? 1 : b & 8 || key('D') || key(0x27) || (st && ax >= ay && x > 0) ? 2 : b & 1 || key('W') || key(0x26) || (st && ay > ax && y > 0) ? 3 : b & 2 || key('S') || key(0x28) || (st && ay > ax && y < 0) ? 4 : hit & 0x100 ? 5 : hit & 0x200 ? 6 : hit & 0x1000 ? 7 : 0;
        if (!act) return r; t0 = now; { static u32 n; if (n++ < 60) lg("[cube] %s", act == 1 ? "left" : act == 2 ? "right" : act == 3 ? "up" : act == 4 ? "down" : act == 5 ? "previous weapon" : act == 6 ? "next weapon" : "choose"); } }
    u64 t = now - t0; if (act >= 5) { if (t > 90000) return r; r.on = 1; r.x = act == 5 ? 561 : act == 6 ? 1373 : 960; r.y = act == 7 ? 586 : 112; return r; }
    if (t > 200000) return r; r.on = 1; s32 m = mix(-130, 130, t, 160000); r.x = 960 + (act == 1 ? -m : act == 2 ? m : 0); r.y = 586 + (act == 3 ? -m : act == 4 ? m : 0); return r;
}
/* The weapon wheel only knows touch as well: with the controller's Switch weapon button held, either stick touches the slot it points at (8 slots, 20 and 60 degrees from straight up and
   down, 410 px from the middle; two of the sides have a gap). The choice stays when the stick is let go; the gun comes when the button is let go, as with a finger. */
/* By keyboard and mouse (Dec 23, the user: "the weapon wheel isnt working for mouse and keyboard like it should"): with the key held the arrow starts in the middle; the slot it is moved
   toward is taken, without a click; a scroll steps round from the gun in the hands. Clicks still work, on the cube too. */
static FINGER slot_mouse(int play) {
    static const s16 sl[8][2] = { { -140, -385 }, { 140, -385 }, { -358, -205 }, { 358, -205 }, { -358, 205 }, { 358, 205 }, { -140, 385 }, { 140, 385 } }; static const u8 ring[8] = { 0, 1, 3, 5, 7, 6, 4, 2 }, of[9] = { 7, 7, 0, 2, 6, 1, 3, 5, 4 }, gun[8] = { 2, 5, 3, 6, 8, 7, 4, 0 };      /* the slots clockwise; each gun's slot, each slot's gun (scrolling passes over guns the player does not have) */
    FINGER r = { 0 }; static int in, cur = -1; static s32 ox, oy; static u64 t0; u64 now = now_us(); extern volatile u64 r_cube_at; extern volatile s32 in_weapon;
    STEP *s = script('p', 0); s32 mx = s ? (s32)s->x : r_mouse[0], my = s ? (s32)s->y : r_mouse[1]; int open = in_wheel_at && now - in_wheel_at < 100000;
    if (!open || play || in_dev || !kbound(B_WEAPON, 0) /* the finger goes with the key, or the choice is lost */ || in_binds_open || (r_mouse[2] && !in_mpwheel) || (r_cube_at && now - r_cube_at < 300000)) { if (!open) in = 0, wh_step = 0; cur = -1; return r; }
    if (!in) in = 1, ox = mx, oy = my, wh_step = 0; int b = cur; s32 dx = mx - ox, dy = my - oy;
    if (wh_step) { int q = 0; if (b < 0) b = of[in_weapon >= 0 && in_weapon < 9 ? in_weapon : 0]; while (ring[q] != b) q++; int d = wh_step > 0 ? 1 : -1, k = wh_step * d; extern volatile u32 in_owned; for (; k > 0; k--) for (int j = 0; j < 8; j++) { q = (q + d) & 7; if (in_owned >> gun[ring[q]] & 1) break; } b = ring[q]; wh_step = 0; ox = mx; oy = my; }
    else if (dx * dx + dy * dy > 12 * 12) { s32 x = mx - 960, y = my - 544; ox = oy = -9999;      /* until it moves, the place is the last menu's, or a scroll chose */
        if (x * x + y * y < 130 * 130) { cur = -1; return r; } float best = -1e9f; for (int i = 0; i < 8; i++) { float q = (float)x * sl[i][0] + (float)y * sl[i][1]; if (q > best) best = q, b = i; } }
    if (b < 0) return r; if (b != cur) { cur = b; t0 = now; static u32 n; if (n++ < 60) lg("[slot] wheel slot %d (mouse)", b); }
    if (now - t0 < 50000) return r; r.on = 1; r.x = 960 + sl[b][0]; r.y = 544 + sl[b][1]; return r;
}
static FINGER slot_finger(int play) {
    static const s16 sl[8][2] = { { -140, -385 }, { 140, -385 }, { -358, -205 }, { 358, -205 }, { -358, 205 }, { 358, 205 }, { -140, 385 }, { 140, 385 } }; FINGER r = { 0 }; u64 now = now_us(); static u64 t0, tp; static int cur = -1; if (play) tp = now;
    int held = pbound(B_WEAPON); static int in; if (!held) in = 0; else if (play) in = 1; if (!held || play || !in || in_binds_open) { cur = -1; t0 = 0; return r; }
    { static u64 g; static u32 pb; u32 b = in_pad_now(); if (b & ~pb & 0x40) g = now, lg("[slot] left stick click: Grey Tech"); pb = b; if (g && now - g < 1000000) { if (now - g < 120000) r = (FINGER){ 1, 960, 544 }; return r; } }      /* the cube in the middle of the wheel */
    PAD d = pd; STEP *s = script('l', 0); if (s) d.x[0] = (s16)(((s32)s->x - 1000) * 32), d.x[1] = (s16)(((s32)s->y - 1000) * 32); s32 x = d.x[0], y = d.x[1]; if (in_mpwheel || x / 8 * (x / 8) + y / 8 * (y / 8) < 2000 * 2000) x = d.x[2], y = d.x[3]; if (x / 8 * (x / 8) + y / 8 * (y / 8) < 2000 * 2000) return r;
    int b = 0; float best = -1e9f; for (int i = 0; i < 8; i++) { float q = (float)x * sl[i][0] - (float)y * sl[i][1]; if (q > best) best = q, b = i; } if (b != cur) { cur = b; t0 = now; static u32 n; if (n++ < 60) lg("[slot] wheel slot %d", b); }
    if (now - t0 < 50000) return r; r.on = 1; r.x = 960 + sl[b][0]; r.y = 544 + sl[b][1]; return r;
}
I(sceTouchRead) {
    static struct { int was; u32 id; } f[8]; static u32 id; u32 p = A(1), n = 0; memset(G(p), 0, 144); st_u64(p, now_us()); if (A(0)) RET(1); int play = in_playing(), alt = key(0x12); STEP *s = script('t', 0);
    static u32 said; if ((in_hud = in_hud_now()) && !said) said = 1, lg("HUD at %x", in_hud);
    { static int was, n; int k = play && bound(B_AXE, alt); if (k && !was && n < 20) { s32 mx = 0, my = 0; int pl = w_place(W_AXE, &mx, &my); n++; lg("[melee] key: button shown %d, place known %d at %d,%d (%s HUD %x)", w_shown(W_AXE), pl, mx, my, in_mp ? "online" : "campaign's", in_hud); mel_log(); } was = k; }
    FINGER t2 = { 0 }, t[8] = { { s || (r_mouse[2] && (!play || alt) && !in_binds_open), s ? (s32)s->x : r_mouse[0], s ? (s32)s->y : r_mouse[1] }, { play && (bound(B_AXE, alt) || wheel_axe()), 1800, 714 }, fire2_finger(det_finger(play, f2_note(fire2_mode(det_press(play, play && bound(B_FIRE2, alt)), play), play)), &t2) }; t[7] = t2;      /* mouse, axe, second fire */
    if (t[1].on) w_place(W_AXE, &t[1].x, &t[1].y);
    t[3] = throw_finger(0, f2_note(play && bound(B_GREN, alt), play), W_FRAG, 1800, 478); t[4] = throw_finger(1, f2_note(play && bound(B_HEDGE, alt), play), W_HEDGE, 1800, 242);
    { extern volatile u64 r_frag_t0, r_ring_drawn; static int gone; u64 now = now_us();      /* a held frag (render.c frag_draw); the log measures the fuse: hold time, and when the game stopped drawing its ring while still held */
      { extern volatile u64 r_hedge_t0; if (t[4].on && !r_hedge_t0) r_hedge_t0 = now; else if (!t[4].on && r_hedge_t0) { lg("[hedge] held %u ms", (u32)((now - r_hedge_t0) / 1000)); r_hedge_t0 = 0; } }      /* a held hedgehog: its spiked circle (render.c) */
      if (t[3].on && !r_frag_t0) { r_frag_t0 = now; gone = 0; } else if (!t[3].on && r_frag_t0) { lg("[frag] held %u ms", (u32)((now - r_frag_t0) / 1000)); r_frag_t0 = 0; }
      if (r_frag_t0 && !gone && now - r_frag_t0 > 600000 && now - r_ring_drawn > 300000) { gone = 1; lg("[frag] ring no longer drawn %u ms after the press, grenade still held", (u32)((r_ring_drawn - r_frag_t0) / 1000)); } } t[5] = prompt_finger(bound(B_TOUCH, alt), &t[6]); if (play && now_us() >= det_from && now_us() < det_tap && (now_us() - det_from) / 100000 % 2 == 0) t[5] = (FINGER){ 1, 1460, 980 };
    { extern volatile u64 r_menu_at; if (!play && !r_menu_at && !in_binds_open && !t[0].on && ((in_pad_now() & 0x1010) || key(0x0D) || key(0x20))) t[0] = (FINGER){ 1, 954, 750 }; }      /* the Start screen only takes a touch: A / Menu, Enter or Space touch its button */
    { FINGER q = slot_finger(play && !in_mpwheel); if (!q.on) q = slot_mouse(play && !in_mpwheel); if (q.on && !t[0].on) t[0] = q; }
    { FINGER q = cube_finger(); if (q.on && !t[0].on) t[0] = q; }
    { FINGER wf = wheel_finger(play); if (!play && wf.on) t[3] = wf; }
    { extern volatile int r_ring_mode; static u64 at; static int last; int m = t[2].on || t[7].on ? 2 : t[3].on || t[4].on ? 1 : 0; u64 now = now_us();      /* the aiming ring: a second fire hides it, a grenade makes it small (render.c ring_fix); kept 0.6 s after letting go, while the ring fades */
      if (m) { last = m; at = now; } { extern volatile u64 r_ring_drawn; u64 rd = r_ring_drawn; r_ring_mode = m ? m : at && (now - at < 600000 || (last == 2 && now - at < 5000000 && rd > at && now - rd < 300000)) ? last : 0; } }
    if (play && in_drone_now() && !t[3].on && !t[4].on) { int l = bound(B_DRONEL, alt), rr = bound(B_DRONER, alt); if (l != rr) t[3] = (FINGER){ 1, l ? 240 : 1680, 544 }; }      /* drone steering: a finger on that side  */
    for (u32 i = 0; i < 8; i++) { int on = n < 6 && t[i].on && t[i].x >= 0 && t[i].y >= 0 && t[i].x < 1920 && t[i].y < 1088; if (on && !f[i].was) f[i].id = id = (id + 1) & 127; f[i].was = on; if (!on) continue; u32 o = p + 16 + 16 * n++; st_u8(o, (u8)f[i].id); st_u8(o + 1, 128); st_u16(o + 2, (u16)t[i].x); st_u16(o + 4, (u16)t[i].y); }
    st_u32(p + 12, n); RET(1);
}
I(sceTouchGetPanelInfo) { u32 p = A(1); memset(G(p), 0, 48); st_u16(p + 4, 1919); st_u16(p + 6, A(0) ? 889 : 1087); st_u16(p + 12, 1919); st_u16(p + 14, A(0) ? 889 : 1087); st_u8(p + 17, 128); RET(0); }
