/* Start-up, memory, logging, crash reports, calls through pointers. */
#include "rt.h"
int _fltused;
extern const struct { u32 a; GFN f; } g_funcs[], g_stubs[]; extern const u32 g_nfuncs, g_nstubs;
extern const struct { const char *n; u32 *count; } g_missing[]; extern const u32 g_nmissing;
char g_root[300]; SRW g_lock; static SRW log_lock, mem_lock; static HANDLE log_h; static s64 qpf, qp0;

void *memcpy(void *d, const void *s, u64 n) { void *r = d; __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory"); return r; }
void *memset(void *d, int v, u64 n) { void *r = d; __asm__ volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(v) : "memory"); return r; }
void *memmove(void *d, const void *s, u64 n) { u8 *a = d; const u8 *b = s; if (a <= b || a >= b + n) return memcpy(d, s, n); while (n--) { a[n] = b[n]; __asm__ volatile(""); } return d; }
int memcmp(const void *x, const void *y, u64 n) { const u8 *a = x, *b = y; for (; n--; a++, b++) if (*a != *b) return *a - *b; return 0; }
u32 slen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }
int streq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
void scopy(char *d, const char *s, u32 max) { u32 i = 0; for (; s[i] && i + 1 < max; i++) d[i] = s[i]; d[i] = 0; }
/* Test aid (Dec 22): fuzz.txt = random pauses (up to 0.25 ms, now and then 1 ms) before and after every kernel object call, so rare timing errors between threads show up
   at once; fuzzload.txt = only from the loading of a level on. It found the loading freeze (hooks.c, "THE LOADING FREEZE"). */
int g_fuzz; static void fz(void) { static volatile u32 r = 7; u32 x = (r = r * 1664525u + 1013904223u) ^ GetCurrentThreadId() * 2654435761u; x ^= x >> 13; if (x & 7) return; if (!(x >> 3 & 127)) { Sleep(1); return; } u64 t = now_us() + (x >> 10) % 250; while (now_us() < t) _mm_pause(); }
void lk(void) { if (g_fuzz) fz(); AcquireSRWLockExclusive(&g_lock); } void ulk(void) { ReleaseSRWLockExclusive(&g_lock); if (g_fuzz) fz(); }

int fmt(char *d, int max, const char *f, __builtin_va_list a) {         /* %s %d %u %x %X %p %c %f, with width, 0 and l */
    int n = 0;
#define P(ch) do { if (n < max - 1) d[n] = (ch); n++; } while (0)
    for (; *f; f++) {
        if (*f != '%') { P(*f); continue; }
        int w = 0, z = 0, l = 0, left = 0, pr = -1; f++;
        for (; *f == '0' || *f == '-'; f++) if (*f == '0') z = 1; else left = 1;
        for (; *f >= '0' && *f <= '9'; f++) w = w * 10 + *f - '0';
        if (*f == '.') for (pr = 0, f++; *f >= '0' && *f <= '9'; f++) pr = pr * 10 + *f - '0';
        while (*f == 'l') l++, f++;
        char b[40]; const char *s = b; int k = 0;
        if (*f == 's') { s = __builtin_va_arg(a, const char *); if (!s) s = "(null)"; while (s[k] && (pr < 0 || k < pr)) k++; z = 0; }
        else if (*f == 'c') { b[0] = (char)__builtin_va_arg(a, int); k = 1; }
        else if (*f == '%') { b[0] = '%'; k = 1; }
        else if (*f == 'f') { double x = __builtin_va_arg(a, double); int neg = x < 0; if (neg) x = -x; u64 v = (u64)(x * 1000 + 0.5); char t[40]; int q = 0; for (int i = 0; i < 3; i++) { t[q++] = '0' + v % 10; v /= 10; } t[q++] = '.'; do { t[q++] = '0' + v % 10; v /= 10; } while (v); if (neg) t[q++] = '-'; while (q) b[k++] = t[--q]; }
        else {
            int hex = *f == 'x' || *f == 'X' || *f == 'p'; u64 v; int neg = 0;
            if (l > 1 || *f == 'p') v = __builtin_va_arg(a, u64); else if (*f == 'd' || *f == 'i') v = (u64)(s64)__builtin_va_arg(a, int); else v = __builtin_va_arg(a, u32);
            if ((*f == 'd' || *f == 'i') && (s64)v < 0) { neg = 1; v = -v; }
            char t[32]; int q = 0; do { t[q++] = "0123456789abcdef"[v % (hex ? 16 : 10)]; v /= hex ? 16 : 10; } while (v);
            if (neg) t[q++] = '-'; while (q) b[k++] = t[--q];
        }
        if (!left) for (int i = k; i < w; i++) P(z ? '0' : ' ');
        for (int i = 0; i < k; i++) P(s[i]);
        if (left) for (int i = k; i < w; i++) P(' ');
    }
    if (max > 0) d[n < max ? n : max - 1] = 0;
    return n;
}
void lgn(const char *s, u32 n) { u32 w; AcquireSRWLockExclusive(&log_lock); WriteFile(log_h, s, n, &w, 0); ReleaseSRWLockExclusive(&log_lock); }
void lg(const char *f, ...) {
    char b[1200]; u64 t = now_us(); __builtin_va_list a; __builtin_va_start(a, f);
    b[0] = 0; int k = 0; { u32 ms = (u32)(t / 1000); char h[16]; int q = 0; do { h[q++] = '0' + ms % 10; ms /= 10; } while (ms); while (q < 6) h[q++] = ' '; while (q) b[k++] = h[--q]; b[k++] = ' '; }
    int n = fmt(b + k, sizeof b - k - 2, f, a); __builtin_va_end(a); if (n > (int)sizeof b - k - 3) n = sizeof b - k - 3;
    b[k + n] = '\r'; b[k + n + 1] = '\n'; lgn(b, k + n + 2);
}
u64 now_us(void) { s64 t; QueryPerformanceCounter(&t); return qpf ? (u64)((double)(t - qp0) * 1e6 / (double)qpf) : 0; }

/* ---- guest memory: 64 KB units, main memory and graphics memory in separate ranges */
#define UNIT 0x10000u
static u8 used[65536];
u32 gmem(u32 size, u32 align, int cdram) {
    u32 n = (size + UNIT - 1) / UNIT, al = align > UNIT ? align / UNIT : 1, lo = cdram ? 0x6000 : 0x8400, hi = cdram ? 0x7000 : 0xC000; u32 r = 0;
    if (!n) n = 1;
    AcquireSRWLockExclusive(&mem_lock);
    for (u32 i = (lo + al - 1) / al * al; i + n <= hi; i += al) {
        u32 k = 0; while (k < n && !used[i + k]) k++;
        if (k == n) { memset(used + i, 1, n); r = i * UNIT; break; }
    }
    ReleaseSRWLockExclusive(&mem_lock);
    if (!r || !VirtualAlloc(G(r), (u64)n * UNIT, 0x1000, 4)) { lg("OUT OF MEMORY: %x bytes", size); return 0; }
    return r;
}
int gmem_ok(u32 a, u32 n) { for (u32 u = a / UNIT; u <= (a + n - 1) / UNIT; u++) if (!used[u]) return 0; return 1; }
void gmem_free(u32 a, u32 size) {
    u32 n = (size + UNIT - 1) / UNIT; if (!n) n = 1; VirtualFree(G(a), (u64)n * UNIT, 0x4000);
    AcquireSRWLockExclusive(&mem_lock); memset(used + a / UNIT, 0, n); ReleaseSRWLockExclusive(&mem_lock);
}

/* ---- calls through pointers: one 32-bit host offset per halfword of code */
#define TLO 0x81000000u
#define THI 0x83300000u
extern const char __ImageBase[];
static u32 *table;
void call_ind(CPU *c, u32 t) {
    u32 k = t & ~1u, f = k - TLO < THI - TLO ? table[(k - TLO) >> 1] : 0;
    if (!f) { trap(c, t, "call to an address that is not a function"); return; }
    ((GFN)(__ImageBase + f))(c);
}
void guest_call(CPU *c, u32 fn) { __asm__ volatile("movq %0, %%gs:0x28" : : "r"(c)); c->r[14] = 1; call_ind(c, fn); }

static u32 nearest(u64 host, u32 *off) {           /* translated function that contains a host address */
    void rt_first(void); *off = 0; if (host >= (u64)rt_first) return 0;       /* the runtime itself is linked behind the translated code */
    u32 best = 0; u64 bd = ~0ULL;
    for (u32 i = 0; i < g_nfuncs; i++) { u64 f = (u64)g_funcs[i].f; if (f <= host && host - f < bd) { bd = host - f; best = g_funcs[i].a; } }
    *off = bd < 0x40000 ? (u32)bd : 0; return bd < 0x40000 ? best : 0;
}
static u64 tracetop; u64 stacktop(void) { u64 x; __asm__ volatile("movq %%gs:8, %0" : "=r"(x)); return x; }
void trace(u64 rip, u64 rsp) {
    u32 o, f = nearest(rip, &o); void rt_end(void); u64 lo = (u64)__ImageBase + 0x1005, hi = (u64)rt_end; int n = 0; u64 top = tracetop ? tracetop : stacktop();
    lg("  at %llx = f_%X + %x", rip, f, o);
    for (u64 *p = (u64 *)(rsp & ~7ULL); n < 24 && (u64)p < top && (char *)p < (char *)rsp + 0x10000; p++) {
        u64 v = *p; if (v < lo || v >= hi || ((u8 *)v)[-5] != 0xE8) continue;      /* a return address after a call */
        f = nearest(v, &o); if (f) { lg("  from f_%X + %x", f, o); n++; }
    }
}
void trace_here(void) { trace((u64)__builtin_return_address(0), (u64)__builtin_frame_address(0)); }
void die(const char *why) {
    extern THREAD *g_threads; lg("STOP: %s", why);
    for (THREAD *t = g_threads; t; t = t->next) if (!t->ended) lg("  thread %x %s: %s %x", t->uid, t->name, t->waiting ? t->waiting : "running", t->waitid);
    for (u32 i = 0; i < g_nmissing; i++) if (*g_missing[i].count) lg("  not written yet: %s, called %u times", g_missing[i].n, *g_missing[i].count);
    ExitProcess(1);
}
void trap(CPU *c, u32 a, const char *why) {
    lg("TRAP at %x: %s (thread %s)", a, why, SELF ? SELF->name : "?");
    lg("  r0-r7 %08x %08x %08x %08x %08x %08x %08x %08x lr %08x sp %08x", c->r[0], c->r[1], c->r[2], c->r[3], c->r[4], c->r[5], c->r[6], c->r[7], c->r[14], c->r[13]);
    trace((u64)__builtin_return_address(0), (u64)__builtin_frame_address(0)); die("trap");
}
volatile int g_watch_n; static u64 w_a1, w_a2; u64 w_rw = 0xF; static HANDLE w_th;
static u32 watch_arm(void *p) {
    (void)p; static u8 cx[1232] __attribute__((aligned(16))); SuspendThread(w_th); *(u32 *)(cx + 0x30) = 0x100010; GetThreadContext(w_th, cx);
    *(u64 *)(cx + 0x48) = w_a1; *(u64 *)(cx + 0x50) = w_a2; *(u64 *)(cx + 0x68) = 0;
    *(u64 *)(cx + 0x70) = 1 | (w_a2 ? 4 : 0) | (w_rw << 16) | (w_a2 ? (w_rw << 20) : 0);     /* 0xD write, 0xF read or write; 4 bytes */
    int ok = SetThreadContext(w_th, cx); ResumeThread(w_th); lg("[watch] armed %llx %llx: %d", w_a1, w_a2, ok); return 0;
}
void watch_writes(u32 a1, u32 a2, int n) {        /* watch guest words a1 (and a2) on this thread for the next n writes */
    w_a1 = GBASE + a1; w_a2 = a2 ? GBASE + a2 : 0; g_watch_n = n; w_th = OpenThread(0x1FFFFF, 0, GetCurrentThreadId());
    HANDLE h = CreateThread(0, 0, watch_arm, 0, 0, 0); WaitForSingleObject(h, 5000);
}
static u32 w_skip;
static u32 watch_arm_all(void *p) {               /* the same watch on every game thread but the one asking */
    (void)p; extern THREAD *g_threads; static u8 cx[1232] __attribute__((aligned(16))); int n = 0;
    for (THREAD *t = g_threads; t; t = t->next) if (t->started && !t->ended && t->h && GetThreadId(t->h) != w_skip) {
        SuspendThread(t->h); *(u32 *)(cx + 0x30) = 0x100010; if (GetThreadContext(t->h, cx)) { *(u64 *)(cx + 0x48) = w_a1; *(u64 *)(cx + 0x50) = w_a2; *(u64 *)(cx + 0x68) = 0;
            *(u64 *)(cx + 0x70) = 1 | (w_a2 ? 4 : 0) | (w_rw << 16) | (w_a2 ? (w_rw << 20) : 0); n += SetThreadContext(t->h, cx) != 0; } ResumeThread(t->h); }
    lg("[watch] armed on %d threads", n); return 0;
}
void watch_all(u32 a1, u32 a2, int n, int rw) { w_a1 = GBASE + a1; w_a2 = a2 ? GBASE + a2 : 0; g_watch_n = n; w_rw = rw; w_skip = GetCurrentThreadId(); HANDLE h = CreateThread(0, 0, watch_arm_all, 0, 0, 0); WaitForSingleObject(h, 5000); }
static long on_fault(void *ep) {
    u32 *er = *(u32 **)ep; u8 *cx = ((u8 **)ep)[1]; u32 code = er[0]; static int busy;
    if (code == 0x80000004 && (g_watch_n || (*(u64 *)(((u8 **)ep)[1] + 0x68) & 3))) {          /* test aid: a hardware write watch set by watch_writes() */
        u64 rip = *(u64 *)(cx + 0xF8), rsp = *(u64 *)(cx + 0x98); u64 d6 = *(u64 *)(cx + 0x68);
        if (g_watch_n > 0) { g_watch_n--; lg("[watch] access to %s (dr6 %llx) on thread %u", (d6 & 2) ? "watch 2" : "watch 1", d6, GetCurrentThreadId()); tracetop = 0; trace(rip, rsp); }
        *(u64 *)(cx + 0x68) = 0; if (g_watch_n <= 0) *(u64 *)(cx + 0x70) = 0; return -1;
    }
    if (code != 0xC0000005 && code != 0xC000001D && code != 0xC0000094 && code != 0xC00000FD) return 0;
    if (__atomic_fetch_add(&busy, 1, 5)) { Sleep(1000000); }
    u64 *ei = (u64 *)(er + 8); u64 rip = *(u64 *)(cx + 0xF8), rsp = *(u64 *)(cx + 0x98);
    lg("FAULT %x, %s address %llx (game address %x)", code, ei[0] == 1 ? "writing" : ei[0] == 8 ? "running" : "reading", ei[1], (u32)(ei[1] - GBASE));
    u64 *r = (u64 *)(cx + 0x78); lg("  rax %llx rcx %llx rdx %llx rbx %llx rsi %llx rdi %llx r8 %llx r9 %llx", r[0], r[1], r[2], r[3], r[6], r[7], r[8], r[9]);
    trace(rip, rsp); die("fault"); return 0;
}
void miss(CPU *c, const char *name, u32 *count) {
    if (__atomic_fetch_add(count, 1, 5) == 0) lg("not written yet: %s(%x, %x, %x, %x) from %x [%s]", name, c->r[0], c->r[1], c->r[2], c->r[3], c->r[14] & ~1u, SELF->name);
    c->r[0] = 0;
}

static void where(void) {                          /* what every thread is doing */
    extern THREAD *g_threads; static u8 cx[1232] __attribute__((aligned(16)));
    for (THREAD *t = g_threads; t; t = t->next) if (t->started && !t->ended) {
        SuspendThread(t->h); *(u32 *)(cx + 0x30) = 0x10000B; int ok = GetThreadContext(t->h, cx);
        lg(" thread %s (%s %x)", t->name, t->waiting ? t->waiting : "running", t->waitid); if (ok) { tracetop = t->hosttop; trace(*(u64 *)(cx + 0xF8), *(u64 *)(cx + 0x98)); tracetop = 0; } ResumeThread(t->h);
    }
}
static u32 where_th(void *p) { (void)p; lg("F7: what every thread is doing"); where(); return 0; }
void where_now(void) { CreateThread(0, 0, where_th, 0, 0, 0); }      /* F7 in the game window */
static u32 watchdog(void *p) { u32 s = (u32)(u64)p; Sleep(s * 1000); where(); die("time limit of the test run"); return 0; }
static HANDLE rd(const char *rel) { char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), rel, 90); return CreateFileA(b, 0x80000000u, 3, 0, 3, 0, 0); }
void start(void) {
    QueryPerformanceFrequency(&qpf); QueryPerformanceCounter(&qp0);
    u32 n = GetModuleFileNameA(0, g_root, 290); while (n && g_root[n - 1] != '\\') n--; g_root[n] = 0;      /* folder of the program, with the last \ */
    { int r_already(void); char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), "timelimit.txt", 40); if (GetFileAttributesA(q) == 0xFFFFFFFFu && r_already()) ExitProcess(0); }
    char b[400]; scopy(b, g_root, 300); scopy(b + slen(b), "resistance.log", 40); { char o[400]; scopy(o, g_root, 300); scopy(o + slen(o), "resistance_prev.log", 40); MoveFileExA(b, o, 1); }      /* the last session's log stays as resistance_prev.log */
    log_h = CreateFileA(b, 0x40000000u, 3, 0, 2, 0, 0);
    void calls_init(void); calls_init(); void on_start(void); on_start(); { int have(const char *); g_fuzz = have("fuzz.txt"); } lg("Resistance: Burning Skies, PC port. %u functions", g_nfuncs);
    /* Dec 27 (the friend's uneven walking at 50 Hz): Windows' timer ticks every 15.6 ms unless a program asks for better, so each Sleep(1) of ours could take 15.6 ms. Ask for 0.5 ms, and that Windows
       keeps it while the window is covered. coarsetimer.txt = as before. */
    { int have(const char *); if (!have("coarsetimer.txt")) { void *k = LoadLibraryExA("kernel32.dll", 0, 0x800), *n = LoadLibraryExA("ntdll.dll", 0, 0x800); u32 pt[3] = { 1, 4, 0 }, was = 0; int r1 = 0; s32 r2 = -1;
        int (*spi)(void *, int, void *, u32) = (int (*)(void *, int, void *, u32))GetProcAddress(k, "SetProcessInformation"); if (spi) r1 = spi((void *)-1LL, 4, pt, 12);
        s32 (*str)(u32, u8, u32 *) = (s32 (*)(u32, u8, u32 *))GetProcAddress(n, "NtSetTimerResolution"); if (str) r2 = str(5000, 1, &was);
        u64 t = now_us(); for (int i = 0; i < 5; i++) Sleep(1); lg("[timer] Sleep(1) takes %u us (resolution %u, result %x, kept when covered: %d)", (u32)(now_us() - t) / 5, was, r2, r1); } }
    if (!VirtualAlloc((void *)GBASE, 1ULL << 32, 0x2000, 4)) { lg("could not reserve the game's address range, error %u", GetLastError()); ExitProcess(2); }
    AddVectoredExceptionHandler(1, on_fault);
    table = VirtualAlloc(0, (THI - TLO) * 2ULL, 0x3000, 4);
    for (u32 i = 0; i < g_nfuncs; i++) table[(g_funcs[i].a - TLO) >> 1] = (u32)((const char *)g_funcs[i].f - __ImageBase);
    for (u32 i = 0; i < g_nstubs; i++) table[(g_stubs[i].a - TLO) >> 1] = (u32)((const char *)g_stubs[i].f - __ImageBase);
    HANDLE f = rd("image.bin"); s64 size = 0; GetFileSizeEx(f, &size); u8 *img = size ? VirtualAlloc(0, size, 0x3000, 4) : 0;
    if (!img || !ReadFile(f, img, (u32)size, &n, 0) || *(u32 *)img != 0x4D494252) { lg("image.bin is missing"); ExitProcess(3); }
    u32 *h = (u32 *)(img + 8);
    for (u32 i = 0; i < *(u32 *)(img + 4); i++, h += 4) { VirtualAlloc(G(h[0]), h[2] + 4096, 0x1000, 4); memcpy(G(h[0]), img + h[3], h[1]); }
    VirtualFree(img, 0, 0x8000);
    f = rd("timelimit.txt"); if (f != (HANDLE)-1) { char t[16] = { 0 }; ReadFile(f, t, 15, &n, 0); u32 s = 0; for (char *q = t; *q >= '0' && *q <= '9'; q++) s = s * 10 + *q - '0'; CreateThread(0, 0, watchdog, (void *)(u64)s, 0, 0); }
    { void tm_start(void); tm_start(); } void boot(CPU * c); THREAD *t = thread_new("main", 0, 160, 0x100000); thread_run(t, 0, 0);
    Sleep(0xFFFFFFFF);
}
extern const u32 g_starts[]; extern const u32 g_nstarts;
void boot(CPU *c) {                                /* runs on the main game thread; a library starts on a thread of its own */
    for (u32 i = 0; i < g_nstarts; i++) {
        lg("module start %x", g_starts[i]);
        if (i + 1 < g_nstarts) { THREAD *t = thread_new("module start", g_starts[i], 160, 0x40000); HANDLE h; thread_run(t, 0, 0); h = t->h; WaitForSingleObject(h, 0xFFFFFFFF); lg("  returned %x", t->c.r[0]); }
        else { c->r[0] = c->r[1] = 0; guest_call(c, g_starts[i]); lg("  returned %x", c->r[0]); }
    }
    die("the program's start function returned");
}
