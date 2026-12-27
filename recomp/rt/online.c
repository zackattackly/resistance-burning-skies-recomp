/* Online play. The game's matchmaking runs on Sony's servers; here its system functions (sceNpMatching2, sceRudp, UDP sockets, the sign-in) are
   answered with our own server: dist\online\worker.js on Cloudflare. One WebSocket per room carries everything; the server passes packets on.
   - ..\..\online.txt: the server's address and path (not in the project's public parts). Without it going online says "no network".
   - gamertag.txt: the player's name and a random number that proves it is this PC's. Nothing else about the player or the PC is sent.
   - Players in a room have ids (place + 1) * 16 + count, as the game expects (it reads the place back from them), and made-up addresses 10.77.0.<place + 1>.
   - Answers and events are kept in a queue and given to the game in sceNpCheckCallback, on its own thread.
   Structures of the game's calls: see the put_* functions; offsets were read from the game's code (81206xxx, 81207xxx). Log lines: [online]. */
#include "rt.h"
void fmtname(char *b, const char *f, ...);      /* render.c */
char on_tag[17], on_id[33]; volatile int on_tag_ask;
static SRW nl; static u32 on_n;
#define L() AcquireSRWLockExclusive(&nl)
#define U() ReleaseSRWLockExclusive(&nl)
#define NLOG(...) do { if (on_n < 600) { on_n++; lg("[online] " __VA_ARGS__); } } while (0)

/* ---- the gamertag */
int on_tag_ok(const char *t) { u32 n = slen(t); if (n < 3 || n > 16) return 0; for (u32 i = 0; i < n; i++) { char c = t[i], l = c | 32; if (!(l >= 'a' && l <= 'z') && (!i || (!(c >= '0' && c <= '9') && c != '-' && c != '_'))) return 0; } return 1; }
static u32 rdfile(const char *rel, char *o, u32 max) { char b[400]; u32 n = 0; scopy(b, g_root, 300); scopy(b + slen(b), rel, 90); HANDLE f = CreateFileA(b, 0x80000000u, 3, 0, 3, 0, 0); if (f == (HANDLE)-1) return 0; ReadFile(f, o, max - 1, &n, 0); CloseHandle(f); o[n] = 0; return n; }
void on_save(void) { char b[400], t[60]; u32 n; scopy(b, g_root, 300); scopy(b + slen(b), "gamertag.txt", 20); scopy(t, on_tag, 17); scopy(t + slen(t), "\r\n", 3); scopy(t + slen(t), on_id, 33); scopy(t + slen(t), "\r\n", 3); HANDLE f = CreateFileA(b, 0x40000000u, 0, 0, 2, 0x80, 0); if (f == (HANDLE)-1) { lg("[gamertag] gamertag.txt could not be written"); return; } WriteFile(f, t, slen(t), &n, 0); CloseHandle(f); }
static void rnd(void *p, u32 n) { static u8 (*f)(void *, u32); if (!f) f = (u8 (*)(void *, u32))GetProcAddress(LoadLibraryExA("advapi32.dll", 0, 0x800), "SystemFunction036"); if (!f || !f(p, n)) for (u32 i = 0; i < n; i++) { s64 q; QueryPerformanceCounter(&q); ((u8 *)p)[i] = (u8)(q * 0x9E3779B1u >> 13); } }
void on_start(void) {      /* before the first picture (main.c) */
    char t[80]; u32 n = rdfile("gamertag.txt", t, sizeof t), i = 0, k = 0; char a[17] = { 0 }; while (i < n && t[i] > ' ' && k < 16) a[k++] = t[i++]; while (i < n && t[i] <= ' ') i++; k = 0; while (i < n && k < 32 && ((t[i] >= '0' && t[i] <= '9') || (t[i] >= 'a' && t[i] <= 'f'))) on_id[k++] = t[i++];
    if (on_tag_ok(a) && k == 32) scopy(on_tag, a, 17); else { u8 r[16]; rnd(r, 16); for (int j = 0; j < 16; j++) { on_id[2 * j] = "0123456789abcdef"[r[j] >> 4]; on_id[2 * j + 1] = "0123456789abcdef"[r[j] & 15]; } on_id[32] = 0; }
    lg("[gamertag] %s", on_tag[0] ? "there is one" : "none yet: asked for when Multiplayer is chosen");
}

/* ---- https and the WebSocket (WinHTTP, loaded at run time) */
#define FNS(X) X(HANDLE, Open, (const u16 *, u32, const u16 *, const u16 *, u32)) X(int, SetTimeouts, (HANDLE, s32, s32, s32, s32)) X(HANDLE, Connect, (HANDLE, const u16 *, u16, u32)) X(HANDLE, OpenRequest, (HANDLE, const u16 *, const u16 *, const u16 *, const u16 *, const u16 **, u32)) \
    X(int, SendRequest, (HANDLE, const u16 *, u32, void *, u32, u32, u64)) X(int, ReceiveResponse, (HANDLE, void *)) X(int, QueryHeaders, (HANDLE, u32, const u16 *, void *, u32 *, u32 *)) X(int, ReadData, (HANDLE, void *, u32, u32 *)) X(int, CloseHandle, (HANDLE)) X(int, SetOption, (HANDLE, u32, void *, u32)) \
    X(HANDLE, WebSocketCompleteUpgrade, (HANDLE, u64)) X(u32, WebSocketSend, (HANDLE, u32, void *, u32)) X(u32, WebSocketReceive, (HANDLE, void *, u32, u32 *, u32 *)) X(u32, WebSocketClose, (HANDLE, u16, void *, u32))
#define D(r, n, a) static r (*h##n) a;
FNS(D)
#undef D
static u16 on_host[120], on_path[200]; static HANDLE on_ses, on_con; static SRW ol;
static int net_open(void) {      /* the connection's handles, made once */
    AcquireSRWLockExclusive(&ol); static int st; if (!st) { st = -1; void *m = LoadLibraryExA("winhttp.dll", 0, 0x800); int ok = m != 0;
#define D(r, n, a) h##n = m ? (r (*) a)GetProcAddress(m, "WinHttp" #n) : 0; ok &= h##n != 0;
        FNS(D)
#undef D
        char t[400]; u32 i = 0, k = 0; if (!rdfile("..\\..\\online.txt", t, sizeof t) && !rdfile("online.txt", t, sizeof t)) { ok = 0; lg("[online] online.txt is missing: no online play"); } else { while (t[i] > ' ' && k < 119) on_host[k++] = (u8)t[i++]; while (t[i] && t[i] <= ' ') i++; k = 0; while (t[i] > ' ' && k < 100) on_path[k++] = (u8)t[i++]; on_path[k] = 0; }
        static const u16 ag[] = { 'R', 'e', 'c', 'o', 'm', 'p', 0 }; if (ok && (on_ses = hOpen(ag, 4, 0, 0, 0))) { hSetTimeouts(on_ses, 10000, 10000, 10000, 10000); on_con = hConnect(on_ses, on_host, 443, 0); } if (on_con) st = 1; }
    int r = st == 1; ReleaseSRWLockExclusive(&ol); return r;
}
static void url(u16 *o, const char *more) { u32 k = 0; while (on_path[k]) o[k] = on_path[k], k++; while (*more && k < 398) o[k++] = (u8)*more++; o[k] = 0; }
static u32 get(const char *what, u8 *o, u32 max) {      /* one page; its length, 0 = no answer */
    if (!net_open()) return 0; u16 w[400]; url(w, what); u32 got = 0, n = 0, st = 0, sl = 4; HANDLE r = hOpenRequest(on_con, 0, w, 0, 0, 0, 0x00800000);
    if (r && hSendRequest(r, 0, 0, 0, 0, 0, 0) && hReceiveResponse(r, 0) && hQueryHeaders(r, 19 | 0x20000000, 0, &st, &sl, 0) && st == 200) while (got < max && hReadData(r, o + got, max - got, &n) && n) got += n;
    if (!got) NLOG("no answer from the server (status %u, error %u)", st, GetLastError()); if (r) hCloseHandle(r); return got;
}
int on_claim(void) { char w[120], a[32] = { 0 }; scopy(w, "/claim?tag=", 20); scopy(w + slen(w), on_tag, 17); scopy(w + slen(w), "&id=", 5); scopy(w + slen(w), on_id, 33); u32 n = get(w, (u8 *)a, 31); return !n ? -1 : a[0] == 'o' ? 1 : a[0] == 't' ? 0 : -1; }

/* ---- the room this PC is in */
enum { M8 = 8, RBUF = 1 << 20 };
typedef struct { u32 id, team, join, open; char tag[17]; u8 *r; u32 rd, wr; } MEM;      /* r: the reliable stream from this player (length u16 + bytes), open: that player has opened it */
static MEM mb[M8]; static struct { int in; u64 id; u32 me, owner, max, flag, serial; } room; static struct { u32 id, num; } attr[16]; static u32 nattr; static u8 abin[256]; static u32 nabin; static volatile s32 ping_ms = -1;
typedef struct { u32 kind, req, cb, arg, err, a, b, serial; MEM m; } EV; static EV evq[256]; static u32 ev_rd, ev_wr;      /* for the game */
enum { E_CTX, E_ROOMEV, E_SIG, E_WORLDS, E_CREATE, E_JOIN, E_SEARCH, E_EXT, E_DONE, E_PASS };
static void ev(EV e) { if (ev_wr - ev_rd < 256) evq[ev_wr++ & 255] = e; }      /* with the lock held */
typedef struct { u64 at; u8 src; u16 port, len; u8 d[1500]; } DG; static DG dg[512]; static u32 dg_rd, dg_wr;
/* test aid, test runs only: netlag.txt N = fast packets come N to 3 N ms late, unevenly, in order */
static u64 dg_due(void) { static int lag = -1; static u32 q = 1; static u64 l; if (lag < 0) { char b[16] = { 0 }; u32 got = 0; lag = 0; HANDLE h = GetFileAttributesA("timelimit.txt") == ~0u ? (HANDLE)-1 : CreateFileA("netlag.txt", 0x80000000u, 3, 0, 3, 0, 0); if (h != (HANDLE)-1) { ReadFile(h, b, 15, &got, 0); CloseHandle(h); for (char *c = b; *c >= '0' && *c <= '9'; c++) lag = lag * 10 + *c - '0'; } }
    if (!lag) return 0; q = q * 1103515245u + 12345u; u64 t = now_us() + (u64)lag * 1000 + (q >> 8) % ((u32)lag * 2000); if (t < l) t = l; return l = t; }
static int dg_ready(void) { return dg_rd != dg_wr && (!dg[dg_rd & 511].at || dg[dg_rd & 511].at <= now_us()); }
static u8 *ob, *oc; static u32 on_len, last_data = ~0u; enum { OMAX = 1 << 20 }; static HANDLE o_ev;      /* messages to send: length u32 + bytes; last_data: where the last one begins if frames can still be added */
static HANDLE ws; static volatile u32 ws_serial; static u32 sent_n, got_n, sent_b, got_b, drop_n;
static int slot_of(u32 id) { return id >= 16 && id < 16 * 9 ? (int)(id >> 4) - 1 : -1; }
static void put_msg(const u8 *m, u32 n) { if (!ob || on_len + n + 4 > OMAX) return; memcpy(ob + on_len, &n, 4); memcpy(ob + on_len + 4, m, n); on_len += 4 + n; last_data = ~0u; SetEvent(o_ev); }
static void put_frame(u32 slot, u32 kind, u32 port, const void *d, u32 n) {      /* lock held */
    if (!ob || !room.in || on_len + n + 16 > OMAX) { drop_n++; return; } u32 l; if (last_data != ~0u) { memcpy(&l, ob + last_data, 4); if (l > 8000) last_data = ~0u; } if (last_data == ~0u) { last_data = on_len; l = 1; memcpy(ob + on_len, &l, 4); ob[on_len + 4] = 2; on_len += 5; }
    u8 *p = ob + on_len; p[0] = (u8)slot; p[1] = (u8)kind; p[2] = (u8)port; p[3] = (u8)(port >> 8); p[4] = (u8)n; p[5] = (u8)(n >> 8); memcpy(p + 6, d, n); on_len += 6 + n; memcpy(&l, ob + last_data, 4); l += 6 + n; memcpy(ob + last_data, &l, 4); sent_n++; sent_b += n; SetEvent(o_ev);
}
static void mem_reset(MEM *m) { u8 *r = m->r; memset(m, 0, sizeof *m); m->r = r; }
static const u8 *rmem(const u8 *p, MEM *m) { memset(m, 0, sizeof *m); m->id = (u32)p[0] | p[1] << 8; m->team = p[2]; memcpy(m->tag, p + 3, 16); memcpy(&m->join, p + 19, 4); return p + 23; }
static void set_mem(const MEM *n) { int s = slot_of(n->id); if (s < 0) return; MEM *m = mb + s; mem_reset(m); u8 *r = m->r; *m = *n; m->r = r ? r : VirtualAlloc(0, RBUF, 0x3000, 4); }
static void rb_put(MEM *m, const u8 *d, u32 n) { if (!m->r || !n || n > 0xFFFF || m->wr - m->rd + n + 2 > RBUF) { drop_n++; return; } m->r[m->wr & (RBUF - 1)] = (u8)n; m->r[(m->wr + 1) & (RBUF - 1)] = (u8)(n >> 8); for (u32 i = 0; i < n; i++) m->r[(m->wr + 2 + i) & (RBUF - 1)] = d[i]; m->wr += n + 2; }      /* each message keeps its length: the game handles one message per read (glued together, all but the first were lost) */
#include "direct.h"
static void dead_all(void) {      /* the room is gone (connection lost, or thrown out): the game hears it as "room destroyed" */
    if (room.in) { ev((EV){ .kind = E_ROOMEV, .a = 0x1103, .serial = room.serial }); room.in = 0; } for (int s = 0; s < M8; s++) mem_reset(mb + s), d_reset(s); }
static void frames(const u8 *p, u32 n) {
    while (n >= 6) { u32 s = p[0], k = p[1], port = (u32)p[2] | p[3] << 8, l = (u32)p[4] | p[5] << 8; if (l + 6 > n || s >= M8) return; const u8 *d = p + 6; got_n++; got_b += l; MEM *m = mb + s;
        if (k == 0) dg_put(s, port, d, l); else if (k == 4) d_announced((int)s, d, l);
        else if (k == 1) { m->open = 1; m->rd = m->wr = 0; } else if (k == 2) rb_put(m, d, l); else if (k == 3) m->open = 0;
        p += 6 + l; n -= 6 + l; } }
static void message(const u8 *p, u32 n, EV *join, u32 serial) {      /* from the server, lock held */
    if (!n) return; if (p[0] == 0x82) { frames(p + 1, n - 1); return; }
    if (p[0] == 0x87 && n >= 9) { u64 t; memcpy(&t, p + 1, 8); ping_ms = (s32)((now_us() - t) / 1000); return; }
    if (p[0] == 0x80 && n >= 2) { NLOG("the server refused (reason %u)", p[1]); join->err = p[1] == 1 ? 0x80550D19u : 0x80550D13u; return; }      /* the two errors the game knows: room full, no such room */
    if (p[0] == 0x81 && n >= 11) { room.me = (u32)p[1] | p[2] << 8; room.owner = (u32)p[3] | p[4] << 8; room.max = p[5]; memcpy(&room.flag, p + 6, 4); u32 k = p[10]; if (n < 11 + 23 * k) return; for (int s = 0; s < M8; s++) mem_reset(mb + s), d_reset(s); const u8 *q = p + 11; room.in = 1; room.serial = serial; dg_rd = dg_wr;
        NLOG("in the room: %u of %u players, our id %x, host %x", k, room.max, room.me, room.owner); ev(*join); join->req = 0; join->cb = 0; for (u32 i = 0; i < k; i++) { MEM m; q = rmem(q, &m); set_mem(&m); if (m.id != room.me) ev((EV){ .kind = E_SIG, .a = m.id, .b = 0x5102, .serial = serial }); } return; }
    if (!room.in) return;
    if (p[0] == 0x83 && n >= 24) { MEM m; rmem(p + 1, &m); set_mem(&m); if (slot_of(m.id) >= 0) d_reset(slot_of(m.id)); NLOG("a player joined (id %x)", m.id); ev((EV){ .kind = E_ROOMEV, .a = 0x1101, .m = m, .serial = serial }); ev((EV){ .kind = E_SIG, .a = m.id, .b = 0x5102, .serial = serial }); }
    else if (p[0] == 0x84 && n >= 4) { int s = slot_of((u32)p[1] | p[2] << 8); if (s < 0 || !mb[s].id) return; MEM m = mb[s]; mem_reset(mb + s); d_reset(s); NLOG("a player left (id %x)", m.id); ev((EV){ .kind = E_ROOMEV, .a = 0x1102, .b = p[3], .m = m, .serial = serial }); }
    else if (p[0] == 0x85 && n >= 5) { u32 was = (u32)p[1] | p[2] << 8; room.owner = (u32)p[3] | p[4] << 8; NLOG("new host: %x", room.owner); ev((EV){ .kind = E_ROOMEV, .a = 0x1105, .b = was, .arg = room.owner, .serial = serial }); }
    else if (p[0] == 0x86) { NLOG("removed from the room by the host"); dead_all(); }
}
typedef struct { u32 serial, n; u64 id; EV join; u8 hello[600]; } SES;
static u32 sender(void *p) { u32 me = (u32)(u64)p; u64 pt = 0; while (ws_serial == me) { WaitForSingleObject(o_ev, 500); if (now_us() - pt > 2000000) { pt = now_us(); u8 m[9] = { 7 }; memcpy(m + 1, &pt, 8); L(); if (ws_serial == me) put_msg(m, 9); U(); }
        for (;;) { L(); if (ws_serial != me) { U(); return 0; } u32 n = on_len; u8 *t = ob; ob = oc; oc = t; on_len = 0; last_data = ~0u; HANDLE w = ws; U(); if (!n || !w) break; for (u32 i = 0; i < n;) { u32 l; memcpy(&l, t + i, 4); if (hWebSocketSend(w, 0, t + i + 4, l)) return 0; i += 4 + l; } } } return 0; }
static u32 session(void *p) {      /* the thread of one room, from hello to the end */
    SES *s = p; char w[40]; scopy(w, "/room/", 8); for (int i = 0; i < 16; i++) w[6 + i] = "0123456789abcdef"[s->id >> (60 - 4 * i) & 15]; w[22] = 0; u16 u[400]; HANDLE r = 0, h = 0; EV j = s->join; j.err = 0x80550605u; const char *step = "start"; static u8 *rb; u32 e = 0;
    if (net_open()) { url(u, w); step = "request"; r = hOpenRequest(on_con, 0, u, 0, 0, 0, 0x00800000); if (r && hSetOption(r, 114, 0, 0) && (step = "send", hSendRequest(r, 0, 0, 0, 0, 0, 0)) && (step = "answer", hReceiveResponse(r, 0)) && (step = "upgrade", h = hWebSocketCompleteUpgrade(r, 0)) != 0) step = "hello"; else e = GetLastError(); if (r) hCloseHandle(r); }
    if (h && !hWebSocketSend(h, 0, s->hello, s->n)) { L(); int live = ws_serial == s->serial; if (live) ws = h; U(); if (live) { CreateThread(0, 0, sender, (void *)(u64)s->serial, 0, 0); step = "play"; } u8 *b = VirtualAlloc(0, 1 << 20, 0x3000, 4); u32 n = 0; j.err = 0;
        while (live && b) { u32 got = 0, ty = 0; e = hWebSocketReceive(h, b + n, (1 << 20) - n, &got, &ty); if (ws_serial != s->serial) break; if (e == 12002) continue; if (e || ty == 4) break; n += got; if (ty == 1) { if (n >= 1 << 20) break; continue; } if (ty == 0) { L(); if (ws_serial == s->serial) message(b, n, &j, s->serial); U(); if (j.err) break; } n = 0; }
        if (b) VirtualFree(b, 0, 0x8000); }
    (void)rb; L(); if (ws_serial == s->serial) { ws_serial++; ws = 0; NLOG("the room connection ended (at %s, error %u)", step, e); if (j.cb) { if (!j.err) j.err = 0x80550605u; j.serial = 0; ev(j); } dead_all(); } U();
    if (h) { hWebSocketClose(h, 1000, 0, 0); hCloseHandle(h); } VirtualFree(s, 0, 0x8000); return 0;
}
static void leave(void) { L(); ws_serial++; ws = 0; room.in = 0; on_len = 0; last_data = ~0u; for (int s = 0; s < M8; s++) mem_reset(mb + s), d_reset(s); U(); if (o_ev) SetEvent(o_ev); }      /* the session thread sees the new number and closes; the server tells the others */
static void enter(SES *s) { d_start(); leave(); L(); if (!ob) { ob = VirtualAlloc(0, OMAX, 0x3000, 4); oc = VirtualAlloc(0, OMAX, 0x3000, 4); o_ev = CreateEventA(0, 0, 0, 0); } s->serial = ++ws_serial; s->join.serial = s->serial; U(); CreateThread(0, 0, session, s, 0, 0); }
static u32 hello(u8 *o, int create, u32 max, u32 flag) { u32 n = 0; memset(o, 0, 64); o[n++] = 1; o[n++] = 1; memcpy(o + n, on_tag, slen(on_tag)); n += 16; for (int i = 0; i < 16; i++) { u32 a = on_id[2 * i], b = on_id[2 * i + 1]; o[n++] = (u8)((a > '9' ? a - 87 : a - 48) << 4 | (b > '9' ? b - 87 : b - 48)); } o[n++] = (u8)create; o[n++] = (u8)max; memcpy(o + n, &flag, 4); return n + 4; }
static u32 put_attr(u8 *o) { u32 n = 0; o[n++] = (u8)nattr; for (u32 i = 0; i < nattr; i++) { o[n++] = (u8)attr[i].id; o[n++] = (u8)(attr[i].id >> 8); memcpy(o + n, &attr[i].num, 4); n += 4; } o[n++] = (u8)nabin; o[n++] = (u8)(nabin >> 8); memcpy(o + n, abin, nabin); return n + nabin; }
static void take_attr(u32 ints, u32 n, u32 bins, u32 nb) {      /* the game's attribute lists: {id, number} and {id, pointer, size} */
    for (u32 i = 0; i < n && ints; i++) { u32 id = ld_u16(ints + 8 * i), k = 0; while (k < nattr && attr[k].id != id) k++; if (k == 16) continue; if (k == nattr) nattr++; attr[k].id = id; attr[k].num = ld_u32(ints + 8 * i + 4); }
    if (bins && nb) { u32 l = ld_u32(bins + 8); nabin = l > 256 ? 256 : l; if (nabin) memcpy(abin, G(ld_u32(bins + 4)), nabin); } }

/* ---- the list of rooms */
typedef struct { u64 id; u32 max, cur, flag, n; char owner[17]; struct { u32 id, num; } a[16]; u32 nb; u8 b[256]; } RM; static RM rl[200]; static u32 nrl; static SRW rll;
static u32 rl_wait; static int fetch_rooms(u32 want) { static u8 *b; if (!b) b = VirtualAlloc(0, 1 << 17, 0x3000, 4); char wh[40] = "/rooms"; if (want) { scopy(wh + 6, "?want=", 8); for (int i = 0; i < 8; i++) wh[12 + i] = "0123456789abcdef"[want >> 28 - 4 * i & 15]; wh[20] = 0; } u32 n = b ? get(wh, b, 1 << 17) : 0, at = 2, c; if (n < 2) return 0; c = (u32)b[0] | b[1] << 8; nrl = 0;
    for (u32 i = 0; i < c && nrl < 200 && at + 33 <= n; i++) { RM *r = rl + nrl; memset(r, 0, sizeof *r); memcpy(&r->id, b + at, 8); r->max = b[at + 8]; r->cur = b[at + 9]; memcpy(&r->flag, b + at + 10, 4); memcpy(r->owner, b + at + 14, 16); u32 k = b[at + 30]; at += 31; if (at + 6 * k + 2 > n) break;
        for (u32 j = 0; j < k; j++, at += 6) if (j < 16) { r->a[j].id = (u32)b[at] | b[at + 1] << 8; memcpy(&r->a[j].num, b + at + 2, 4); r->n = j + 1; } r->nb = (u32)b[at] | b[at + 1] << 8; at += 2; if (r->nb > 256 || at + r->nb > n) break; memcpy(r->b, b + at, r->nb); at += r->nb; nrl++; } rl_wait = want && at < n && b[at];
    return 1; }
typedef struct { EV e; u32 ff, fa, nf, max, nid; struct { u32 op, id, num; } f[8]; u64 ids[20]; } ASK;      /* a search, or the data of named rooms */
static RM hits[4][20]; static u32 nhits[4], hit_n;
/* Two players who search at the same moment both find nothing and each make a room, and then never meet (seen Dec 22, two copies 30 ms apart).
   So a search without a result asks once more with what it looks for: the server tells the first to make the room and the others to wait and look again
   (up to 6 times, 0.7 s apart). Random waits alone met again in the next test. */
/* From the second look on the game type (number 4e: Large Game 20000, Small Game 10003) no longer matters: with few players online any open room is better
   than being alone in the right kind (the user, Dec 22: picked another card than the test player and never met it). */
static u32 asker(void *p) { ASK *q = p; int again = 0; u32 want = 2166136261u; for (u32 k = 0; k < q->nf && k < 8; k++) if (q->f[k].id != 0x4E) want = ((want ^ q->f[k].id * 31 ^ q->f[k].op) * 16777619u ^ q->f[k].num) * 16777619u; want |= 1; look: AcquireSRWLockExclusive(&rll); int ok = fetch_rooms(again ? want : 0); u32 h = hit_n++ & 3, n = 0;
    for (u32 i = 0; ok && i < nrl && n < q->max && n < 20; i++) { RM *r = rl + i; int y = 1; if (q->nid) { y = 0; for (u32 k = 0; k < q->nid; k++) y |= q->ids[k] == r->id; } else { y = (r->flag & q->ff) == (q->fa & q->ff);
            for (u32 k = 0; k < q->nf && y; k++) { if (again && q->f[k].id == 0x4E) continue; u32 v = 0, w = q->f[k].num; for (u32 j = 0; j < r->n; j++) if (r->a[j].id == q->f[k].id) v = r->a[j].num; switch (q->f[k].op) { case 1: y = v == w; break; case 2: y = v != w; break; case 3: y = v < w; break; case 4: y = v <= w; break; case 5: y = v > w; break; case 6: y = v >= w; break; } } }
        if (y) hits[h][n++] = *r; }
    if (ok && !n && !q->nid && (!again || (rl_wait && again < 7))) { int w = again++; ReleaseSRWLockExclusive(&rll); if (w) { NLOG("search: another player is making a room, looking again"); Sleep(700); } goto look; }
    nhits[h] = n; if (!q->nid) NLOG("search: %u rooms in all, %u fit", nrl, n); ReleaseSRWLockExclusive(&rll); q->e.a = h; if (!ok) q->e.err = 0x80550605u; L(); ev(q->e); U(); VirtualFree(q, 0, 0x8000); return 0; }

/* ---- answers in the game's memory */
static u32 gm, gm_at; static u32 galloc(u32 n) { if (!gm) gm = gmem(0x20000, 0x1000, 0); n = (n + 15) & ~15u; if (gm_at + n > 0x20000) gm_at = 0; u32 a = gm + gm_at; gm_at += n; memset(G(a), 0, n); return a; }
static void put_npid(u32 a, const char *tag) { memset(G(a), 0, 36); memcpy(G(a), tag, slen(tag) > 16 ? 16 : slen(tag)); }
static u32 put_group(void) { u32 g = galloc(32); st_u32(g + 0, 1); st_u32(g + 0x10, room.max); return g; }
static u32 put_member(const MEM *m, u32 next, u32 g) { u32 a = galloc(0x60); st_u32(a, next); put_npid(a + 4, m->tag); st_u64(a + 0x28, 63000000000000000ULL + (u64)m->join * 1000000); st_u16(a + 0x30, (u16)m->id); st_u8(a + 0x32, (u8)m->team); st_u32(a + 0x34, g); st_u32(a + 0x38, 2); return a; }
static u32 put_room(void) {      /* room data as its members see it (812077F2, 812061DA) */
    u32 a = galloc(0x80), g = put_group(), next = 0, me = 0, ow = 0, n = 0; for (int s = M8 - 1; s >= 0; s--) if (mb[s].id) { next = put_member(mb + s, next, g); n++; if (mb[s].id == room.me) me = next; if (mb[s].id == room.owner) ow = next; }
    st_u16(a, (u16)room.max); st_u16(a + 2, 1); st_u32(a + 4, 1); st_u64(a + 8, 0); st_u64(a + 0x10, room.id); st_u32(a + 0x30, next); st_u32(a + 0x34, n); st_u32(a + 0x38, me); st_u32(a + 0x3C, ow); st_u32(a + 0x40, g); st_u32(a + 0x44, 1); st_u32(a + 0x48, room.flag); return a; }
static u32 put_ext(const RM *r, u32 next) {      /* ... and as others see it (81207894, 812074D2: the numbers in the order 4C..53) */
    u32 a = galloc(0x80), g = put_group(), o = galloc(0x40), t = galloc(8 * 8), b = galloc(12 + 8), d = galloc(r->nb + 4); put_npid(o, r->owner); for (u32 k = 0; k < 8; k++) { st_u16(t + 8 * k, (u16)(0x4C + k)); for (u32 j = 0; j < r->n; j++) if (r->a[j].id == 0x4C + k) st_u32(t + 8 * k + 4, r->a[j].num); }
    memcpy(G(d), r->b, r->nb); st_u16(b, 0x55); st_u32(b + 4, d); st_u32(b + 8, r->nb); st_u32(a, next); st_u16(a + 4, (u16)r->max); st_u16(a + 6, (u16)r->cur); st_u16(a + 8, 1); st_u32(a + 0xC, 1); st_u64(a + 0x18, r->id); st_u32(a + 0x38, o); st_u32(a + 0x3C, r->flag); st_u32(a + 0x40, g); st_u32(a + 0x44, 1); st_u32(a + 0x48, t); st_u32(a + 0x4C, 8); st_u32(a + 0x58, b); st_u32(a + 0x5C, 1); return a; }
static u32 cb_ctx, cb_ctxa, cb_room, cb_rooma, cb_sig, cb_siga, cb_net, cb_neta, m2_on; enum { CTX = 1 };
static void call(CPU *c, u32 fn, const u32 *a, u32 n) { if (!fn) return; CPU k = *c; u32 sp = (c->r[13] - 64) & ~7u; c->r[13] = sp; for (u32 i = 0; i < n; i++) if (i < 4) c->r[i] = a[i]; else st_u32(sp + 4 * (i - 4), a[i]); guest_call(c, fn); *c = k; }
#define CALL(fn, ...) do { u32 v_[] = { __VA_ARGS__ }; call(c, fn, v_, sizeof v_ / 4); } while (0)
static void deliver(CPU *c, EV *e) {
    static const char *const kn[] = { "context", "room event", "signal", "worlds", "create", "join", "search", "room data", "done", "online pass" }; static u32 nlg; if (e->kind != E_SEARCH && e->kind != E_EXT && nlg++ < 300) lg("[online] to the game: %s %x (%x, error %x)", kn[e->kind], e->kind == E_ROOMEV ? e->a : e->b, e->kind == E_ROOMEV ? e->m.id : e->a, e->err);
    u32 lo = (u32)room.id, hi = (u32)(room.id >> 32), d = 0;
    switch (e->kind) {
        case E_CTX: CALL(cb_ctx, CTX, e->a, 10, e->err, cb_ctxa); return;
        case E_PASS: CALL(e->cb, e->req, 64, e->arg); return;
        case E_SIG: CALL(cb_sig, CTX, 0, lo, hi, e->a, e->b, 0, cb_siga); return;
        case E_ROOMEV: d = galloc(0x40); if (e->a == 0x1101 || e->a == 0x1102) { L(); u32 g = put_group(); U(); st_u32(d, put_member(&e->m, 0, g)); st_u8(d + 4, e->a == 0x1102 && e->b ? 2 : 1); } else if (e->a == 0x1105) { st_u16(d, (u16)e->b); st_u16(d + 2, (u16)e->arg); } CALL(cb_room, CTX, 0, lo, hi, e->a, d, cb_rooma); return;
        case E_WORLDS: d = galloc(16); { u32 w = galloc(0x40); st_u32(w + 4, 1); st_u32(w + 0x14, 1); st_u32(w + 0x18, 1); st_u32(d, w); /* +14: how many rooms there are; with 0 the game makes one without searching */ st_u32(d + 4, 1); } break;
        case E_CREATE: case E_JOIN: if (!e->err) { L(); d = galloc(16); st_u32(d, put_room()); U(); } break;
        case E_SEARCH: case E_EXT: if (!e->err) { AcquireSRWLockExclusive(&rll); u32 next = 0, n = nhits[e->a]; for (u32 i = n; i--;) next = put_ext(&hits[e->a][i], next); ReleaseSRWLockExclusive(&rll); d = galloc(16); if (e->kind == E_SEARCH) { st_u32(d, n ? 1 : 0); st_u32(d + 4, n); st_u32(d + 8, n); st_u32(d + 12, next); } else { st_u32(d, next); st_u32(d + 4, n); if (!n) d = 0; } } break;
        case E_DONE: d = galloc(16); st_u64(d, room.id); break; }
    CALL(e->cb, CTX, e->req, 0, e->err, d, e->arg);
}
I(sceNpCheckCallback) {
    { u32 q = 0x81F66EB0 + 0x98 + 0xC0; static u32 n; if (*(u8 *)G(q) != 2 || *(u8 *)G(q + 1) != 2) { if (n++ < 5) NLOG("players a match needs: %u small, %u large", ld_u8(q), ld_u8(q + 1)); if (ld_u8(q) - 2u < 7 && ld_u8(q + 1) - 2u < 7) { st_u8(q, 2); st_u8(q + 1, 2); } } }      /* two are enough (RoomQuorumSmall / Large, 81209B56) */
    static int first; if (!first && cb_net && on_tag[0]) { first = 1; CALL(cb_net, 3, cb_neta); }
    static u64 st; u64 n = now_us(); if (room.in && n - st > 10000000) { st = n; NLOG("sent %u packets (%u KB), received %u (%u KB), lost here %u, server answer %d ms", sent_n, sent_b >> 10, got_n, got_b >> 10, drop_n, ping_ms); for (int s = 0; s < M8; s++) if (dp[s].st == 2) NLOG("direct to place %d: sent %u, received %u, saved by spare copies %u, round trip %d ms", s, dp[s].tx, dp[s].nrx, dp[s].spare, dp[s].rtt); }
    { static u32 was[6]; u32 o = ld_u32(0x81865C28); if (o) { u32 v[6] = { ld_u32(o + 8), ld_u32(o + 12), ld_u32(o + 16), ld_u32(o + 20), ld_u32(o + 24), ld_u8(0x81865C2C) }; if (memcmp(v, was, 24)) { memcpy(was, v, 24); NLOG("match: %x %x %x %x %x, game type %x", v[0], v[1], v[2], v[3], v[4], v[5]); } } }      /* NetMatch: byte +9 = the map */
    { static u32 was[10]; u32 m = ld_u32(0x818657F0), o = m ? ld_u32(m + 8) : 0; if (o) { u32 v[10] = { o, ld_u32(o + 8), ld_u32(o + 12), ld_u32(o + 0x3C), ld_u32(o + 0x140), ld_u32(o + 0x144), ld_u32(m + 0x98), ld_u32(m + 0x24), ld_u32(m + 0x64), ld_u32(0x81F67558) }; if (memcmp(v, was, 40)) { memcpy(was, v, 40); NLOG("state: object %x: %x %x step %u goal %u end %u; waiting %u, %x %u, context %x, object of type %x; subsystem %x %x %x", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], ld_u32(o), ld_u32(0x81F66EB0 + 0x3C), ld_u32(0x81F66EB0 + 0x70), ld_u32(0x81F66EB0 + 0x74)); } } }      /* the game's matchmaking (8120521C): step 1 = start ... */
    for (u32 i = 0; i < 64; i++) { L(); if (ev_rd == ev_wr) { U(); break; } EV e = evq[ev_rd++ & 255]; int old = e.serial && e.serial != ws_serial && !(e.kind == E_ROOMEV && e.a == 0x1103); U(); if (!old) deliver(c, &e); }      /* answers about a room that was left meanwhile are dropped */
    RET(0);
}

/* ---- signing in: the network check asks the server, "PlayStation Network" is then on under the gamertag */
static volatile u32 dl, dl_ok, dl_back;      /* dl: 1 running, 2 finished; dl_back: the player left the gamertag page */
static void ask_tag(int why) { on_tag_ask = why; while (on_tag_ask) Sleep(30); }      /* gamertag.h: until the page is closed */
volatile u32 on_mp;      /* the menu's Multiplayer was chosen (hooks.c). The game checks the network also at Start: that check ends at once as cancelled, as before */
static u32 check(void *p) {
    (void)p; int r = -1; if (!on_mp) { dl_back = 1; __atomic_store_n(&dl, 2, 5); return 0; } on_mp = 0; if (!on_tag[0]) ask_tag(1); while (on_tag[0]) { r = on_claim(); if (r) break; char was[17]; scopy(was, on_tag, 17); ask_tag(2); int same = 1; for (int i = 0; i < 17; i++) same &= was[i] == on_tag[i]; if (same) break; }      /* someone else has it by now: a new one is asked for */
    dl_back = !on_tag[0] || r == 0; dl_ok = r == 1; NLOG("sign-in: %s", r == 1 ? "ok" : dl_back ? "left without a gamertag" : "no answer"); __atomic_store_n(&dl, 2, 5); return 0; }
I(sceNetCheckDialogInit) { if (dl) RET(0x80020401u); dl = 1; dl_ok = dl_back = 0; CreateThread(0, 0, check, 0, 0, 0); RET(0); }
I(sceNetCheckDialogGetStatus) { RET(dl); } I(sceNetCheckDialogTerm) { dl = 0; RET(0); } I(sceNetCheckDialogAbort) { RET(0); }
I(sceNetCheckDialogGetResult) { st_u32(A(0), dl_back ? 1 : 0); RET(dl_ok || dl_back ? 0 : 0x80550605u); }
I(sceNetCtlInetRegisterCallback) { cb_net = A(0); cb_neta = A(1); if (A(2)) st_u32(A(2), 1); RET(0); }
I(sceNetCtlInetGetState) { if (A(0)) st_u32(A(0), 3); RET(0); }
I(sceNetCtlInetGetInfo) { u32 k = A(0), p = A(1); if (k == 1) { static const u8 id[6] = { 2, 0x52, 0x42, 0x53, 0, 1 }; memcpy(G(p), id, 6); } else if (k == 15 || k == 16 || k == 17) scopy(G(p), k == 15 ? "10.77.0.1" : k == 16 ? "255.255.255.0" : "10.77.0.254", 16); else st_u32(p, k == 4 ? 1500 : k == 5 ? 1 : k == 9 ? 100 : 0); RET(0); }
I(sceNetCtlInetGetResult) { if (A(1)) st_u32(A(1), 0); RET(0); }
I(sceNetCtlGetNatInfo) { st_u32(A(0) + 4, 2); st_u32(A(0) + 8, 2); st_u32(A(0) + 12, 0x01004D0A); RET(0); }
I(sceNpManagerGetNpId) { if (!on_tag[0]) RET(0x80550006u); put_npid(A(0), on_tag); RET(0); }
I(sceNpGetServiceState) { st_u32(A(0), on_tag[0] && dl_ok ? 3 : 1); RET(0); }
I(sceNpManagerGetContentRatingFlag) { st_u32(A(0), 0); st_u32(A(1), 30); RET(0); }
I(sceNpManagerGetAccountRegion) { st_u8(A(0), 'u'); st_u8(A(0) + 1, 's'); st_u16(A(0) + 2, 0); if (A(1)) st_u32(A(1), 1); RET(0); }

/* the online pass: Sony's service that checked it is gone, and this is our own server, so the answer is yes (811CCE30: a ticket, then the entitlement in it; 0 = there) */
I(sceNpAuthCreateStartRequest) { static u32 q; EV e = { .kind = E_PASS, .req = ++q, .cb = A(1), .arg = A(2) }; L(); ev(e); U(); RET(q); }
I(sceNpAuthGetTicket) { memset(G(A(1)), 0, A(2)); RET(A(2)); } I(sceNpAuthGetEntitlementById) { RET(0); } I(sceNpAuthDestroyRequest) { RET(0); }

/* ---- sceNpMatching2 */
static u32 req_n = 1; static u32 opt(CPU *c, u32 o, EV *e, u32 idp) { e->req = req_n++; if (o) { e->cb = ld_u32(o); e->arg = ld_u32(o + 4); } if (idp) st_u32(idp, e->req); return e->req; }
static u32 done(CPU *c, u32 o, u32 idp, u32 err) { EV e = { .kind = E_DONE, .err = err }; opt(c, o, &e, idp); L(); if (e.cb) ev(e); U(); return 0; }
I(sceNpMatching2Init) { m2_on = 1; RET(0); } I(sceNpMatching2Term) { leave(); m2_on = 0; RET(0); }
I(sceNpMatching2SignalingGetLocalNetInfo) { st_u32(A(0) + 4, 0x01004D0A); st_u32(A(0) + 8, 0x01004D0A); st_u32(A(0) + 12, 2); RET(0); }
I(sceNpMatching2CreateContext) { st_u16(A(3), CTX); RET(0); } I(sceNpMatching2DestroyContext) { leave(); L(); ev_rd = ev_wr; U(); cb_ctx = cb_room = cb_sig = 0; RET(0); }
I(sceNpMatching2ContextStart) { L(); ev((EV){ .kind = E_CTX, .a = 0x6F02 }); U(); RET(0); }
I(sceNpMatching2RegisterContextCallback) { cb_ctx = A(0); cb_ctxa = A(1); RET(0); } I(sceNpMatching2RegisterRoomEventCallback) { cb_room = A(1); cb_rooma = A(2); RET(0); } I(sceNpMatching2RegisterRoomMessageCallback) { RET(0); } I(sceNpMatching2RegisterSignalingCallback) { cb_sig = A(1); cb_siga = A(2); RET(0); }
I(sceNpMatching2GetServerLocal) { st_u16(A(1), 1); st_u8(A(1) + 2, 1); RET(0); }
I(sceNpMatching2GetWorldInfoList) { EV e = { .kind = E_WORLDS }; opt(c, A(2), &e, A(3)); L(); ev(e); U(); RET(0); }
static SES *ses(void) { return VirtualAlloc(0, sizeof(SES), 0x3000, 4); }
I(sceNpMatching2CreateJoinRoom) {
    u32 r = A(1); SES *s = ses(); s->join.kind = E_CREATE; opt(c, A(2), &s->join, A(3)); u64 id; rnd(&id, 8); id &= 0x7FFFFFFFFFFFFFFFULL; if (!id) id = 1; L(); room.id = s->id = id; nattr = nabin = 0; take_attr(ld_u32(r + 0x20), ld_u32(r + 0x24), ld_u32(r + 0x30), ld_u32(r + 0x34)); s->n = hello(s->hello, 1, ld_u32(r + 0x10), ld_u32(r + 0x14)); s->n += put_attr(s->hello + s->n); U();
    NLOG("create a room: up to %u players, flags %x, numbers %x %x %x %x %x %x %x %x", ld_u32(r + 0x10), ld_u32(r + 0x14), attr[0].num, attr[1].num, attr[2].num, attr[3].num, attr[4].num, attr[5].num, attr[6].num, attr[7].num); enter(s); RET(0); }
I(sceNpMatching2JoinRoom) { u32 r = A(1); SES *s = ses(); s->join.kind = E_JOIN; opt(c, A(2), &s->join, A(3)); L(); room.id = s->id = ld_u64(r); s->n = hello(s->hello, 0, 0, 0); U(); NLOG("join a room"); enter(s); RET(0); }
I(sceNpMatching2LeaveRoom) { u64 id = ld_u64(A(1)); if (id == room.id) { NLOG("leave the room"); leave(); } done(c, A(2), A(3), 0); RET(0); }
I(sceNpMatching2SearchRoom) { u32 r = A(1); ASK *q = VirtualAlloc(0, sizeof *q, 0x3000, 4); q->e.kind = E_SEARCH; opt(c, A(2), &q->e, A(3)); q->max = ld_u32(r + 0x14); q->ff = ld_u32(r + 0x18); q->fa = ld_u32(r + 0x1C); u32 f = ld_u32(r + 0x20); q->nf = ld_u32(r + 0x24); if (q->nf > 8) q->nf = 8;
    for (u32 i = 0; i < q->nf; i++) { q->f[i].op = ld_u8(f + 12 * i); q->f[i].id = ld_u16(f + 12 * i + 4); q->f[i].num = ld_u32(f + 12 * i + 8); } if (q->nf > 2) NLOG("search: %x=%x %x=%x %x=%x", q->f[0].id, q->f[0].num, q->f[1].id, q->f[1].num, q->f[2].id, q->f[2].num); CreateThread(0, 0, asker, q, 0, 0); RET(0); }
I(sceNpMatching2GetRoomDataExternalList) { u32 r = A(1), p = ld_u32(r); ASK *q = VirtualAlloc(0, sizeof *q, 0x3000, 4); q->e.kind = E_EXT; opt(c, A(2), &q->e, A(3)); q->max = 20; q->nid = ld_u32(r + 4); if (q->nid > 20) q->nid = 20; for (u32 i = 0; i < q->nid; i++) q->ids[i] = ld_u64(p + 8 * i); CreateThread(0, 0, asker, q, 0, 0); RET(0); }
I(sceNpMatching2SetRoomDataExternal) { u32 r = A(1); u8 m[400] = { 3 }; L(); take_attr(ld_u32(r + 8), ld_u32(r + 0xC), ld_u32(r + 0x18), ld_u32(r + 0x1C)); u32 n = 1 + put_attr(m + 1); if (room.in) put_msg(m, n); U(); done(c, A(2), A(3), 0); RET(0); }
I(sceNpMatching2SetRoomDataInternal) { u32 r = A(1), f = ld_u32(r + 8), v = ld_u32(r + 0xC), l = ld_u32(r + 0x24), n = ld_u32(r + 0x28); u8 m[40] = { 4 }; if (n > 8) n = 8; memcpy(m + 1, &f, 4); memcpy(m + 5, &v, 4); m[9] = (u8)(l ? n : 0); for (u32 i = 0; i < m[9]; i++) { m[10 + 2 * i] = ld_u8(l + 2 * i); m[11 + 2 * i] = ld_u8(l + 2 * i + 1); } L(); if (room.in) put_msg(m, 10 + 2 * m[9]); U(); done(c, A(2), A(3), 0); RET(0); }
I(sceNpMatching2KickoutRoomMember) { u32 id = ld_u16(A(1) + 8); u8 m[3] = { 5, (u8)id, (u8)(id >> 8) }; NLOG("remove player %x", id); L(); if (room.in) put_msg(m, 3); U(); done(c, A(2), A(3), 0); RET(0); }
static u32 addr_of(int s) { return 0x00004D0Au | (u32)(s + 1) << 24; } static int slot_at(u32 a) { u32 s = a >> 24; return (a & 0xFFFFFF) == 0x4D0A && s >= 1 && s <= M8 ? (int)s - 1 : -1; } enum { PORT = 0x4A0E };      /* 3658 */
I(sceNpMatching2SignalingGetConnectionStatus) { int s = slot_of(A(4) & 0xFFFF); L(); int up = room.in && s >= 0 && mb[s].id == (A(4) & 0xFFFF); U(); st_u32(A(5), up ? 2 : 0); if (up) { if (A(6)) st_u32(A(6), addr_of(s)); if (A(7)) st_u16(A(7), PORT); } RET(0); }
I(sceNpMatching2SignalingGetConnectionInfo) { st_u32(A(6), 0); RET(0); }

/* ---- UDP sockets: one per port, all through the room */
static struct { u32 used, port; } sk[32]; enum { SK0 = 0x40 }; static u32 g_errno;
static u32 fail(u32 e) { if (!g_errno) g_errno = gmem(0x1000, 0x1000, 0); st_u32(g_errno, e); return 0x80410100u | e; }
I(sceNetErrnoLoc) { if (!g_errno) fail(0); RET(g_errno); }
I(sceNetSocket) { for (u32 i = 0; i < 32; i++) if (!sk[i].used) { sk[i].used = 1; sk[i].port = 0; RET(SK0 + i); } RET(fail(24)); }
I(sceNetSocketClose) { u32 i = A(0) - SK0; if (i < 32) sk[i].used = 0; RET(0); }
I(sceNetSetsockopt) { RET(0); }
I(sceNetBind) { u32 i = A(0) - SK0; if (i >= 32) RET(fail(9)); sk[i].port = ld_u16(A(1) + 8); RET(0); }
I(sceNetAccept) { RET(fail(35)); }
static void udplog(const char *w, int s, u32 p, u32 n) { static int on = -1; static u32 k; static u64 t; if (on < 0) { char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), "udplog.txt", 20); on = GetFileAttributesA(b) != ~0u; } if (!on) return; u64 x = now_us(); if (x - t > 1000000) { t = x; k = 0; } if (k++ > 8) return;      /* test aid udplog.txt: 8 fast packets each second */
    char h[97]; u32 i = 0; for (; i < n && i < 48; i++) { u32 c = ld_u8(p + i); h[2 * i] = "0123456789abcdef"[c >> 4]; h[2 * i + 1] = "0123456789abcdef"[c & 15]; } h[2 * i] = 0; lg("[udp] %s %d, %u bytes: %s", w, s, n, h); }
I(sceNetSendto) { u32 to = A(4), n = A(2); int s = to ? slot_at(ld_u32(to + 4)) : -1; udplog("to", s, A(1), n); if (s >= 0 && n <= 1500) { L(); if (mb[s].id && !d_send((u32)s, ld_u16(to + 8), G(A(1)), n)) put_frame((u32)s, 0, ld_u16(to + 8), G(A(1)), n); U(); } RET(n); }
I(sceNetRecvfrom) { u32 i = A(0) - SK0, max = A(2), fr = A(4); if (i >= 32) RET(fail(9)); L(); while (dg_ready()) { DG *g = dg + (dg_rd++ & 511); if (g->port != sk[i].port) { drop_n++; continue; } u32 n = g->len > max ? max : g->len; memcpy(G(A(1)), g->d, n); udplog("from", g->src, A(1), n); if (fr) { memset(G(fr), 0, 16); st_u8(fr, 16); st_u8(fr + 1, 2); st_u16(fr + 2, PORT); st_u32(fr + 4, addr_of(g->src)); st_u16(fr + 8, sk[i].port); } if (A(5)) st_u32(A(5), 16); U(); RET(n); } U(); RET(fail(35)); }
I(sceNetHtons) { u32 a = A(0); RET((a & 255) << 8 | (a >> 8 & 255)); } I(sceNetNtohs) { u32 a = A(0); RET((a & 255) << 8 | (a >> 8 & 255)); } I(sceNetHtonl) { RET(__builtin_bswap32(A(0))); } I(sceNetNtohl) { RET(__builtin_bswap32(A(0))); }
static struct { u32 fd, ev; u64 data; } ep[8];      /* the game has one wait list with the one socket for fast packets */
I(sceNetEpollCreate) { RET(0x80); } I(sceNetEpollDestroy) { memset(ep, 0, sizeof ep); RET(0); }
I(sceNetEpollControl) { u32 op = A(1), fd = A(2), p = A(3); for (u32 i = 0; i < 8; i++) if (ep[i].fd == fd) { if (op == 3) ep[i].fd = 0; else { ep[i].ev = ld_u32(p); ep[i].data = ld_u64(p + 0x18); } RET(0); } if (op == 1) for (u32 i = 0; i < 8; i++) if (!ep[i].fd) { ep[i].fd = fd; ep[i].ev = ld_u32(p); ep[i].data = ld_u64(p + 0x18); break; } RET(0); }
I(sceNetEpollWait) { u32 p = A(1), max = A(2), n = 0; L(); int have = dg_ready(); U(); if (have) for (u32 i = 0; i < 8 && n < max; i++) if (ep[i].fd) { memset(G(p + 0x20 * n), 0, 0x20); st_u32(p + 0x20 * n, 1); st_u64(p + 0x20 * n + 0x18, ep[i].data); n++; } RET(n); }

/* ---- sceRudp: the reliable connection between two players. The room connection is reliable and in order already, so this only marks open / closed. */
static struct { u32 used, started, poll, cut; int s; u32 sent; } ru[16];      /* id = index + 1; s: the other player's place; cut: it was open and the other side is gone */
enum { RU_BLOCK = 0x80770016u, RU_END = 0x80770024u };
static int ru_open(u32 i) { int s = ru[i].s; if (!ru[i].started || s < 0) return 0; int o = room.in && mb[s].id && mb[s].open; if (o) ru[i].cut = 1; return o ? 1 : ru[i].cut ? -1 : 0; }      /* lock held */
static void test_map(u32 p, u32 n) {      /* test aid, test runs only: testmap.txt = the map's number, put into the host's "the map is ..." message (0A) and its own match */
    char b[16]; u32 v = 0, o = ld_u32(0x81865C28), t = ld_u32(0x818612B8); static int tr = -1; if (tr < 0) tr = GetFileAttributesA("timelimit.txt") != 0xFFFFFFFFu; if (!tr || n < 9 || ld_u8(p) != 0x0A || !o) return;
    if (t) for (u32 i = 0; i < ld_u32(t + 4) && i < 40; i++) { u32 e = ld_u32(t + 8 + 4 * i); if (e) NLOG("map %u = %s", i, STR(e + 4)); }
    HANDLE h = CreateFileA("testmap.txt", 0x80000000u, 3, 0, 3, 0, 0); u32 got = 0; if (h == (HANDLE)-1) return; ReadFile(h, b, 15, &got, 0); CloseHandle(h);
    for (u32 i = 0; i < got && b[i] >= '0' && b[i] <= '9'; i++) v = v * 10 + (u32)(b[i] - '0'); st_u8(p + 7, (u8)v); st_u8(o + 9, (u8)v); NLOG("test: map %u", v); }
static void hexlog(const char *w, u32 p, u32 n) { static u32 lines; char h[161]; u32 k = 0; static int on = -1; if (on < 0) { char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), "udplog.txt", 20); on = GetFileAttributesA(b) != ~0u; } if (!on || lines++ > 150) return; for (; k < n && k < 80; k++) { h[2 * k] = "0123456789abcdef"[ld_u8(p + k) >> 4]; h[2 * k + 1] = "0123456789abcdef"[ld_u8(p + k) & 15]; } h[2 * k] = 0; NLOG("%s %u bytes: %s", w, n, h); }
I(sceRudpInit) { RET(0); } I(sceRudpEnableInternalIOThread) { RET(0); } I(sceRudpSetEventHandler) { RET(0); } I(sceRudpSetOption) { RET(0); } I(sceRudpPollCreate) { RET(1); } I(sceRudpPollDestroy) { RET(0); } I(sceRudpEnd) { memset(ru, 0, sizeof ru); RET(0); }
I(sceRudpCreateContext) { for (u32 i = 0; i < 16; i++) if (!ru[i].used) { memset(ru + i, 0, sizeof ru[i]); ru[i].used = 1; ru[i].s = -1; st_u32(A(2), i + 1); RET(0); } RET(0x80770002u); }
I(sceRudpBind) { RET(0); }
I(sceRudpInitiate) { u32 i = A(0) - 1; int s = slot_at(ld_u32(A(1) + 4)); if (i >= 16 || s < 0) RET(0x80770004u); L(); ru[i].s = s; ru[i].started = 1; put_frame((u32)s, 1, 0, "", 0); U(); NLOG("connect to player at place %d", s); RET(0); }
I(sceRudpTerminate) { u32 i = A(0) - 1; if (i < 16 && ru[i].used) { L(); if (ru[i].started && ru[i].s >= 0 && mb[ru[i].s].id) put_frame((u32)ru[i].s, 3, 0, "", 0), mb[ru[i].s].open = 0; U(); ru[i].used = 0; } RET(0); }
I(sceRudpGetOption) { u32 i = A(0) - 1; if (A(1) == 14 && A(2)) { L(); int o = i < 16 ? ru_open(i) : -1; U(); st_u32(A(2), o < 0 ? RU_END : 0); } RET(0); }
I(sceRudpPollControl) { u32 i = A(2) - 1; if (i < 16) ru[i].poll = A(1) == 3 ? 0 : A(3) | 0x100; RET(0); }
static u32 ru_len(u32 i) { MEM *m = mb + ru[i].s; return m->wr == m->rd ? 0 : m->r[m->rd & (RBUF - 1)] | (u32)m->r[(m->rd + 1) & (RBUF - 1)] << 8; }
I(sceRudpPollWait) { u32 p = A(1), max = A(2), n = 0; L(); for (u32 i = 0; i < 16 && n < max; i++) if (ru[i].used && ru[i].poll) { int o = ru_open(i); u32 e = o < 0 ? 8 : o > 0 ? 2 | (ru_len(i) ? 1 : 0) : 0; if (!e) continue; st_u32(p + 8 * n, i + 1); st_u16(p + 8 * n + 4, 0); st_u16(p + 8 * n + 6, (u16)e); n++; } U(); RET(n); }
I(sceRudpGetSizeReadable) { u32 i = A(0) - 1, r = RU_END; L(); if (i < 16 && ru[i].used) { int o = ru_open(i); r = o < 0 ? RU_END : o ? ru_len(i) : 0; } U(); RET(r); }
I(sceRudpRead) { u32 i = A(0) - 1, n = 0, max = A(2); L(); int o = i < 16 && ru[i].used ? ru_open(i) : -1; if (o > 0) { MEM *m = mb + ru[i].s; u32 all = ru_len(i); n = all > max ? max : all; for (u32 k = 0; k < n; k++) st_u8(A(1) + k, m->r[(m->rd + 2 + k) & (RBUF - 1)]); if (n && n == all) m->rd += n + 2; else if (n) { m->rd += n; all -= n; m->r[m->rd & (RBUF - 1)] = (u8)all; m->r[(m->rd + 1) & (RBUF - 1)] = (u8)(all >> 8); }  if (n) hexlog("got", A(1), n); } U(); RET(n ? n : o < 0 ? RU_END : RU_BLOCK); }
I(sceRudpWrite) { u32 i = A(0) - 1, n = A(2); if (n > 30000) n = 30000; test_map(A(1), n); L(); int o = i < 16 && ru[i].used ? ru_open(i) : -1; if (o > 0) { put_frame((u32)ru[i].s, 2, 0, G(A(1)), n); hexlog("sent", A(1), n); } U(); RET(o > 0 ? n : o < 0 ? RU_END : RU_BLOCK); }

/* ---- the F3 panel's online part (render.c, once a second): what it says, one line each; the number of lines */
int on_perf(char o[][96], int max) {
    static u32 ps, pg, hi[M8], nr[M8]; static u64 at; int n = 0; u64 now = now_us(); if (max < 1) return 0; L();
    if (!room.in) { fmtname(o[n++], "Online: %s", on_tag[0] ? "not in a game" : "not in a game, no gamertag yet"); at = 0; U(); return n; }
    u32 cnt = 0; for (int s = 0; s < M8; s++) cnt += mb[s].id != 0; u32 ms = at ? (u32)((now - at) / 1000) : 0, tx = sent_n + d_tx, rx = got_n + d_rx;
    if (ping_ms >= 0) fmtname(o[n++], "Online: %u of %u players, server %d ms%s", cnt, room.max, ping_ms, room.owner == room.me ? ", you are the host" : ""); else fmtname(o[n++], "Online: %u of %u players%s", cnt, room.max, room.owner == room.me ? ", you are the host" : "");
    if (n < max) { if (ms > 200) fmtname(o[n++], "Packets each second: %u sent, %u received", (tx - ps) * 1000 / ms, (rx - pg) * 1000 / ms); else fmtname(o[n++], "Packets each second: measuring"); } ps = tx; pg = rx; at = now;
    for (int s = 0; s < M8 && n < max; s++) { MEM *m = mb + s; DP *p = dp + s; if (!m->id || m->id == room.me) continue; const char *h = m->id == room.owner ? " (host)" : "";
        u32 dh = p->hi - hi[s], dn = p->nrx - nr[s], lost = p->st == 2 && hi[s] && dh < 5000 && dh > dn ? (dh - dn) * 100 / dh : 0; hi[s] = p->hi; nr[s] = p->nrx;
        if (p->st == 2) fmtname(o[n++], "%s%s: DIRECT, ping %d ms, lost %u%%, saved %u", m->tag, h, p->rtt, lost, p->spare); else fmtname(o[n++], "%s%s: through the server%s", m->tag, h, p->st == 1 ? ", trying a direct way" : d_off ? "" : p->st == 3 ? ", no direct way" : ""); }
    U(); return n; }
