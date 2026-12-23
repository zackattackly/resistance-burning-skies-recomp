/* The Button Layout page (part of render.c; Dec 23, the user: "a button layout inside the keybinding page but a page to the right"): the controller's side of the key binding page.
   Right from the keys (arrow at the edge, RB / R1, or a click on "Controller") comes here, Left / LB / L1 goes back. 22 actions in two columns, one button each (input.c in_pad), and
   the controller's own sensitivity sliders (hooks.c in_psens). The controller works both sides: d-pad or left stick, A = choose, B = back, X = clear, View / Share = defaults. */
extern int in_psens[3]; void in_psens_load(void), in_psens_save(void);
enum { PP_ROWS = 11, PP_ACT = 22, PP_N = 25, PP_T0 = 560, PP_T1 = 710, PP_TW = 140, PP_Y = 74, PP_H = 28, PP_C0 = 45, PP_C1 = 495, PP_B = 215, PP_BW = 210, PP_SY = 396, PP_SX = 300, PP_SW = 450 };
static const u8 pp_a[PP_ACT] = { B_FIRE, B_ZOOM, B_FIRE2, B_JUMP, B_CROUCH, B_RELOAD, B_USE, B_WEAPON, B_SPRINT, B_AXE, B_GREN, B_HEDGE, B_DET, B_TOUCH, B_UP, B_LLEFT, B_LRIGHT, B_DRONEL, B_DRONER, B_PAUSE, B_TAB, B_AXESW };
static const char *const pp_sn[3] = { "Look Sensitivity", "ADS Sensitivity", "Scope Sensitivity" };
static int pp_on, pp_wait, pp_sel, pp_drag = -1, pp_dirty; static u32 pp_hit;      /* pp_hit: buttons that went down this frame */
static void pp_keys(int *ev, int open, int waiting) {      /* the controller's buttons as the page's keys */
    static u32 was; static u64 rep; PAD_ST st; in_pad_sticks(&st); u32 b = in_pad_now(), dir = 0; if (!(b & 15)) { if (st.y > 16000) dir = 1; else if (st.y < -16000) dir = 2; else if (st.x < -16000) dir = 4; else if (st.x > 16000) dir = 8; }
    static u32 wdir; u32 all = (b & 15) | dir, hd = all & ~wdir; u64 n = now_us(); if (hd) rep = n + 400000; else if (all && n > rep) hd = all, rep = n + 70000; wdir = all; pp_hit = b & ~was; was = b; if (!open || waiting) return;
    if (hd & 1) ev[0x26] = 1; if (hd & 2) ev[0x28] = 1; if (hd & 4) ev[0x25] = 1; if (hd & 8) ev[0x27] = 1;
    if (pp_hit & 0x1000) ev[0x0D] = 1; if (pp_hit & 0x2000) ev[0x08] = 1; if (pp_hit & 0x4000) ev[0x2E] = 1; if (pp_hit & 0x20) ev[0x74] = 1; if (pp_hit & 0x10) ev[0x1B] = 1; if (pp_hit & 0x100) ev[0x21] = 1; if (pp_hit & 0x200) ev[0x22] = 1;
}
static void pp_test(int open, int *ev) { static int on = -1; if (on < 0) on = exists("bindstest.txt") ? (int)number("bindspage.txt") : 0; if (on && open && frame == (u32)on) ev[0x22] = 1; }      /* test aid: the frame at which the page turns */
static int pp_tabs(const int *ev, s32 gx, s32 gy, int edge, int waiting) {      /* turning the page: 1 = done */
    if (waiting) return 0; int to = -1; if (ev[1] && gy >= 28 && gy < 56) { if (gx >= PP_T0 && gx < PP_T0 + PP_TW) to = 0; if (gx >= PP_T1 && gx < PP_T1 + PP_TW) to = 1; }
    if (ev[0x21]) to = 0; if (ev[0x22]) to = 1; if (!pp_on && ev[0x27] && edge) to = 1; if (pp_on && ev[0x25] && pp_sel < PP_ROWS) to = 0; if (to < 0 || to == pp_on) return 0; pp_on = to; pp_drag = -1; return 1;
}
static void pp_input(const int *ev, s32 gx, s32 gy) {
    int hr = -1; for (int c = 0; c < 2; c++) { s32 x = (c ? PP_C1 : PP_C0) + PP_B; if (gx >= x && gx < x + PP_BW && gy >= PP_Y && gy < PP_Y + PP_ROWS * PP_H && (gy - PP_Y) % PP_H < 26) hr = c * PP_ROWS + (gy - PP_Y) / PP_H; }
    int hs = gy >= PP_SY && gy < PP_SY + 3 * PP_H && gx >= PP_SX - 10 && gx < PP_SX + PP_SW + 10 ? (gy - PP_SY) / PP_H : -1;
    if (pp_wait) {
        if (ev[0x1B] || (ev[1] && hr != pp_sel)) { pp_wait = 0; return; } u32 a = pp_a[pp_sel]; if (ev[0x2E]) { in_pad[a] = 0; pp_wait = 0; in_pad_save(); return; }
        u32 h = pp_hit; if (!h) return; h &= ~h + 1; for (u32 i = 0; i < PP_ACT; i++) { u32 o = pp_a[i]; if (o != a && in_pad[o] == h && in_pad_def[o] != in_pad_def[a]) in_pad[o] = 0; }      /* actions that share a button from the start may share any */
        in_pad[a] = (u16)h; pp_wait = 0; char n[24]; in_padname(h, n); lg("controller: %s = %s", in_bind_name[a], n); in_pad_save(); return;
    }
    if (hr >= 0 || hs >= 0) { static s32 lx, ly; if (gx != lx || gy != ly) pp_sel = hr >= 0 ? hr : PP_ACT + hs; lx = gx; ly = gy; }
    if (ev[0x26]) { if (pp_sel > PP_ACT) pp_sel--; else if (pp_sel == PP_ACT) pp_sel = PP_ROWS - 1; else if (pp_sel % PP_ROWS) pp_sel--; }
    if (ev[0x28]) { if (pp_sel >= PP_ACT) { if (pp_sel < PP_N - 1) pp_sel++; } else if (pp_sel % PP_ROWS == PP_ROWS - 1) pp_sel = PP_ACT; else pp_sel++; }
    if (pp_sel < PP_ACT) { if (ev[0x27] && pp_sel < PP_ROWS) pp_sel += PP_ROWS; else if (ev[0x25] && pp_sel >= PP_ROWS) pp_sel -= PP_ROWS; }
    else { int *v = &in_psens[pp_sel - PP_ACT], o = *v; if (ev[0x25]) *v -= 5; if (ev[0x27]) *v += 5; if (*v < 0) *v = 0; if (*v > 100) *v = 100; if (*v != o) in_psens_save(); }
    if (pp_sel < PP_ACT && (ev[0x0D] || (ev[1] && hr >= 0))) { if (ev[1] && hr >= 0) pp_sel = hr; pp_wait = 1; return; } if (ev[0x2E] && pp_sel < PP_ACT) { in_pad[pp_a[pp_sel]] = 0; in_pad_save(); }
    if (ev[1] && hs >= 0) pp_drag = hs; if (!r_keys[1]) { if (pp_drag >= 0 && pp_dirty) in_psens_save(); pp_drag = -1; pp_dirty = 0; }
    if (pp_drag >= 0) { s32 v = (gx - PP_SX) * 100 / PP_SW; v = v < 0 ? 0 : v > 100 ? 100 : v; if (v != in_psens[pp_drag]) in_psens[pp_drag] = v, pp_dirty = 1; }
    if (ev[0x74]) { memcpy(in_pad, in_pad_def, sizeof in_pad); for (int i = 0; i < 3; i++) in_psens[i] = 50; in_pad_save(); in_psens_save(); lg("controller buttons and sensitivities back to the defaults"); }
}
static void pp_draw(u32 *pix, s32 pw, s32 ph, float k) {
    enum { CREAM = 0xE8D8AE, DIM = 0xBBA77E, DARK = 0x4A1610 };
    for (int i = 0; i < PP_ACT; i++) { int c = i >= PP_ROWS, on = i == pp_sel, w = on && pp_wait; float cx = (c ? PP_C1 : PP_C0) * k, y = (PP_Y + i % PP_ROWS * PP_H) * k, x0 = cx + PP_B * k, x1 = x0 + PP_BW * k, em = 17 * k; const char *nm = in_bind_name[pp_a[i]]; float nw = gf_width(GF_TYPE, em, nm); if (nw > 205 * k) em *= 205 * k / nw;
        gf_text(pix, pw, ph, GF_TYPE, em, cx, (s32)(y + 13 * k - em * 0.62f), CREAM, nm); rrect(pix, pw, ph, x0, y, x1, y + 25 * k, 5 * k, (on ? 2.2f : 1.4f) * k, CREAM, w ? 1.0f : on ? 0.22f : 0);
        char n[24]; if (w) scopy(n, "Press a button", 20); else in_padname(in_pad[pp_a[i]], n); float ke = 12.5f * k, kw = gf_width(GF_DIN, ke, n); gf_text(pix, pw, ph, GF_DIN, ke, (x0 + x1 - kw) / 2, (s32)(y + 12.5f * k - ke * 0.6f), w ? DARK : on ? 0xFFF4D8 : CREAM, n); }
    for (int i = 0; i < 3; i++) { int on = pp_sel == PP_ACT + i, v = in_psens[i]; float y = (PP_SY + i * PP_H) * k, cy = y + 12.5f * k, em = 17 * k, x0 = PP_SX * k, x1 = (PP_SX + PP_SW) * k, xv = x0 + (x1 - x0) * v / 100.0f, r = (on ? 8.5f : 7) * k;
        gf_text(pix, pw, ph, GF_TYPE, em, PP_C0 * k, (s32)(cy - em * 0.6f), on ? 0xFFF4D8 : CREAM, pp_sn[i]); rrect(pix, pw, ph, x0, cy - 3 * k, x1, cy + 3 * k, 3 * k, k, DIM, 0.35f); if (xv > x0 + 1) rrect(pix, pw, ph, x0, cy - 3 * k, xv, cy + 3 * k, 3 * k, k, CREAM, 1.0f);
        rrect(pix, pw, ph, xv - r, cy - r, xv + r, cy + r, r, 1.4f * k, CREAM, 1.0f); char t[8]; int n = 0; if (v > 99) t[n++] = '1'; if (v > 9) t[n++] = (char)('0' + v / 10 % 10); t[n++] = (char)('0' + v % 10); t[n] = 0; gf_text(pix, pw, ph, GF_DIN, 13.5f * k, (PP_SX + PP_SW + 22) * k, (s32)(cy - 8 * k), on ? 0xFFF4D8 : CREAM, t); }
    char h[200]; if (!in_pad_on()) scopy(h, "No controller is connected.   Click a box and press a button.   Delete clears it.   F5 puts back the defaults.   Esc goes back.", 200);
    else scopy(h, in_pad_ps() ? "Cross: choose, then press the new button.   Square clears it.   Share puts back the defaults.   Circle goes back.   L1: the keys." : "A: choose, then press the new button.   X clears it.   View puts back the defaults.   B goes back.   LB: the keys.", 200);
    float he = 11 * k, hw = gf_width(GF_DIN, he, h); if (hw > 920 * k) { he *= 920 * k / hw; hw = gf_width(GF_DIN, he, h); } gf_text(pix, pw, ph, GF_DIN, he, (960 * k - hw) / 2, (s32)(498 * k), DIM, h);
}
