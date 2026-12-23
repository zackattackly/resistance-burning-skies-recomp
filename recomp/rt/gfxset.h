/* Graphics settings (part of render.c): the graphics page (F2 in play; Options > Graphics in the menus, the game's View Controls entry, which now opens an empty
   page made like the Key Bindings one: kernel.c kpatch). Every change applies at once and is saved: graphics.txt holds V-Sync, anti-aliasing, texture filtering, sharpening, brightness, contrast,
   saturation and the performance panel; the window, resolution, frame rate, screen shape keep their own switch files (fullscreen.txt, scale.txt,
   fps60.txt, sidebars.txt / stretch.txt), which other code reads too. Anti-aliasing, sharpening and the colour settings are one pass over the finished
   picture (gs_post); when all are neutral the picture is copied to the screen as before. */
enum { GS_MODE, GS_RES, GS_FPS, GS_VSYNC, GS_AA, GS_ANISO, GS_SHARP, GS_BRIGHT, GS_CONTRAST, GS_SAT, GS_SHAPE, GS_PERF, GS_N };
static const char *const gs_name[GS_N] = { "Display Mode", "Resolution", "Frame Rate", "V-Sync", "Anti-Aliasing", "Texture Filtering", "Sharpening", "Brightness", "Contrast", "Colour Saturation", "Screen Shape", "Performance Panel" };
static const char *const gs_opt[GS_N][6] = { { "Window", "Full Screen" }, { "960x544", "1920x1088", "2880x1632", "3840x2176" }, { "30 FPS", "60 FPS" }, { "Off", "On" }, { "Off", "FXAA" },
    { "Trilinear", "2x", "4x", "8x", "16x" }, { "Off", "Low", "Medium", "High" }, { 0 }, { 0 }, { 0 }, { "Fill", "Black Bars", "Stretch" }, { "Off", "On" } };
static const char *const gs_key[GS_N] = { 0, 0, 0, "vsync", "aa", "aniso", "sharpen", "brightness", "contrast", "saturation", 0, "perf" };
static int gs_v[GS_N], gs_loaded, gs_rescale; static int (__stdcall *g_swapint)(int);
static int gs_lo(int i) { return i == GS_SAT ? 0 : 50; }
static int gs_hi(int i) { return i == GS_SAT ? 200 : 150; }
static int gs_slider(int i) { return !gs_opt[i][0]; }
static int gs_nopt(int i) { int n = 0; while (n < 6 && gs_opt[i][n]) n++; return n; }
static int gs_auto_scale(void) { int s = (GetSystemMetrics(1) + 272) / 544; return s < 2 ? 2 : s > 4 ? 4 : s; }
static void gs_touch(const char *name, int on) { char b[400]; if (on) { HANDLE f = CreateFileA(path(b, name), 0x40000000u, 0, 0, 2, 0x80, 0); if (f != (HANDLE)-1) CloseHandle(f); } else DeleteFileA(path(b, name)); }
static void gs_write_num(const char *name, int v) { char b[400], t[16]; int n = 0; if (!v) t[n++] = '0'; else { char r[12]; int k = 0; while (v) { r[k++] = (char)('0' + v % 10); v /= 10; } while (k) t[n++] = r[--k]; }
    HANDLE f = CreateFileA(path(b, name), 0x40000000u, 0, 0, 2, 0x80, 0); u32 w; if (f != (HANDLE)-1) { WriteFile(f, t, n, &w, 0); CloseHandle(f); } }
static void gs_defaults(void) { gs_v[GS_MODE] = 1; gs_v[GS_RES] = gs_auto_scale() - 1; gs_v[GS_FPS] = 1; gs_v[GS_VSYNC] = 1; gs_v[GS_AA] = 0; gs_v[GS_ANISO] = 0; gs_v[GS_SHARP] = 0;
    gs_v[GS_BRIGHT] = gs_v[GS_CONTRAST] = gs_v[GS_SAT] = 100; gs_v[GS_SHAPE] = 0; gs_v[GS_PERF] = 0; }
static void gs_save(void) {
    char b[400], t[400]; int n = 0; for (int i = 0; i < GS_N; i++) if (gs_key[i]) { const char *k = gs_key[i]; while (*k) t[n++] = *k++; t[n++] = ' '; int v = gs_v[i]; char r[12]; int m = 0; if (!v) r[m++] = '0'; while (v) { r[m++] = (char)('0' + v % 10); v /= 10; } while (m) t[n++] = r[--m]; t[n++] = '\r'; t[n++] = '\n'; }
    HANDLE f = CreateFileA(path(b, "graphics.txt"), 0x40000000u, 0, 0, 2, 0x80, 0); u32 w; if (f != (HANDLE)-1) { WriteFile(f, t, n, &w, 0); CloseHandle(f); }
}
static void gs_load(void) {      /* from start_gl, once the window and g_scale are made */
    gs_defaults(); gs_v[GS_MODE] = exists("fullscreen.txt"); gs_v[GS_RES] = (int)g_scale - 1; gs_v[GS_FPS] = exists("fps60.txt"); gs_v[GS_SHAPE] = exists("stretch.txt") ? 2 : exists("sidebars.txt") ? 1 : 0;
    char b[400], t[1024] = { 0 }; u32 n = 0; HANDLE f = CreateFileA(path(b, "graphics.txt"), 0x80000000u, 3, 0, 3, 0, 0); if (f != (HANDLE)-1) { ReadFile(f, t, 1000, &n, 0); CloseHandle(f); }
    for (char *p = t; *p;) { char *e = p; while (*e && *e != '\n') e++; for (int i = 0; i < GS_N; i++) { const char *k = gs_key[i]; if (!k) continue; u32 l = slen(k); int ok = 1; for (u32 j = 0; j < l; j++) if (p[j] != k[j]) ok = 0; if (!ok || p[l] != ' ') continue;
            int v = 0; for (char *q = p + l + 1; *q >= '0' && *q <= '9'; q++) v = v * 10 + (*q - '0'); if (gs_slider(i)) { if (v < gs_lo(i)) v = gs_lo(i); if (v > gs_hi(i)) v = gs_hi(i); } else if (v >= gs_nopt(i)) v = gs_nopt(i) - 1; gs_v[i] = v; }
        p = *e ? e + 1 : e; }
    static const float an[5] = { 1, 2, 4, 8, 16 }; g_aniso = an[gs_v[GS_ANISO]]; perf_on = gs_v[GS_PERF] || exists("perf.txt"); gs_loaded = 1;
    lg("graphics: v-sync %d, anti-aliasing %d, filtering %dx, sharpen %d, brightness %d, contrast %d, saturation %d (graphics.txt)", gs_v[GS_VSYNC], gs_v[GS_AA], (int)g_aniso, gs_v[GS_SHARP], gs_v[GS_BRIGHT], gs_v[GS_CONTRAST], gs_v[GS_SAT]);
}
static void gs_apply(int i) {      /* one setting changed (renderer thread) */
    int v = gs_v[i];
    switch (i) {
        case GS_MODE: fullscreen(v); break;
        case GS_RES: if ((u32)v + 1 != g_scale) { g_scale = (u32)v + 1; gs_rescale = 1; if (g_scale == (u32)gs_auto_scale()) { char b[400]; DeleteFileA(path(b, "scale.txt")); } else gs_write_num("scale.txt", (int)g_scale); } break;
        case GS_FPS: gs_touch("fps60.txt", v); break;
        case GS_VSYNC: if (g_swapint) g_swapint(v ? 1 : 0); break;
        case GS_ANISO: { static const float an[5] = { 1, 2, 4, 8, 16 }; g_aniso = an[v]; for (u32 k = 0; k < nsmp; k++) { u32 key = smp[k].key; if (!(key >> 18 & 1) && (key >> 8 & 3)) glSamplerParameterf(smp[k].id, 0x84FE, g_aniso); } break; }
        case GS_SHAPE: gs_touch("sidebars.txt", v == 1); gs_touch("stretch.txt", v == 2); break;
        case GS_PERF: perf_on = v; break;
    }
    gs_save();
    if (gs_slider(i)) { static int last = -1; static u64 lt; if (last != i || now_us() - lt > 1000000) lg("graphics: %s %d", gs_name[i], v); last = i; lt = now_us(); } else lg("graphics: %s %s", gs_name[i], gs_opt[i][v]);
}
/* Dec 21: sharpening skips differences under 3 of 255 (red vertical lines in the damage glow: the gradient's 8-bit steps sharpened, user). */
/* The pass over the finished picture: FXAA, sharpening (a sharpen limited to the neighbours' range), brightness (gamma), contrast, saturation. 0 = nothing to do. */
static int gs_post(u32 src, u32 sw, u32 sh, s32 x, s32 y, s32 pw, s32 ph, s32 H) {
    if (!gs_loaded || (!gs_v[GS_AA] && !gs_v[GS_SHARP] && gs_v[GS_BRIGHT] == 100 && gs_v[GS_CONTRAST] == 100 && gs_v[GS_SAT] == 100)) return 0;
    static u32 tex, fbo, tw, th, vs, fs, pipe, vao, smpl;
    if (!vs) {
        vs = mk(0x8B31, "#version 450 core\nout gl_PerVertex{vec4 gl_Position;};layout(location=0) out vec2 uv;void main(){vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1);uv=q;gl_Position=vec4(q*2.0-1.0,0,1);}");
        fs = mk(0x8B30, "#version 450 core\nlayout(binding=0) uniform sampler2D T;layout(location=0) uniform vec4 P;layout(location=1) uniform vec4 Q;layout(location=0) in vec2 uv;layout(location=0) out vec4 o;"
            "float L(vec3 c){return dot(c,vec3(0.299,0.587,0.114));}"
            "vec3 fxaa(vec2 p){vec2 r=P.xy;vec3 nw=texture(T,p+vec2(-1,-1)*r).rgb,ne=texture(T,p+vec2(1,-1)*r).rgb,sw=texture(T,p+vec2(-1,1)*r).rgb,se=texture(T,p+vec2(1,1)*r).rgb,m=texture(T,p).rgb;"
            "float a=L(nw),b=L(ne),c=L(sw),d=L(se),lm=L(m);float mn=min(lm,min(min(a,b),min(c,d))),mx=max(lm,max(max(a,b),max(c,d)));"
            "vec2 dir=vec2(-((a+b)-(c+d)),((a+c)-(b+d)));float red=max((a+b+c+d)*0.03125,1.0/128.0);float rm=1.0/(min(abs(dir.x),abs(dir.y))+red);dir=clamp(dir*rm,vec2(-8.0),vec2(8.0))*r;"
            "vec3 A=0.5*(texture(T,p+dir*(1.0/3.0-0.5)).rgb+texture(T,p+dir*(2.0/3.0-0.5)).rgb);vec3 B=A*0.5+0.25*(texture(T,p-dir*0.5).rgb+texture(T,p+dir*0.5).rgb);float lb=L(B);return (lb<mn||lb>mx)?A:B;}"
            "void main(){vec3 c=P.z>0.5?fxaa(uv):texture(T,uv).rgb;"
            "if(P.w>0.0){vec3 n=texture(T,uv+vec2(0,-P.y)).rgb,s=texture(T,uv+vec2(0,P.y)).rgb,e=texture(T,uv+vec2(P.x,0)).rgb,w=texture(T,uv+vec2(-P.x,0)).rgb;"
            "vec3 lo=min(c,min(min(n,s),min(e,w))),hi=max(c,max(max(n,s),max(e,w)));vec3 dd=(c*4.0-n-s-e-w)*0.25;dd=sign(dd)*max(abs(dd)-0.012,0.0);vec3 sh=c+dd*P.w;float sp=0.04+0.06*P.w;c=clamp(sh,lo-sp,hi+sp);}"
            "c=pow(max(c,vec3(0.0)),vec3(1.0/Q.x));c=(c-0.5)*Q.y+0.5;float l=L(c);c=mix(vec3(l),c,Q.z);o=vec4(clamp(c,0.0,1.0),1.0);}");
        glGenProgramPipelines(1, &pipe); glUseProgramStages(pipe, 1, vs); glUseProgramStages(pipe, 2, fs); glGenVertexArrays(1, &vao);
        glCreateSamplers(1, &smpl); glSamplerParameteri(smpl, 0x2800, 0x2601); glSamplerParameteri(smpl, 0x2801, 0x2601); glSamplerParameteri(smpl, 0x2802, 0x812F); glSamplerParameteri(smpl, 0x2803, 0x812F);
    }
    if (!vs || !fs) return 0;
    if (tw != sw || th != sh) { if (tex) { glDeleteFramebuffers(1, &fbo); glDeleteTextures(1, &tex); } glCreateTextures(0x0DE1, 1, &tex); glTextureStorage2D(tex, 1, 0x8058, sw, sh); glCreateFramebuffers(1, &fbo); glNamedFramebufferTexture(fbo, 0x8CE0, tex, 0); tw = sw; th = sh; }
    glBlitNamedFramebuffer(src, fbo, 0, 0, sw, sh, 0, 0, sw, sh, 0x4000, 0x2600);
    static const float sharp[4] = { 0, 1.2f, 2.4f, 4.0f };      /* Dec 20: was 0.6 / 1.2 / 2.0 with half the overshoot cut off: "barely noticed" */
    float p[4] = { 1.0f / sw, 1.0f / sh, gs_v[GS_AA] ? 1.0f : 0, sharp[gs_v[GS_SHARP]] }, q[4] = { gs_v[GS_BRIGHT] / 100.0f, gs_v[GS_CONTRAST] / 100.0f, gs_v[GS_SAT] / 100.0f, 0 };
    glProgramUniform4fv(fs, 0, 1, p); glProgramUniform4fv(fs, 1, 1, q);
    glBindFramebuffer(0x8D40, 0); glViewport(x, H - y - ph, pw, ph); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0C11); glDisable(0x0B44); glDisable(0x0BE2); glColorMask(1, 1, 1, 1);
    glBindProgramPipeline(pipe); glBindVertexArray(vao); glBindTextureUnit(0, tex); glBindSampler(0, smpl); glDrawArrays(5, 0, 4); glBindSampler(0, 0);
    return 1;
}
/* The graphics tab: input (ev = keys pressed this frame, gx / gy = the mouse in game units) and drawing into pix (the page picture, k = window pixels per game unit). */
enum { GR_Y = 80, GR_H = 30, GR_NX = 70, GR_CX = 340, GR_CW = 560, GR_SW = 450 };
static int gs_sel, gs_drag = -1;
static void gs_chip(int i, int j, float *x0, float *x1) { int n = gs_nopt(i); float w = (GR_CW - (n - 1) * 8.0f) / n; if (w > 130) w = 130; *x0 = GR_CX + j * (w + 8); *x1 = *x0 + w; }
static void gs_set(int i, int v) { if (gs_slider(i)) { if (v < gs_lo(i)) v = gs_lo(i); if (v > gs_hi(i)) v = gs_hi(i); } else { int n = gs_nopt(i); if (v < 0) v = 0; if (v >= n) v = n - 1; } if (v != gs_v[i]) { gs_v[i] = v; gs_apply(i); } }
static void gs_input(const int *ev, s32 gx, s32 gy) {
    if (!gs_loaded) return;
    int hr = gy >= GR_Y && gy < GR_Y + GS_N * GR_H ? (gy - GR_Y) / GR_H : -1;
    if (ev[0x26] && gs_sel > 0) gs_sel--; if (ev[0x28] && gs_sel < GS_N - 1) gs_sel++;
    if (hr >= 0) { static s32 lx, ly; if (gx != lx || gy != ly) gs_sel = hr; lx = gx; ly = gy; }
    int i = gs_sel;
    if (ev[0x25]) gs_set(i, gs_v[i] - (gs_slider(i) ? 5 : 1)); if (ev[0x27]) gs_set(i, gs_v[i] + (gs_slider(i) ? 5 : 1));
    if (ev[0x0D] && !gs_slider(i)) gs_set(i, (gs_v[i] + 1) % gs_nopt(i));
    if (ev[1] && hr >= 0) { if (gs_slider(hr)) { if (gx >= GR_CX - 10 && gx < GR_CX + GR_SW + 10) gs_drag = hr; } else for (int j = 0; j < gs_nopt(hr); j++) { float a, b; gs_chip(hr, j, &a, &b); if (gx >= a && gx < b) gs_set(hr, j); } }
    if (!r_keys[1]) gs_drag = -1;
    if (gs_drag >= 0) { int lo = gs_lo(gs_drag), hi = gs_hi(gs_drag); float f = (gx - GR_CX) / (float)GR_SW; if (f < 0) f = 0; if (f > 1) f = 1; int v = lo + (int)((hi - lo) * f / 5 + 0.5f) * 5; gs_set(gs_drag, v); }
    if (ev[0x74]) { int was[GS_N]; memcpy(was, gs_v, sizeof was); gs_defaults(); for (int k = 0; k < GS_N; k++) if (gs_v[k] != was[k]) gs_apply(k); gs_save(); lg("graphics settings back to the defaults"); }
}
static void gs_draw(u32 *pix, s32 pw, s32 ph, float k, int dim) {
    enum { CREAM = 0xE8D8AE, DIM = 0xBBA77E, DARK = 0x4A1610 };
    if (dim) { s32 y0 = (s32)((GR_Y - 8) * k), y1 = (s32)((GR_Y + GS_N * GR_H + 4) * k), x0 = (s32)(40 * k), x1 = (s32)(920 * k); if (y1 > ph) y1 = ph;
        for (s32 y = y0; y < y1; y++) for (s32 x = x0; x < x1 && x < pw; x++) { u32 v = pix[y * pw + x]; pix[y * pw + x] = (v >> 16 & 255) * 22 / 100 << 16 | (v >> 8 & 255) * 22 / 100 << 8 | (v & 255) * 22 / 100; } }
    for (int i = 0; i < GS_N; i++) {
        float y = (GR_Y + i * GR_H) * k; int on = i == gs_sel;
        if (on) rrect(pix, pw, ph, 50 * k, y - 1 * k, 910 * k, y + 26 * k, 6 * k, 1.0f * k, DIM, 0.10f);
        float em = 17 * k; gf_text(pix, pw, ph, GF_TYPE, em, GR_NX * k, (s32)(y + 13 * k - em * 0.62f), on ? 0xFFF4D8 : CREAM, gs_name[i]);
        if (gs_slider(i)) {
            int lo = gs_lo(i), hi = gs_hi(i), v = gs_v[i]; float f = (v - lo) / (float)(hi - lo), cy = y + 12.5f * k, x0 = GR_CX * k, x1 = (GR_CX + GR_SW) * k, xv = x0 + (x1 - x0) * f;
            rrect(pix, pw, ph, x0, cy - 3 * k, x1, cy + 3 * k, 3 * k, 1.0f * k, DIM, 0.35f);
            if (xv > x0 + 1) rrect(pix, pw, ph, x0, cy - 3 * k, xv, cy + 3 * k, 3 * k, 1.0f * k, CREAM, 1.0f);
            float r = (on ? 8.5f : 7) * k; rrect(pix, pw, ph, xv - r, cy - r, xv + r, cy + r, r, 1.4f * k, CREAM, 1.0f);
            char t[16]; int n = 0, a = v; char rr[8]; int m = 0; if (!a) rr[m++] = '0'; while (a) { rr[m++] = (char)('0' + a % 10); a /= 10; } while (m) t[n++] = rr[--m]; t[n++] = '%'; t[n] = 0;
            float ke = 13.5f * k; gf_text(pix, pw, ph, GF_DIN, ke, (GR_CX + GR_SW + 22) * k, (s32)(cy - ke * 0.6f), on ? 0xFFF4D8 : CREAM, t);
        } else for (int j = 0; j < gs_nopt(i); j++) {
            float a, b; gs_chip(i, j, &a, &b); a *= k; b *= k; int pick = gs_v[i] == j;
            rrect(pix, pw, ph, a, y, b, y + 25 * k, 5 * k, (on ? 2.0f : 1.4f) * k, CREAM, pick ? 1.0f : 0);
            const char *s = gs_opt[i][j]; float ke = 12.5f * k, kw = gf_width(GF_DIN, ke, s); if (kw > (b - a) - 10 * k) { ke *= ((b - a) - 10 * k) / kw; kw = gf_width(GF_DIN, ke, s); }
            gf_text(pix, pw, ph, GF_DIN, ke, (a + b - kw) / 2, (s32)(y + 12.5f * k - ke * 0.6f), pick ? DARK : on ? 0xFFF4D8 : CREAM, s);
        }
    }
    static const char h[] = "Click or use the arrows to change a setting; it applies at once and is saved.   F5 puts back the defaults.   Esc goes back.";
    float he = 11 * k, hw = gf_width(GF_DIN, he, h); if (hw > 920 * k) { he *= 920 * k / hw; hw = gf_width(GF_DIN, he, h); } gf_text(pix, pw, ph, GF_DIN, he, (960 * k - hw) / 2, (s32)(498 * k), DIM, h);
}
