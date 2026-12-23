/* The game's own menu fonts, read at run time from the player's game files (app0:FrontEnd/EN/Fonts.gfx): DefineFont3 tags
   "DIN Next LT Pro Medium" (headers, hints) and "AmericanTypewriter Medium" (menu items). Glyph outlines (lines + quadratic curves,
   1024 x 20 units per em) are flattened into segments and filled even-odd with 4 sub-rows and exact horizontal coverage.
   Only characters 32..126 are kept. Part of render.c. Nothing of the game's data is written anywhere. */
enum { GF_DIN, GF_TYPE, GF_N };
typedef struct { float *seg; u32 nseg; float adv, x0, y0, x1, y1; } GF_GLYPH;
typedef struct { u8 *a; s32 w, h, ox, oy; } GF_BMP;
static struct { int ok; GF_GLYPH g[95]; float asc; } gf[GF_N];
static struct { int f; float px; GF_BMP b[95]; } gfc[8]; static u32 ngfc;      /* rasterised glyphs per font and size */
static u8 *gf_ar[2]; static u32 gf_used[2];      /* 0 outlines (kept), 1 glyph pictures (emptied when full) */
static void *gf_alloc(u32 n, int k) { if (!gf_ar[k]) gf_ar[k] = VirtualAlloc(0, 8u << 20, 0x3000, 4); n = (n + 7) & ~7u; if (!gf_ar[k] || gf_used[k] + n > (8u << 20)) return 0; void *p = gf_ar[k] + gf_used[k]; gf_used[k] += n; return p; }
typedef struct { const u8 *b; u32 p; } GF_BITS;
static u32 gf_u(GF_BITS *r, u32 n) { u32 v = 0; while (n--) { v = v << 1 | (r->b[r->p >> 3] >> (7 - (r->p & 7)) & 1); r->p++; } return v; }
static s32 gf_s(GF_BITS *r, u32 n) { u32 v = gf_u(r, n); return n && v >> (n - 1) ? (s32)v - (1 << n) : (s32)v; }
int hostpath(const char *g, char *d);
static int gf_load(void) {
    static int tried; if (tried) return gf[0].ok && gf[1].ok; tried = 1;
    char p[400]; if (!hostpath("app0:FrontEnd/EN/Fonts.gfx", p)) return 0; HANDLE h = CreateFileA(p, 0x80000000u, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) { lg("font: %s not found", p); return 0; }
    s64 sz = 0; GetFileSizeEx(h, &sz); u8 *d = VirtualAlloc(0, (u64)sz + 16, 0x3000, 4); u32 n = 0; if (!d) { CloseHandle(h); return 0; } ReadFile(h, d, (u32)sz, &n, 0); CloseHandle(h);
    static const char *const want[GF_N] = { "DIN Next LT Pro Medium", "AmericanTypewriter Medium" };
    u32 nb = d[8] >> 3, q = 8 + (5 + 4 * nb + 7) / 8 + 4;
    while (q + 6 <= n) {
        u16 hd = (u16)(d[q] | d[q + 1] << 8); q += 2; u32 t = hd >> 6, l = hd & 63; if (l == 63) { l = d[q] | d[q + 1] << 8 | d[q + 2] << 16 | (u32)d[q + 3] << 24; q += 4; } if (q + l > n) break;
        if (t == 75) { u32 fl = d[q + 2], nl = d[q + 4]; const char *nm = (const char *)d + q + 5; int f = -1;
            for (int k = 0; k < GF_N; k++) { u32 i = 0; while (want[k][i] && nm[i] == want[k][i]) i++; if (!want[k][i] && (i == nl || !nm[i])) f = k; }
            if (f >= 0 && (fl & 0x8C) == 0x8C) {
                u32 r = q + 5 + nl, ng = d[r] | d[r + 1] << 8, ot = r + 2; const u8 *o4 = d + ot; u32 cto = o4[4 * ng] | o4[4 * ng + 1] << 8 | o4[4 * ng + 2] << 16 | (u32)o4[4 * ng + 3] << 24;
                const u8 *codes = d + ot + cto, *lay = codes + 2 * ng; gf[f].asc = (float)(s16)(lay[0] | lay[1] << 8); const u8 *adv = lay + 6;
                static float tmp[8192];
                for (u32 i = 0; i < ng; i++) {
                    u32 c = codes[2 * i] | codes[2 * i + 1] << 8; if (c < 32 || c > 126) continue; GF_GLYPH *g = &gf[f].g[c - 32]; g->adv = (float)(s16)(adv[2 * i] | adv[2 * i + 1] << 8);
                    u32 off = o4[4 * i] | o4[4 * i + 1] << 8 | o4[4 * i + 2] << 16 | (u32)o4[4 * i + 3] << 24; GF_BITS br = { d + ot + off, 0 }; u32 nf = gf_u(&br, 4), nlb = gf_u(&br, 4);
                    s32 x = 0, y = 0; float px = 0, py = 0; int have = 0; u32 m = 0; g->x0 = g->y0 = 1e9f; g->x1 = g->y1 = -1e9f;
#define GF_PT(X, Y) do { float X_ = (X), Y_ = (Y); if (have && m + 4 <= 8192) { tmp[m++] = px; tmp[m++] = py; tmp[m++] = X_; tmp[m++] = Y_; } px = X_; py = Y_; have = 1; \
                        if (X_ < g->x0) g->x0 = X_; if (X_ > g->x1) g->x1 = X_; if (Y_ < g->y0) g->y0 = Y_; if (Y_ > g->y1) g->y1 = Y_; } while (0)
                    for (int guard = 0; guard < 4000; guard++) {
                        if (!gf_u(&br, 1)) { u32 sf = gf_u(&br, 5); if (!sf) break; if (sf & 1) { u32 k = gf_u(&br, 5); x = gf_s(&br, k); y = gf_s(&br, k); have = 0; GF_PT((float)x, (float)y); }
                            if (sf & 2) gf_u(&br, nf); if (sf & 4) gf_u(&br, nf); if (sf & 8) gf_u(&br, nlb); if (sf & 16) break; }
                        else if (gf_u(&br, 1)) { u32 k = gf_u(&br, 4) + 2; if (gf_u(&br, 1)) { x += gf_s(&br, k); y += gf_s(&br, k); } else if (gf_u(&br, 1)) y += gf_s(&br, k); else x += gf_s(&br, k); GF_PT((float)x, (float)y); }
                        else { u32 k = gf_u(&br, 4) + 2; s32 cx = x + gf_s(&br, k), cy = y + gf_s(&br, k), ax = cx + gf_s(&br, k), ay = cy + gf_s(&br, k);
                            for (int j = 1; j <= 6; j++) { float s = j / 6.0f, u = 1 - s; GF_PT(u * u * x + 2 * u * s * cx + s * s * ax, u * u * y + 2 * u * s * cy + s * s * ay); } x = ax; y = ay; }
                    }
#undef GF_PT
                    g->seg = gf_alloc(m * 4, 0); if (g->seg) { memcpy(g->seg, tmp, m * 4); g->nseg = m / 4; }
                }
                gf[f].ok = 1; lg("font: %s read from the game (%u glyphs)", want[f], ng);
            }
        }
        q += l;
    }
    VirtualFree(d, 0, 0x8000); return gf[0].ok && gf[1].ok;
}
static void gf_raster(int f, int c, float px, GF_BMP *b) {
    GF_GLYPH *g = &gf[f].g[c]; float sc = px / 20480.0f; b->a = 0; b->w = b->h = 0; if (!g->nseg) return;
    b->ox = (s32)(g->x0 * sc) - 1; b->oy = (s32)(g->y0 * sc) - 1; b->w = (s32)(g->x1 * sc) - b->ox + 2; b->h = (s32)(g->y1 * sc) - b->oy + 2; b->a = gf_alloc((u32)(b->w * b->h), 1); if (!b->a) { b->w = 0; return; }
    static float acc[512], xs[512];
    for (s32 yy = 0; yy < b->h; yy++) { u32 w = (u32)b->w; if (w > 512) w = 512; for (u32 i = 0; i < w; i++) acc[i] = 0;
        for (int sub = 0; sub < 4; sub++) { float fy = (b->oy + yy + (sub + 0.5f) / 4) / sc; u32 nx = 0;
            for (u32 s = 0; s < g->nseg && nx < 512; s++) { float *e = g->seg + 4 * s; if ((e[1] <= fy) != (e[3] <= fy)) xs[nx++] = (e[0] + (fy - e[1]) * (e[2] - e[0]) / (e[3] - e[1])) * sc - b->ox; }
            for (u32 i = 1; i < nx; i++) { float v = xs[i]; u32 j = i; while (j && xs[j - 1] > v) { xs[j] = xs[j - 1]; j--; } xs[j] = v; }
            for (u32 i = 0; i + 1 < nx; i += 2) { float a0 = xs[i], a1 = xs[i + 1]; s32 x0 = (s32)a0, x1 = (s32)a1; if (x0 < 0) x0 = 0; if (x1 >= (s32)w) x1 = (s32)w - 1;
                for (s32 xx = x0; xx <= x1; xx++) { float l = a0 > xx ? a0 : (float)xx, r = a1 < xx + 1 ? a1 : (float)(xx + 1); if (r > l) acc[xx] += (r - l) * 0.25f; } } }
        for (u32 i = 0; i < w; i++) { float v = acc[i]; b->a[yy * b->w + (s32)i] = (u8)(v >= 1 ? 255 : v * 255); } }
}
static GF_BMP *gf_size(int f, float px) {
    for (u32 i = 0; i < ngfc; i++) if (gfc[i].f == f && gfc[i].px == px) return gfc[i].b;
    if (ngfc == 8 || gf_used[1] > (6u << 20)) { ngfc = 0; gf_used[1] = 0; }
    gfc[ngfc].f = f; gfc[ngfc].px = px; for (int c = 0; c < 95; c++) gf_raster(f, c, px, gfc[ngfc].b + c); return gfc[ngfc++].b; }
static float gf_width(int f, float px, const char *s) { float w = 0; for (; *s; s++) if (*s >= 32 && *s <= 126) w += gf[f].g[*s - 32].adv * px / 20480.0f; return w; }
/* text into a 32-bit top-down picture (pix, w x h), baseline-less: y = top of the line; colour 0xRRGGBB */
static void gf_text(u32 *pix, s32 W, s32 H, int f, float px, float x, s32 y, u32 col, const char *s) {
    if (!gf[f].ok) return; GF_BMP *bm = gf_size(f, px); s32 base = y + (s32)(gf[f].asc * px / 20480.0f + 0.5f); u32 cr = col >> 16 & 255, cg = col >> 8 & 255, cb = col & 255;
    for (; *s; s++) { if (*s < 32 || *s > 126) continue; GF_BMP *b = bm + (*s - 32); s32 x0 = (s32)(x + 0.5f) + b->ox, y0 = base + b->oy;
        for (s32 j = 0; j < b->h; j++) { s32 yy = y0 + j; if (yy < 0 || yy >= H) continue; for (s32 i = 0; i < b->w; i++) { s32 xx = x0 + i; u32 a = b->a[j * b->w + i]; if (!a || xx < 0 || xx >= W) continue;
            u32 *p = pix + yy * W + xx, d = *p; u32 r = ((d >> 16 & 255) * (255 - a) + cr * a) / 255, gg = ((d >> 8 & 255) * (255 - a) + cg * a) / 255, bb = ((d & 255) * (255 - a) + cb * a) / 255; *p = r << 16 | gg << 8 | bb; } }
        x += gf[f].g[*s - 32].adv * px / 20480.0f; }
}
