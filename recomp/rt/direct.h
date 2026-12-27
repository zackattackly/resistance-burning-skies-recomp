/* Direct connections between players (part of online.c): UDP hole punching, the same way as in our Brute Force port (punch.h there).
   1. STUN servers (Cloudflare, Google) tell which address and port the internet sees for our socket.
   2. Every 2 s each player sends that, his home address and a random token to the others through the room (frame kind 4).
   3. Both send pings to all of the other's addresses every 100 ms; each router lets answers in because its own PC sent first. An answer = open.
   4. The game's fast packets then go straight to that player, small ones with the two before them as spare copies against loss (numbers drop doubles).
   5. Silent for 1 s = through the room again, and trying anew. No way in 15 s = the room (again after 30 s). The reliable stream always uses the room.
   Packets count only with our token, which only players of the same room get. The log never shows an address. nodirect.txt = off; punchloss.txt = test aid, loses 1 in 8. */
typedef struct { u16 fam, port; u32 addr; u8 z[8]; } SIN;
typedef struct { u8 tok[8]; u32 on, st, nc; SIN cand[4], addr; u64 ann, p0, ping, rx, fail, upat; s32 rtt; u32 tx, hi, seen[256], nrx, spare; u32 hseq[2]; u16 hlen[2]; u8 hist[2][400]; } DP;      /* st: 1 trying, 2 open, 3 gave up */
static DP dp[M8]; static u8 dtok[8]; static u64 dsock = ~0ULL; static SIN d_pub, d_lan, d_stun[2]; static int d_npub, d_off, d_loss; static u32 d_tx, d_rx;
static int (__stdcall *s_sendto)(u64, const void *, int, int, const SIN *, int), (__stdcall *s_recvfrom)(u64, void *, int, int, SIN *, int *);
static void d_to(const void *b, int n, const SIN *a) { if (d_loss) { static u32 r; r = r * 1664525u + 1013904223u; if (r >> 29 == 0) return; } s_sendto(dsock, b, n, 0, a, 16); }
static void d_reset(int s) { memset(dp + s, 0, sizeof *dp); }
static void d_cand(DP *p, SIN a) { if (!a.addr || !a.port) return; for (u32 i = 0; i < p->nc; i++) if (p->cand[i].addr == a.addr && p->cand[i].port == a.port) return; memset(a.z, 0, 8); p->cand[p->nc < 4 ? p->nc++ : 3] = a; }
static void d_announced(int s, const u8 *d, u32 n) {      /* lock held */
    if (d_off || n < 20 || !mb[s].id) return; DP *p = dp + s; u64 now = now_us(); if (!p->on || memcmp(p->tok, d, 8)) { d_reset(s); memcpy(p->tok, d, 8); p->on = 1; p->st = 1; p->p0 = now; }
    SIN a = { 2 }; memcpy(&a.addr, d + 8, 4); memcpy(&a.port, d + 12, 2); d_cand(p, a); memcpy(&a.addr, d + 14, 4); memcpy(&a.port, d + 18, 2); d_cand(p, a); p->ann = now; if (p->st == 3 && now - p->fail > 30000000) p->st = 1, p->p0 = now; }
static void d_head(u8 *b, int ty, DP *p) { b[0] = 'R'; b[1] = 'B'; b[2] = 'S'; b[3] = 'Q'; b[4] = (u8)ty; b[5] = (u8)slot_of(room.me); memcpy(b + 6, p->tok, 8); memcpy(b + 14, dtok, 8); }
enum { HQ = 22 };
static void d_ping(DP *p, const SIN *a, int ty, u64 t) { u8 b[HQ + 8]; d_head(b, ty, p); memcpy(b + HQ, &t, 8); d_to(b, HQ + 8, a); }
static int d_send(u32 s, u32 port, const u8 *f, u32 n) {      /* a fast packet of the game; 1 = went directly. Lock held. Copies: number u32, port u16, length u16, bytes; oldest first */
    DP *p = dp + s; if (p->st != 2 || n > 1300) return 0; static u8 b[1500]; d_head(b, 3, p); u32 o = HQ;
    for (u32 k = 1; k <= 2; k++) { u32 j = (p->tx + k) & 1; if (!p->hseq[j] || o + 8 + p->hlen[j] + 8 + n > 1250) continue; memcpy(b + o, p->hist[j], 8 + p->hlen[j]); o += 8 + p->hlen[j]; }
    u32 q = ++p->tx; u8 *c = b + o; memcpy(c, &q, 4); c[4] = (u8)port; c[5] = (u8)(port >> 8); c[6] = (u8)n; c[7] = (u8)(n >> 8); memcpy(c + 8, f, n); o += 8 + n; u32 j = q & 1; if (n + 8 <= 400) { p->hseq[j] = q; p->hlen[j] = (u16)n; memcpy(p->hist[j], c, 8 + n); } else p->hseq[j] = 0;
    d_tx++; d_to(b, (int)o, &p->addr); return 1; }
static void dg_put(u32 s, u32 port, const u8 *d, u32 l) { if (l > 1500) return; if (dg_wr - dg_rd >= 512) dg_rd++, drop_n++; DG *g = dg + (dg_wr++ & 511); g->at = dg_due(); g->src = (u8)s; g->port = (u16)port; g->len = (u16)l; memcpy(g->d, d, l); }
static void d_stunned(const u8 *b, int n) { if (b[0] != 1 || b[1] != 1 || memcmp(b + 12, dtok, 8) || b[11] > 1) return; static u32 port[2], got, told;
    for (int o = 20; o + 12 <= n;) { u32 ty = (u32)b[o] << 8 | b[o + 1], l = (u32)b[o + 2] << 8 | b[o + 3]; if ((ty == 0x20 || ty == 1) && b[o + 5] == 1) { u8 a[6]; memcpy(a, b + o + 6, 6); if (ty == 0x20) { static const u8 x[6] = { 0x21, 0x12, 0x21, 0x12, 0xA4, 0x42 }; for (int i = 0; i < 6; i++) a[i] ^= x[i]; } L(); memcpy(&d_pub.port, a, 2); memcpy(&d_pub.addr, a + 2, 4); d_npub = 1; U(); port[b[11]] = d_pub.port; got |= 1u << b[11]; break; } o += 4 + (int)((l + 3) & ~3u); }
    if (got == 3 && !told) { told = 1; NLOG("hole punch: %s", port[0] == port[1] ? "easy (the same port for two servers)" : "hard (the router gives every server another port): may stay on the server"); } }
static void d_in(const u8 *b, int n, const SIN *f, u64 now) {
    if (n >= 20 && b[4] == 0x21 && b[5] == 0x12 && b[6] == 0xA4 && b[7] == 0x42) { d_stunned(b, n); return; } if (n < HQ || memcmp(b, "RBSQ", 4) || memcmp(b + 6, dtok, 8) || b[5] >= M8) return;
    L(); DP *p = dp + b[5]; if (room.in && p->on && !memcmp(p->tok, b + 14, 8)) { u64 t; if (n >= HQ + 8) memcpy(&t, b + HQ, 8);
        if (b[4] == 1 && n >= HQ + 8) { d_cand(p, *f); d_ping(p, f, 2, t); if (p->st == 2 && p->addr.addr == f->addr && p->addr.port == f->port) p->rx = now; }
        else if (b[4] == 2 && n >= HQ + 8) { p->rx = now; p->rtt = (s32)((now - t) / 1000); if (p->st != 2) { p->st = 2; p->addr = *f; p->upat = now; NLOG("hole punch: direct connection to place %d is open, round trip %d ms", b[5], p->rtt); } }
        else if (b[4] == 3 && p->st) { p->rx = now; for (int o = HQ; o + 8 <= n;) { u32 q; memcpy(&q, b + o, 4); u32 l = (u32)b[o + 6] | b[o + 7] << 8; if (o + 8 + (int)l > n) break; int last = o + 8 + (int)l == n; if (q && p->seen[q & 255] != q && (s32)(p->hi - q) < 200) { p->seen[q & 255] = q; if ((s32)(q - p->hi) > 0) p->hi = q; if (!last) p->spare++; p->nrx++; d_rx++; dg_put(b[5], (u32)b[o + 4] | b[o + 5] << 8, b + o + 8, l); } o += 8 + (int)l; } } }
    U(); }
static u32 d_thread(void *x) {
    (void)x; void *m = LoadLibraryExA("ws2_32.dll", 0, 0x800); if (!m) { d_off = 1; return 0; }
#define S(r, v, nm, a) r (__stdcall *v) a = (r (__stdcall *) a)GetProcAddress(m, nm)
    S(int, wsas, "WSAStartup", (u16, void *)); S(u64, sock, "socket", (int, int, int)); S(int, bind_, "bind", (u64, const SIN *, int)); S(int, sopt, "setsockopt", (u64, int, int, const void *, int)); S(int, conn, "connect", (u64, const SIN *, int)); S(int, gsn, "getsockname", (u64, SIN *, int *)); S(int, clos, "closesocket", (u64)); S(u8 *, ghbn, "gethostbyname", (const char *)); S(int, ioc, "WSAIoctl", (u64, u32, void *, u32, void *, u32, u32 *, void *, void *));
#undef S
    s_sendto = (void *)GetProcAddress(m, "sendto"); s_recvfrom = (void *)GetProcAddress(m, "recvfrom"); static u8 wd[512]; if (!wsas || wsas(0x202, wd) || (dsock = sock(2, 2, 17)) == ~0ULL) { d_off = 1; NLOG("hole punch: no UDP socket, the server carries everything"); return 0; }
    SIN any = { 2 }, me = { 0 }; bind_(dsock, &any, 16); int ln = 16; gsn(dsock, &me, &ln); u32 ms = 10, big = 1 << 20, no = 0, br; sopt(dsock, 0xFFFF, 0x1006, &ms, 4); sopt(dsock, 0xFFFF, 0x1002, &big, 4); sopt(dsock, 0xFFFF, 0x1001, &big, 4); ioc(dsock, 0x9800000C, &no, 4, 0, 0, &br, 0, 0);      /* no error for a dead address */
    u64 t = sock(2, 2, 17); SIN cf = { 2, 0x3500, 0x01010101 }; ln = 16; SIN la = { 0 }; if (!conn(t, &cf, 16) && !gsn(t, &la, &ln)) { la.port = me.port; L(); d_lan = la; U(); } clos(t);      /* our home address: nothing is sent by this */
    static const char *const h[2] = { "stun.cloudflare.com", "stun.l.google.com" }; for (int i = 0; i < 2; i++) { u8 *e = ghbn(h[i]); u8 **l = e ? *(u8 ***)(e + 24) : 0; if (l && l[0]) { d_stun[i].fam = 2; d_stun[i].port = i ? 0x664B : 0x960D; memcpy(&d_stun[i].addr, l[0], 4); } }
    static u8 b[2048]; u64 st = 0, an = 0; for (;;) {
        SIN f; ln = 16; int n = s_recvfrom(dsock, b, sizeof b, 0, &f, &ln); u64 now = now_us(); if (n > 0) d_in(b, n, &f, now); if (!room.in) { Sleep(20); }
        if (!st || now - st > 30000000) { st = now; for (int i = 0; i < 2; i++) if (d_stun[i].fam) { u8 r[20] = { 0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42, 'R', 'B', 'S', (u8)i }; memcpy(r + 12, dtok, 8); s_sendto(dsock, r, 20, 0, d_stun + i, 16); } }
        L(); if (room.in) { int say = now - an > 2000000; if (say) an = now; for (int s = 0; s < M8; s++) { if (!mb[s].id || mb[s].id == room.me) continue; DP *p = dp + s;
            if (say) { u8 a[20]; memcpy(a, dtok, 8); memcpy(a + 8, &d_pub.addr, 4); memcpy(a + 12, &d_pub.port, 2); memcpy(a + 14, &d_lan.addr, 4); memcpy(a + 18, &d_lan.port, 2); put_frame((u32)s, 4, 0, a, 20); }
            if (p->st == 1) { if (now - p->p0 > 15000000) { p->st = 3; p->fail = now; NLOG("hole punch: no direct way to place %d in 15 s, the server carries the game (tried again in 30 s)", s); } else if (now - p->ping > 100000) { p->ping = now; for (u32 k = 0; k < p->nc; k++) d_ping(p, p->cand + k, 1, now); } }
            else if (p->st == 2) { if (now - p->rx > 1000000) { p->st = 1; p->p0 = now; NLOG("hole punch: direct connection to place %d lost after %u s, the server carries the game", s, (u32)((now - p->upat) / 1000000)); } else if (now - p->ping > 250000) { p->ping = now; d_ping(p, &p->addr, 1, now); } } } } U(); }
}
static void d_start(void) { static int on; if (on) return; on = 1; char t[8]; char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), "nodirect.txt", 20); if (GetFileAttributesA(b) != ~0u) { d_off = 1; NLOG("hole punch: off (nodirect.txt)"); return; } scopy(b, g_root, 300); scopy(b + slen(b), "punchloss.txt", 20); d_loss = GetFileAttributesA(b) != ~0u; (void)t; rnd(dtok, 8); CreateThread(0, 0, d_thread, 0, 0, 0); }
