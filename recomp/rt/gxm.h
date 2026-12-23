/* Graphics state shared by gxm.c and, later, the renderer. */
#pragma once
typedef struct { u32 refs, program, nattr, nstream, samplers; struct { u16 stream, offset; u8 format, count; u16 reg; } attr[16]; struct { u16 stride, source; } stream[16]; s32 shader; } VPROG;
typedef struct { u32 refs, program, outfmt, msaa, blended, blend, vprog, samplers; s32 shader; } FPROG;
typedef struct { u32 dfunc, dwrite, fpoff, poly, sref, sfunc, sfail, zfail, pass, cmask, wmask; s32 bias, units; } SIDE;
typedef struct {
    struct { u32 cull, twosided, vistest, vpoff, vprog, fprog, vub, fub, pvert, pfrag, clip, rect[4], stream[16], tex[16][4]; float vp[6]; SIDE f, b; } s;
    u32 notify, vring, vsize, vpos, fring, fsize, fpos, target, inscene, scenes, draws, programs, color[8], depth[5];
    struct { u32 base, pitch, format, w, h; } fb;
} GXM;
extern GXM gx;
u32 galloc(u32 n); void gfree(u32 a, u32 n); u32 tex_w(u32 t), tex_h(u32 t);
/* render.c */
void r_start(void), r_begin(void), r_end(void), r_show(void), r_draw(u32 prim, u32 ifmt, u32 idx, u32 count, u32 streams); s32 r_shader(u32 hash);
