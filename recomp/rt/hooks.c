/* Our own code inside the game's functions. HOOK(ADDRESS) at the start of a line runs before that function of the game;
   tools\\arm2c.py looks for these lines, so after adding one, the C code has to be made again (README, step 2). */
#include "rt.h"
#define HOOK(a) void hook_##a(CPU *c)
int ngplus(void); void ng_tick(void); static void g1_tick(CPU *c);
extern volatile u8 r_keys[256]; extern volatile s32 r_mouse[3]; extern u32 g_frames;
int in_pressed(u32 key);

/* Movies: the player's state is at 818C10D8 (3, 4 = playing), its flags at 818C10DC (2 = repeats), the open movie at 81860484 (+8 frames in all, +C this frame).
   Space, Enter, Esc, a click or the controller's A, B, START (Dec 23, user: "i cant skip cutscenes on controller") puts it on its last frame, so that it ends the usual way. A key has to go down while the movie runs. */
HOOK(810E02F6) {
    static u32 movie, held; u32 st = ld_u32(0x818C10D8), m = ld_u32(0x81860484), down = in_pressed(0x20) || in_pressed(0x0D) || in_pressed(0x1B) || r_mouse[2] || (in_pad_now() & 0x3010);
    if ((st != 3 && st != 4) || !m || ld_u32(0x818C10DC) & 2) { movie = 0; return; }
    if (movie != m) { movie = m; held = 1; } if (!down) held = 0; if (!down || held || ld_u32(m + 12) < 10) return;
    if (ld_u32(m + 12) < ld_u32(m + 8)) { lg("movie skipped at picture %u of %u", ld_u32(m + 12), ld_u32(m + 8)); st_u32(m + 12, ld_u32(m + 8)); } held = 1;
}

/* Three sensitivities (Dec 22, the user): Look = the game's own (profile +330, 0 to 1), ADS (aiming) and Scope (while the game draws a gun's scope over the picture, 8102E67E) are ours, kept in
   sens.txt as 0 to 100; until they are set they follow Look, which is how it was before. The sliders are Options.flipSticks / flipTriggers (kernel.c kpatch, tools\sensmenu.py): the game fills its
   options in 81020F62 (r0 +4 the movie, r1 the path) and ours are filled just before, by the same calls; a moved slider sends fscommand(its label's name, value), see 811E486E.
   Mouse: sens_now in the hook below. Controller: the look code 8118B0E8 reads the profile's value at its start, so ours stands there until 8118AF3E, which it calls. */
int have(const char *n); int in_aiming(void); volatile u64 in_scope_at; static int sens_v[2] = { -1, -1 }, sens_dirty, sens_ok; static u32 sens_at; static u32 sens_was;
static const char *sens_path(char *p) { scopy(p, g_root, 300); scopy(p + slen(p), "sens.txt", 40); return p; }
static void sens_load(void) { if (sens_ok) return; sens_ok = 1; char p[400], b[64] = { 0 }; u32 n = 0; HANDLE h = CreateFileA(sens_path(p), 0x80000000u, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) return; ReadFile(h, b, 60, &n, 0); CloseHandle(h);
    int i = 0; for (char *q = b; *q && i < 2;) { if (*q >= '0' && *q <= '9') { int v = 0; while (*q >= '0' && *q <= '9' && v < 1000) v = v * 10 + *q++ - '0'; sens_v[i++] = v > 100 ? 100 : v; } else if (*q == '-') { i++; q++; while (*q >= '0' && *q <= '9') q++; } else q++; } lg("[sens] ads %d, scope %d (-1 = as Look)", sens_v[0], sens_v[1]); }
volatile int in_mpmenu; void in_psens_save(void); static void sens_save(void) { if (sens_dirty & 2) in_psens_save(); if (!(sens_dirty & 1)) { sens_dirty = 0; return; } sens_dirty = 0; char p[400], b[64]; int n = 0; for (int i = 0; i < 2; i++) { int v = sens_v[i]; if (v < 0) { b[n++] = '-'; b[n++] = '1'; } else { if (v > 99) b[n++] = (char)('0' + v / 100); if (v > 9) b[n++] = (char)('0' + v / 10 % 10); b[n++] = (char)('0' + v % 10); } b[n++] = i ? '\n' : ' '; }
    u32 w; HANDLE h = CreateFileA(sens_path(p), 0x40000000u, 0, 0, 2, 0x80, 0); if (h != (HANDLE)-1) { WriteFile(h, b, n, &w, 0); CloseHandle(h); } lg("[sens] saved: ads %d, scope %d", sens_v[0], sens_v[1]); }
/* The controller has its own three (Look, ADS, Scope; Dec 23, the user), set on the same page when it is opened by controller, kept in padsens.txt: 0-100, 50 = the game's middle */
int in_psens[3] = { 60, 50, 70 };      /* the user's own (Dec 23) */ static int psens_ok;
static void psens_load(void) { if (psens_ok) return; psens_ok = 1; char p[400], b[64] = { 0 }; u32 n = 0; scopy(p, g_root, 300); scopy(p + slen(p), "padsens.txt", 40); HANDLE h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) return; ReadFile(h, b, 60, &n, 0); CloseHandle(h);
    int i = 0; for (char *q = b; *q && i < 3;) if (*q >= '0' && *q <= '9') { int v = 0; while (*q >= '0' && *q <= '9' && v < 1000) v = v * 10 + *q++ - '0'; in_psens[i++] = v > 100 ? 100 : v; } else q++; }
void in_psens_load(void) { psens_load(); }
void in_psens_save(void) { char p[400], b[64]; u32 n = 0, w; for (int i = 0; i < 3; i++) { int v = in_psens[i]; if (v > 99) b[n++] = '1'; if (v > 9) b[n++] = (char)('0' + v / 10 % 10); b[n++] = (char)('0' + v % 10); b[n++] = i < 2 ? ' ' : '\n'; }
    scopy(p, g_root, 300); scopy(p + slen(p), "padsens.txt", 40); HANDLE h = CreateFileA(p, 0x40000000u, 0, 0, 2, 0x80, 0); if (h != (HANDLE)-1) { WriteFile(h, b, n, &w, 0); CloseHandle(h); } lg("[sens] controller: look %d, ads %d, scope %d", in_psens[0], in_psens[1], in_psens[2]); }
static int sens_mode(void) { return now_us() - in_scope_at < 150000 ? 2 : in_aiming() ? 1 : 0; }
static float sens_now(int m, float look) { sens_load(); return m && sens_v[m - 1] >= 0 ? sens_v[m - 1] * 0.01f : look; }
static u32 accel_at, accel_was; static void sens_back(void) { if (accel_at) st_u32(accel_at, accel_was), accel_at = 0; if (sens_at) { st_u32(sens_at, sens_was); sens_at = 0; } }
/* The page shows the three of the device it was opened with (Dec 23, the user wanted the controller's on this page, not on Button Layout): opened by controller, the sliders are in_psens and
   named "Controller ..." (keytext.h, kernel.c kt_ask). They are filled when the page is chosen (811E486E, "lala(" "List_Controls..."); Look's own command is made unknown to the game then. */
int sens_pad; static u32 sens_mv; static char sens_mp[160];
static int sens_cmd(CPU *c, const char *k, const char *a) {      /* a slider of ours was moved */
    if (sens_pad) { static const char *const pn[3] = { "setlooksensitivity", "UI_LABEL_FLIPANALOGSTICKS", "UI_LABEL_FLIPTRIGGERS" };
        for (int i = 0; i < 3; i++) { u32 j = 0; while (pn[i][j] && pn[i][j] == k[j]) j++; if (pn[i][j] || k[j]) continue; int v = 0; while (*a >= '0' && *a <= '9' && v < 1000) v = v * 10 + *a++ - '0'; v = v > 100 ? 100 : v; if (v != in_psens[i]) in_psens[i] = v, sens_dirty |= 2; if (!i) c->r[1]++; return 1; } }
    static const char *const nm[2] = { "UI_LABEL_FLIPANALOGSTICKS", "UI_LABEL_FLIPTRIGGERS" };
    for (int i = 0; i < 2; i++) { u32 j = 0; while (nm[i][j] && nm[i][j] == k[j]) j++; if (nm[i][j] || k[j]) continue; int v = 0; while (*a >= '0' && *a <= '9' && v < 1000) v = v * 10 + *a++ - '0'; sens_load(); sens_v[i] = v > 100 ? 100 : v; sens_dirty |= 1; return 1; }
    sens_save(); return 0;
}
HOOK(8102E67E) { static u32 last; if (c->v.f[0] < 0.3f) return; if (last != c->r[2]) { last = c->r[2]; static int n; if (n < 30) n++, lg("[sens] scope picture %x", c->r[2]); } in_scope_at = now_us(); }
static void sens_look(CPU *c) {
    sens_back(); int m = sens_mode(); { static int was = -1, n; if (m != was && n < 60) n++, lg("[sens] %s", m == 2 ? "scope" : m ? "aiming" : "look"); was = m; } psens_load(); CPU k = *c; guest_call(c, 0x8115E0A1); c->r[1] = 0; guest_call(c, 0x8115E125); u32 pr = c->r[0]; *c = k; if (!gmem_ok(pr, 0x340)) return;
    u32 w = ld_u32(pr + 0x330); float f; memcpy(&f, &w, 4); float v = (float)in_psens[m], e = v <= 50 ? v * 0.01f : 0.5f + (v - 50) * 0.07f;      /* Dec 23, the user: more at the top, twice; 50 = the game's middle as before, 100 = 4 (the game's own slider ends at 1) */
    /* Look Acceleration (profile +324 bit 8, on from the start; its row went from Control Options on Dec 22): the turn took a second to reach its speed. Off for the look step, or on: the switch on Button Layout (Dec 23) */
    { u32 a = ld_u32(pr + 0x324), w = in_popt[POPT_ACCEL] ? a | 8u : a & ~8u; if (w != a) accel_at = pr + 0x324, accel_was = a, st_u32(accel_at, w); }
    if (e != f) { sens_at = pr + 0x330; sens_was = w; memcpy(&w, &e, 4); st_u32(sens_at, w); }
}
static void sens_show(CPU *c, u32 mv, const char *path, int all) {      /* all: Look too (the game fills that one itself when the menu is loaded) */
    sens_load(); psens_load(); sens_back(); u32 pl = slen(path); if (pl > 150) return; CPU k = *c;
    guest_call(c, 0x8115E0A1); c->r[1] = 0; guest_call(c, 0x8115E125); u32 pr = c->r[0]; *c = k; float look = 0.5f; if (gmem_ok(pr, 0x340)) { u32 w = ld_u32(pr + 0x330); memcpy(&look, &w, 4); }
    sens_pad = in_dev != 0;
    static const char *const nm[3] = { ".sensitivity", ".flipSticks", ".flipTriggers" };
    for (int i = all ? 0 : 1; i < 3; i++) {
        u32 sp = (k.r[13] - 0x400) & ~15u, val = sp + 0x40, num = sp + 0x50, str = sp + 0x80; memset(G(sp), 0, 0x200); scopy(G(str), path, 160); scopy((char *)G(str) + pl, nm[i], 20);
        *c = k; c->r[13] = sp; c->r[0] = mv; c->r[1] = val; c->r[2] = str; guest_call(c, 0x81320F35); u32 t = ld_u32(val + 4), ob = ld_u32(val); u32 tt = t & 0x8F;
        if (tt >= 8 && tt <= 10 && ob) { double d = sens_pad ? in_psens[i] : i && sens_v[i - 1] >= 0 ? sens_v[i - 1] : 100.0 * look; u64 q; memcpy(&q, &d, 8); d = (int)(d + 0.5); st_u32(num, 0); st_u32(num + 4, 5); st_u32(num + 8, (u32)q); st_u32(num + 12, (u32)(q >> 32));
            c->r[13] = sp; st_u32(sp, tt == 10); c->r[0] = ob; c->r[1] = ld_u32(val + 8); c->r[2] = 0x81775AC4; c->r[3] = num; guest_call(c, ld_u32(ld_u32(ob) + 0x18)); static int n; if (n < 40) n++, lg("[sens] slider%s = %d (%u)", nm[i], (int)d, c->r[0]); }
        else { static int n; if (n < 12) n++, lg("[sens] %s: not found (type %x)", (char *)G(str), t); }
        if (t & 0x40 && ob) { c->r[13] = sp; c->r[0] = ob; c->r[1] = val; c->r[2] = ld_u32(val + 8); guest_call(c, ld_u32(ld_u32(ob) + 0xC)); }
    }
    *c = k;
}
volatile u64 in_left_at; static void left_note(const char *k) { static const char w[] = "saveprofile"; u32 i = 0; while (w[i] && k[i] == w[i]) i++; if (!w[i] && !k[i]) in_left_at = now_us(); }
HOOK(810207F2) { if (c->r[1]) left_note(STR(c->r[1])); if (sens_pad && c->r[1] && c->r[2] && STR(c->r[1])[0] == 's') sens_cmd(c, STR(c->r[1]), STR(c->r[2])); }      /* the options' own commands, every menu: Look */
HOOK(81020F62) { u32 mv = ld_u32(c->r[0] + 4); if (!mv || slen(STR(c->r[1])) > 150) return; sens_mv = mv; scopy(sens_mp, STR(c->r[1]), 160); sens_show(c, mv, sens_mp, 0); }

/* Mouse look. The look object (r0) holds the view's pitch (+8) and heading (+10) in degrees; the game has just added the stick's speed x time and now
   makes the view from them. The game's own LOOK SENSITIVITY (profile +330, 0 to 1) and INVERT settings (+324: 1 up/down, 2 left/right) count for the mouse too. */
extern volatile u64 in_look_at; void in_mouse(float *x, float *y); int in_aiming(void);
static float flt(u32 a) { u32 b = ld_u32(a); float f; memcpy(&f, &b, 4); return f; }
static float flt2(u32 b) { float f; memcpy(&f, &b, 4); return f; }
static void put(u32 a, float f) { u32 b; memcpy(&b, &f, 4); st_u32(a, b); }
int have(const char *n);
/* The game still reads the developers' start switches. Test aid: args.txt, for example "-giveallweapons -infiniteammo". */
HOOK(8111FD36) {
    /* The 3D scene at full size: the game's mode table 8178B428 (0x90 each: name, +0x80 width, +0x84 height, +0x88 samples); mode 2 = 960x544, 1 sample (the Vita used
       5 = 720x408, 1 sample, and stretched it, which swam up and down at 60 fps). Current mode [81860AC0] (as 810FCCE4 does). res960.txt = on (CRASHES at the mission start, Dec 18: the game ran past its own memory; off). */
    if (have("res960.txt")) { st_u32(0x81860AC0, 0x8178B428 + 2 * 0x90); lg("3D scene drawn at 960x544"); }
    char p[400]; static char b[500]; u32 l = 0; scopy(p, g_root, 300); scopy(p + slen(p), "args.txt", 40); HANDLE h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) return; ReadFile(h, b, 499, &l, 0); CloseHandle(h); while (l && b[l - 1] <= ' ') l--; b[l] = 0;
    lg("start switches: '%s' instead of '%s'", b, (char *)G(c->r[0])); memcpy(G(c->r[0]), b, l + 1);
}
/* test aid camlog.txt N: at N ms, walking: every place in memory that holds a point near the player's head; then for 90 steps each one's position, so the camera's own movement can be read ("[cam]") */
static void cam_log(void) {
    static int at = -1; extern u32 number(const char *); if (at < 0) at = have("camlog.txt") ? (int)number("camlog.txt") : 0; if (!at || now_us() < (u64)at * 1000) return;
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x900)) return; float x = flt(pl + 0x310), y = flt(pl + 0x314), z = flt(pl + 0x318);
    static u32 ca[400], nc, pass, k; static float sx[400], sy[400];
    if (pass < 2) { if (pass && now_us() < (u64)at * 1000 + 700000) return;
        if (!pass) { for (u32 g = 0x81000000u; g < 0xA0000000u; g += 4096) { if (!gmem_ok(g, 4096)) continue; const float *f = (const float *)G(g); for (u32 i = 0; i < 1022; i++) { float dx = f[i] - x; if (!(dx < 0.6f && dx > -0.6f)) continue; float dy = f[i + 1] - y, dz = f[i + 2] - z; if (dy < 0.6f && dy > -0.6f && dz > 0.3f && dz < 2.5f && nc < 400) { ca[nc] = g + 4 * i; sx[nc] = f[i]; sy[nc++] = f[i + 1]; } } } lg("[cam] %u places at %.3f %.3f %.3f", nc, x, y, z); }
        else { u32 m = 0; for (u32 i = 0; i < nc; i++) { float a = flt(ca[i]) - x, b = flt(ca[i] + 4) - y; if (a < 0.8f && a > -0.8f && b < 0.8f && b > -0.8f && (flt(ca[i]) != sx[i] || flt(ca[i] + 4) != sy[i])) ca[m++] = ca[i]; } nc = m; lg("[cam] %u of them move along", nc); } pass++; return; }
    if (k++ < 90) for (u32 i = 0; i < nc && i < 60; i++) lg("[camp] %u %08x %.5f %.5f %.5f %.5f %.5f %.5f", k, ca[i], flt(ca[i]), flt(ca[i] + 4), flt(ca[i] + 8), x, y, z);
}
HOOK(8118AF3E) {
    cam_log();
    if (sens_dirty && !in_mpmenu) sens_save();      /* the menu was left with Esc */ sens_back(); u32 o = c->r[0]; float x, y; if (!in_look_at) lg("the player can look around"); int first = now_us() - in_look_at > 200000; in_look_at = now_us(); in_mouse(&x, &y); { static int on = -1; static u32 k; if (on < 0) on = have("sticklog.txt"); if (on && k < 4000) k++, lg("[turn] %llu us heading %f pitch %f", now_us(), flt(o + 16), flt(o + 8)); }
    { static float lp, lh; static u32 n, ch, fl, nl; static float ld; static u64 t0; extern volatile int r_caught; float p = flt(o + 8), hd = flt(o + 16), d = (p - lp) + (hd - lh); n++;      /* (Dec 20) the shake: does the view turn without mouse input? */
      { static u64 lt; static u32 sh[5]; u64 t = now_us(); if (lt) { u64 dd = t - lt; sh[dd < 12000 ? 0 : dd < 15000 ? 1 : dd < 19000 ? 2 : dd < 30000 ? 3 : 4]++; } lt = t; if (n == 1) memset(sh, 0, sizeof sh); if (now_us() - t0 > 4990000 && t0) lg("[steps] game steps: gaps under 12 ms %u, 12-15 %u, 15-19 %u, 19-30 %u, over 30 %u", sh[0], sh[1], sh[2], sh[3], sh[4]); }
      if (x == 0 && y == 0 && (p != lp || hd != lh)) { ch++; if ((d > 0 && ld < 0) || (d < 0 && ld > 0)) fl++; ld = d; } lp = p; lh = hd;
      if (!t0) t0 = now_us(); if (now_us() - t0 > 5000000) { if (nl < 300) { nl++; lg("[view] last 5 s (mouse %s): %u steps, %u turned without mouse input, %u back-and-forth", r_caught ? "captured" : "free", n, ch, fl); } t0 = now_us(); n = ch = fl = 0; } }
    /* Up and down by stick a little slower than sideways (Dec 23, the user: "feels a bit fast"). The game has just added [o + 20] x the step's time [81FE0908] to the pitch: part of that is taken back.
       vertlook.txt = percent (70). The mouse is not touched. */
    { static float keep = -1; if (keep < 0) { int n = 0; char p[400], b[16] = { 0 }; u32 l = 0; scopy(p, g_root, 300); scopy(p + slen(p), "vertlook.txt", 40); HANDLE f = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (f != (HANDLE)-1) { ReadFile(f, b, 8, &l, 0); CloseHandle(f); } for (char *q = b; *q >= '0' && *q <= '9'; q++) n = n * 10 + *q - '0'; keep = (n ? n : 70) * 0.01f; }
      float v = flt(o + 0x20), q = flt(o + 8); if (v != 0 && q < 79.9f && q > -79.9f) { put(o + 8, q - (1 - keep) * v * flt(0x81FE0908)); } }
    if (have("looklog.txt")) { static u64 l; if (now_us() - l > 300000) l = now_us(), lg("pitch %f, heading %f", flt(o + 8), flt(o + 16)); } if (first || (x == 0 && y == 0)) return;
    CPU k = *c; guest_call(c, 0x8115E0A1); c->r[1] = 0; guest_call(c, 0x8115E125); u32 pr = c->r[0]; *c = k;
    float s = 0.5f; u32 fl = 0; if (gmem_ok(pr, 0x340)) { s = flt(pr + 0x330); fl = ld_u32(pr + 0x324); } int sm = sens_mode(); s = sens_now(sm, s); s = 0.05f * (s <= 0.5f ? 0.25f + 1.5f * s : 1 + 6 * (s - 0.5f)) * (sm ? 0.6f : 1);      /* Dec 23: 100 = 4 x the speed of 50 (was 1.75), 50 and below as before */ { static int was = -1, k; if (sm != was && k < 40) k++, lg("[sens] mouse %s: %f degrees a count", sm == 2 ? "scope" : sm ? "ads" : "look", s); was = sm; } static u32 n; if (n < 10) n++, lg("look: mouse %f %f, sensitivity %f, flags %x, pitch %f, heading %f", x, y, s, fl, flt(o + 8), flt(o + 16));
    float q = flt(o + 8) - y * s * (fl & 1 ? -1 : 1), lo = -80, hi = 80; put(o + 8, q < lo ? lo : q > hi ? hi : q); put(o + 16, flt(o + 16) - x * s * (fl & 2 ? -1 : 1));
}

/* The HUD object: its widgets lie at fixed offsets in it (constructor 810104E8, touch test 81013DB4) */
/* There are two, the campaign's (class 8181158C) and the one for online play, made from the same base (810104E8): widgets below +BBFD0 lie at the same place in both.
   The live one goes by the HUD file loaded last (kernel.c, in_mp). Dec 22: always taking the campaign's left the grenade keys dead online. */
volatile int in_mp; static u32 huds[4], nhud; u32 in_hud_now(void) { for (u32 i = 0; i < nhud; i++) if (gmem_ok(huds[i], 0x100) && (ld_u32(huds[i]) == 0x8181158C) == !in_mp) return huds[i]; return 0; }
HOOK(810104E8) { if (nhud < 4) huds[nhud++] = c->r[0]; }
/* Second fire by sliding the thumb (the other weapons only want a touch that is held): which way the gun in the hands wants it now. 1 down, 2 up, 3 two fingers apart (the Auger's shield). Asked every step while that gun is held. */
volatile u32 in_drag; volatile u64 in_drag_at; static void drag(u32 w, u32 way, u32 len, u32 need) { static u32 last; in_drag = way; in_drag_at = now_us(); if (last != w + way) { last = w + way; lg("this gun's second fire: slide %s, length %f, at least %f of it", way == 3 ? "two fingers apart" : way == 1 ? "down" : "up", flt(len), flt(need)); } }
HOOK(8109C24C) { u32 w = c->r[0]; drag(w, (ld_u32(w + 0x340) & 0x7FFFFFFF) ? 2 : 1, w + 0x728, w + 0x72C); }
HOOK(81097BF4) { u32 w = c->r[0]; drag(w, 3, w + 0x1A0, w + 0x1A4); }
HOOK(8109F30A) { u32 w = c->r[0]; drag(w, 1, w + 0x17C, w + 0x180); }
/* Axe in the hands by a double scroll (input.c sets in_axe_req). The weapon wheel equips a weapon when it closes: fscommand ("weaponWheel", "exit")
   -> 810116CC (the HUD movie's fscommand handler, r0 its object) -> 81011448, which asks the wheel for its slot (810353BE) and hands the weapon to
   810A63B0 (r2 = weapon; 1 = the axe). So on the game thread (the look step below, every frame in play) the same handler is called with "exit"
   and 810A63B0's weapon is made the axe for that call. Log "[axe]". */
volatile int in_axe_req, in_swap_own; static s32 gun_now = -1, gun_was = -1; static u32 g_hudfs; static int g_axe_force;
HOOK(810116CC) { g_hudfs = c->r[0]; }
void kt_ask(CPU *c);      /* kernel.c: the game asks for a text by its key; ours name the keys or the controller's buttons */
HOOK(8130E534) { kt_ask(c); }
static u32 g_force_w = 1;
HOOK(810A63B0) { if (g_axe_force) { lg("[axe] weapon %d -> %u", c->r[2], g_force_w); c->r[2] = g_force_w; g_axe_force = 2; } }
/* in_axe_req 2 = scroll down: the next gun the player owns, in the wheel's order (slots: weapons 3 2 5 6 8 4 0 7; the axe 1 is left out). Current weapon = 810A8276(obj, player, 0)
   (as the HUD asks it, 810151F0), owned = 810A83C0(obj, player, 0, weapon) (as the wheel asks, 810353BE); obj = [8185D760]; player as in 81011448. */
static u32 gcall(CPU *c, u32 fn, u32 a, u32 b, u32 d, u32 e) { CPU k = *c; c->r[0] = a; c->r[1] = b; c->r[2] = d; c->r[3] = e; guest_call(c, fn); u32 v = c->r[0]; *c = k; return v; }
static int next_gun(CPU *c, int dir) {      /* dir 1 = next, -1 = previous */
    static const u8 ord[8] = { 3, 2, 5, 6, 8, 4, 0, 7 }; u32 obj = ld_u32(0x8185D760), pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!obj || !pl) return -1;
    s32 cur = (s32)gcall(c, 0x810A8276, obj, pl, 0, 0); int at = -1; for (int i = 0; i < 8; i++) if (ord[i] == cur) at = i;
    if (at < 0) at = dir > 0 ? -1 : 0; for (int j = 1; j <= 8; j++) { int w = ord[((at + dir * j) % 8 + 8) % 8]; if (w != cur && gcall(c, 0x810A83C0, obj, pl, 0, (u32)w)) { lg("[wheel] %s: weapon %d -> %d", dir > 0 ? "down" : "up", cur, w); return w; } }
    return -1;
}
static int last_gun(CPU *c) {      /* in_axe_req 4: the gun held before this one (or before the axe) */
    u32 obj = ld_u32(0x8185D760), pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!obj || !pl) return -1; s32 cur = (s32)gcall(c, 0x810A8276, obj, pl, 0, 0), w = cur == 1 ? gun_now : gun_was;
    if (w >= 0 && w != cur && gcall(c, 0x810A83C0, obj, pl, 0, (u32)w)) { lg("[swap] weapon %d -> %d", cur, w); return w; } return next_gun(c, 1);
}
static void axe_now(CPU *c) {
    extern u32 g_frames; static int test = -1; if (test < 0) test = have("axetest.txt"); { extern volatile u32 g_halves; static int done; if (test && !done && g_halves / 2 >= 2300) { done = 1; in_axe_req = have("nexttest.txt") ? 2 : 1; } }      /* test aid: the axe at script frame 2300 */
    if (!in_axe_req) return; int req = in_axe_req; in_axe_req = 0; { static s32 a = -1, b = -1; if (req == 4) a = gun_now, b = gun_was; if (req == 5) { req = 1; if (a >= 0) gun_now = a, gun_was = b; lg("[axe] double tap, the gun to come back to: %d", gun_now); } }      /* the first tap has already swapped: the axe goes back to the gun from before it */ if (req == 1 && in_mp) { lg("[axe] no axe in online matches: key ignored"); return; }      /* it left the hands empty */ if (!g_hudfs) { lg("[axe] no HUD handler seen yet"); return; }
    if (req >= 2) { int w = req == 4 ? last_gun(c) : next_gun(c, req == 2 ? 1 : -1); if (w < 0) return; g_force_w = (u32)w; lg("[wheel] HUD handler %x, live HUD %x", g_hudfs, in_hud_now()); } else g_force_w = 1;      /* 1 axe, 2 next gun, 3 previous gun */
    u32 sel = g_hudfs + 0xA08E4 + 0x668, was = ld_u32(sel); st_u32(sel, 5);      /* the wheel's choice: slot key 5 = weapon 1 (table 8185D0DC: weapon, key) */
    CPU k = *c; c->r[0] = g_hudfs; c->r[1] = 0x81774BD8; c->r[2] = 0; g_axe_force = 1; guest_call(c, 0x81011448); int ok = g_axe_force == 2; g_axe_force = 0; *c = k; st_u32(sel, was);
    if (!ok) lg("[axe] the wheel had no choice, nothing equipped");
}
static void pos_survey(void) {      /* test aid poslog.txt: which words of the player object change at every look step and which at every other (60 fps tests) */
    static int on = -1; if (on < 0) on = have("poslog.txt"); if (!on) return; u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x1000)) return;
    static u32 prev[1024], ch[1024], steps, alt[1024], last[1024]; static u64 t0; for (u32 i = 0; i < 1024; i++) { u32 v = ld_u32(pl + 4 * i); int c = v != prev[i]; if (c) ch[i]++; if (c != last[i]) alt[i]++; last[i] = c; prev[i] = v; } steps++;
    { static u32 n; float vx = flt(pl + 0x310), vy = flt(pl + 0x314), vz = flt(pl + 0x318); static float ox, oy, oz; if ((vx != ox || vy != oy || vz != oz) && n < 3000) { n++; lg("[step] %llu us  x %.4f  y %.4f  h %.5f  dh %.5f  vz %.5f  +6f0 %.4f %.4f", now_us(), vx, vy, vz, vz - oz, flt(pl + 0x6F8), flt(pl + 0x6F0), flt(pl + 0x6F4)); } ox = vx; oy = vy; oz = vz; }
    if (!t0) t0 = now_us(); if (now_us() - t0 < 5000000) return; t0 = now_us(); lg("[pos] %u steps of player %x:", steps, pl);
    for (u32 i = 0; i < 1024; i++) if (ch[i] > steps / 4) lg("[pos]   +%x changed %u times, on/off flips %u, now %f", i * 4, ch[i], alt[i], flt(pl + 4 * i)); memset(ch, 0, sizeof ch); memset(alt, 0, sizeof alt); steps = 0;
}
/* fps60.txt: standing still, the game's physics (tuned for 30 steps a second) lets the character sink 0.5 cm, 0.6 cm, then the ground check pushes it up 1.2 cm, in a
   3-step cycle (player +318 height, +6F8 vertical speed): the whole view bobbed. When the player stands still (same x, y) and the height of the last 3 steps lies within
   2.5 cm, its vertical speed +6F8 is set to 0 at every step. fps60bob.txt = off. Log "[settle]". */
static int g_still;      /* steps the player has stood on the same x, y */
static u32 g_lsteps;      /* look steps so far (one per game step) */
static int have_exact(void) { static int e = -1; if (e < 0) e = have("settleexact.txt"); return e; }      /* settleexact.txt = still only when x, y do not change at all (before Dec 19) */
/* (Dec 27, crash in an online match: the online player's record is another class and +878 is not the height there) a copy of the player's place? Only then is the height written into it. */
static int st_copy(u32 a, float x, float y) { float dx = flt(a) - x, dy = flt(a + 4) - y; return dx < 0.1f && dx > -0.1f && dy < 0.1f && dy > -0.1f; }
static void settle(CPU *c) {
    static int on = -1; static u64 ont; if (on < 0 || now_us() - ont > 1000000) { ont = now_us(); int n = have("fps60.txt") && !have("fps60bob.txt"); if (on >= 0 && n != on) lg("[settle] %s (fps60bob.txt, read every second)", n ? "on" : "off"); on = n; } if (!on) return;
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x900)) return;
    static float lx, ly, h[8], keep, hb[12]; static u32 nb, bobn; static int bobheld; static u32 n, held, step = ~0u, nl;
    if (step != g_lsteps) {           /* first physics job of this step: judge from the height the last step left */
        step = g_lsteps; float x = flt(pl + 0x310), y = flt(pl + 0x314), z = flt(pl + 0x318);
        static float lvz; static u32 snaps; float vz = flt(pl + 0x6F8);      /* on the ground the vertical speed falls to -0.16 and snaps back to 0; in the air it never snaps back */
        if (vz < -0.25f || vz > 0.01f) snaps = 0; else if (vz > -0.001f && lvz < -0.05f) snaps++; lvz = vz;
        float mdx = x - lx, mdy = y - ly; int near = mdx < 0.004f && mdx > -0.004f && mdy < 0.004f && mdy > -0.004f;      /* against a wall the push-back moves x, y by a few mm each step: still too */
        { static u32 nsl; if (near && (x != lx || y != ly) && nsl < 300) { nsl++; lg("[settle] almost still: moved %.4f %.4f, height %.4f, vertical speed %.3f, snaps %u", mdx, mdy, z, vz, snaps); } }
        { typedef struct { u32 ms; float x, y, z, z2, z3, vz; u8 near, snaps, held, still; } SR; static SR sr[256]; static u32 sn, kp; extern volatile u8 r_keys[256];      /* F8: the last 256 steps written to the log ("[settlerec]"), for the shake after stopping */
          sr[sn++ & 255] = (SR){ (u32)(now_us() / 1000), x, y, z, flt(pl + 0x328), flt(pl + 0x878), vz, (u8)near, (u8)(snaps > 255 ? 255 : snaps), (u8)held, (u8)g_still };
          static u32 nst, ndump, nwin; static float bl = 1e9f, bh = -1e9f; static u64 lastd; int auto_ = 0;      /* (Dec 20) also by itself: standing (near) 20+ steps, not held, height swinging over 3 mm in the last 20 steps */
          if (near && !held) { nst++; if (z < bl) bl = z; if (z > bh) bh = z; if (nst >= 20) { if (nwin++ && bh - bl > 0.003f && ndump < 8 && /* not the first 20 steps: landing after a respawn */ now_us() - lastd > 15000000) { auto_ = 1; ndump++; lastd = now_us(); lg("[settlerec] SHAKE seen by itself: standing %u steps, not held, height swung %.4f", nst, bh - bl); } nst = 0; bl = 1e9f; bh = -1e9f; } } else { nst = nwin = 0; bl = 1e9f; bh = -1e9f; }
          { static int sl = -1; static u64 ls; if (sl < 0) sl = have("settlelog.txt"); if (sl && now_us() > 61500000 && now_us() - ls > 3500000) { ls = now_us(); auto_ = 1; } }      /* test aid: settlelog.txt = the steps written every 3.5 s */
          int k = r_keys[0x77] != 0 || auto_; if (k && !kp) { lg("[settlerec] last steps (ms, x, y, height 318 328 878, vertical speed, near, snaps, held, still steps):"); for (u32 i = sn > 256 ? sn - 256 : 0; i < sn; i++) { SR *r = sr + (i & 255); lg("[settlerec] %u %.4f %.4f %.4f %.4f %.4f %.3f %u %u %u %u", r->ms, r->x, r->y, r->z, r->z2, r->z3, r->vz, r->near, r->snaps, r->held, r->still); } } kp = k; }
        int still = (have_exact() ? x == lx && y == ly : near) && snaps >= 2; lx = x; ly = y; g_still = still ? g_still + 1 : 0; h[n++ % 8] = z;
        static int quick = -1; if (quick < 0) quick = !have("settleslow.txt");      /* settleslow.txt = wait 8 steps after stopping (before Dec 19): the view shook meanwhile */
        int win = quick ? 4 : 8; float lo = z, hi = z; for (int i = 1; i <= win - 1; i++) { float q = h[(n - 1 - i) % 8]; if (q < lo) lo = q; if (q > hi) hi = q; }
        /* (Dec 20, "make sure this sticks across the whole game") a second way in: standing (near) and the height repeating every 3 steps with a 3-25 mm swing for 12
           steps is the physics bob, whatever the vertical-speed pattern (snaps) says; it is held too. Log "[settle] bob caught". nobobcatch.txt = off. */
        int bob = 0; if (near) { hb[nb++ % 12] = z; if (nb >= 12) { float bl = 1e9f, bh = -1e9f; int rep = 1; for (u32 i = 0; i < 12; i++) { float q = hb[(nb - 1 - i) % 12]; if (q < bl) bl = q; if (q > bh) bh = q; if (i + 3 < 12) { float r = hb[(nb - 4 - i) % 12] - q; if (r > 0.001f || r < -0.001f) rep = 0; } }
            static int off = -1; if (off < 0) off = have("nobobcatch.txt"); bob = !off && rep && bh - bl > 0.003f && bh - bl < 0.025f; if (bob) { hi = bh; lo = bl; if (!held && bobn < 40) { bobn++; lg("[settle] bob caught (swing %.4f, snaps %u, still steps %d): held", bh - bl, snaps, g_still); } } } } else nb = 0, bobheld = 0;
        if (bob) bobheld = 1; if (!held) bobheld = bob;      /* held by the bob rule: stays held while standing (the held height no longer repeats a swing) */
        if (!bob && !bobheld && (!still || g_still < (quick ? 3 : 8) || hi - lo > 0.025f)) { held = 0; return; }
        if (!held) { keep = hi; if (nl < 40) { nl++; lg("[settle] standing: height held at %.4f (it swung %.4f)", hi, hi - lo); } } held = 1;
    }
    if (held && (flt(pl + 0x6F8) > 0.01f || flt(pl + 0x6F8) < -0.25f || flt(pl + 0x318) > keep + 0.02f)) { held = 0; lg("[settle] let go: going up (jump)"); }      /* at rest that speed is never upward */
    if (held) { float px = flt(pl + 0x310), py = flt(pl + 0x314); float was = flt(pl + 0x318), o8 = flt(pl + 0x878), d8 = o8 - was; int c2 = st_copy(pl + 0x320, px, py), c8 = (ld_u32(pl + 0x878) & 0x7F800000) && d8 < 0.05f && d8 > -0.05f;
        put(pl + 0x318, keep); if (c2) put(pl + 0x328, keep); if (c8) put(pl + 0x878, keep); { static u32 lp; if (lp != pl) { lp = pl; lg("[settle] player %x: +328 %s, +878 %s (%x)", pl, c2 ? "written" : "LEFT ALONE", c8 ? "written" : "LEFT ALONE", ld_u32(pl + 0x878)); } } put(pl + 0x6F8, 0.0f);
        static int oldh = -1; if (oldh < 0) oldh = have("settleold.txt"); u32 bd = ld_u32(pl + 0x1F0); if (!oldh && bd && gmem_ok(bd + 0x1B0, 12)) put(bd + 0x1B8, 0.0f); }      /* (Dec 20) +6F8 is only a copy: the physics body's own vertical speed [pl+1F0]+1B8 kept the 3-step bob going under the hold (camera 1.2 cm). settleold.txt = old */
}
/* (Dec 20) the whole world shakes while standing: F8 records 24 steps of the look object (+0..+0x1000) and of the player (+0..+0x1000), then logs every float that went
   up and down several times ("[shake] obj +off: values"), so whatever swings is named. Also the objects the look object points to (first level), 0x400 each. */
#define SV_N 24
static void cam_survey2(u32 o, u32 sz, int id) { (void)o; (void)sz; (void)id; }
static int sv_fmt(char *d, int m, const char *f, ...) { __builtin_va_list a; __builtin_va_start(a, f); int n = fmt(d, m, f, a); __builtin_va_end(a); return n; }
static void sv_take(u32 *dst, u32 o, u32 sz) { if (o && gmem_ok(o, sz)) for (u32 i = 0; i < sz / 4; i++) dst[i] = ld_u32(o + 4 * i); else memset(dst, 0, sz); }
static void cam_survey(u32 o) {
    extern volatile u8 r_keys[256]; static int kp, k; static u32 objs[16], nob, *rec; int down = r_keys[0x77] != 0;
    if (down && !kp && !k) { nob = 0; objs[nob++] = o; u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); objs[nob++] = pl;
        if (gmem_ok(o, 0x400)) for (u32 i = 0; i < 0x100 && nob < 16; i++) { u32 p = ld_u32(o + 4 * i); if (p >= 0x81000000u && p < 0xA0000000u && (p & 3) == 0 && gmem_ok(p, 0x400) && p != pl) { int dup = 0; for (u32 q = 0; q < nob; q++) dup |= objs[q] == p; if (!dup) objs[nob++] = p; } }
        static u32 buf[SV_N * 16 * 0x400]; rec = buf; k = 1; lg("[shake] recording %u steps of %u objects (look %x, player %x)", SV_N, nob, o, pl); }
    kp = down; if (!k) return;
    for (u32 q = 0; q < nob; q++) sv_take(rec + ((k - 1) * 16 + q) * 0x400, objs[q], 0x1000);
    if (++k <= SV_N) return; k = 0; u32 nl = 0;
    for (u32 q = 0; q < nob; q++) for (u32 i = 0; i < 0x400; i++) {
        int ups = 0, dns = 0; float pv = 0; for (u32 s = 0; s < SV_N; s++) { u32 w = rec[(s * 16 + q) * 0x400 + i]; float v; memcpy(&v, &w, 4); if (v != v || v > 1e6f || v < -1e6f) { ups = dns = -99; break; } if (s) { if (v > pv) ups++; else if (v < pv) dns++; } pv = v; }
        if (ups >= 3 && dns >= 3 && nl < 120) { nl++; char line[700]; u32 l = 0; for (u32 s = 0; s < SV_N && l < 640; s++) { u32 w = rec[(s * 16 + q) * 0x400 + i]; float v; memcpy(&v, &w, 4); l += (u32)sv_fmt(line + l, 60, " %d", (int)(v * 10000)); }
            lg("[shake] object %u (%x) +%x up %d down %d, x10000:%s", q, objs[q], i * 4, ups, dns, line); }
    }
    lg("[shake] done: %u swinging fields", nl);
}
/* test aid falllog.txt: while the player is in the air, each step: time since the last step, position, how far it moved sideways (per second) and the
   floats +6E0..+6FC (the speeds). Log "[fall]". For the sprint-off-a-ledge fling (stronger at 60). */
static void fall_log(void) {
    static int on = -1; if (on < 0) { on = have("falllog.txt"); if (on) lg("[fall] logging the player's falls"); } if (!on) return;
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x900)) return;
    static u32 step = ~0u, nl, air; static float lx, ly, lz; static u64 lt; if (step == g_lsteps) return; step = g_lsteps;
    u64 t = now_us(); float x = flt(pl + 0x310), y = flt(pl + 0x314), z = flt(pl + 0x318), vz = flt(pl + 0x6F8), dt = lt ? (t - lt) / 1e6f : 0; lt = t;
    air = vz < -0.3f || vz > 0.05f ? air + 1 : 0;
    if (air && nl < 1500) { nl++; float dx = x - lx, dy = y - ly, h = 0; { float s = dx * dx + dy * dy; if (s > 0) { h = s; for (int i = 0; i < 20; i++) h = 0.5f * (h + s / h); } }
        lg("[fall] step %u in air %u dt %.4f pos %.2f %.2f %.2f moved %.3f (%.2f/s) down %.3f | %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f", g_lsteps, air, dt, x, y, z, h, dt > 0 ? h / dt : 0, lz - z,
           flt(pl + 0x6E0), flt(pl + 0x6E4), flt(pl + 0x6E8), flt(pl + 0x6EC), flt(pl + 0x6F0), flt(pl + 0x6F4), flt(pl + 0x6F8), flt(pl + 0x6FC)); }
    lx = x; ly = y; lz = z;
}
/* fps60.txt: sliding off a ledge's edge, the physics engine adds forward speed every step in proportion to the fall speed, per step, not per second (gravity
   and air drag are per second and fine). At 30 a sprint off a 4.8 m ledge peaked near 10 m/s, at 60 near 14.5 m/s (falllog.txt). At the first physics job
   of each step, while the player falls (vertical speed below -0.5 and growing downward), a rise of the sideways speed the last step made counts 30 % (half left 12.3 m/s against 30's ~10). The speed is
   the physics body's: [player +1F0] +1B0 (x, y, z; +6F0 is only a copy). fps60fall.txt = the game's. Log "[airfix]". */
volatile u64 in_halt;      /* input.c: forward let go in a sprint and nothing else pushed */
static void halt_step(void) {
    u64 t = in_halt; if (!t) return; if (now_us() - t > 150000) { in_halt = 0; return; }
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x900)) return;
    u32 b = ld_u32(pl + 0x1F0); if (!b || !gmem_ok(b + 0x1B0, 12)) return; float z = flt(b + 0x1B8); if (z < -1.5f || z > 1.5f) return;      /* in the air the leap goes on */
    put(b + 0x1B0, 0); put(b + 0x1B4, 0); put(pl + 0x6F0, 0); put(pl + 0x6F4, 0);
}
static void air_fix(void) {
    static int on = -1; static u64 ont; if (on < 0 || now_us() - ont > 1000000) { ont = now_us(); on = have("fps60.txt") && !have("fps60fall.txt"); } if (!on) return;      /* read every second: the graphics tab can switch it */
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x900)) return;
    u32 b = ld_u32(pl + 0x1F0); if (!b || !gmem_ok(b + 0x1B0, 12)) return;
    static u32 step = ~0u, lb, nl; static float ph, pvz; static int pair; if (step == g_lsteps) return; step = g_lsteps;
    float vx = flt(b + 0x1B0), vy = flt(b + 0x1B4), vz = flt(b + 0x1B8), s = vx * vx + vy * vy, h = 0; if (s > 0) { h = s; for (int i = 0; i < 20; i++) h = 0.5f * (h + s / h); }
    int air = vz < -0.5f && vz - pvz < -0.2f; pvz = vz;      /* falling: gravity speeds the body up downward (on a ramp the vertical speed stays even) */
    if (b == lb && air && pair && h > ph + 0.001f && h > 0.01f) { float nh = ph + (h - ph) * 0.3f, k = nh / h; vx *= k; vy *= k; put(b + 0x1B0, vx); put(b + 0x1B4, vy);
        if (nl < 60) { nl++; lg("[airfix] step %u: sideways speed %.3f -> %.3f (fall speed %.3f)", g_lsteps, h, nh, vz); } h = nh; }
    lb = b; ph = h; pair = air;
}
/* test aid watchfall.txt: the first time the player falls (vertical speed below -1), a hardware watch on writes to +6F8 and +6F0 for 8 hits, armed from
   a thread of its own so that every game thread is watched. Log "[watch]" with the writer's code. */
static u32 wf_a;
static u32 wf_arm(void *x) { void watch_all(u32, u32, int, int); lg("[watchfall] watching %x", wf_a); watch_all(wf_a + 0x6F8, wf_a + 0x6F0, 8, 0xD); return 0; }
static void watch_fall(void) {
    static int on = -1, done; if (on < 0) on = have("watchfall.txt"); if (!on || done) return;
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl, 0x900)) return;
    if (flt(pl + 0x6F8) < -1.0f) { done = 1; wf_a = pl; CreateThread(0, 0, wf_arm, 0, 0, 0); }
}
/* test aid watchsprint.txt: the word at player -94 is 3 while sprinting, 4 otherwise (sprintrec.bin); the first time it is 3, write watches on it and on the
   pointer at -9C log who ends and starts a sprint ("[watch]"). */
static u32 ws_a; static u32 ws_arm(void *x) { void watch_all(u32, u32, int, int); lg("[watchsprint] watching %x (now %u)", ws_a - 0x94, ld_u32(ws_a - 0x94)); watch_all(ws_a - 0x94, ws_a - 0x9C, 12, 0xD); return 0; }
static void watch_sprint(void) {
    static int on = -1, done; if (on < 0) on = have("watchsprint.txt"); if (!on || done) return;
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!pl || !gmem_ok(pl - 0x100, 0x200)) return;
    if (ld_u32(pl - 0x94) == 3) { done = 1; ws_a = pl; CreateThread(0, 0, ws_arm, 0, 0, 0); }
}
static void st_report(void);
volatile s32 in_weapon = -1;      /* the gun in the hands (0 Auger, 1 Axe, 2 Bullseye, 3 Carbine, 4 Hunter, 5 Mauler, 6 SWARM, 7 Mule, 8 Sixeye), every step */
volatile u32 in_owned;      /* bit n: the player has gun n (once a second) */
static void weapon_note(CPU *c) { u32 obj = ld_u32(0x8185D760), pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); in_weapon = obj && pl ? (s32)gcall(c, 0x810A8276, obj, pl, 0, 0) : -1;
    s32 two = obj && pl ? (s32)gcall(c, 0x810A8276, obj, pl, 1, 0) : -1, w = in_weapon; { static u64 t; u64 n = now_us(); if (obj && pl && n - t > 1000000) { t = n; u32 m = 0; for (u32 i = 0; i < 9; i++) if (gcall(c, 0x810A83C0, obj, pl, 0, i)) m |= 1u << i; if (m != in_owned) lg("[weapon] owned: %x", m); in_owned = m; } } { static int t = -1; if (t < 0) t = have("mpguns.txt") && have("timelimit.txt"); extern volatile u32 g_halves; if (t && in_mp && obj && pl && g_halves / 2 >= 2660) { { t = 0; for (u32 g = 0; g < 3; g++) gcall(c, 0x810A749A, obj, pl, g, 1); lg("mpguns.txt: more guns asked for"); } } }      /* test aid: more guns online at script frame 2660 (a match takes them away again as play starts) */
    if (w >= 0 && w != 1 && w != gun_now) gun_was = gun_now, gun_now = w;      /* the game's two weapon slots: a tap of the swap button exchanges them */
    in_swap_own = w < 0 ? in_swap_own : w == 1 ? gun_now >= 0 && two != gun_now : two == 1 || two < 0; { static s32 l0 = -9, l1 = -9; static u32 n; if ((w != l0 || two != l1) && n++ < 300) lg("[slots] %d and %d, last guns %d, %d%s", w, two, gun_now, gun_was, in_swap_own ? ": a tap takes the last gun" : ""); l0 = w; l1 = two; } }
static void near_put(CPU *c); static void who_log(CPU *c); static void steps_note(CPU *c);
HOOK(8114AFD0) { weapon_note(c); who_log(c); near_put(c); steps_note(c); st_report(); watch_fall(); fall_log(); halt_step(); air_fix(); settle(c); }
/* The sound duck while a second fire aims: the game turns an FMOD event category down (volume 0.5) and lower (-5 semitones) through
   EventCategory::setVolume (815A35E4, s0 = volume) and ::setPitch (815A3648, s0 = pitch, r1 = units). While the aim's slow-down is on
   (hooks no_slowmo saw it within 0.3 s), a lower volume is kept at 1 and a lower pitch at none. keepduck.txt = the game's sound. */
/* Is the second fire's aim on? The slow-down is seen only once, at its start; the main sound group (815B2F96) is halved for exactly as long as the aim
   lasts, so that is the signal (g_aim_snd, set below), with 0.3 s after the slow-down was seen for the first frames. */
volatile int g_aim_snd;
/* Dec 23: the music slider moves the same volume, so turning the music down in a menu looked like an aim that never ended (g_aim_snd stayed on; tint_fix then kept a match's fade
   from black: a black world). Now the aim can only start within 1 s of the second fire being down (in_f2_at) and ends at the latest 3 s after it. With the music at 0 there is no volume
   to watch: there the slow-down starts it and letting go ends it. */
int old_aimsnd(void) { static int o = -1; if (o < 0) o = have("oldaimsnd.txt"); return o; }      /* oldaimsnd.txt = as before */
static volatile int g_vol_base, g_vol_zero; static u64 f2_ago(void) { extern volatile u64 in_f2_at; return in_f2_at ? now_us() - in_f2_at : ~0ull; }
static int duck_now(void) { extern volatile u64 g_slow_at; return g_aim_snd || (g_slow_at && now_us() - g_slow_at < 300000); }
int in_aim_now(void) { return duck_now(); }      /* input.c: the game is in its hold-and-release aim (a projectile's second fire) */
/* for now only logged: a value that changes (per object and kind) is written to the log with whether the aim is on */
static void duck_log(const char *what, u32 obj, float v, u32 from) {
    static struct { u32 o, k; float v; } m[512]; static u32 nm, n; u32 k = (u32)(u64)what; for (u32 i = 0; i < nm; i++) if (m[i].o == obj && m[i].k == k) { if (m[i].v == v) return; m[i].v = v; goto out; }
    if (nm < 512) { m[nm].o = obj; m[nm].k = k; m[nm].v = v; nm++; }
out:; static u32 na; int am = duck_now(); if (am ? na++ < 300 : n++ < 300) lg("[duck] %s %08x -> %.3f from %x%s", what, obj, v, from, am ? " (aiming)" : "");
}
/* The aim's sound change (found with the log above): FMOD EventI::setPitch (8158C1B8: s0 pitch, r2 units, 2 = semitones) gets -5 semitones for
   the events, and 815B2F96 (s0 = volume for the group at [r0 + 0x80]) halves the main volume (0.5 -> 0.25). While the aim's slow-down is on, a
   lowered event pitch is set back to none and that volume keeps its value from before the aim. keepduck.txt = the game's sound. */
static int keepduck = -1;
HOOK(8158C1B8) { if (keepduck < 0) keepduck = have("keepduck.txt"); if (!keepduck && duck_now() && c->v.f[0] < -0.0001f) { static int n; if (n < 10) n++, lg("[duck] event %08x pitch %.3f (units %u) during the aim: none", c->r[0], c->v.f[0], c->r[2]); c->v.f[0] = 0; } }
static int have_volramp(void) { static int on = -1; if (on < 0) on = have("volramp.txt"); return on; }
HOOK(815B2F96) { if (keepduck < 0) keepduck = have("keepduck.txt"); static u32 obj[16]; static float before[16], last[16]; static u64 since[16]; float v = c->v.f[0]; u64 t = now_us(); u32 i = 0;
    while (i < 16 && obj[i] && obj[i] != c->r[0]) i++; if (i == 16) return; if (!obj[i]) { obj[i] = c->r[0]; before[i] = -1; last[i] = v; since[i] = t; }
    if (have_volramp()) { static u64 t0; if (!t0) t0 = t; if (t - t0 > 20000000) { float k = 1.0f - (float)(t - t0 - 20000000) / 400000.0f; v = c->v.f[0] = k > 0 ? v * k : 0; } }      /* test aid volramp.txt: the music slider turned down 20 s after the start */
    if (i == 0) { if (g_vol_base) g_vol_base = 0, before[0] = v; g_vol_zero = before[0] >= 0 && before[0] < 0.01f; }
    int am = duck_now(); { static int q; static float lv = -9; if (q < 60 && v != lv) q++, lv = v, lg("[duck] main volume %08x %.3f (steady %.3f)%s", c->r[0], v, before[i], am ? " aiming" : ""); }
    if (i == 0 && before[i] > 0) { int on = v < before[i] * 0.75f && (old_aimsnd() || g_aim_snd || f2_ago() < 1000000); if (on != g_aim_snd) { g_aim_snd = on; lg("[duck] aim sound %s", on ? "on" : "off"); } am = duck_now(); }
    if (!am) { if (v != last[i]) { last[i] = v; since[i] = t; } else if (t - since[i] > 150000) before[i] = v; return; }
    if (!keepduck && before[i] >= 0 && v < before[i] - 0.001f) c->v.f[0] = before[i]; }
/* FMOD EventI::setVolume (8158C04C: s0 volume): the events are halved during the aim; each keeps its volume from before (the newest 512 events). */
HOOK(8158C04C) { if (keepduck < 0) keepduck = have("keepduck.txt"); static u32 obj[512], nx; static float before[512]; float v = c->v.f[0]; u32 i = 0; while (i < 512 && obj[i] != c->r[0]) i++;
    if (i == 512) { i = nx++ % 512; obj[i] = c->r[0]; before[i] = duck_now() ? -1 : v; }
    static int m; if (m < 200 && (duck_now() || v != before[i])) m++, lg("[duck] event %08x volume %.3f (before the aim %.3f)%s", c->r[0], v, before[i], duck_now() ? " aiming" : "");
    if (!duck_now()) { before[i] = v; return; } if (!keepduck && before[i] >= 0 && v < before[i] - 0.001f) c->v.f[0] = before[i]; }
/* FMOD Event::setVolume (8158E9A6: s0 = the event's own level, +0x34): the game halves it during the aim. Each event keeps its level from before the
   aim; an event started during the aim gets the level its caller gave it outside an aim (learned per caller), else twice the value. */
HOOK(8158E9A6) { if (keepduck < 0) keepduck = have("keepduck.txt"); static u32 obj[1024], nx, cal[64]; static float before[1024], last[1024], norm[64]; static u64 since[1024];
    float v = c->v.f[0]; u32 lr = c->r[14] & ~1u, i = 0, k = 0; u64 t = now_us();
    while (k < 64 && cal[k] && cal[k] != lr) k++; if (k < 64) cal[k] = lr;
    while (i < 1024 && obj[i] != c->r[0]) i++; if (i == 1024) { i = nx++ % 1024; obj[i] = c->r[0]; before[i] = -1; last[i] = v; since[i] = t; }
    int am = duck_now(); static int m; if (m < 150 && (am || (before[i] >= 0 && v != before[i]))) m++, lg("[duck] event %08x level %.3f from %x (steady %.3f)%s", c->r[0], v, lr, before[i], am ? " aiming" : "");
    if (!am) { if (v != last[i]) { last[i] = v; since[i] = t; } else if (t - since[i] > 150000) { before[i] = v; if (k < 64) norm[k] = v; } return; }       /* the duck starts a frame before the aim is seen: only a level held 0.15 s counts */
    if (keepduck) return; float w = before[i] >= 0 ? before[i] : v * 2;      /* all levels come through one caller, so an event new in the aim is simply doubled */ if (w > 1) w = 1; if (v < w - 0.001f) c->v.f[0] = w; }
/* FMOD's low-pass filters (the aim muffles the whole mix: measured in port_0.raw): setparameter of FMOD Lowpass (8155F120), Lowpass Simple (815603AE),
   IT Lowpass (8155FB56): r0 = the DSP, r1 = parameter (0 = cutoff Hz), s0 = value. Every change is logged; during the aim a lowered cutoff is opened (22000). */
static void lp_set(CPU *c, const char *kind) { if (keepduck < 0) keepduck = have("keepduck.txt"); static u32 obj[256], n; static float last[256]; float v = c->v.f[0]; u32 i = 0, p = c->r[1];
    while (i < n && obj[i] != c->r[0] + p) i++; if (i == n && n < 256) { obj[n] = c->r[0] + p; last[n] = -1; n++; } int am = duck_now();
    static int m; if (i < 256 && last[i] != v && m < 300) m++, lg("[lowpass] %s %08x parameter %u = %.1f%s", kind, c->r[0], p, v, am ? " (aiming)" : ""); if (i < 256) last[i] = v;
    if (!keepduck && am && p == 0 && v < 21000) c->v.f[0] = 22000; }
HOOK(8155F120) { lp_set(c, "lowpass"); }
HOOK(815603AE) { lp_set(c, "lowpass simple"); }
HOOK(8155FB56) { lp_set(c, "IT lowpass"); }
HOOK(815A35E4) { duck_log("category volume", c->r[0], c->v.f[0], c->r[14] & ~1u); }
HOOK(815A3648) { duck_log(c->r[1] ? "category pitch (other units)" : "category pitch", c->r[0], c->v.f[0], c->r[14] & ~1u); }
HOOK(81519A88) { duck_log("group volume", c->r[0], c->v.f[0], c->r[14] & ~1u); }
HOOK(81519ACC) { duck_log("group pitch", c->r[0], c->v.f[0], c->r[14] & ~1u); }
/* test aid snapdiff.txt "A B": the game's globals (8185D000, 0x7DCEA4 bytes) at frame A and B; floats that changed, near 1.0 at A, are logged */
static void snapdiff(void) {
    static int on = -1; static u32 fa, fb; if (on < 0) { char b[64]; on = 0; extern u32 g_frames; (void)g_frames; HANDLE h; char p[400]; scopy(p, g_root, 300); scopy(p + slen(p), "snapdiff.txt", 40); h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0);
        if (h != (HANDLE)-1) { u32 l = 0; ReadFile(h, b, 63, &l, 0); CloseHandle(h); b[l] = 0; char *q = b; while (*q >= '0' && *q <= '9') fa = fa * 10 + *q++ - '0'; while (*q == ' ') q++; while (*q >= '0' && *q <= '9') fb = fb * 10 + *q++ - '0'; on = 1; } }
    if (!on) return; extern volatile u32 g_halves; u32 gfr = g_halves / 2; static u32 *s; const u32 n = 0x7DCEA4 / 4;
    if (gfr >= fa && !s) { s = VirtualAlloc(0, n * 4, 0x3000, 4); memcpy(s, G(0x8185D000), n * 4); lg("[snap] frame %u taken", fa); }
    if (gfr >= fb && s) { u32 k = 0; for (u32 i = 0; i < n && k < 200; i++) { u32 v = ld_u32(0x8185D000 + 4 * i); if (v == s[i]) continue; float a, b2; memcpy(&a, &s[i], 4); memcpy(&b2, &v, 4);
            if (a > 0.2f && a < 1.5f && b2 > 0.0f && b2 < 1.5f && a != b2) { k++; lg("[snap] %x: %.4f -> %.4f", 0x8185D000 + 4 * i, a, b2); } } lg("[snap] frame %u: %u floats", fb, k); on = 0; }
}
/* Aiming a second fire (the carbine's launcher and others, touch aim on the Vita) slows the game: the time scale at 81FE0A2C (target, 0.58 from the game's data) and
   81FE0A28 (eased toward it) drop below 1. Put back to 1 every step; keepslowmo.txt = the game's way. Log "[slowmo]". The first time, this frame's draws and one 3 s after
   the mode ends go to the log (to find the mode's tint and circle). */
volatile int g_cap_req;
volatile u64 g_slow_first, g_slow_at;      /* when the slow-down was first seen (for render.c aim_hud) */
void no_slowmo(void) { ng_tick();          /* every picture (gxm.c), the look step may not run while a second fire aims */
    static int keep = -1; if (keep < 0) keep = have("keepslowmo.txt"); float s = flt(0x81FE0A2C), e = flt(0x81FE0A28); static u32 n, caps;
    if ((s > 0.3f && s < 0.95f) || (e > 0.3f && e < 0.999f)) { if (!g_slow_first) { g_slow_first = now_us(); if (have("watchslow.txt")) { void watch_all(u32, u32, int, int); watch_all(0x81FE0A2C, 0x81FE0A28, 80, 0xF); } } { extern volatile u64 g_slow_at; g_slow_at = now_us(); } if (n++ < 20) lg("[slowmo] the game slowed to %.2f (eased %.2f)%s", s, e, keep ? "" : ", put back to 1"); if (!keep) { put(0x81FE0A2C, 1.0f); put(0x81FE0A28, 1.0f); } }
    if (g_vol_zero && !g_aim_snd && g_slow_at && now_us() - g_slow_at < 300000 && f2_ago() < 300000) g_aim_snd = 1, lg("[duck] aim on (music off: by the slow-down)");
    if (g_aim_snd && !old_aimsnd() && f2_ago() > (g_vol_zero ? 500000 : 3000000)) { g_aim_snd = 0; g_vol_base = 1; lg("[duck] aim off: the second fire was let go"); }
    { extern volatile int g_aim_snd; static u64 on_at, off_at; static int was; u64 tn = now_us(); if (g_aim_snd && !was) on_at = tn; if (!g_aim_snd && was) off_at = tn; was = g_aim_snd;
      if (caps == 0 && g_aim_snd && tn - on_at > 700000) { caps = 1; g_cap_req = 0; caps = 1; } if (0) { caps = 1; g_cap_req = 1; lg("[slowmo] a frame while the second fire aims:"); }
      if (0 && caps == 1 && !g_aim_snd && off_at && tn - off_at > 2000000) { caps = 2; g_cap_req = 1; lg("[slowmo] a frame 2 s after the aim:"); }}
}
/* Diagonals (Dec 23, the user: "turning diagonally up or down is so slow"). The look step gets the stick in r2, r3 (floats x, y) and takes each axis through a speed curve by itself: 8118B02A,
   s0 = the axis, s2 = the top speed, s3 = the dead zone, r1 = 0 up / down, 1 sideways. A full diagonal is 0.71 on each axis, where the curves are still low: 48 degrees a second instead of 197.
   So the curve gets the stick's whole way, and the top speed is shared out by direction. nodiagfix.txt = the game's. */
static float lk_x, lk_y; static u32 lk_sp;
HOOK(8118B02A) {
    static int off = -1; if (off < 0) off = have("nodiagfix.txt"); if (off || !lk_sp) return; float a = c->v.f[0]; a = a < 0 ? -a : a; float b = c->r[1] ? lk_y : lk_x; if (a < 0.0001f || b == 0) return;
    float q = a * a + b * b, m = q > 1 ? q : 1; for (int i = 0; i < 12; i++) m = 0.5f * (m + q / m); c->v.f[2] = c->v.f[1] + (c->v.f[2] - c->v.f[1]) * (a / m); c->v.f[0] = m > 1 ? 1 : m;
}
HOOK(8118B0E8) { { u32 a = c->r[2], b = c->r[3]; memcpy(&lk_x, &a, 4); memcpy(&lk_y, &b, 4); lk_sp = 1; static int on = -1; static u32 k; if (on < 0) on = have("sticklog.txt"); if (on && (lk_x != 0 || lk_y != 0) && k++ % 30 == 0) lg("[stick] %f %f", lk_x, lk_y); } sens_look(c); g1_tick(c); g_lsteps++; snapdiff(); cam_survey(c->r[0]); { static int on = -1; if (on < 0) on = have("watch100.txt"); extern u32 g_frames; static int done; if (on && !done && g_frames >= 5000) { done = 1; void watch_writes(u32, u32, int);
        u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); watch_writes(pl + 0x328, pl + 0x878, 30); } }
    { static int on = -1; if (on < 0) on = have("hold100.txt"); static float keep; if (on) { if (g_still > 3) { if (g_still == 4) keep = flt(c->r[0] + 0x100); put(c->r[0] + 0x100, keep); } } } pos_survey(); { static int on = -1; if (on < 0) on = have("pitchlog.txt"); static u32 n; extern u32 g_frames; if (on && g_frames > 4560 && n < 600) { n++; lg("[pitch] %u  pitch %.5f  heading %.5f", g_frames, flt(c->r[0] + 8), flt(c->r[0] + 16)); } } { static u64 t0; static u32 n; u64 now = now_us(); n++; if (!t0) t0 = now; if (now - t0 > 5000000) { lg("[look] %u look steps per second", (u32)(n * 1000000ull / (now - t0))); n = 0; t0 = now; } } axe_now(c); static u64 l; static int on = -1; if (on < 0) on = have("looklog.txt"); if (!on || now_us() - l < 300000) return; l = now_us(); u32 s = c->r[13], o = c->r[0]; float a, b; memcpy(&a, &c->r[2], 4); memcpy(&b, &c->r[3], 4); lg("look step: stick %f %f, then %f %f, object +78 %f +7C %f +20 %f +24 %f, from %x", a, b, flt(s), flt(s + 4), flt(o + 0x78), flt(o + 0x7C), flt(o + 0x20), flt(o + 0x24), c->r[14]); }
/* Starting weapons of a mission (810a7646): r0 = the loadout table (+0x530, entries of 0x38 bytes: mission, checkpoint, share of the ammunition for each of 12 weapons; count +0xD10).
   The game then asks for each weapon if this player ever found it (81078ac6, r1 = weapon), so a mission chosen without having played up to it began with the axe alone.
   For a chosen mission the table decides: the question is asked about the axe (1), which everybody has. The save is not changed. 810a6730 is the last thing 810a7646 calls. */
static u32 lo_have;
/* New Game+ mission 1 (Dec 21, user): its opening starts unarmed whatever the table says. g1_tick (every look step, game thread) waits until the player
   holds a weapon (0x810A8276 = current weapon), 1 s more, then runs the start-of-mission giving 0x810A749A for the three wheel groups again (as 0x810A7646). */
static u32 g1_m, g1_pl; static int g1_wait; static u64 g1_at;
static void g1_tick(CPU *c) {
    if (!g1_wait || !ngplus()) return; u32 obj = ld_u32(0x8185D760), pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); if (!obj || !pl) return;
    s32 cur = (s32)gcall(c, 0x810A8276, obj, pl, 0, 0); static s32 last = -99; if (cur != last) { lg("[ngplus] mission 1: weapon in hand %d", cur); last = cur; }
    if (g1_wait == 1 && (cur < 0 || cur >= 12)) { g1_at = 0; return; } u64 now = now_us(); if (!g1_at) { g1_at = now; return; } if (now - g1_at < 1000000) return;
    int mode = g1_wait; g1_wait = 0; if (!gmem_ok(g1_m, 0xD20) || !g1_pl) { lg("[ngplus] mission 1: weapon table gone, nothing given"); return; }
    for (u32 grp = 0; grp < 3; grp++) gcall(c, 0x810A749A, g1_m, g1_pl, grp == 0 ? 1 : grp == 1 ? 0 : 2, 1); lg("[ngplus] %s: every weapon given again", mode == 1 ? "mission 1 after its opening" : "after the checkpoint loaded");
}
HOOK(810A7646) {
    u32 m = c->r[0], n = ld_u32(m + 0xD10), g = 0x81F365E8, lv = ld_u32(g + 0x49C), cp = ld_u32(g + 0x4A0); lo_have = 0; if ((!ld_u32(g + 0x4AC) && !ngplus()) || n > 36) return;
    for (u32 i = 0; i < n; i++) { u32 e = m + 0x530 + 0x38 * i; if (ld_u32(e) != lv || ld_u32(e + 4) != cp) continue; for (u32 k = 0; k < 12; k++) if (ld_u32(e + 8 + 4 * k)) lo_have |= 1u << k;
        if (have("allweapons.txt") || ngplus()) { u32 mx = 0; for (u32 k = 0; k < 12; k++) if (ld_u32(e + 8 + 4 * k) > mx) mx = ld_u32(e + 8 + 4 * k); lg("allweapons.txt: shares %x %x %x %x %x %x %x %x %x %x %x %x", ld_u32(e + 8), ld_u32(e + 12), ld_u32(e + 16), ld_u32(e + 20), ld_u32(e + 24), ld_u32(e + 28), ld_u32(e + 32), ld_u32(e + 36), ld_u32(e + 40), ld_u32(e + 44), ld_u32(e + 48), ld_u32(e + 52));
            u32 big[12] = { 0 }; for (u32 j = 0; j < n; j++) for (u32 k = 0; k < 12; k++) { u32 v = ld_u32(m + 0x530 + 0x38 * j + 8 + 4 * k); if (v > big[k]) big[k] = v; }      /* Dec 21: mission 1's entry gives no ammunition at all (mx 0): */
            for (u32 k = 0; k < 12; k++) if (!ld_u32(e + 8 + 4 * k)) st_u32(e + 8 + 4 * k, mx ? mx : big[k]);      /* each missing weapon gets the most it has anywhere in the table */
            lo_have = 0; for (u32 k = 0; k < 12; k++) if (ld_u32(e + 8 + 4 * k)) lo_have |= 1u << k; lg("[ngplus] weapons given %x (shares now %x %x %x %x %x %x %x %x %x %x %x %x)", lo_have, ld_u32(e + 8), ld_u32(e + 12), ld_u32(e + 16), ld_u32(e + 20), ld_u32(e + 24), ld_u32(e + 28), ld_u32(e + 32), ld_u32(e + 36), ld_u32(e + 40), ld_u32(e + 44), ld_u32(e + 48), ld_u32(e + 52)); } }      /* test aid: every weapon (the table in memory only) */
    g1_wait = !ngplus() ? 0 : lv == 0 && cp == 0 ? 1 : 2;      /* Dec 21 (user: Continue went back to no weapons): a checkpoint puts back its saved weapons after this, so 2 = again 1 s into play */ g1_m = m; g1_pl = c->r[1]; g1_at = 0; if (g1_wait == 1) lg("[ngplus] mission 1 starts unarmed: every weapon follows once the player holds one");
    lg("mission %d, checkpoint %d: starts with weapons %x", lv + 1, cp + 1, lo_have);
    { char b[200]; u32 k = 0; for (u32 w = 0; w < 12; w++) { u32 d = ld_u32(m + 0x94 + 4 * w); s32 cat = d && gmem_ok(d + 8, 4) ? (s32)ld_u32(d + 8) : -1; b[k++] = cat < 0 ? '-' : (char)('0' + (cat > 9 ? 9 : cat)); } b[k] = 0;
      lg("  weapon definitions in this mission (wheel group per weapon 0-11, - = none): %s", b); }      /* 0x810A749A gives weapon w only when [table +0x94 + 4w] exists and its +8 is the group */
}
HOOK(81078AC6) {      /* "has this player found weapon r2" (0x8107883E: the upgrade manager r0's entry of type 2 (+0x44) for it; state = record of 0x81078924; no entry = yes) */
    if (ngplus()) { static u32 done_mgr; u32 m = c->r[0]; if (m != done_mgr && gmem_ok(m, 0x28)) { done_mgr = m; u32 n = 0;      /* New Game+ (Dec 21, user: a save that never found them got no weapons): every weapon found */
        for (u32 L = 0; L < 2; L++) { u32 base = ld_u32(m + 0xC + 4 * L), cnt = ld_u32(m + 0x1C + 4 * L), rec = ld_u32(m + 0x14 + 4 * L); if (!base || !rec || cnt > 400) continue;
            for (u32 i = 0; i < cnt && i < 0x40; i++) { u32 e = base + 0xA0 * i; if (ld_u32(e + 0x44) == 2 && !ld_u32(rec + 4 * i)) { st_u32(rec + 4 * i, 1); n++; } } }
        lg("[ngplus] weapons marked found: %u", n); } }
    if (c->r[1] < 12 && (lo_have >> c->r[1] & 1)) c->r[1] = 1; }
HOOK(810A6730) { lo_have = 0; }
/* Hunter drone in flight: the drone component's update (vtable 81817894 slot 11, r0 = component, +0x14 owner with +0x334 bit 0x20). While it runs,
   the steering keys put a finger on that side of the screen (input.c). Log "[drone]" once per flight. */
volatile u64 in_drone_at;
/* Every menu fscommand comes here first (r1 command, r2 arguments). The patched menus send ("lala(", target) when an item is chosen:
   List_Flip = our "Key Bindings" entry -> open the binding panel (render.c), which taps Back when it closes. */
volatile int in_binds_req, in_gfx_req;      /* in_gfx_req: our "Graphics" entry (the game's View Controls, target Popup_Controls) -> the graphics page */
/* New Game+ (Dec 21, user: no restarts). kernel.c makes the main menu's 2nd entry "New Game +": it opens the Single Player page with every mission and
   sends fscommand("ViewEULA"); "Single Player" sends fscommand("mainMenu_singlePlayer"). The game reads its two save files once at boot into the save storage
   ([0x8185F99C]): section 0 = level.dat (the checkpoint, read when a level loads), section 1 = profile.dat (campaign slot, statistics with Grey Tech, upgrades
   and more; type 0). Each section's current stream is at +0x188 + 0x1C x section, its buffer at stream +4, 64 KB. ng_load puts the other folder's files in
   those buffers and has the game read section 1 again with its own reader (0x810CD2D0, as the slot does at boot); kernel.c then writes saves to
   save_ngplus\ (g_ngp_live). First visit: the normal save is copied (options and upgrades kept; New Game starts the New Game+ campaign).
   In New Game+: every mission (developer switch 0x819724C0 bit 0x4000000), at least 99 Grey Tech (ng_tick), all weapons (810A7646). Log "[ngplus]". */
extern int g_ngp_live;
static u32 ng_flag_was; static int g_ngp_fresh, ng_newgame;      /* fresh.txt in the New Game+ folder: its campaign not started yet (deleted when a level is started there) */
static int ng_file(const char *dir, const char *name, u32 buf, int write) {
    char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), dir, 40); CreateDirectoryA(q, 0); scopy(q + slen(q), "\\savedata0", 20); CreateDirectoryA(q, 0); scopy(q + slen(q), "\\", 4); scopy(q + slen(q), name, 40);
    HANDLE h = CreateFileA(q, write ? 0x40000000u : 0x80000000u, 1, 0, write ? 2 : 3, 0x80, 0); if (h == (HANDLE)-1) return 0; u32 n = 0;
    int ok = write ? WriteFile(h, (void *)G(buf), 0x10000, &n, 0) : ReadFile(h, (void *)G(buf), 0x10000, &n, 0); CloseHandle(h); return ok && n == 0x10000;
}
static const char *ng_dir(int ngp) { return have("timelimit.txt") ? (ngp ? "save_test_ngplus" : "save_test") : (ngp ? "save_ngplus" : "save"); }
static u32 ng_stats(void) { u32 so = ld_u32(0x8186267C); return so && gmem_ok(so + 0x34 + 6 * 40, 16) ? so + 0x34 + 6 * 40 + 8 : 0; }
static int ng_load(CPU *c, int ngp) {
    u32 s = ld_u32(0x8185F99C); if (!s) { lg("[ngplus] no save storage yet: not switched"); return 0; }
    u32 b0 = ld_u32(ld_u32(s + 0x188) + 4), b1 = ld_u32(ld_u32(s + 0x188 + 0x1C) + 4); if (!gmem_ok(b0, 0x10000) || !gmem_ok(b1, 0x10000)) { lg("[ngplus] save buffers not found: not switched"); return 0; }
    const char *d = ng_dir(ngp); char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), d, 40); scopy(q + slen(q), "\\savedata0\\profile.dat", 40);
    if (ngp) { char v[400]; scopy(v, g_root, 300); scopy(v + slen(v), d, 40); u32 dl = slen(v); scopy(v + dl, "\\ngp_v3.txt", 20);      /* a New Game+ folder made before Dec 21 v2 (found weapons wiped) is set aside once */
        if (GetFileAttributesA(q) != 0xFFFFFFFF && GetFileAttributesA(v) == 0xFFFFFFFF) { char o[400]; v[dl] = 0; scopy(o, v, 380); scopy(o + slen(o), "_old_v2", 10); int ok = MoveFileA(v, o); lg("[ngplus] the older New Game+ save moved to %s (%s)", o, ok ? "ok" : "FAILED"); } }
    if (ngp && GetFileAttributesA(q) == 0xFFFFFFFF) {      /* first visit: start from a copy of the normal save */
        u32 g = gmem(0x10000, 64, 0); if (!g) return 0; int ok = 1;
        for (int f = 0; f < 2 && ok; f++) { const char *nm = f ? "profile.dat" : "level.dat"; ok = ng_file("ng_template", nm, g, 0) && ng_file(d, nm, g, 1); }      /* Dec 21 (user: no Grey Tech applied to weapons): the game's own fresh save, not the normal one */
        gmem_free(g, 0x10000); lg("[ngplus] first visit: the game's fresh save (ng_template) copied to %s (%s)", d, ok ? "ok" : "FAILED"); if (!ok) return 0;
        char fr[400]; scopy(fr, g_root, 300); scopy(fr + slen(fr), d, 40); scopy(fr + slen(fr), "\\fresh.txt", 20); HANDLE h = CreateFileA(fr, 0x40000000u, 0, 0, 2, 0x80, 0); if (h != (HANDLE)-1) CloseHandle(h); scopy(fr + slen(fr) - 9, "ngp_v3.txt", 20); h = CreateFileA(fr, 0x40000000u, 0, 0, 2, 0x80, 0); if (h != (HANDLE)-1) CloseHandle(h); }
    u32 st = ng_stats(), gt0 = st ? ld_u32(st) : 0, mgr = ld_u32(0x818612C0), sl = mgr ? ld_u32(mgr) : 0, lv0 = sl ? ld_u32(sl + 8) : 0;
    if (!ng_file(d, "level.dat", b0, 0) || !ng_file(d, "profile.dat", b1, 0)) { lg("[ngplus] %s could not be read: the other save read back, not switched", d); ng_file(ng_dir(!ngp), "level.dat", b0, 0); ng_file(ng_dir(!ngp), "profile.dat", b1, 0); return 0; }
    { char fr[400]; scopy(fr, g_root, 300); scopy(fr + slen(fr), d, 40); scopy(fr + slen(fr), "\\fresh.txt", 20); g_ngp_fresh = ngp && GetFileAttributesA(fr) != 0xFFFFFFFF; }
    g_ngp_live = ngp; u32 m = gmem(16, 16, 0); st_u32(m, 1u << 1); gcall(c, 0x810CD2D0, s, 0, m, 0); gmem_free(m, 16);
    u32 f = ld_u32(0x819724C0); if (ngp) { ng_flag_was = f & 0x4000000; st_u32(0x819724C0, f | 0x4000000); } else if (!ng_flag_was) st_u32(0x819724C0, f & ~0x4000000u);
    if (g_ngp_fresh && sl) { st_u32(sl + 8, 0); st_u32(sl + 0x14, 0); lg("[ngplus] no New Game+ campaign started yet: last level and checkpoint of the copy set to 0 (the page shows New Game, Load Level)"); }      /* only these two (8115DC74): the slot also holds which weapons were found (Dec 21: clearing all of it gave no axe and empty weapons) */
    st = ng_stats(); lg("[ngplus] now %s (%s): Grey Tech %d -> %d, campaign level %u -> %u", ngp ? "New Game+" : "the normal campaign", d, (s32)gt0, st ? (s32)ld_u32(st) : -1, lv0, sl ? ld_u32(sl + 8) : 0); return 1;
}
/* An install made from a VPK has no ng_template\ (it is game data, so the download does not hold it): it is copied from the game's own first save. The game writes one when it
   finds none, before anything was played; level.dat then has no checkpoint (2 bytes that are not 0; a played one has ~34,000). Called by misc.c after each save. */
void ng_capture(void) {
    static int done; if (done || g_ngp_live) return; char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), "ng_template\\savedata0\\profile.dat", 60);
    if (GetFileAttributesA(q) != 0xFFFFFFFF) { done = 1; return; } u32 g = gmem(0x20000, 64, 0), k = 0; if (!g) return; const char *d = ng_dir(0);
    if (ng_file(d, "level.dat", g, 0) && ng_file(d, "profile.dat", g + 0x10000, 0)) {
        for (u32 i = 0; i < 0x10000; i++) k += *(u8 *)G(g + i) != 0;
        if (k < 16) { done = ng_file("ng_template", "level.dat", g, 1) && ng_file("ng_template", "profile.dat", g + 0x10000, 1); lg("[newgame] the game's fresh save kept as ng_template (%s)", done ? "ok" : "FAILED"); }
        else { done = 1; lg("[newgame] no ng_template, and this save was already played (%u): New Game and New Game + can't start fresh", k); } }
    gmem_free(g, 0x20000);
}
/* Single Player "New Game" (Dec 21, user: always there, with a warning that all weapon upgrades and progress are lost): after Yes (fscommand "newGamePlus",
   normal campaign only) the normal save is backed up to save_before_newgame_N\, and the game's own brand-new save (ng_template\, made by the game when it
   found no save) is read in place of it like a New Game+ switch; Grey Tech (statistics 6 and 7) set to 0. The game then asks the difficulty and starts mission 1,
   and its saves overwrite save\. The template also has default options. */
static int ng_reset(CPU *c) {
    u32 s = ld_u32(0x8185F99C); if (!s) return 0; u32 b0 = ld_u32(ld_u32(s + 0x188) + 4), b1 = ld_u32(ld_u32(s + 0x188 + 0x1C) + 4); if (!gmem_ok(b0, 0x10000) || !gmem_ok(b1, 0x10000)) return 0;
    char q[400]; int k; for (k = 1; k < 1000; k++) { scopy(q, g_root, 300); scopy(q + slen(q), "save_before_newgame_", 30); u32 l = slen(q); u32 v = k; char nb[8]; int m = 0; do nb[m++] = (char)('0' + v % 10), v /= 10; while (v); while (m) q[l++] = nb[--m]; q[l] = 0; if (GetFileAttributesA(q) == 0xFFFFFFFF) break; }
    const char *bk = q + slen(g_root); u32 g = gmem(0x10000, 64, 0); if (!g) return 0; int ok = 1;
    for (int f = 0; f < 2 && ok; f++) { const char *nm = f ? "profile.dat" : "level.dat"; ok = ng_file(ng_dir(0), nm, g, 0) && ng_file(bk, nm, g, 1); }
    gmem_free(g, 0x10000); if (!ok) { lg("[newgame] the backup to %s failed: nothing changed", bk); return 0; }
    if (!ng_file("ng_template", "level.dat", b0, 0) || !ng_file("ng_template", "profile.dat", b1, 0)) { lg("[newgame] ng_template could not be read: the save read back, nothing changed"); ng_file(ng_dir(0), "level.dat", b0, 0); ng_file(ng_dir(0), "profile.dat", b1, 0); return 0; }
    u32 m = gmem(16, 16, 0); st_u32(m, 1u << 1); gcall(c, 0x810CD2D0, s, 0, m, 0); gmem_free(m, 16);
    u32 st = ng_stats(); if (st) st_u32(st, 0), st_u32(st + 40, 0);
    lg("[newgame] new campaign: the save was backed up to %s, the game's fresh save read in, Grey Tech 0", bk); return 1;
}
/* menuData.singlePlayer (0x81021E14 reads slot +8 = lastLevelReached, +0x14 = lastCheckpointReached when +0xC is below the level count; called by the main
   menu's start-up 0x8101F324 and by 0x8102547A). In New Game+ the slot is changed for that call only: level 7 = "New Game+" for the menu (kernel.c) and
   every mission in Load Level, checkpoint 0 until its campaign started (fresh.txt), else +1 (the page then has Continue). Put back by the next call of
   both callers (0x810232AC, 0x81024F58), ng_fill, or the next picture. */
static u32 nf_sl, nf_a, nf_b, nf_d; static int nf_on;
static void nf_restore(void) { if (!nf_on) return; nf_on = 0; st_u32(nf_sl + 8, nf_a); st_u32(nf_sl + 0xC, nf_b); st_u32(nf_sl + 0x14, nf_d); }
HOOK(81021E14) { u32 sl = ld_u32(0x818612C0); sl = sl ? ld_u32(sl) : 0; if (!g_ngp_live || !sl || nf_on) return;
    nf_sl = sl; nf_a = ld_u32(sl + 8); nf_b = ld_u32(sl + 0xC); nf_d = ld_u32(sl + 0x14); nf_on = 1; st_u32(sl + 8, 7); st_u32(sl + 0xC, 0); st_u32(sl + 0x14, g_ngp_fresh ? 0 : nf_d + 1); }
HOOK(810232AC) { nf_restore(); }
HOOK(81024F58) { nf_restore(); }
static void ng_fill(CPU *c, u32 me) { gcall(c, 0x81021E14, me, me + 0x14B8, 0, 0); nf_restore(); }
static int ng_is(const char *k, const char *w) { u32 i = 0; while (w[i] && k[i] == w[i]) i++; return !w[i] && !k[i]; }
HOOK(8101E08E) { const char *k = c->r[1] ? STR(c->r[1]) : "";      /* the menu command dispatcher (r1 = the command); hooks attach only at function entries */
    u32 me = c->r[0];      /* the main menu object (vtable 0x818116xx); 0x81021E14(me, me + 0x14B8) fills menuData.singlePlayer (lastLevelReached = slot +8 ...), as its start-up 0x8101F324 does */
    if (ng_is(k, "mainMenu_transition") || ng_is(k, "singlePlayer_transition")) { extern volatile u64 r_menu_at; r_menu_at = now_us(); lg("[menu] page shown: %s", k); }      /* our own two calls (kernel.c ngpatch): update.h */
    if (ng_is(k, "loadLevel") || ng_is(k, "level") || ng_is(k, "startMP")) { extern volatile u64 r_level_at; r_level_at = now_us(); }      /* the menus are left: no UPDATE NOW (update.h) */
    { extern int g_fuzz; if (k[0] == 'l' && k[4] == 'L' && k[5] == 'e' && have("fuzzload.txt")) g_fuzz = 1; }      /* loadLevel: test aid, see main.c */
    { static u32 n; if (n++ < 400) lg("[menu] command %s %s", k, c->r[2] ? STR(c->r[2]) : ""); }
    { extern volatile u32 on_mp; if (ng_is(k, "PSNSignIn")) { const char *v = c->r[2] ? STR(c->r[2]) : ""; on_mp = v[0] == '1'; lg("[menu] sign-in %s (%s)", on_mp ? "from the Multiplayer button" : "from the Start screen", v); } else if (ng_is(k, "mainMenu_transition")) on_mp = 0; }
    if (ng_is(k, "leaderboardRequest")) { extern volatile int on_tag_ask; if (!on_tag_ask) on_tag_ask = 3; c->r[1] = 0x81783D70; lg("[gamertag] Change Gamertag chosen"); }
    else if (ng_is(k, "ViewEULA")) { if (!g_ngp_live && ng_load(c, 1)) ng_fill(c, me); c->r[1] = 0x81783D70; }      /* "New Game +"; the command becomes a name nobody answers ("level.dat"): no EULA */
    else if (ng_is(k, "newGamePlus") && !g_ngp_live) { if (ng_reset(c)) ng_fill(c, me); c->r[1] = 0x81783D70; }      /* the game's own New Game Plus step is not run */
    else if (ng_is(k, "setReplay")) ng_newgame = 1;      /* New Game: setReplay, then the difficulty popup's setDifficulty; Load Level sends setLevel / setCheckpoint first */
    else if (ng_is(k, "setLevel") || ng_is(k, "setCheckpoint")) ng_newgame = 0;
    else if (ng_is(k, "setDifficulty") && ng_newgame && g_ngp_live) { ng_newgame = 0; u32 sl = ld_u32(0x818612C0); sl = sl ? ld_u32(sl) : 0;      /* New Game in New Game+: mission 1 from the start, found weapons and upgrades kept */
        if (sl) { lg("[ngplus] New Game: campaign position (level %u, checkpoint %u) set to the start", ld_u32(sl + 8), ld_u32(sl + 0x14)); for (u32 i = 8; i < 0x18; i += 4) st_u32(sl + i, 0); } }
    else if (g_ngp_live && g_ngp_fresh && (ng_is(k, "loadLevel") || ng_is(k, "setLevel"))) { char fr[400]; scopy(fr, g_root, 300); scopy(fr + slen(fr), ng_dir(1), 40); scopy(fr + slen(fr), "\\fresh.txt", 20); DeleteFileA(fr); g_ngp_fresh = 0; lg("[ngplus] the New Game+ campaign started (%s)", k); }
    else if ((ng_is(k, "mainMenu_singlePlayer") || ng_is(k, "PSNSignIn")) && g_ngp_live && ng_load(c, 0)) ng_fill(c, me); }
static void ng_dump(void) {      /* ngdump.txt: the save storage's registered objects and sections, once, 4 s after start */
    u32 s = ld_u32(0x8185F99C); lg("[ngdump] storage %08x", s); if (!s) return;
    for (u32 i = 0; i < 32; i++) { u32 o = ld_u32(s + 8 + i * 4); if (!o) continue; lg("[ngdump]  object %2u %08x vtable %08x type %u section %u", i, o, ld_u32(o), ld_u32(s + 0x88 + i * 4), ld_u32(s + 0x108 + i * 4)); }
    for (u32 k = 0; k < 3; k++) { u32 e = s + 0x188 + k * 0x1C; lg("[ngdump]  section %u: %08x %08x %08x state %u %u %08x %08x", k, ld_u32(e), ld_u32(e + 4), ld_u32(e + 8), ld_u32(e + 12), ld_u32(e + 16), ld_u32(e + 20), ld_u32(e + 24));
        for (u32 j = 0; j < 2; j++) { u32 m = ld_u32(e + j * 4); if (!m) continue; { u32 b = ld_u32(m + 4), h = 0; for (u32 w = 0; w < 0x4000; w++) h = h * 31 + ld_u32(b + w * 4); lg("[ngdump]    buffer %08x hash %08x first %08x %08x %08x %08x", b, h, ld_u32(b), ld_u32(b + 4), ld_u32(b + 8), ld_u32(b + 12)); } lg("[ngdump]    stream %08x: %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x", m, ld_u32(m), ld_u32(m + 4), ld_u32(m + 8), ld_u32(m + 12), ld_u32(m + 16), ld_u32(m + 20), ld_u32(m + 24), ld_u32(m + 28), ld_u32(m + 32), ld_u32(m + 36)); } }
    u32 mgr = ld_u32(0x818612C0); u32 sl = mgr ? ld_u32(mgr) : 0; lg("[ngdump] slot %08x +4 %x +8 %u +0x30c %u +0x310 %u +0x348 %u +0x34c %u", sl, sl ? ld_u32(sl + 4) : 0, sl ? ld_u32(sl + 8) : 0, sl ? ld_u32(sl + 0x30C) : 0, sl ? ld_u32(sl + 0x310) : 0, sl ? ld_u32(sl + 0x348) : 0, sl ? ld_u32(sl + 0x34C) : 0);
}
void steps_frame(CPU *c);
void ng_frame(CPU *c) { steps_frame(c);      /* test aid (ngtest.txt with timelimit.txt): into New Game+ at 4 s, back at 7 s, into it again at 10 s */
    static int on = -1, st; static u64 t0; if (on < 0) on = have("ngtest.txt") && have("timelimit.txt"); if (on != 1) return; if (!t0) t0 = now_us(); u64 d = now_us() - t0;
    if ((st == 0 && d > 4000000) || (st == 1 && d > 7000000) || (st == 2 && d > 10000000)) { lg("[ngtest] step %d", st); ng_load(c, st != 1); st++; }
}
void ng_tick(void) {
    nf_restore();
    if (!ngplus()) return;
    u32 so = ld_u32(0x8186267C); if (!so || !gmem_ok(so + 0x34 + 6 * 40, 16)) return; u32 a = so + 0x34 + 6 * 40 + 8; s32 v = (s32)ld_u32(a);
    if (v < 99) { static int nl; if (nl < 10) nl++, lg("[ngplus] Grey Tech %d -> 99", v); st_u32(a, 99); }
}
/* The online match's pause menu (cFrontEndPauseMenuMP, vtable 818118A8; +10 shown, +14 hidden, +C unloaded). The match goes on behind it, so the look step
   still runs and the loader took it for play: the mouse stayed caught, Backspace did nothing. in_playing (input.c) is false while it is shown. */
static void mpm(int on) { if (in_mpmenu != on) lg("[mpmenu] %s", on ? "shown" : "hidden"); in_mpmenu = on; }
HOOK(81024802) { mpm(0); }
HOOK(81024A68) { mpm(1); }
HOOK(81024C7A) { mpm(0); }
HOOK(811E486E) { const char *k = STR(c->r[1]), *a = c->r[2] ? STR(c->r[2]) : ""; left_note(k); if (sens_cmd(c, k, a)) return; if (k[0] == 'l' && k[1] == 'a' && k[2] == 'l' && k[3] == 'a' && k[4] == '(' && !k[5]) { lg("[menu] chosen %s", a);
    const char *w = "List_Flip"; u32 i = 0; while (w[i] && a[i] == w[i]) i++; { const char *g = "Popup_Controls"; u32 j = 0; while (g[j] && a[j] == g[j]) j++; if (!g[j] && !a[j]) in_gfx_req = 1; } if (!w[i] && !a[i]) in_binds_req = 1; } { const char *g = "List_Controls"; u32 j = 0; while (g[j] && a[j] == g[j]) j++; if (!g[j] && sens_mv) sens_show(c, sens_mv, sens_mp, 1); } }
HOOK(8108B9CA) { u32 o = ld_u32(c->r[0] + 0x14); if (!o || !gmem_ok(o + 0x334, 4) || !(ld_u32(o + 0x334) & 0x20)) return; u64 n = now_us(); if (n - in_drone_at > 1000000) lg("[drone] in flight (component %x)", c->r[0]); in_drone_at = n; }

/* Streaming (missing objects / ground: the game stops asking for archive data after 2-6 minutes while the Fios threads sit idle). Calls from the game
   into libfios2 (import stubs 81714Bxx-81714CFx) and the game's "Streaming:IO" functions are counted; every 10 s "[stream]" lists the counts and each
   one's latest caller, to see which call goes quiet when loading stops. */
static const u32 st_fn[12] = { 0x831071E0u, 0x83103CD2u, 0x831044B4u, 0x831065A0u, 0x8310A1D2u, 0x8310B8DCu, 0x83106940u, 0x831066B0u, 0x83103E28u, 0x8112D9F2u, 0x81130342u, 0x8112D88Eu };
static volatile u32 st_n[12], st_lr[12];
static void st_note(int i, CPU *c) { st_n[i]++; st_lr[i] = c->r[14]; }
static void st_report(void) {      /* from the physics step (8114AFD0) */
    static u64 t0; u64 n = now_us(); if (!t0) t0 = n; if (n - t0 < 10000000) return; t0 = n; char b[900]; int k = 0; extern int fmtv(char *, int, const char *, ...);
    for (int i = 0; i < 12; i++) { k += fmtv(b + k, 900 - k, " %x:%u(%x)", st_fn[i], st_n[i], st_lr[i]); st_n[i] = 0; } lg("[stream] 10 s:%s", b); }
HOOK(831071E0) { st_note(0, c); }
HOOK(83103CD2) { st_note(1, c); }
HOOK(831044B4) { st_note(2, c); }
HOOK(831065A0) { st_note(3, c); }
HOOK(8310A1D2) { st_note(4, c); }
HOOK(8310B8DC) { st_note(5, c); }
HOOK(83106940) { st_note(6, c); }
HOOK(831066B0) { st_note(7, c); }
HOOK(83103E28) { st_note(8, c); }
HOOK(8112D9F2) { st_note(9, c); }
HOOK(81130342) { st_note(10, c); }
/* Stuck loads (Dec 22): seen twice in ~60 test starts (once at the menu, once loading a mission): the main thread waits in 8112B654 (all resources ready?) for ever while
   every reading thread is idle. Cause found and fixed: "THE LOADING FREEZE" below; this recorder stays for anything else. After 8 s in one
   such wait "[stuck]" lists what is not ready: the counts per kind (81F1EBEC), the lists (81F1E680, next at +48) and the reads still out. */
/* THE LOADING FREEZE (Dec 22; about 1 start in 30, the game waits for ever while every file thread sleeps). An error in Sony's file library (SceFios), which the
   Vita's fixed thread priorities hide. A scheduler (list at 831336C8; mutex +8, condition +30, count +1070, cursor +1074, index taken +107C) looks through its
   requests from the cursor on and sleeps when none is ready; whoever makes one ready sets the cursor to 0 and signals. f_83118828 tries a request WITHOUT the lock; if it
   is not ready it takes the lock again, puts it back (f_831183C6, called at 8311897E) and adds 1 to the cursor. A reset that came in between became 1 that way: the first
   request, now ready, was never looked at again. Here such a reset is noticed (every reset is followed by a signal under the same lock) and the cursor put to -1,
   so the library's own + 1 makes it 0. Proof: fuzz runs (random pauses at the thread hand-overs) froze 24 of 24 without this. nofiosfix.txt (read at the start) = off. */
static struct { u32 q; volatile u32 reset; } fq[8]; static u32 fiosfix_n;
static volatile u32 *fq_of(u32 q) { for (int i = 0; i < 8; i++) { if (!fq[i].q) { u32 z = 0; __atomic_compare_exchange_n(&fq[i].q, &z, q, 0, 5, 5); } if (fq[i].q == q) return &fq[i].reset; } return 0; }
HOOK(83118442) { if (c->r[14] == 0x8311886Du) { volatile u32 *p = fq_of(c->r[0]); if (p) *p = 0; } }                /* a request is about to be tried; the lock is held */
HOOK(8311998E) { u32 k = c->r[0]; for (int i = 0; i < 8 && fq[i].q; i++) if (fq[i].q + 0x30 == k) fq[i].reset = 1; }      /* signal: the cursor was set to 0 just before */
HOOK(831183C6) {
    if (c->r[14] != 0x83118983u) return; static int off = -1; if (off < 0) off = have("nofiosfix.txt"); u32 q = c->r[0]; volatile u32 *p = fq_of(q);
    if (off || !p || !*p || ld_u32(q + 0x1074)) return; st_u32(q + 0x1074, 0xFFFFFFFFu); if (fiosfix_n++ < 20) lg("[fios] a finished file request would have been skipped (%u)", fiosfix_n);
}
static u64 sk_t0; static int sk_said;
HOOK(8112FD2A) { sk_t0 = c->r[0] ? 0 : now_us(); }
HOOK(8112FAAE) {
    if (!sk_t0 || sk_said >= 3 || now_us() - sk_t0 < 8000000ull * (sk_said + 1)) return; sk_said++; u32 rq = ld_u32(0x81861104u);
    lg("[stuck] a load waits for %u s; reads out %u, finished ring %u/%u, ready ring %u/%u, lists %x %x %x %x", (u32)((now_us() - sk_t0) / 1000000), rq ? ld_u32(rq + 4) : 0, ld_u32(0x81F1F390u), ld_u32(0x81F1F394u), ld_u32(0x81EFE674u), ld_u32(0x81EFE678u),
       ld_u32(0x81D7E65Cu), ld_u32(0x81E3E668u), ld_u32(0x8197E62Cu), ld_u32(0x81F1F2F4u));
    for (u32 a = 0x81F1EBECu; a < 0x81F1EE10u; a += 32) { u32 any = 0; for (u32 i = 0; i < 8; i++) any |= ld_u32(a + i * 4); if (any) lg("[stuck] count %x: %x %x %x %x %x %x %x %x", a, ld_u32(a), ld_u32(a + 4), ld_u32(a + 8), ld_u32(a + 12), ld_u32(a + 16), ld_u32(a + 20), ld_u32(a + 24), ld_u32(a + 28)); }
    for (u32 a = 0x81F1E680u; a < 0x81F1EBECu; a += 4) { u32 h = ld_u32(a); if (!h || !gmem_ok(h, 0x50) || h & 3) continue; u32 n = 0;
        for (u32 o = h; o && gmem_ok(o, 0x50) && n < 300; o = ld_u32(o + 0x48)) if (n++ < 6) { u32 q = ld_u32(o); lg("[stuck] list %x: %x = %x %x %x %x %x %x %x %x, 30: %x %x %x %x %x %x", a, o, q, ld_u32(o + 4), ld_u32(o + 8), ld_u32(o + 12), ld_u32(o + 16), ld_u32(o + 20), ld_u32(o + 24), ld_u32(o + 28), ld_u32(o + 0x30), ld_u32(o + 0x34), ld_u32(o + 0x38), ld_u32(o + 0x3C), ld_u32(o + 0x40), ld_u32(o + 0x44));
            if (q && gmem_ok(q, 0x60)) lg("[stuck]   its resource: %x %x kind %x %x %x %x %x flags %x %x %x %x %x", ld_u32(q), ld_u32(q + 4), ld_u32(q + 8), ld_u32(q + 12), ld_u32(q + 16), ld_u32(q + 20), ld_u32(q + 24), ld_u32(q + 28), ld_u32(q + 32), ld_u32(q + 0x50), ld_u32(q + 0x54), ld_u32(q + 0x58)); }
        if (n > 1) lg("[stuck] list %x holds %u", a, n); }
}
HOOK(8112D88E) { st_note(11, c); }


/* (Dec 20) The game's frame timer (f_81307E36, main one at 81FE07A0): +28 last time (us, 64-bit), +10 this frame in ms (float), +0C / +40 the step in WHOLE ms
   (float -> integer, so 16.67 became 16), +38 game ms, +44 step in s. The cut-off part was lost every frame: game time ran 4% slow at 60 (1% at 30).
   Before each call the leftover of the last frame is put back by moving +28 earlier, so the steps go 16, 17, 17 ms. Skipped when paused (+150) or on the
   fixed-step path (+2A0). timercarry_off.txt = off. Log "[timer]". */
/* (Dec 26, the friend: the picture shakes sideways while moving) The step's length is the gap before it, read on the game thread (gxm.c's even clock reaches only the picture thread): when the PC misses a
   refresh, the picture stands 33 ms but has moved 72 mm, the next stands 17 ms and moves 149. At 60 in play each step is now the average gap of the last ~16 steps, and what a missed refresh owes is paid back over
   ~12 steps. Whole ms in, whole ms out: game time adds up as before, and even pictures get the same 16 as before. rawsteps.txt = off. Log "[smooth]". */
static void smooth_step(u32 t) {
    static int off = -1; if (off < 0) off = have("rawsteps.txt"); static float avg; static int bank, on; static u32 n, un; extern void *volatile g_step_thread;
    u64 now = now_us(), last = (u64)ld_u32(t + 0x28) | (u64)ld_u32(t + 0x2C) << 32; if (off || !g_step_thread || ld_u32(t + 0x150) || ld_u32(t + 0x2A0) || now <= last || now - last > 100000 || now - last < 1000) { on = 0; return; }
    int raw = (int)((now - last) / 1000); if (!on) { on = 1; avg = (float)raw; bank = 0; }
    avg += ((float)raw - avg) / 16; bank += raw; int d = (int)(avg + ((float)bank - avg) / 12 + 0.5f); if (d < 1) d = 1; if (d > 100) d = 100; bank -= d; n++; if (d != raw) un++; { static int pl = -1; static u32 k; if (pl < 0) pl = have("poslog.txt"); if (pl && now > 58000000 && k++ < 400) lg("[smoothstep] gap %d ms -> step %d ms, average %d.%02d, owed %d", raw, d, (int)avg, (int)(avg * 100) % 100, bank); }
    if (d != raw) { last = now - (u64)d * 1000 - 200; st_u32(t + 0x28, (u32)last); st_u32(t + 0x2C, (u32)(last >> 32)); }
    static u64 l; static u32 k; if (now - l > 10000000) { if (l && k < 200 && un) k++, lg("[smooth] %u of the last %u steps evened out (average gap %d ms, %d ms owed)", un, n, (int)(avg + 0.5f), bank); l = now; n = un = 0; }
}
static void play_cut(CPU *c); static void tap_test(CPU *c);
/* endmission.txt N (test): each mission counts as finished N seconds after its loading screen. */
static void end_mission(CPU *c) {
    static int on = -1; static u64 t0; if (on < 0) { extern u32 number(const char *); on = have("endmission.txt") ? (int)number("endmission.txt") : 0; } if (!on) return; u64 now = now_us(); u32 g = ld_u32(0x81878310);
    if (!g || !ld_u32(g + 0x18) || ld_u32(0x818C0550) == 2 || !t0) { t0 = now; return; } if (now - t0 < on * 1000000ull) return; t0 = now; if (have("reloadcp.txt")) { lg("[endmission] back to the checkpoint"); gcall(c, ld_u32(ld_u32(g) + 0x70), g, 0, 0, 0); return; } { extern u32 number(const char *); u32 m = number("jumpmission.txt"); static int once; if (m && !once) { once = 1; st_u32(0x81F36A84, m); } } lg("[endmission] mission %u finished, answer %u", ld_u32(0x81F36A84), gcall(c, 0x8103B69C, g, 0, 0, 0));
}
HOOK(81307E36) { end_mission(c); play_cut(c); tap_test(c);
    if (c->r[0] == 0x81FE07A0u) smooth_step(0x81FE07A0u);
    { static int on = -1; static u32 n, k; if (on < 0) on = have("ticklog.txt"); extern void *volatile g_step_thread; extern volatile u64 g_step_time; u32 q = c->r[0]; if (on && q == 0x81FE07A0u && now_us() > 57000000 && n < 300) { n++; u64 now = now_us(); static u64 l; lg("[tick] thread %s, from %08x: gap %d us, even clock ahead by %d us, last step %u ms", c->host == g_step_thread ? "= picture thread" : g_step_thread ? "another" : "none", c->r[14], (int)(now - l), (int)(s64)(g_step_time - now), ld_u32(q + 0xC)); l = now; } (void)k; }
    static int off = -1; if (off < 0) off = !have("timercarry.txt"); if (off) return; u32 t = c->r[0];      /* OFF by default (Dec 20): the two sessions with it stopped streaming level data after ~60 s (area unloaded) */ if (t != 0x81FE07A0u) return;      /* the main timer (in the program's data, not the heap: gmem_ok refused it) */
    if (ld_u32(t + 0x150) || ld_u32(t + 0x2A0)) return; u32 dt = ld_u32(t + 0xC); float ms = flt(t + 0x10); if (dt < 1 || dt > 200 || ms < dt || ms > dt + 1.0f) return;
    u64 last = (u64)ld_u32(t + 0x28) | (u64)ld_u32(t + 0x2C) << 32; u32 carry = (u32)((ms - (float)dt) * 1000.0f + 0.5f); if (carry >= 1000 || carry > last) return;
    last -= carry; st_u32(t + 0x28, (u32)last); st_u32(t + 0x2C, (u32)(last >> 32));
    static u32 n; if (n++ == 600) lg("[timer] the frame timer keeps the leftover of each step (last step %u ms, %.3f measured, %u us carried)", dt, ms, carry);
}

/* (Dec 20) Large enemy at 60 fps (README "Dec 20"): enemylog.txt (read every second) logs, for big actors of class 0x81812d4c (health 2000..1e6), every
   SetVelocity (8114D222: speed asked + caller), root-motion velocity (81187EA0: its scales s0 s1) and collision move (8118761C: vector length, s0). */
static int en_on(u32 a) { static int on; static u64 t; if (now_us() - t > 1000000) { t = now_us(); on = have("enemylog.txt"); } if (!on || !gmem_ok(a, 0x800) || ld_u32(a) != 0x81812d4cu) return 0; float h = flt(a + 0x5D0); return h > 2000 && h < 1e6f; }
static u32 en_n;
HOOK(8114D222) { u32 a = c->r[0], v = c->r[1]; if (!en_on(a) || en_n > 12000 || !gmem_ok(v, 12)) return; en_n++; float x = flt(v), y = flt(v + 4); lg("[enemy] step %u set velocity %.3f m/s (z %.3f) from %08x, dt %.4f", ld_u32(0x81FE07A4), _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x * x + y * y))), flt(v + 8), c->r[14], flt(0x81FE07A0 + 0x168)); }
HOOK(81187EA0) { u32 a = c->r[0]; if (!en_on(a) || en_n > 12000) return; en_n++; lg("[enemy] step %u root motion: s0 %.4f s1 %.4f r1 %08x from %08x", ld_u32(0x81FE07A4), c->v.f[0], c->v.f[1], c->r[1], c->r[14]); }
HOOK(8118761C) { u32 a = c->r[0], v = c->r[2]; if (!en_on(a) || en_n > 12000) return; en_n++; float x = v && gmem_ok(v, 12) ? flt(v) : 0, y = v && gmem_ok(v, 12) ? flt(v + 4) : 0; lg("[enemy] step %u move: vector %.3f, s0 %.4f, r1 %08x r3 %08x from %08x", ld_u32(0x81FE07A4), _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x * x + y * y))), c->v.f[0], c->r[1], c->r[3], c->r[14]); }
HOOK(811870D0) { if (c->r[14] != 0x8118D27Bu || !en_on(c->r[7]) || en_n > 12000) return; en_n++; u32 a = c->r[7], an = ld_u32(a + 0x4EC); an = an && gmem_ok(an, 0x100) ? ld_u32(an + 0xE0) : 0; float rx = 0, rz = 0; if (an && gmem_ok(an, 0x50)) { rx = flt(an + 0x40); rz = flt(an + 0x48); }
    u32 r6 = c->r[6]; float w18 = gmem_ok(r6, 0x20) ? flt(r6 + 0x18) : -1; lg("[enemy] step %u speed: now %.3f, target %.3f; move type %x r4 %x, +740 %.3f +73C %.3f +5CC %.3f, [r6 %08x]+18 %.4f; anim root step %.4f m (x62.5 = %.3f)", ld_u32(0x81FE07A4), c->v.f[0], c->v.f[1], c->r[5], c->r[4], flt(a + 0x740), flt(a + 0x73C), flt(a + 0x5CC), r6, w18, _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(rx * rx + rz * rz))), 62.5f * _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(rx * rx + rz * rz)))); }
HOOK(811C44E0) { if (c->r[14] != 0x8118D11Du || !en_on(c->r[7]) || en_n > 12000) return; en_n++; lg("[enemy] step %u target from table: s0 %.4f s1 %.4f s2 %.4f r0 %08x r1 %08x r2 %08x", ld_u32(0x81FE07A4), c->v.f[0], c->v.f[1], c->v.f[2], c->r[0], c->r[1], c->r[2]); }
HOOK(8118CDB4) { u32 a = c->r[1]; if (!en_on(a) || en_n > 12000) return; static u32 last_m, last_a; u32 m = c->r[0]; if (m == last_m && a == last_a) return; en_n++;
    u32 s = c->r[3]; lg("[enemy] step %u motion %x -> %x from %08x (r2 %08x, state %08x: %08x %08x %08x %08x %08x %08x %08x %08x)", ld_u32(0x81FE07A4), last_m, m, c->r[14], c->r[2], s,
       gmem_ok(s, 0x20) ? ld_u32(s) : 0, gmem_ok(s, 0x20) ? ld_u32(s + 4) : 0, gmem_ok(s, 0x20) ? ld_u32(s + 8) : 0, gmem_ok(s, 0x20) ? ld_u32(s + 12) : 0, gmem_ok(s, 0x20) ? ld_u32(s + 16) : 0, gmem_ok(s, 0x20) ? ld_u32(s + 20) : 0, gmem_ok(s, 0x20) ? ld_u32(s + 24) : 0, gmem_ok(s, 0x20) ? ld_u32(s + 28) : 0);
    last_m = m; last_a = a; }
HOOK(8104B06A) { u32 a = c->r[0], d = c->r[1]; if (!en_on(a) || en_n > 12000 || !gmem_ok(d, 8)) return; en_n++; u32 up[4] = { 0 }; int k = 0; u32 sp = c->r[13];
    for (u32 p = sp; p < sp + 0x300 && k < 4; p += 4) { if (!gmem_ok(p, 4)) break; u32 w = ld_u32(p); if ((w & 1) && w >= 0x81000000u && w < 0x81800000u) up[k++] = w; }
    lg("[enemy] step %u play motion %x (r2 %x r3 %x s0 %.3f s1 %.3f) from %08x <- %08x <- %08x <- %08x <- %08x", ld_u32(0x81FE07A4), ld_u32(d + 4), c->r[2], c->r[3], c->v.f[0], c->v.f[1], c->r[14], up[0], up[1], up[2], up[3]); }
HOOK(8118E62A) { if (c->r[14] != 0x8118EA49u) return; u32 a = c->r[0], s = c->r[4]; if (!en_on(a) || en_n > 12000) return; en_n++;
    CPU k = *c; c->r[0] = a; guest_call(c, 0x8118707Bu); float d = c->v.f[0]; *c = k;
    lg("[enemy] step %u check: distance %.4f (moving flag %u) state +2C %u +30 %u +34 %u, dt %.4f", ld_u32(0x81FE07A4), d, ld_u32(s + 8), ld_u32(s + 0x2C), ld_u32(s + 0x30), ld_u32(s + 0x34), flt(0x81FE07A0 + 0x168)); }
static u32 g_en_brain, g_en_actor;
HOOK(8118E8FE) { u32 a = c->r[1], q = c->r[2]; if (!en_on(a) || en_n > 12000 || !gmem_ok(q, 0x20)) return; g_en_brain = ld_u32(a + 0x5E8); g_en_actor = a; static u32 k; if (k++ & 3) return; en_n++;
    lg("[enemy] step %u request at %08x: move %.3f %.3f %.3f, weight %.4f, flags %08x %08x, from %08x", ld_u32(0x81FE07A4), q, flt(q + 8), flt(q + 12), flt(q + 16), flt(q + 0x18), ld_u32(q), ld_u32(q + 4), c->r[14]); }
HOOK(81185FE6) { u32 ct = c->r[0]; if (!gmem_ok(ct + 0x2AF0, 0x200)) return; u32 a = ld_u32(ct + 0x774); if (!en_on(a) || en_n > 12000) return; static u32 k; if (k++ & 3) return; en_n++;
    u32 s = ld_u32(ct + 0x324); if (!gmem_ok(s, 0x30)) return; u32 t = ld_u32(ct + 0x2AF0); u32 i = ld_u32(s + 8);
    lg("[enemy] step %u stick: state %d type %d index %d, table %.3f %.3f (%08x), stored %.3f %.3f, push %.3f, dir %.3f %.3f %.3f; 2C40 %x 2C44 %x 2C00 %.3f %.3f %.3f",
       ld_u32(0x81FE07A4), (int)ld_u32(s), (int)ld_u32(s + 4), (int)i, gmem_ok(t + i * 8, 8) ? flt(t + i * 8) : -9, gmem_ok(t + i * 8, 8) ? flt(t + i * 8 + 4) : -9, t, flt(s + 0x10), flt(s + 0x14), flt(s + 0x18), flt(s + 0x20), flt(s + 0x24), flt(s + 0x28),
       ld_u32(ct + 0x2C40), ld_u32(ct + 0x2C44), flt(ct + 0x2C48), flt(ct + 0x2C4C), flt(ct + 0x2C50)); }
HOOK(811B133A) { if (!g_en_brain || c->r[0] != g_en_brain || en_n > 12000) return; u32 v = c->r[2], o = c->r[4], e = c->r[6]; en_n++;
    float x = gmem_ok(v, 12) ? flt(v) : 0, y = gmem_ok(v, 12) ? flt(v + 4) : 0, z = gmem_ok(v, 12) ? flt(v + 8) : 0;
    lg("[enemy] step %u stick %u set: %.3f %.3f %.3f (length %.3f); action %08x time %u ms, event start %u for %u ms, %u events, step ms %u, from %08x", ld_u32(0x81FE07A4), c->r[1], x, y, z, _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x * x + y * y + z * z))),
       o, gmem_ok(o, 8) ? ld_u32(o + 4) : 0, gmem_ok(e, 0x20) ? ld_u32(e + 0x18) : 0, gmem_ok(e, 0x20) ? ld_u32(e + 0x1C) : 0, gmem_ok(o, 0x120) ? ld_u32(o + 0x110) : 0, ld_u32(0x81FE07A0 + 0x164), c->r[14]); }
/* fps60.txt: the AI's path steering (0x811C3640, agent = brain +0x348) sets its wanted speed to the character's real speed plus force / mass x step time (mass +0x80,
   cap +0x90); the stick it gives the character is that speed / the walk speed (0x811C4ED2). The character only partly follows the stick, so the speed it settles at grows
   with the step time: at 60 steps the large enemy (the one after the hall) never got past "start walking" and crawled. The added speed is scaled to what one 30-a-second
   step adds (mass x step x 30 for this call, put back at 0x811C38A9). noaifix.txt = off (read every second). */
static u32 g_ai_s, g_ai_m;
HOOK(811C3640) { u32 s = c->r[0]; float dt = c->v.f[1];
    static int on = -1; static u64 ont; if (on < 0 || now_us() - ont > 1000000) { ont = now_us(); int n = !have("noaifix.txt"); if (on >= 0 && n != on) lg("[aisteer] 60 fps steering fix %s (noaifix.txt, read every second)", n ? "on" : "off"); on = n; }
    if (on && dt > 0.001f && dt < 0.03f && gmem_ok(s, 0x100)) { float m = flt(s + 0x80); if (m > 0) { g_ai_s = s; g_ai_m = ld_u32(s + 0x80); float nm = m * dt * 30.0f; u32 b; memcpy(&b, &nm, 4); st_u32(s + 0x80, b); } }
    if (!g_en_actor || en_n > 12000 || !gmem_ok(g_en_actor + 0x5E8, 4)) return; { u32 b = ld_u32(g_en_actor + 0x5E8); if (!gmem_ok(b + 0x348, 4) || s != ld_u32(b + 0x348)) return; } static u32 k; if (k++ & 1) return; en_n++;
    lg("[enemy] step %u steer: speed %.3f, accel %.3f %.3f, mass %.3f (was %.3f), cap %.3f, push %.3f, dt %.4f", ld_u32(0x81FE07A4), flt(s + 0x88), flt(s + 0xB0), flt(s + 0xB4), flt(s + 0x80), g_ai_s == s ? flt2(g_ai_m) : flt(s + 0x80), flt(s + 0x90), flt(s + 0xF0), dt); }
HOOK(811C2B68) { if (g_ai_s && c->r[14] == 0x811C38A9u) { st_u32(g_ai_s + 0x80, g_ai_m); g_ai_s = 0; } }

/* Dec 23 (the user, online: no footsteps of the other player, his run looks slow): foleylog.txt logs every animation sound asked for (811DF19E: r0 = the character's sounds, r1 = number,
   name from 811DF574) and, twice a second, the speeds the online walk / run animation gets (810D006A from 81040552: how fast, and the walk-to-run share) with the step time. */
static int fol_on(void) { static int on = -1; if (on < 0) on = have("foleylog.txt"); return on; }
HOOK(811DF19E) { if (!fol_on()) return; static u32 n; if (n > 3000) return; u32 id = c->r[1]; if (!id || id == 18 || id >= 0xAE) return; n++; lg("[foley] sound %u for %08x from %x", id, c->r[0], c->r[14]); }
static void fol_ev(const char *w, u32 o, u32 id, u32 lr) { static u32 n; if (!fol_on() || n > 3000 || !gmem_ok(o + 0x270, 4)) return; n++; lg("[foley] %s %u, object %08x type %08x at %.1f %.1f %.1f, sounds %08x, from %x", w, id, o, ld_u32(o), flt(o + 0x310), flt(o + 0x314), flt(o + 0x318), ld_u32(o + 0x270), lr); }
HOOK(8114A23A) { fol_ev("object plays", c->r[0], c->r[1], c->r[14]); }
HOOK(8116DFDA) { if (fol_on() && gmem_ok(c->r[3], 4)) { static u32 n; u32 q = ld_u32(c->r[3]), e = ld_u32(q + 0x10); if (n++ < 3000 && gmem_ok(e, 16)) lg("[foley] event kind %u, flags %x, sound %u", c->r[1], ld_u32(e + 12), ld_u32(e + 4)); } }
HOOK(81040552) { if (fol_on()) { static u32 n; if (n++ < 40) lg("[mpwalk] event %u step %.4f", c->r[1], c->v.f[0]); } }
static float fol_dt;
HOOK(810D006A) { if (!fol_on() || c->r[14] < 0x81040552u || c->r[14] > 0x81040A80u) return; static u64 t; static u32 n, k; static float a, b; float v = c->v.f[0]; if (c->r[14] < 0x8104088Cu) a += v, k++; else b += v; u64 w = now_us(); if (w - t > 500000 && k) { t = w; if (n++ < 2000) lg("[mpwalk] speed %.3f, run share %.3f, step %.4f s, %u values", a / k, b / k, fol_dt, k); a = b = 0; k = 0; } }
static void who_log(CPU *c) { if (!fol_on()) return; static u32 o[16], n; static u64 t[16]; u32 i = 0, a = c->r[0]; while (i < n && o[i] != a) i++; if (i == 16) return; if (i == n) o[n++] = a; u64 w = now_us(); if (w - t[i] < 1000000) return; t[i] = w;
    lg("[who] object %08x type %08x at %.2f %.2f %.2f, flags %x", a, ld_u32(a), flt(a + 0x310), flt(a + 0x314), flt(a + 0x318), ld_u32(a + 0x334)); }
/* test aid nearby.txt (97 s after the start): puts this PC's player where the other player is (every copy of the position in the character and its physics body) */
static void near_put(CPU *c) { static int at = -2; if (at == -2) at = have("nearby.txt") ? 97000 : -1; if (at < 0) return; static u32 oth; static int done; u32 a = c->r[0], pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8);
    if (ld_u32(a) == 0x81812D4C && a != pl) oth = a; { extern volatile int nb_turn; static u32 k; if (a == pl && oth && gmem_ok(oth, 0x400) && now_us() > (u64)at * 1000 + 500000) { float dx = flt(oth + 0x310) - flt(pl + 0x310), dy = flt(oth + 0x314) - flt(pl + 0x314), fx = flt(pl + 0x2F0), fy = flt(pl + 0x2F4), cr = fx * dy - fy * dx, dt = fx * dx + fy * dy, l = dx * dx + dy * dy; int v = l < 0.01f ? 0 : cr > 0 ? -1 : 1; if (dt > 0) { float q = cr * cr / l; v *= q < 0.0009f ? 0 : q < 0.02f ? 12 : 60; } else v *= 120; nb_turn = v; if (k++ % 120 == 0) lg("[near] look: axes %.2f %.2f, %.2f %.2f, %.2f %.2f, to the other %.2f %.2f, turn %d", flt(pl + 0x2E0), flt(pl + 0x2E4), fx, fy, flt(pl + 0x300), flt(pl + 0x304), dx, dy, v); } }
    if (a != pl || !oth || !gmem_ok(oth, 0x400) || done > 3 || now_us() < (u64)at * 1000) return; done++;
    float o[3] = { flt(pl + 0x310), flt(pl + 0x314), flt(pl + 0x318) }, w[3] = { flt(oth + 0x310), flt(oth + 0x314), flt(oth + 0x318) + 0.05f }; u32 base[2] = { pl, ld_u32(pl + 0x1F0) }, n = 0;
    for (int b = 0; b < 2; b++) for (u32 k = 0; k < (b ? 0x400u : 0x1000u); k += 4) { u32 q = base[b] + k; if (!gmem_ok(q, 12)) break; float x = flt(q) - o[0], y = flt(q + 4) - o[1], z = flt(q + 8) - o[2]; if (x > -0.6f && x < 0.6f && y > -0.6f && y < 0.6f && z > -2.5f && z < 2.5f) { put(q, w[0] + x); put(q + 4, w[1] + y); put(q + 8, w[2] + z); n++; lg("[near] %s +%x", b ? "body" : "character", k); } }
    lg("[near] moved from %.2f %.2f %.2f to %.2f %.2f %.2f, %u places", o[0], o[1], o[2], w[0], w[1], w[2], n); }
/* where a sound comes from: foleylog.txt logs each request for a sound (81268AC6, 81269EF6, 81269C66) with the first return addresses on the guest stack */
static void snd_from(CPU *c, const char *w) { if (!fol_on()) return; static u32 n; if (n > 6000) return; n++; u32 u[6] = { 0 }; int k = 0; for (u32 p = c->r[13]; p < c->r[13] + 0x300 && k < 6; p += 4) { if (!gmem_ok(p, 4)) break; u32 x = ld_u32(p); if ((x & 1) && x >= 0x81000000u && x < 0x81700000u) u[k++] = x; }
    lg("[from] %s %08x %x %x, lr %x < %x %x %x %x %x %x", w, c->r[0], c->r[1], c->r[2], c->r[14], u[0], u[1], u[2], u[3], u[4], u[5]); }
HOOK(81269EF6) { snd_from(c, "new"); }
HOOK(81269598) { snd_from(c, "start"); }
/* animation actions (81195C18: r2 = the object, on the stack: kind, number, ., sound / template, object): 0 / 1 walk steps, 2 / 3 run steps, 13 sound, 22-25 step effects */
HOOK(81195C18) { if (!fol_on()) return; static struct { u32 o, k, w; u32 n; } m[256]; static u32 nm; u32 sp = c->r[13], k = ld_u32(sp), w = ld_u32(sp + 12), o = c->r[2], i = 0; while (i < nm && (m[i].o != o || m[i].k != k || m[i].w != w)) i++; if (i == nm) { if (nm == 256) return; m[i].o = o; m[i].k = k; m[i].w = w; nm++; }
    if (m[i].n++ < 6) lg("[act] kind %u, object %08x type %08x, arms %08x, number %u, name %08x, target %08x, step %.4f, lr %x", k, o, gmem_ok(o, 4) ? ld_u32(o) : 0, c->r[1], ld_u32(sp + 4), w, ld_u32(sp + 16), c->v.f[0], c->r[14]); }
/* an animation moves on (8125C2BC: r0 = the player of the animation: +0 rate, +8 time; r1 = its owner; s0 = step; r2, r3 = flags): twice a second how far it went */
HOOK(8125C2BC) { if (!fol_on() || now_us() < 90000000) return; static struct { u32 a; u64 t; float t0, went; u32 n; } m[64]; static u32 nm, tot; u32 a = c->r[0], i = 0; float nw = flt(a + 8); while (i < nm && m[i].a != a) i++; if (i == nm) { if (nm == 64) return; nm++; m[i].a = a; m[i].t = now_us(); m[i].t0 = nw; m[i].n = 0; m[i].went = 0; }
    if (nw >= m[i].t0) m[i].went += nw - m[i].t0; m[i].t0 = nw; m[i].n++; u64 w = now_us(); if (w - m[i].t < 500000 || tot > 3000) return; tot++; u32 q = ld_u32(a + ld_u32(a + 0x28) * 16 + 0x30), k = q && gmem_ok(q, 4) ? gcall(c, 0x810BFB3E, q, 0, 0, 0) : 0; if (k && !gmem_ok(k, 0x28)) k = 0;
    lg("[anim] %08x of %08x: clip %08x length %.2f, %u markers, time %.2f, rate %.3f, went %.2f in %.3f s, %u steps of %.4f, r2 %u, flags %x", a, c->r[1], q, k ? flt(k + 0x24) : 0.0f, k ? ld_u32(k + 0x18) : 0, nw, flt(a), m[i].went, (float)(w - m[i].t) / 1e6f, m[i].n, c->v.f[0], c->r[2], ld_u32(a + 0x20)); m[i].t = w; m[i].n = 0; m[i].went = 0; }
/* Footsteps of the other players (Dec 23, user: "we couldnt hear eachothers footsteps"). A player hears his own steps from markers in the running clip of his own arms (SoundEvent, kind 166); the clips the
   others' bodies run with have no markers at all in the game's files, at 30 as at 60 steps a second. So the step event of the own player is asked for at the other player (8126815A: manager,
   marker, object: the sound comes from him) twice in each round of his running clip while he moves faster than 2 m/s. Played from the frame hook, not from the physics jobs. nosteps.txt = off. */
static float sqrtf_(float v) { __asm__("sqrtss %0, %0" : "+x"(v)); return v; }
static struct { u32 o; u64 seen; float x, y, z, ph, sp; u64 t; } ost[16]; 
static void steps_note(CPU *c) { u32 o = c->r[0]; if (ld_u32(o) != 0x81812D4C) return; u32 f = 16; for (u32 i = 0; i < 16; i++) { if (ost[i].o == o) { ost[i].seen = now_us(); return; } if (f == 16 && (!ost[i].o || now_us() - ost[i].seen > 5000000)) f = i; } if (f < 16) { memset(&ost[f], 0, sizeof ost[f]); ost[f].seen = now_us(); ost[f].o = o; } }
HOOK(8126815A) { u32 e = c->r[1], o = c->r[2]; if (!e || !gmem_ok(e, 12) || ld_u32(e + 4) != 0xA6) return; u32 q = ld_u32(e + 8); if (!q || !gmem_ok(q, 4)) return; u32 h = ld_u32(q), pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8);
    if (fol_on()) { static u32 seen[64], n; u32 i = 0; while (i < n && seen[i] != h) i++; if (i == n && n < 64) { seen[n++] = h; char nm[48]; u32 k = 0; for (; k < 47 && gmem_ok(h + k, 1) && ld_u8(h + k); k++) nm[k] = (char)ld_u8(h + k); nm[k] = 0; lg("[steps] sound event %08x \"%s\", object %08x type %08x%s, set %08x", h, nm, o, ld_u32(o), o == pl ? " (own player)" : "", ld_u32(o + 0x270)); } } }
void steps_frame(CPU *c) {
    static int off = -1; if (off < 0) off = have("nosteps.txt"); extern volatile int in_mp; if (off || !in_mp) return; u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8); u64 now = now_us(); if (!pl) return;
    for (u32 i = 0; i < 16; i++) { u32 o = ost[i].o; if (!o || o == pl || now - ost[i].seen > 300000 || !gmem_ok(o, 0x500) || ld_u32(o) != 0x81812D4C) continue;
        float x = flt(o + 0x310), y = flt(o + 0x314), z = flt(o + 0x318); if (!ost[i].t || now - ost[i].t > 300000) { ost[i].x = x; ost[i].y = y; ost[i].z = z; ost[i].t = now; ost[i].sp = 0; continue; }
        if (now - ost[i].t >= 50000) { float dt = (float)(now - ost[i].t) / 1e6f, dx = x - ost[i].x, dy = y - ost[i].y, dz = (z - ost[i].z) / dt, v2 = (dx * dx + dy * dy) / (dt * dt); ost[i].sp = dz > 3.0f || dz < -3.0f || v2 > 400 ? 0 : v2; ost[i].x = x; ost[i].y = y; ost[i].z = z; ost[i].t = now; }
        u32 an = gcall(c, 0x81151D1A, o, 0, 0, 0); if (!an || !gmem_ok(an + 0x1F4, 0x40)) continue; u32 a = an + 0x1F4, q = ld_u32(a + (ld_u32(a + 0x28) & 7) * 16 + 0x30), k = q && gmem_ok(q, 4) ? gcall(c, 0x810BFB3E, q, 0, 0, 0) : 0; if (!k || !gmem_ok(k, 0x28)) continue;
        float len = flt(k + 0x24), ph = len > 1 ? flt(a + 8) / len : 0, was = ost[i].ph; ost[i].ph = ph; if (len <= 1 || ost[i].sp < 4.0f) continue; if (!((was < 0.5f && ph >= 0.5f) || ph < was - 0.25f)) continue;
        u32 mg = gcall(c, 0x811DF288, 0, 0, 0, 0); if (!mg || !gmem_ok(mg, 4)) continue; u32 sp = c->r[13], e = (sp - 0x40) & ~15u; c->r[13] = e; st_u32(e, 0); st_u32(e + 4, 0xA6); st_u32(e + 8, e + 16); st_u32(e + 16, e + 20); int fast = ost[i].sp > 25.0f; memcpy(G(e + 20), fast ? "Step_Run" : "Step_Walk", fast ? 9 : 10); u32 r = gcall(c, ld_u32(ld_u32(mg) + 0xD4), mg, e, o, 0); c->r[13] = sp;
        { static u32 n; if (n++ < (fol_on() ? 400u : 12u)) { float ex = flt(pl + 0x310) - x, ey = flt(pl + 0x314) - y; lg("[steps] other player %08x: %s at %.1f %.1f %.1f, distance %.1f m, speed %.1f m/s, clip %08x phase %.2f, played %u", o, fast ? "run" : "walk", x, y, z, sqrtf_(ex * ex + ey * ey), sqrtf_(ost[i].sp), q, ph, r); } } }
}
/* Mission finished (timer.c): 0x8103B69C sends event 8 only when it accepts the end. The last mission: 0x8107CEA8's rule finds no next record. */
HOOK(8111E79A) {
    extern volatile u32 tm_ended; if (c->r[1] != 8 || (c->r[14] & ~1u) != 0x8103B7C0) return; u32 t = ld_u32(0x818612B8), m = ld_u32(0x81F36A84), nx = t && m + 1 < ld_u32(t + 4) ? ld_u32(t + 8 + 4 * (m + 1)) : 0;
    u32 last = !nx || *(u8 *)G(nx + 0xAC); tm_ended = (tm_ended + 1 & 0xFFFF) | last << 16 | m << 17;
}
HOOK(81165966) { void tm_event(u32); tm_event(c->r[0]); }
/* startat.txt MCC (test): the next level loaded from the menus is mission M (0 = first) at checkpoint CC. */
HOOK(8103B974) { extern u32 number(const char *); static int once; if (once || !have("startat.txt")) return; once = 1; u32 v = number("startat.txt"); gcall(c, 0x811A394A, 0x81F365E8, v / 100, 0, 0); st_u32(0x81F36A88, v % 100); lg("[startat] mission %u checkpoint %u", v / 100, v % 100); }
/* Cutscenes: 0x811A15CC(manager 0x81F26188, name, actor) starts one. Its button prompt is run by 0x81075460 (r2 = who, stack: command 0x9E opens it, 0x9F closes it, 0xA0 branches on the answer). */
HOOK(811A15CC) { void tm_cut(u32); tm_cut(c->r[1]); }
HOOK(81075460) { void tm_prompt(u32, u32); tm_prompt(ld_u32(c->r[13]), ld_u32(c->r[13] + 4)); }
/* playcut.txt N (test): cutscene LV060_CSN, 3 s after a level is there. */
static void play_cut(CPU *c) {
    static int on = -1; static u64 t0; if (on < 0) { extern u32 number(const char *); on = have("playcut.txt") ? (int)number("playcut.txt") : 0; } if (on <= 0) return; u32 g = ld_u32(0x81878310);
    if (!g || !ld_u32(g + 0x18) || ld_u32(0x818C0550) == 2) { t0 = 0; return; } if (!t0) t0 = now_us(); if (now_us() - t0 < 3000000) return; u32 a = gmem(4096, 4096, 0); if (!a) return; char *n = G(a); memcpy(n, "LV060_CS000", 12); n[8] = '0' + on / 100; n[9] = '0' + on / 10 % 10; n[10] = '0' + on % 10; on = 0;
    lg("[playcut] %s", n); gcall(c, 0x81039D60, a, 0, 1, 0);
}
/* Dec 26 (user, speedrun, Bayonne: "i skipped an e prompt with a glitch then ran into another then it took me back to the original one"; "i was supposed to pick up the soldier but i went back to the
   switch"): a tap on the world hand is one event (kind 0xCA, id 0x7A or 0xE8) for every script that waits for one. cBodyCarryScript (0x810BBB68) asks for less than 4 m, cWaypointScript (0x810B53FA) asks for
   nothing: a switch skipped 78 m back answered the tap on the soldier too. Now a waypoint more than 8 m away leaves the tap to a nearer script that waits (a carry only within its 4 m). Alone it answers as before.
   oldprompts.txt = the game's way. */
#define PT_WAY 0x8181B7ECu
#define PT_CARRY 0x81821D18u
static float pt_dist(CPU *c, u32 s) {
    u32 pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8), o = ld_u32(s + 0x24); if (!pl || !o) return 1e9f; o = gcall(c, 0x81146B88, o, 0, 0, 0); if (!o || !gmem_ok(o, 0x320) || !gmem_ok(pl, 0x320)) return 1e9f;
    float d = 0; for (u32 i = 0; i < 12; i += 4) { float e = flt(o + 0x310 + i) - flt(pl + 0x310 + i); d += e * e; } { __m128 q = _mm_sqrt_ss(_mm_set_ss(d)); return _mm_cvtss_f32(q); }
}
static struct { u32 ev; u64 t; u32 s; float d; } pt_carry;      /* a carry that has just answered: it may have left the list already */
static int pt_tap(u32 e) { if (!e || ld_u32(e + 4) != 0xCA) return 0; u32 id = ld_u32(e + 8); return id == 0x7A || id == 0xE8; }
HOOK(810BBB68) { u32 e = ld_u32(c->r[1]); if (!pt_tap(e)) return; float d = pt_dist(c, c->r[0]); static u32 n; if (n++ < 60) lg("[tap] carry %x: %d cm away", c->r[0], (int)(d < 1e5f ? d * 100 : -1)); if (d < 4) { pt_carry.ev = e; pt_carry.t = now_us(); pt_carry.s = c->r[0]; pt_carry.d = d; } }
HOOK(810B53FA) {
    u32 e = ld_u32(c->r[1]), me = c->r[0], disp = ld_u32(0x818612FC); if (!pt_tap(e) || !disp) return; static int off = -1; if (off < 0) off = have("oldprompts.txt");
    float d = pt_dist(c, me), best = 1e9f; u32 who = 0; if (pt_carry.ev == e && now_us() - pt_carry.t < 50000) best = pt_carry.d, who = pt_carry.s;
    static u32 key; if (!key) key = gmem(4096, 4096, 0); if (!key) return; st_u32(key, 0xCA); u32 r = gcall(c, 0x81163CC8, disp + 4, key, 0, 0), k = r ? ld_u32(r + 8) : 0;
    for (int i = 0; k && i < 5000 /* over 64 on Bayonne */ && gmem_ok(k, 12); i++, k = ld_u32(k)) { u32 s = ld_u32(k + 4); if (!s || s == me || !gmem_ok(s, 0x28)) continue; u32 v = ld_u32(s); if (v != PT_WAY && v != PT_CARRY) continue; float q = pt_dist(c, s); if (v == PT_CARRY && q >= 4) continue; if (q < best) best = q, who = s; }
    int no = !off && who && d > 8 && d < 1e8f && best < d; static u32 n; if (n++ < 60) lg("[tap] waypoint %x: %d cm away, nearest other %x: %d cm%s", me, (int)(d < 1e5f ? d * 100 : -1), who, (int)(best < 1e5f ? best * 100 : -1), no ? ": left to it" : "");
    if (no) { st_u32(key + 16, key + 32); st_u32(key + 32, 0); st_u32(key + 36, 0); c->r[1] = key + 16; }
}
/* taptest.txt (test, Bayonne): 5 s into the level the switch and the first soldier both wait, the player stands at the soldier, one tap is sent. */
static u32 pt_find(CPU *c, u32 vt, float x, float y) {
    for (u32 b = 0x82100000u; b < 0xA0000000u; b += 4096) { if (!gmem_ok(b, 4096)) continue; for (u32 a = b; a < b + 4096; a += 4) if (ld_u32(a) == vt && gmem_ok(a, 0x40)) { u32 h = ld_u32(a + 0x24), o = h ? gcall(c, 0x81146B88, h, 0, 0, 0) : 0; { int ok = o && gmem_ok(o, 0x320); lg("[taptest] script %x at %x: handle %x object %x at %d %d %d", vt, a, h, o, ok ? (int)flt(o + 0x310) : 0, ok ? (int)flt(o + 0x314) : 0, ok ? (int)flt(o + 0x318) : 0); if (!ok) continue; }
        float dx = flt(o + 0x310) - x, dy = flt(o + 0x314) - y; if (dx * dx + dy * dy < 4) return a; } } return 0;
}
static void tap_test(CPU *c) {
    static int on = -1; static u64 t0; if (on < 0) on = have("taptest.txt"); if (!on) return; u32 g = ld_u32(0x81878310); if (!g || !ld_u32(g + 0x18) || ld_u32(0x818C0550) == 2) { t0 = 0; return; } if (!t0) t0 = now_us(); if (now_us() - t0 < 5000000) return; on = 0;
    u32 w = pt_find(c, PT_WAY, 68.5f, 245.5f), b = pt_find(c, PT_CARRY, -8.5f, 261.5f), pl = ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8), k = gmem(4096, 4096, 0); lg("[taptest] switch %x, soldier %x, player %x", w, b, pl); if (!w || !b || !pl || !k) return;
    u32 o = gcall(c, 0x81146B88, ld_u32(b + 0x24), 0, 0, 0); for (u32 i = 0; i < 12; i += 4) st_u32(pl + 0x310 + i, ld_u32(o + 0x310 + i)); st_u32(k, 0xCA); gcall(c, 0x8116449E, w, k, 0, 0); gcall(c, 0x8116449E, b, k, 0, 0);
    st_u32(k + 16, 0x8182E500u); st_u32(k + 20, 0xCA); st_u32(k + 24, 0x7A); gcall(c, 0x81165966, k + 16, 0, 0, 0); lg("[taptest] tap sent");
}
/* Dec 27 (the friend's 50 Hz screen: walking shook): the physics cuts each game step into slices of 1/60 s (world settings r1 +0x14) and keeps a small rest (world r0 +0x10) for a later step. A step of 20 ms
   moved the player 75, 100, 75, 100 mm. At 60 in play a step (time at 81FE0908) of 17 to 26 ms, with the rest, is now one slice. 16 ms (60 Hz) and 33 ms (30 pictures) are cut as before. oldslices.txt = off. */
HOOK(81106E6C) {
    static int off = -1; if (off < 0) off = have("oldslices.txt"); extern volatile int g_on60; u32 w = c->r[0], s = c->r[1], i = (s - 0x8196BB10u) / 0x120; if (off || i > 1) return;      /* two worlds: +10 = 0 the player's (a short rest under 4 ms waits), 1 = whole slices only */
    static u32 own[2], mine[2]; u32 now = ld_u32(s + 0x14); if (now != mine[i]) { float f = flt(s + 0x14); if (f < 0.0166f || f > 0.0168f) return; own[i] = mine[i] = now; }
    float t = flt(0x81FE0908u) + flt(w + 0x10); u32 v = own[i]; if (g_on60 && t > 0.0168f && t < 0.026f) { union { float f; u32 u; } q = { t * 0.9999f }; v = q.u; } mine[i] = v; if (v != now) st_u32(s + 0x14, v);
    static u32 n, k; static u64 l; if (v != own[i]) n++; if (now_us() - l > 10000000) { l = now_us(); if (n && k < 100) k++, lg("[slices] %u physics steps in one piece (the last of %u us)", n, (u32)(t * 1e6f)); n = 0; }
}
/* Dec 27 (crash in an online match): 0x810C039E copies an animation's state (r1) into the one it blends from (r0): +10 the bones' data, +14 how many words. That number was 0xC08051D1 = -4.01, a height, so
   the copy ran 1.9 MB over the game's memory. Who wrote it is NOT known. Now a number that cannot be is logged with its surroundings ("[animguard]") and replaced by the source's (both have the same skeleton). */
HOOK(810C039E) {
    u32 d = c->r[0], s = c->r[1], n = ld_u32(d + 0x14), m = ld_u32(s + 0x14); static int log = -1; if (log < 0) log = have("animlog.txt"); static u32 k; if (log && in_mp && k < 400) { k++; lg("[animlog] into %x (data %x, %x words) from %x (data %x, %x words), player %x", d, ld_u32(d + 0x10), n, s, ld_u32(s + 0x10), m, ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8)); }
    if (n <= 4096 && m <= 4096) return; static u32 bad; if (bad++ < 20) { lg("[animguard] into %x: %x words, from %x: %x words, called from %08x, player %x", d, n, s, m, c->r[14], ld_u32(0x81F365E8 + 0x3C + 0x88 * ld_u32(0x81F365E8 + 0x48C) + 8));
        for (u32 q = 0; q < 2; q++) for (u32 a = (q ? s : d) - 0x40; a < (q ? s : d) + 0xA0; a += 32) if (gmem_ok(a, 32)) lg("[animguard] %08x: %08x %08x %08x %08x %08x %08x %08x %08x", a, ld_u32(a), ld_u32(a + 4), ld_u32(a + 8), ld_u32(a + 12), ld_u32(a + 16), ld_u32(a + 20), ld_u32(a + 24), ld_u32(a + 28));
        for (u32 i = 0; i < 16; i++) if (ost[i].o) lg("[animguard] character %x at %.3f %.3f %.3f", ost[i].o, ost[i].x, ost[i].y, ost[i].z); }
    st_u32(d + 0x14, m <= 4096 ? (n > 4096 ? m : n) : 0);
}
/* Dec 29 (user: "the weapon wheel in multiplayer didnt work right for mouse and keyboard like in singleplayer"): 8103529A opens the wheel ("weaponWheelRevealIn"), 81035384 closes it ("weaponWheelRevealOut").
   Online the match goes on behind the wheel, so in_playing () cannot tell that it is open; input.c asks this. 81011448 = what the wheel's film tells the HUD: "exit", or a slot's key as one is touched. */
volatile int in_wheel_film;
HOOK(8103529A) { (void)c; in_wheel_film = 1; static u32 n; if (n++ < 60) lg("[wheel] opens"); }
HOOK(81035384) { (void)c; static u32 n; if (in_wheel_film && n++ < 60) lg("[wheel] closes"); in_wheel_film = 0; }
HOOK(81011448) { u32 a = c->r[1], w = c->r[0] + 0xA08E4 + 0x668; static u32 n; if (a && n++ < 80) lg("[wheel] the film says \"%s\", choice %x", STR(a), gmem_ok(w, 4) ? ld_u32(w) : 0); }
