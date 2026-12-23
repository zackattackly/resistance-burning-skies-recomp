/* The gamertag page (part of render.c, the user, Dec 22): comes up when a player without a gamertag chooses Multiplayer; without one there is no way into it (Back = the
   main menu). "Change Gamertag" on the multiplayer page opens it again. on_tag_ask: 1 make one, 2 someone else has yours, 3 change it; 0 = closed.
   Kept in run\gamertag.txt: the name, then a random number that proves to our server that the name is this PC's. online.c reads both. Nothing about
   the player or the PC is used. While the page is up nothing reaches the game (in_binds_open). tagtest.txt = test aid: also in test runs, types the name in that file. */
extern char on_tag[17], on_id[33]; extern volatile int on_tag_ask; int on_claim(void); int on_tag_ok(const char *t); void on_save(void);      /* online.c. on_claim: 1 yours, 0 taken, -1 no answer */
static volatile int tag_busy, tag_res; static char tag_new[17];
static u32 tag_check(void *p) { (void)p; char was[17]; scopy(was, on_tag, 17); scopy(on_tag, tag_new, 17); int r = on_claim(); if (r == 0) scopy(on_tag, was, 17); tag_res = r == 0 ? 1 : 2; if (r) { on_save(); lg("[gamertag] made%s", r < 0 ? " (the server did not answer: asked again when going online)" : ""); } __atomic_store_n(&tag_busy, 0, 5); return 0; }
static int tag_page(s32 W, s32 H) {      /* 1 = the page is up */
    static char tname[17]; static int st, skip; if (!st) { st = 1; skip = testing && !exists("tagtest.txt"); if (testing) upd_read("tagtest.txt", tname, sizeof tname); }
    static int open, n, dirty; static char msg[80]; static u32 seen[256]; static u64 hold; if (skip || (!on_tag_ask && !open)) return 0;
    if (!open) { if (!gf_load()) return 0; open = 1; dirty = 1; n = 0; tag_new[0] = 0; if (on_tag_ask == 3 && !testing) { scopy(tag_new, on_tag, 17); n = (int)slen(tag_new); } for (int i = 0; i < 256; i++) seen[i] = r_keyn[i]; if (on_tag_ask == 2) scopy(msg, "Another player already has your gamertag. Please make a new one.", 80); else msg[0] = 0; lg("[gamertag] page opened"); }
    in_binds_open = 1; u64 now = now_us(); s32 vx = view[0], vy = view[1], pw = view[2], ph = view[3]; if (pw < 64 || ph < 64) return 1; float k = pw / 960.0f;
    s32 gx = (s32)((g_mx - vx) / k), gy = (s32)((g_my - vy) / k); int row = gy >= 335 && gy < 375, over = row && gx >= 270 && gx < 470 ? 1 : row && gx >= 490 && gx < 690 ? 2 : 0, go = 0, no = 0; static int wover; if (over != wover) wover = over, dirty = 1;
    if (!tag_busy && tag_res) { int r = tag_res; tag_res = 0; dirty = 1; if (r == 2) { open = 0; on_tag_ask = 0; in_binds_open = 0; in_binds_closed = now; lg("[gamertag] page closed"); return 0; } scopy(msg, "That gamertag is taken. Please try another one.", 80); }
    if (testing && tname[0] == '-') { static int bf; if (++bf == 200) { no = 1; for (int i = 0; i < 16; i++) tname[i] = tname[i + 1]; } }      /* test aid: "-Name" = Back the first time, then Name */
    else { } int sh = r_keys[0x10] != 0; static int cap; if (testing && tname[0] != '-' && frame % 20 == 0 && tname[n] > ' ') { tag_new[n] = tname[n]; n++; tag_new[n] = 0; dirty = 1; } if (testing && n && tname[n] <= ' ' && frame % 200 == 0) go = 1;
    if (seen[0x14] != r_keyn[0x14]) seen[0x14] = r_keyn[0x14], cap = !cap;
    for (u32 c = 1; c < 256; c++) { u32 m = r_keyn[c] - seen[c]; seen[c] = r_keyn[c]; if (!m || tag_busy) continue; char ch = 0;
        if (c == 1) { if (over == 1) go = 1; else if (over) no = 1; } else if (c == 0x1B) no = 1; else if (c == 0x0D) go = 1; else if (c == 8) { if (n) tag_new[--n] = 0; hold = now + 400000; dirty = 1; msg[0] = 0; }
        else if (c >= 'A' && c <= 'Z') ch = (char)(sh != cap ? c : c + 32); else if (c >= '0' && c <= '9' && !sh) ch = (char)c; else if (c >= 0x60 && c <= 0x69) ch = (char)(c - 0x30); else if (c == 0xBD) ch = sh ? '_' : '-'; else if (c == 0x6D) ch = '-';
        if (ch) { msg[0] = 0; dirty = 1; if (!n && !((ch | 32) >= 'a' && (ch | 32) <= 'z')) scopy(msg, "A gamertag starts with a letter.", 80); else while (m-- && n < 16) { tag_new[n++] = ch; tag_new[n] = 0; } } }
    if (r_keys[8] && hold && now > hold && n && !tag_busy) { tag_new[--n] = 0; hold = now + 50000; dirty = 1; } if (!r_keys[8]) hold = 0;
    if (no && !tag_busy) { open = 0; on_tag_ask = 0; in_binds_open = 0; in_binds_closed = now; lg("[gamertag] page left without a new name"); return 0; }
    if (go && !tag_busy) { dirty = 1; if (!on_tag_ok(tag_new)) scopy(msg, "Use 3 to 16 characters: letters, numbers, - and _", 80); else { msg[0] = 0; tag_res = 0; tag_busy = 1; CreateThread(0, 0, tag_check, 0, 0, 0); } }
    static int blink; int bl = (int)(now / 500000 & 1); if (bl != blink) blink = bl, dirty = 1; static int wbusy; if (wbusy != tag_busy) wbusy = tag_busy, dirty = 1;
    static u32 tex, fbo, *pix; static s32 tw, th; if (tw != pw || th != ph) { if (tex) { glDeleteFramebuffers(1, &fbo); glDeleteTextures(1, &tex); } if (pix) VirtualFree(pix, 0, 0x8000); tw = pw; th = ph; pix = VirtualAlloc(0, (u64)pw * ph * 4, 0x3000, 4); dirty = 1;
        glCreateTextures(0x0DE1, 1, &tex); glTextureStorage2D(tex, 1, 0x8058, pw, ph); glCreateFramebuffers(1, &fbo); glNamedFramebufferTexture(fbo, 0x8CE0, tex, 0); }
    if (!pix) return 1;
    if (dirty) { dirty = 0; enum { CREAM = 0xE8D8AE, DIM = 0xBBA77E, DARK = 0x4A1610 }; for (s32 y = 0; y < ph; y++) { u32 g = 0x17120D - (u32)(y * 6 / ph) * 0x010101; for (s32 x = 0; x < pw; x++) pix[y * pw + x] = g; }
#define MID(size, y, col, s) do { const char *s_ = (s); float e_ = (size) * k; gf_text(pix, pw, ph, GF_DIN, e_, (pw - gf_width(GF_DIN, e_, s_)) / 2, (s32)((y) * k), col, s_); } while (0)
        MID(30, 120, CREAM, on_tag_ask == 3 ? "Change your gamertag" : "Create your gamertag"); MID(14, 168, DIM, "This is the name other players see when you play online.");
        rrect(pix, pw, ph, 280 * k, 215 * k, 680 * k, 265 * k, 7 * k, 1.8f * k, CREAM, 0.10f); float e = 24 * k, w = gf_width(GF_DIN, e, tag_new), x0 = (pw - w) / 2; gf_text(pix, pw, ph, GF_DIN, e, x0, (s32)(225 * k), 0xFFF4D8, tag_new);
        if (bl && !tag_busy) for (s32 y = (s32)(226 * k); y < (s32)(254 * k); y++) for (s32 i = 0; i < (s32)(2 * k + 1); i++) { s32 x = (s32)(x0 + w + 3 * k) + i; if (x < pw) pix[y * pw + x] = CREAM; }
        MID(12, 278, DIM, "3 to 16 characters: letters, numbers, - and _"); if (tag_busy) MID(14, 302, CREAM, "Checking the name..."); else if (msg[0]) MID(14, 302, 0xE86048, msg);
        int can = n >= 3 && !tag_busy; for (int b = 0; b < 2; b++) { float bx = b ? 490 : 270; const char *s = b ? "Back (Esc)" : on_tag_ask == 3 ? "Save (Enter)" : "Continue (Enter)"; int c2 = b ? !tag_busy : can, ov = c2 && over == b + 1; rrect(pix, pw, ph, bx * k, 335 * k, (bx + 200) * k, 375 * k, 7 * k, 1.8f * k, c2 ? CREAM : DIM, ov ? 1.0f : 0.10f); gf_text(pix, pw, ph, GF_DIN, 16 * k, (bx + 100) * k - gf_width(GF_DIN, 16 * k, s) / 2, (s32)(345 * k), c2 ? (ov ? DARK : CREAM) : 0x6B604A, s); }
#undef MID
        glPixelStorei(0x0CF2, 0); glPixelStorei(0x0CF5, 4); glTextureSubImage2D(tex, 0, 0, 0, pw, ph, 0x80E1, 0x1401, pix); }
    glDisable(0x0C11); glDisable(0x8DB9); glColorMask(1, 1, 1, 1); glBlitNamedFramebuffer(fbo, 0, 0, ph, pw, 0, vx, H - vy - ph, vx + pw, H - vy, 0x4000, 0x2600); return 1;
}
