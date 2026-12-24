/* Sound: the Vita's output ports (played through Windows' waveOut), ATRAC9 (music, voices; decoded by FFmpeg's libraries in run\ffmpeg) and
   NGS, the Vita's mixer (effects: HEVAG or plain samples, volumes, low-pass filter, reverb). Our own code except for FFmpeg.
   Test runs (timelimit.txt) make no noise; sound.txt writes what each port plays to port_N.raw (16 bits, 48000 Hz). */
#include "rt.h"
#include "hevag.h"
u32 galloc(u32 n);
static int have(const char *n) { char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), n, 60); return GetFileAttributesA(b) != 0xFFFFFFFF; }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float exp2_(float x) { if (x < -60) return 0; s32 i = (s32)x; if ((float)i > x) i--; float f = (x - (float)i) * 0.69314718f, r = 1 + f * (1 + f * (0.5f + f * (0.16666667f + f * (0.041666667f + f * (0.0083333333f + f * 0.0013888889f))))); u32 b = (u32)(i + 127) << 23; float s; memcpy(&s, &b, 4); return r * s; }
static float sin_(float x) { float y = x * x; return x * (1 - y / 6 * (1 - y / 20 * (1 - y / 42 * (1 - y / 72)))); }      /* 0 .. pi / 2 */
static float flt(u32 a) { u32 b = ld_u32(a); float f; memcpy(&f, &b, 4); return f; }

/* ---- output ports */
typedef struct { u16 tag, ch; u32 rate, bytes; u16 align, bits, extra; } WFMT;
typedef struct WHDR { char *data; u32 len, rec; u64 user; u32 flags, loops; struct WHDR *next; u64 res; } WHDR;
static u32 (*wOpen)(void **, u32, const WFMT *, u64, u64, u32), (*wPrep)(void *, WHDR *, u32), (*wWrite)(void *, WHDR *, u32), (*wReset)(void *), (*wClose)(void *), (*wUnprep)(void *, WHDR *, u32);
#define NB 32
static struct { u32 used, samples, rate, ch, wr, rd; u64 next; float vol[2]; void *w, *rec; WHDR h[NB]; s16 *buf; } port[8]; static SRW port_lock; static int quiet, record;
static void wave_load(void) {
    static int done; if (done) return; done = 1; quiet = have("timelimit.txt"); record = have("sound.txt"); void *m = LoadLibraryExA("winmm.dll", 0, 0x800); if (!m) { lg("winmm.dll is missing: no sound"); return; }
    wPrep = GetProcAddress(m, "waveOutPrepareHeader"); wWrite = GetProcAddress(m, "waveOutWrite"); wReset = GetProcAddress(m, "waveOutReset"); wClose = GetProcAddress(m, "waveOutClose"); wUnprep = GetProcAddress(m, "waveOutUnprepareHeader"); wOpen = GetProcAddress(m, "waveOutOpen");
}
static void port_done(u32 n) { while (port[n].rd != port[n].wr && *(volatile u32 *)&port[n].h[port[n].rd % NB].flags & 1) port[n].rd++; }
I(sceAudioOutOpenPort) {
    AcquireSRWLockExclusive(&port_lock); wave_load(); u32 n = 0; while (n < 8 && port[n].used) n++; if (n == 8) { ReleaseSRWLockExclusive(&port_lock); RET(0x80260009u); }
    memset(&port[n], 0, sizeof port[n]); port[n].used = 1; port[n].samples = A(1); port[n].rate = A(2) ? A(2) : 48000; port[n].ch = A(3) ? 2 : 1; port[n].vol[0] = port[n].vol[1] = 1; u32 by = port[n].samples * port[n].ch * 2;
    port[n].buf = VirtualAlloc(0, by * NB, 0x3000, 4); WFMT f = { 1, (u16)port[n].ch, port[n].rate, port[n].rate * port[n].ch * 2, (u16)(port[n].ch * 2), 16, 0 }; u32 e = wOpen ? wOpen(&port[n].w, 0xFFFFFFFF, &f, 0, 0, 0) : 1; if (e) port[n].w = 0;
    for (u32 i = 0; i < NB && port[n].w; i++) { WHDR *h = &port[n].h[i]; h->data = (char *)port[n].buf + i * by; h->len = by; wPrep(port[n].w, h, sizeof *h); h->flags |= 1; }
    if (record) { char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), "port_0.raw", 20); b[slen(b) - 5] += (char)n; port[n].rec = CreateFileA(b, 0x40000000u, 1, 0, 4, 0, 0); if (port[n].rec != (HANDLE)-1) SetFilePointerEx(port[n].rec, 0, 0, 2); }
    ReleaseSRWLockExclusive(&port_lock); lg("sound output %u: %u samples at %u Hz, %u channels%s", n, port[n].samples, port[n].rate, port[n].ch, port[n].w ? quiet ? ", muted for the test" : "" : ", NOT opened (no sound)"); RET(n + 1);
}
I(sceAudioOutReleasePort) {
    u32 n = A(0) - 1; if (n > 7 || !port[n].used) RET(0x80260001u); AcquireSRWLockExclusive(&port_lock);
    if (port[n].w) { wReset(port[n].w); for (u32 i = 0; i < NB; i++) wUnprep(port[n].w, &port[n].h[i], sizeof(WHDR)); wClose(port[n].w); } if (port[n].rec && port[n].rec != (HANDLE)-1) CloseHandle(port[n].rec); VirtualFree(port[n].buf, 0, 0x8000); memset(&port[n], 0, sizeof port[n]); ReleaseSRWLockExclusive(&port_lock); RET(0);
}
I(sceAudioOutSetVolume) { u32 n = A(0) - 1; if (n > 7) RET(0x80260001u); static int said; if (said < 12) said++, lg("sound output %u: volume flags %x, %d %d of 32768", n, A(1), ld_u32(A(2)), ld_u32(A(2) + 4)); for (u32 i = 0; i < 2; i++) if (A(1) >> i & 1) port[n].vol[i] = clampf((float)(s32)ld_u32(A(2) + 4 * i) / 32768.0f, 0, 1); RET(0); }
I(sceAudioOutOutput) {
    u32 n = A(0) - 1; if (n > 7 || !port[n].used) RET(0x80260001u); u32 smp = port[n].samples, by = smp * port[n].ch * 2; SELF->waiting = "sound output";
    if (!A(1)) { if (port[n].w) for (port_done(n); port[n].rd != port[n].wr; port_done(n)) Sleep(1); SELF->waiting = 0; RET(0); }
    if (port[n].rec && port[n].rec != (HANDLE)-1) { u32 k; WriteFile(port[n].rec, G(A(1)), by, &k, 0); }
    if (port[n].w) {
        u32 most = 2600 / smp + 2; if (most > NB - 1) most = NB - 1;      /* about 55 ms waiting at Windows: less makes gaps */
        for (port_done(n); port[n].wr - port[n].rd >= most; port_done(n)) Sleep(1);
        WHDR *h = &port[n].h[port[n].wr % NB]; s16 *d = (s16 *)h->data; const s16 *s = G(A(1)); u32 c = port[n].ch; if (quiet) memset(d, 0, by); else for (u32 i = 0; i < smp * c; i++) d[i] = (s16)((float)s[i] * port[n].vol[c == 2 ? i & 1 : 0]);
        h->flags &= ~1u; if (wWrite(port[n].w, h, sizeof *h)) { h->flags |= 1; Sleep(smp * 1000 / port[n].rate); } port[n].wr++;
    } else { u64 len = (u64)smp * 1000000 / port[n].rate, t = now_us(); if (port[n].next < t) port[n].next = t; while ((t = now_us()) < port[n].next) Sleep(port[n].next - t > 2000 ? 1 : 0); port[n].next += len; }
    SELF->waiting = 0; RET(0);
}
I(sceAudioOutGetRestSample) { u32 n = A(0) - 1; if (n > 7 || !port[n].used) RET(0x80260001u); if (!port[n].w) RET(0); port_done(n); u32 q = port[n].wr - port[n].rd; RET(q ? (q - 1) * port[n].samples : 0); }

/* ---- ATRAC9. ctrl: +8 data, +C bytes used, +10 most bytes, +14 samples out, +18 bytes written, +1C most bytes, +24 info (+4 setup bytes, +8 channels, +C bits/s, +10 Hz, +14 bytes per superframe, +18 frames in it) */
static int at9(const u8 *k, u32 *ch, u32 *hz, u32 *bytes, u32 *frames, u32 *smp) {
    static const u32 rate[16] = { 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 44100, 48000, 64000, 88200, 96000, 128000, 176400, 192000 }; static const u8 chs[8] = { 1, 2, 2, 6, 8, 4, 0, 0 }, pw[16] = { 6, 6, 7, 7, 7, 8, 8, 8, 6, 6, 7, 7, 7, 8, 8, 8 };
    if (k[0] != 0xFE) return 0; u32 f = k[1] >> 4, n = ((u32)k[2] << 3 | k[3] >> 5) + 1, s = k[3] >> 3 & 3; *hz = rate[f]; *ch = chs[k[1] >> 1 & 7]; *frames = 1u << s; *bytes = n << s; *smp = 1u << pw[f]; return *ch != 0;
}
static struct { void *codec; void *(*find)(const char *), *(*ctx)(void *), *(*par)(void), *(*pkt)(void), *(*frm)(void), *(*mal)(u64); int (*toctx)(void *, void *), (*open)(void *, void *, void *), (*send)(void *, void *), (*recv)(void *, void *); void (*flush)(void *), (*freec)(void **); } av;
typedef struct { u32 used; void *c, *p, *f; u8 *in; } DEC; static DEC dec[128]; static SRW dec_lock;
static int av_load(void) {
    static int done; if (done) return av.codec != 0; done = 1; char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), "ffmpeg\\avcodec-61.dll", 40); void *m = LoadLibraryExA(b, 0, 0x1100), *u = 0; if (m) { scopy(b, g_root, 300); scopy(b + slen(b), "ffmpeg\\avutil-59.dll", 40); u = LoadLibraryExA(b, 0, 0x1100); }
    if (!m || !u) { lg("run\\ffmpeg is missing or damaged (error %u): no music and no voices", GetLastError()); return 0; }
    av.find = GetProcAddress(m, "avcodec_find_decoder_by_name"); av.ctx = GetProcAddress(m, "avcodec_alloc_context3"); av.par = GetProcAddress(m, "avcodec_parameters_alloc"); av.pkt = GetProcAddress(m, "av_packet_alloc"); av.frm = GetProcAddress(u, "av_frame_alloc"); av.mal = GetProcAddress(u, "av_mallocz");
    av.toctx = GetProcAddress(m, "avcodec_parameters_to_context"); av.open = GetProcAddress(m, "avcodec_open2"); av.send = GetProcAddress(m, "avcodec_send_packet"); av.recv = GetProcAddress(m, "avcodec_receive_frame"); av.flush = GetProcAddress(m, "avcodec_flush_buffers"); av.freec = GetProcAddress(m, "avcodec_free_context");
    av.codec = av.find("atrac9"); if (!av.codec) lg("this FFmpeg has no ATRAC9"); return av.codec != 0;
}
static DEC *decoder(u32 p) { u32 h = ld_u32(p + 4); return h && h <= 128 && dec[h - 1].used ? &dec[h - 1] : 0; }
I(sceAudiodecInitLibrary) { RET(0); } I(sceAudiodecTermLibrary) { RET(0); } I(sceAudiodecGetInternalError) { st_u32(A(1), 0); RET(0); }
I(sceAudiodecDeleteDecoder) { DEC *d = decoder(A(0)); if (d) { if (d->c) { av.freec(&d->c); d->c = 0; } d->used = 0; } RET(0); }
I(sceAudiodecClearContext) { DEC *d = decoder(A(0)); if (d && d->c) av.flush(d->c); RET(0); }
I(sceAudiodecCreateDecoder) {
    u32 p = A(0), i = ld_u32(p + 36), ch, hz, b, f, s, k = 0; if (A(1) != 0x1003 || !at9(G(i + 4), &ch, &hz, &b, &f, &s)) { lg("sound decoder type %x is not known", A(1)); RET(0x807F0002u); }
    AcquireSRWLockExclusive(&dec_lock); int ok = av_load(); while (k < 128 && dec[k].used) k++; if (k == 128) { ReleaseSRWLockExclusive(&dec_lock); RET(0x807F0005u); } DEC *d = &dec[k]; d->used = 1; ReleaseSRWLockExclusive(&dec_lock);
    if (ok) {
        if (!d->p) { d->p = av.pkt(); d->f = av.frm(); d->in = VirtualAlloc(0, 65536, 0x3000, 4); } u8 *q = av.par(), *x = av.mal(80); d->c = av.ctx(av.codec); x[0] = 2; memcpy(x + 4, G(i + 4), 4);
        *(u32 *)q = 1; *(u32 *)(q + 4) = *(u32 *)((u8 *)av.codec + 20); *(u8 **)(q + 16) = x; *(u32 *)(q + 24) = 12; *(u32 *)(q + 128) = 1; *(u32 *)(q + 132) = ch; *(u64 *)(q + 136) = ch == 1 ? 4 : 3; *(u32 *)(q + 152) = hz; *(u32 *)(q + 156) = b;
        int e = av.toctx(d->c, q); if (e >= 0) e = av.open(d->c, av.codec, 0); if (e < 0) { lg("ATRAC9 decoder: error %d", e); av.freec(&d->c); d->c = 0; }
    }
    static u32 said; if (!(said >> ch & 1)) said |= 1u << ch, lg("ATRAC9: %u channels, %u Hz, %u bytes for %u frames of %u samples", ch, hz, b, f, s);
    st_u32(p + 4, k + 1); st_u32(p + 16, b); st_u32(p + 28, s * f * ch * 2); st_u32(i + 8, ch); st_u32(i + 12, (u32)((u64)b * 8 * hz / (s * f))); st_u32(i + 16, hz); st_u32(i + 20, b); st_u32(i + 24, f); RET(0);
}
I(sceAudiodecDecodeNFrames) {
    u32 p = A(0), n = A(1), i = ld_u32(p + 36), ch, hz, b, f, s; if (!at9(G(i + 4), &ch, &hz, &b, &f, &s)) RET(0x807F0002u); u32 in = b / f * n, want = n * s, got = 0; s16 *o = G(ld_u32(p + 20)); DEC *d = decoder(p);
    if (d && d->c && in <= 65000) {
        memcpy(d->in, G(ld_u32(p + 8)), in); memset(d->in + in, 0, 64); *(u8 **)((u8 *)d->p + 24) = d->in; *(u32 *)((u8 *)d->p + 32) = in; int e = av.send(d->c, d->p);
        while (e >= 0 && got < want) { e = av.recv(d->c, d->f); if (e < 0) break; u8 *q = d->f; u32 m = *(u32 *)(q + 112); if (m > want - got) m = want - got; for (u32 k = 0; k < ch; k++) { const float *v = ((float **)q)[k]; for (u32 t = 0; t < m; t++) { float y = clampf(v[t] * 32768.0f, -32768, 32767); o[(got + t) * ch + k] = (s16)(y < 0 ? y - 0.5f : y + 0.5f); } } got += m; }
        static int said; if (!got && said < 10) said++, lg("ATRAC9: nothing decoded, error %d (%u bytes for %u frames)", e, in, n);
    }
    if (got < want) memset(o + got * ch, 0, (want - got) * ch * 2); st_u32(p + 12, in); st_u32(p + 24, want * ch * 2); RET(0);
}

/* ---- NGS. Every voice has parameter memory per module. Player (id 0x01015CE6, module 0): +8 four buffers {data, bytes, loops (16 bits, -1 = for ever), next (16 bits, -1 = end)},
   +38 Hz, +3C speed, +48 first byte, +4C channels, +4F type (0 = 16-bit samples, 1 = HEVAG), +51 first buffer. Filter (0x01015CEC, module 1): +8 {kind, Hz, Q, gain} x 4 for each channel. Reverb (0x01015CE7): module 1 as well. */
enum { MASTER = 0x10, SIMPLE = 0x20, REVERB = 0x30 }; enum { MAXG = 2048 };
typedef struct { s32 h[4]; s16 out[28]; } CHN;
typedef struct {
    u32 h, rack, idx, kind, par, state, buf, pos, loops, avail, at, bytes, samples, calls, bypass; float frac, last[2][4], lpz[2][2]; CHN ch[2]; float bus[2][MAXG]; float sHz, lHz; u64 hzT; int ducked, lognext;
} VOICE;
typedef struct { u32 used; VOICE *src, *dst; float m[4], now[4], sm[4], lm[4]; u64 mT; int fresh; } PATCH;
static VOICE *vc; static u32 nvc, gran = 256, nrack; static struct { u32 h, kind; } rack[64]; static PATCH pat[512]; static SRW ngs_lock; static s16 mout[MAXG * 2];
static VOICE *voice(u32 h) { u32 i = h - 0x4E470000u; return i < nvc ? vc + i : 0; }
I(sceNgsSystemGetRequiredMemorySize) { st_u32(A(1), 0x10000); RET(0); } I(sceNgsRackGetRequiredMemorySize) { st_u32(A(2), 0x4000); RET(0); }
I(sceNgsSystemInit) { u32 p = A(2); gran = ld_u32(p + 8); if (!gran || gran > MAXG) gran = 256; if (!vc) vc = VirtualAlloc(0, 256 * sizeof(VOICE), 0x3000, 4); lg("NGS: %u voices, %u samples at a time, %u Hz", ld_u32(p + 4), gran, ld_u32(p + 12)); st_u32(A(3), 0x4E530001); RET(0); }
I(sceNgsSystemSetFlags) { RET(0); } I(sceNgsSystemRelease) { RET(0); } I(sceNgsRackRelease) { RET(0); }
I(sceNgsVoiceDefGetMasterBuss) { RET(MASTER); } I(sceNgsVoiceDefGetSimpleVoice) { RET(SIMPLE); } I(sceNgsVoiceDefGetReverbBuss) { RET(REVERB); }
I(sceNgsRackInit) { AcquireSRWLockExclusive(&ngs_lock); u32 i = nrack < 63 ? nrack++ : 63; rack[i].h = 0x4E520000u + i; rack[i].kind = ld_u32(A(2)); st_u32(A(3), rack[i].h); ReleaseSRWLockExclusive(&ngs_lock); RET(0); }
I(sceNgsRackGetVoiceHandle) {
    u32 r = A(0), n = A(1), i; AcquireSRWLockExclusive(&ngs_lock); for (i = 0; i < nvc; i++) if (vc[i].rack == r && vc[i].idx == n) break;
    if (i == nvc) { if (nvc == 256) { ReleaseSRWLockExclusive(&ngs_lock); RET(0x804A0001u); } VOICE *v = vc + i; v->h = 0x4E470000u + i; v->rack = r; v->idx = n; v->kind = rack[(r - 0x4E520000u) & 63].kind; v->par = galloc(0x1000); memset(G(v->par), 0, 0x1000); v->bypass = 2; nvc++; }
    ReleaseSRWLockExclusive(&ngs_lock); st_u32(A(2), vc[i].h); RET(0);
}
I(sceNgsVoiceLockParams) { VOICE *v = voice(A(0)); if (!v || A(1) > 7) RET(0x804A0002u); st_u32(A(3), v->par + A(1) * 0x200); st_u32(A(3) + 4, 0x200); RET(0); } I(sceNgsVoiceUnlockParams) { RET(0); }
I(sceNgsVoiceSetParamsBlock) {      /* a row of { module, channel (-1 = all), id, size, values }; id and size belong to the parameters */
    VOICE *v = voice(A(0)); u32 p = A(1), left = A(2); if (A(3)) st_u32(A(3), 0); if (!v) RET(0x804A0002u);
    while (left >= 16) { u32 m = ld_u32(p), ch = ld_u32(p + 4), n = ld_u32(p + 12); if (m > 7 || n < 8 || n > left - 8 || n > 0x200) break; if (m == 1) v->bypass &= ~2u; memcpy(G(v->par + m * 0x200 + (ch < 2 && m == 1 ? ch * 0x48 : 0)), G(p + 8), n); if (m == 1 && ch > 1 && n <= 0x48) memcpy(G(v->par + 0x248), G(p + 8), n); p += 8 + n; left -= 8 + n; }
    RET(0);
}
I(sceNgsVoiceBypassModule) { VOICE *v = voice(A(0)); if (!v) RET(0x804A0002u); if (A(2)) v->bypass |= 1u << (A(1) & 7); else v->bypass &= ~(1u << (A(1) & 7)); RET(0); }
I(sceNgsPatchCreateRouting) {      /* { from, output, sub output, to, input } */
    VOICE *a = voice(ld_u32(A(0))), *b = voice(ld_u32(A(0) + 12)); if (!a || !b) RET(0x804A0002u); AcquireSRWLockExclusive(&ngs_lock); u32 i = 0; while (i < 512 && pat[i].used) i++; if (i < 512) { memset(&pat[i], 0, sizeof pat[i]); pat[i].src = a; pat[i].dst = b; pat[i].used = 1; } ReleaseSRWLockExclusive(&ngs_lock);
    if (i == 512) RET(0x804A0001u); st_u32(A(1), 0x4E500000u + i); RET(0);
}
I(sceNgsPatchRemoveRouting) { u32 i = A(0) - 0x4E500000u; if (i < 512) pat[i].used = 0; RET(0); }
I(sceNgsVoicePatchSetVolumesMatrix) { u32 i = A(0) - 0x4E500000u; if (i >= 512) RET(0x804A0002u); for (u32 k = 0; k < 4; k++) pat[i].m[k] = clampf(flt(A(1) + 4 * k), 0, 4); RET(0); }
static void rewind_(VOICE *v) { v->buf = ld_u8(v->par + 0x51) & 3; v->pos = ld_u32(v->par + 0x48); v->loops = v->avail = v->at = v->bytes = v->samples = v->calls = 0; v->frac = 1; memset(v->ch, 0, sizeof v->ch); memset(v->last, 0, sizeof v->last); memset(v->lpz, 0, sizeof v->lpz); }
/* soundlog.txt: the sounds started while (and 3 s after) the second fire aims, and every 0.5 s the voices playing (to find the hum) */
extern volatile u64 g_slow_at; static int slog = -1;
static void vlog(VOICE *v, const char *what) { float vm[4] = { 0 }; for (u32 i = 0; i < 512; i++) if (pat[i].used && pat[i].src == v) { for (u32 k = 0; k < 4; k++) vm[k] = pat[i].m[k]; break; } u32 p = v->par, b = p + 8 + 12 * (what[0] == 's' && what[1] == 't' ? ld_u8(p + 0x51) & 3 : v->buf); lg("[snd] %s voice %u: data %08x, %u bytes, loops %d, %.0f Hz x %.3f, %s %u ch, filter %.0f Hz, at %u, volume %.3f %.3f %.3f %.3f, is %08x%08x", what, (u32)(v - vc), ld_u32(b), ld_u32(b + 4), (s16)ld_u16(b + 8), flt(p + 0x38), flt(p + 0x3C), ld_u8(p + 0x4F) ? "HEVAG" : "PCM", ld_u8(p + 0x4C), v->bypass & 2 ? 0.0f : flt(p + 0x200 + 12), v->samples, vm[0], vm[1], vm[2], vm[3], gmem_ok(ld_u32(b) + 64, 8) ? ld_u32(ld_u32(b) + 64) : 0, gmem_ok(ld_u32(b) + 64, 8) ? ld_u32(ld_u32(b) + 68) : 0); }
static u32 slog_n; static int oldvs = -1;
static int slow_now(void) { if (slog < 0) slog = have("soundlog.txt"); return slog && g_slow_at && now_us() - g_slow_at < 3000000; }
I(sceNgsVoicePlay) { VOICE *v = voice(A(0)); if (!v) RET(0x804A0002u); if (oldvs < 0) oldvs = have("oldvolstart.txt"); if (v->kind == SIMPLE && (slow_now() || (slog > 0 && slog_n < 4000))) { slog_n++; vlog(v, "start"); v->lognext = 1; }      /* Dec 21: soundlog.txt logs every start (far gunshots ticking) */ AcquireSRWLockExclusive(&ngs_lock); if (v->kind == SIMPLE) { rewind_(v); v->sHz = v->lHz = 0; v->ducked = 0; for (u32 i = 0; i < 512; i++) if (pat[i].used && pat[i].src == v) { memcpy(pat[i].now, pat[i].m, 16); pat[i].fresh = !oldvs; memset(pat[i].sm, 0, 16); memset(pat[i].lm, 0, 16); } } v->state = (v->state & 0x20) | 1; ReleaseSRWLockExclusive(&ngs_lock); RET(0); }
I(sceNgsVoiceKill) { VOICE *v = voice(A(0)); if (v) { AcquireSRWLockExclusive(&ngs_lock); v->state = 0; ReleaseSRWLockExclusive(&ngs_lock); } RET(0); }
I(sceNgsVoicePause) { VOICE *v = voice(A(0)); if (v) v->state |= 0x20; RET(0); } I(sceNgsVoiceResume) { VOICE *v = voice(A(0)); if (v) v->state &= ~0x20u; RET(0); }
I(sceNgsVoiceGetInfo) { VOICE *v = voice(A(0)); if (!v) RET(0x804A0002u); u32 p = A(1); memset(G(p), 0, 24); st_u32(p, v->state & 1 ? v->state : 0); st_u32(p + 4, 2); st_u32(p + 12, 1); st_u32(p + 16, 2); st_u32(p + 20, v->calls); RET(0); }
I(sceNgsVoiceGetStateData) {
    VOICE *v = voice(A(0)); u32 o = A(2), n = A(3); if (!v || !o) RET(0x804A0002u); memset(G(o), 0, n); if (v->kind == MASTER) { memcpy(G(o), mout, n < gran * 4 ? n : gran * 4); RET(0); }
    if (v->kind == SIMPLE && A(1) == 0 && n >= 24) { st_u32(o, v->pos); st_u32(o + 4, v->buf); st_u32(o + 8, v->samples); st_u32(o + 12, v->bytes); st_u32(o + 16, v->samples); st_u32(o + 20, v->bytes); } RET(0);
}
static int refill(VOICE *v, u32 chn, u32 type) {                 /* decodes the next piece into ch[].out; 0 = the sound has ended */
    u32 step = type ? 16 * chn : 2 * chn;
    for (int tries = 0; tries < 10; tries++) {
        u32 b = v->par + 8 + 12 * v->buf, data = ld_u32(b), n = ld_u32(b + 4);
        if (data && v->pos + step <= n) {
            if (type) { for (u32 c = 0; c < chn; c++) { const u8 *s = G(data + v->pos + 16 * c); if (!gmem_ok(data + v->pos, step)) return 0; CHN *k = &v->ch[c]; const s16 *f = hevag[((u32)s[0] >> 4 | (s[1] & 0xF0u)) & 127]; u32 sh = s[0] & 15, fl = s[1] & 15;
                    for (u32 i = 0; i < 28; i++) { s32 q = s[2 + i / 2] >> (i & 1 ? 4 : 0) & 15; q = fl == 7 ? 0 : (s32)((u32)q << 28) >> 8 >> sh; q += (k->h[0] * f[0] + k->h[1] * f[1] + k->h[2] * f[2] + k->h[3] * f[3]) >> 5; q >>= 8; if (q > 32767) q = 32767; if (q < -32768) q = -32768; k->out[i] = (s16)q; k->h[3] = k->h[2]; k->h[2] = k->h[1]; k->h[1] = k->h[0]; k->h[0] = q; } }
                v->avail = 28; v->pos += step; v->bytes += step; }
            else { u32 m = (n - v->pos) / step; if (m > 28) m = 28; if (!gmem_ok(data + v->pos, m * step)) return 0; const s16 *s = G(data + v->pos); for (u32 i = 0; i < m; i++) for (u32 c = 0; c < chn; c++) v->ch[c].out[i] = s[i * chn + c]; v->avail = m; v->pos += m * step; v->bytes += m * step; }
            v->at = 0; return 1;
        }
        s32 loops = (s16)ld_u16(b + 8), next = (s16)ld_u16(b + 10); v->pos = 0; if (n >= step && data && (loops < 0 || v->loops < (u32)loops)) { v->loops++; continue; } v->loops = 0; if (next < 0 || next > 3) return 0; v->buf = (u32)next;
    }
    return 0;
}
/* The aim (second fire) lowers sounds by 5 semitones and halves them. Undone here, where they are played: a level or pitch that held 0.15 s outside
   the aim is "steady"; during the aim a pitch at steady x 0.749 (-5 semitones) gets the steady one back and a volume at half of steady the steady one.
   A sound started during the aim: a pitch that is a usual sample rate x 0.749 is raised, and its volume doubled. keepduck.txt = the game's sound. */
static int aim_duck(void) { extern volatile u64 g_slow_at; extern volatile int g_aim_snd; static int keep = -1; if (keep < 0) keep = have("keepduck.txt"); return !keep && (g_aim_snd || (g_slow_at && now_us() - g_slow_at < 300000)); }
static float fab(float x) { return x < 0 ? -x : x; }
static float duck_hz(VOICE *v, float hz) {
    const float K = 0.74915354f; u64 t = now_us(); int am = aim_duck();
    if (!am) { v->ducked = 0; if (hz != v->lHz) { v->lHz = hz; v->hzT = t; } else if (t - v->hzT > 150000) v->sHz = hz; return hz; }
    if (v->sHz > 0) { if (fab(hz - v->sHz * K) < v->sHz * 0.01f) { v->ducked = 1; static int n; if (n < 20) n++, lg("[duck] voice %u pitch %.0f back to %.0f", (u32)(v - vc), hz, v->sHz); return v->sHz; } { static int n; if (n < 20 && hz != v->sHz) n++, lg("[duck] voice %u pitch %.0f left (steady %.0f)", (u32)(v - vc), hz, v->sHz); } return hz; }
    static const float r[] = { 48000, 44100, 32000, 24000, 22050, 22000, 16000, 12000, 11025, 8000 }; float u = hz / K;
    for (u32 i = 0; i < sizeof r / sizeof *r; i++) if (fab(u - r[i]) < r[i] * 0.003f) { v->ducked = 1; return r[i]; }
    return hz;
}
static float duck_vol(PATCH *q, u32 k, float m) {
    u64 t = now_us(); if (!aim_duck()) { if (m != q->lm[k]) { q->lm[k] = m; q->mT = t; } else if (t - q->mT > 150000) q->sm[k] = m; return m; }
    if (q->sm[k] > 0) { int f = fab(m - q->sm[k] * 0.5f) <= q->sm[k] * 0.05f; static int n; if (n < 30 && m != q->sm[k]) n++, lg("[duck] voice %u volume %u %.3f %s (steady %.3f)", (u32)(q->src - vc), k, m, f ? "back up" : "left", q->sm[k]); return f ? q->sm[k] : m; }
    return q->src->ducked ? m * 2 : m;
}
static void play(VOICE *v) {
    u32 p = v->par, chn = ld_u8(p + 0x4C) == 2 ? 2 : 1, type = ld_u8(p + 0x4F); float sp = flt(p + 0x3C), step = clampf(duck_hz(v, flt(p + 0x38)) * (sp > 0 ? sp : 1) / 48000.0f, 0.0f, 16.0f); v->calls++; memset(v->bus, 0, sizeof v->bus);
    for (u32 i = 0; i < gran; i++) {
        while (v->frac >= 1) { if (v->at == v->avail && !refill(v, chn, type)) { v->state = 0; return; } for (u32 c = 0; c < chn; c++) { float *l = v->last[c]; l[0] = l[1]; l[1] = l[2]; l[2] = l[3]; l[3] = v->ch[c].out[v->at]; } v->at++; v->samples++; v->frac -= 1; }
        float t = v->frac; for (u32 c = 0; c < chn; c++) { float *l = v->last[c]; v->bus[c][i] = l[1] + 0.5f * t * (l[2] - l[0] + t * (2 * l[0] - 5 * l[1] + 4 * l[2] - l[3] + t * (3 * (l[1] - l[2]) + l[3] - l[0]))); } v->frac += step;
    }
    if (!(v->bypass & 2)) for (u32 c = 0; c < chn; c++) {        /* low-pass */
        u32 f = p + 0x200 + 0x48 * c; float hz = flt(f + 12), q = flt(f + 16); if (hz < 10 || hz > 21000) continue; float w = 3.14159265f * hz / 48000, s = sin_(w), k = sin_(1.57079633f - w) ; float sn = 2 * s * k, cs = 1 - 2 * s * s, al = sn / (2 * clampf(q, 0.3f, 10)), a0 = 1 / (1 + al), b1 = (1 - cs) * a0, b0 = b1 / 2, a1 = -2 * cs * a0, a2 = (1 - al) * a0, *z = v->lpz[c];
        for (u32 i = 0; i < gran; i++) { float x = v->bus[c][i], y = b0 * x + z[0]; z[0] = b1 * x - a1 * y + z[1]; z[1] = b0 * x - a2 * y; v->bus[c][i] = y; }
    }
    if (chn == 1) memset(v->bus[1], 0, sizeof v->bus[1]);
}
static void send(VOICE *v) {                                      /* adds a voice to what it is connected to; volumes move smoothly */
    if (v->lognext && v->calls >= 4) { v->lognext = 0; float pk = 0; for (u32 c = 0; c < 2; c++) for (u32 i = 0; i < gran; i++) { float a = v->bus[c][i] < 0 ? -v->bus[c][i] : v->bus[c][i]; if (a > pk) pk = a; } for (u32 i = 0; i < 512; i++) if (pat[i].used && pat[i].src == v) { lg("[snd] voice %u after %u blocks: volume %.3f %.3f %.3f %.3f, %.0f Hz, peak %.0f", (u32)(v - vc), v->calls, pat[i].m[0], pat[i].m[1], pat[i].m[2], pat[i].m[3], flt(v->par + 0x38), pk); break; } }
    for (u32 i = 0; i < 512; i++) if (pat[i].used && pat[i].src == v) { PATCH *q = &pat[i]; float g = 1.0f / (float)gran; int fr = q->fresh; q->fresh = 0; for (u32 k = 0; k < 4; k++) { float tm = duck_vol(q, k, q->m[k]); if (fr) q->now[k] = tm; float a = q->now[k], d = (tm - a) * g; const float *s = v->bus[k >> 1]; float *o = q->dst->bus[k & 1]; if (a != 0 || d != 0) for (u32 t = 0; t < gran; t++) o[t] += s[t] * (a + d * (float)t); q->now[k] = tm; } }
}
/* The reverb's loudness cap (Dec 20, user: a deafening noise in a tunnel while the creatures crawled): with a long decay (2.7 s, raised level) the eight echo loops
   build a steady sound up to ~8x. Past RLIM the reverb's output is turned down by its own peak (release ~40 ms); normal rooms stay under it. noreverblimit.txt = off. Log "[reverb]". */
#define RLIM 0.25f
static float renv[2]; static u32 rlim_n; static int rlim_off = -1;
static void reverb(VOICE *v) {      /* eight echoes side by side, then four that smear them (Schroeder / Moorer), set from the game's room values: +8 room, +C room at high Hz (1/100 dB), +10 decay s, +14 decay at high Hz, +20 reverb level, +24 its delay s */
    static const u16 cl[8] = { 1214, 1293, 1390, 1476, 1548, 1623, 1695, 1760 }, al[4] = { 605, 480, 371, 245 }; static float cb[2][8][1800], cz[2][8], ab[2][4][640], pre[8192]; static u32 ci[2][8], ai[2][4], pi; static float g, said = -1e9f; u32 p = v->par + 0x200; int set = ld_u32(p) == 0x01015CE7;
    float room = flt(p + 8) + flt(p + 0x20), dec = clampf(flt(p + 0x10), 0.1f, 20), want = !set || v->bypass & 2 || room <= -9000 ? 0 : clampf(exp2_(room * 0.0016609640f), 0, 2) * 0.06f, hf = clampf(1 - flt(p + 0x14), 0, 0.8f); u32 dl = (u32)(clampf(flt(p + 0x24), 0, 0.15f) * 48000); if (set && said != room) { static int n; said = room; if (n < 20) n++, lg("reverb: room %f, decay %f s, level %f, delay %f", flt(p + 8), dec, flt(p + 0x20), flt(p + 0x24)); }
    if (rlim_off < 0) { int have(const char *); rlim_off = have("noreverblimit.txt"); } { static u64 lr; if (rlim_n && now_us() - lr > 2000000) { lr = now_us(); lg("[reverb] turned down for %u samples in the last 2 s (room %f, decay %f s)", rlim_n, room, dec); rlim_n = 0; } }
    float fb[8]; for (u32 k = 0; k < 8; k++) fb[k] = exp2_(-9.9657843f * (float)cl[k] / 48000 / dec);
    for (u32 t = 0; t < gran; t++) {
        g += (want - g) * 0.0005f; pre[pi & 8191] = v->bus[0][t] + v->bus[1][t]; float in = pre[(pi - dl) & 8191]; pi++;
        for (u32 c = 0; c < 2; c++) { float o = 0; for (u32 k = 0; k < 8; k++) { u32 n = cl[k] + 25 * c, *i = &ci[c][k]; float y = cb[c][k][*i]; cz[c][k] = y * (1 - hf) + cz[c][k] * hf; cb[c][k][*i] = in + cz[c][k] * fb[k] + 1e-15f; if (++*i >= n) *i = 0; o += y; } for (u32 k = 0; k < 4; k++) { u32 n = al[k] + 25 * c, *i = &ai[c][k]; float y = ab[c][k][*i]; ab[c][k][*i] = o + y * 0.5f; if (++*i >= n) *i = 0; o = y - o; } float r = o * g, ar = r < 0 ? -r : r; if (ar > renv[c]) renv[c] = ar; else renv[c] *= 0.9995f; if (renv[c] > RLIM && !rlim_off) { r *= RLIM / renv[c]; rlim_n++; } v->bus[c][t] = r; }
    }
}
I(sceNgsSystemUpdate) {
    AcquireSRWLockExclusive(&ngs_lock); VOICE *m = 0, *r = 0; for (u32 i = 0; i < nvc; i++) if (vc[i].kind != SIMPLE) { memset(vc[i].bus, 0, sizeof vc[i].bus); if (vc[i].kind == MASTER) m = vc + i; else r = vc + i; }
    { static u64 last; if (slog > 0 && now_us() - last > (slow_now() ? 500000u : 2000000u)) { last = now_us(); lg("[snd] playing now:"); for (u32 i = 0; i < nvc; i++) if (vc[i].kind == SIMPLE && (vc[i].state & 0x21) == 1) vlog(vc + i, " "); } } for (u32 i = 0; i < nvc; i++) if (vc[i].kind == SIMPLE && (vc[i].state & 0x21) == 1) { play(vc + i); send(vc + i); } if (r && r->state & 1) { reverb(r); send(r); }
    if (m) for (u32 t = 0; t < gran; t++) for (u32 c = 0; c < 2; c++) { float x = m->bus[c][t], a = x < 0 ? -x : x; if (a > 26000) { a = 26000 + 6767 * (1 - 1 / (1 + (a - 26000) / 6767)); x = x < 0 ? -a : a; } mout[t * 2 + c] = (s16)x; }
    ReleaseSRWLockExclusive(&ngs_lock); RET(0);
}
