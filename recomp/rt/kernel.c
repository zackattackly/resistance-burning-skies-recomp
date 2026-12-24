/* Threads, locks, memory blocks, files, time: SceLibKernel, SceThreadmgr, SceSysmem, SceIofilemgr, SceProcessmgr. */
#include "rt.h"
static OBJ objs[8192]; THREAD *g_threads; static u32 objhint;
#define UIDOF(i) (0x40010001u + (i) * 2)

OBJ *obj_new(u32 type, u32 name) {                          /* g_lock held */
    for (u32 k = 0; k < 8192; k++) {
        u32 i = (objhint + k) & 8191; if (objs[i].type) continue;
        memset(&objs[i], 0, sizeof *objs); objs[i].type = type; objs[i].uid = UIDOF(i); if (name) scopy(objs[i].name, STR(name), 32); objhint = i + 1; return &objs[i];
    }
    die("too many objects"); return 0;
}
OBJ *obj_get(u32 uid, u32 type) { u32 i = (uid - 0x40010001u) / 2; return i < 8192 && objs[i].type == type && objs[i].uid == uid ? &objs[i] : 0; }
void obj_free(OBJ *o) { o->type = O_FREE; WakeAllConditionVariable(&o->cv); }
int obj_wait(CPU *c, OBJ *o, const char *what, u32 tp, u64 *dl) {
    u32 ms = 0xFFFFFFFF;
    if (tp) { u64 t = now_us(); if (!*dl) *dl = t + ld_u32(tp); if (t >= *dl) return 0; ms = (u32)((*dl - t + 999) / 1000); }
    SELF->waitid = o->uid; SELF->waiting = what; SleepConditionVariableSRW(&o->cv, &g_lock, ms, 0); SELF->waiting = 0; return 1;
}

/* ---- threads */
#define TLS_FILE 0x8185CA28u                                /* the program's thread-local template: 0xC bytes of 0x18 */
THREAD *thread_new(const char *name, u32 entry, u32 prio, u32 stacksize) {
    THREAD *t = VirtualAlloc(0, sizeof *t, 0x3000, 4); lk(); OBJ *o = obj_new(O_THREAD, 0); scopy(o->name, name, 32); scopy(t->name, name, 32); o->p = t; t->uid = o->uid;
    t->next = g_threads; g_threads = t; ulk();
    t->entry = entry; t->prio = prio; t->stacksize = (stacksize + 0xFFFF) & ~0xFFFFu; t->stack = gmem(t->stacksize, 0, 0); t->tlsbase = gmem(0x1000, 0, 0);
    if (!t->stack || !t->tlsbase) return 0;
    u32 *s = G(t->tlsbase); s[1] = t->uid; s[2] = t->stack + t->stacksize; s[3] = t->stack; s[6] = 0xFEFA7314; s[7] = 0x5A17C0DE; s[8] = prio; s[9] = 0x70000;
    t->c.tls = t->tlsbase + 0x800; memcpy(G(t->c.tls), G(TLS_FILE), 0xC); t->c.host = t; t->status = 0x10; return t;
}
void trace_here(void);
static void thread_end(THREAD *t, u32 status, int del) {
    lg("thread %s ended, %x", t->name, status);
    lk(); t->ended = 1; t->started = 0; t->c.r[0] = status; OBJ *o = obj_get(t->uid, O_THREAD); if (o) { o->count = (s32)status; if (del) obj_free(o); else WakeAllConditionVariable(&o->cv); } ulk();
    if (del) for (THREAD **p = &g_threads; *p; p = &(*p)->next) if (*p == t) { lk(); *p = t->next; ulk(); break; }
    ExitThread(0);
}
void boot(CPU *c);
static u32 thread_main(void *p) {
    THREAD *t = p; CPU *c = &t->c; u64 stacktop(void); t->hosttop = stacktop(); _mm_setcsr(0x1F80 | 0x8040);     /* tiny numbers count as zero, like on the Vita */
    if (t->hostfn) t->hostfn(c); else if (t->entry) guest_call(c, t->entry); else boot(c);
    thread_end(t, c->r[0], 0); return 0;
}
void thread_run(THREAD *t, u32 arglen, u32 argp) {
    CPU *c = &t->c; u32 sp = t->stack + t->stacksize - 0x100;
    if (argp && arglen) { sp -= (arglen + 15) & ~15u; memcpy(G(sp), G(argp), arglen); argp = sp; } else arglen = argp = 0;
    for (int i = 0; i < 13; i++) c->r[i] = 0;
    c->r[0] = arglen; c->r[1] = argp; c->r[13] = sp; t->started = 1; t->ended = 0; t->h = CreateThread(0, 0x400000, thread_main, t, 0, 0);
}
static THREAD *thr(u32 uid, CPU *c) { if (!uid) return SELF; OBJ *o = obj_get(uid, O_THREAD); return o ? o->p : 0; }
I(sceKernelCreateThread) { THREAD *t = thread_new(STR(A(0)), A(1), A(2), A(3)); if (!t) RET(0x80024301); t->attr = A(4); t->affinity = A(5); lg("thread %x created: %s, function %x, priority %x, stack %x", t->uid, t->name, t->entry, t->prio, t->stacksize); RET(t->uid); }
I(sceKernelStartThread) { THREAD *t = thr(A(0), c); if (!t) RET(E_UID); thread_run(t, A(1), A(2)); RET(0); }
I(sceKernelWaitThreadEnd) {
    u64 dl = 0; lk(); OBJ *o; u32 r = 0;
    for (;;) { o = obj_get(A(0), O_THREAD); if (!o) break; if (((THREAD *)o->p)->ended) { r = (u32)o->count; break; } if (!obj_wait(c, o, "thread end", A(2), &dl)) { ulk(); RET(E_TIMEOUT); } }
    ulk(); if (A(1)) st_u32(A(1), r); RET(o ? 0 : 0);
}
I(sceKernelWaitThreadEndCB) { i_sceKernelWaitThreadEnd(c); }
I(sceKernelDeleteThread) { lk(); OBJ *o = obj_get(A(0), O_THREAD); if (o) { THREAD *t = o->p; for (THREAD **p = &g_threads; *p; p = &(*p)->next) if (*p == t) { *p = t->next; break; } obj_free(o); gmem_free(t->stack, t->stacksize); } ulk(); RET(o ? 0 : E_UID); }
I(ksceKernelExitThread) { thread_end(SELF, A(0), 0); }
I(ksceKernelExitDeleteThread) { thread_end(SELF, A(0), 1); }
I(sceKernelGetThreadId) { RET(SELF->uid); }
I(ksceKernelGetThreadCurrentPriority) { RET(SELF->prio); }
I(ksceKernelGetProcessId) { RET(0x10005); }
I(sceKernelChangeThreadPriority) { THREAD *t = thr(A(0), c); if (!t) RET(E_UID); u32 old = t->prio; if (A(1)) t->prio = A(1); st_u32(t->tlsbase + 32, t->prio); RET(old); }
I(sceKernelChangeThreadCpuAffinityMask) { RET(0x70000); }
I(sceKernelChangeThreadVfpException) { RET(0); }
I(sceKernelGetTLSAddr) { RET(A(0) < 0x200 ? SELF->tlsbase + A(0) * 4 : 0); }
I(sceKernelGetThreadInfo) {
    THREAD *t = thr(A(0), c); u32 p = A(1); if (!t) RET(E_UID); u32 n = ld_u32(p); memset(G(p + 4), 0, n > 4 && n < 200 ? n - 4 : 0x7C);
    st_u32(p + 4, 0x10005); memcpy(G(p + 8), t->name, 32); st_u32(p + 40, t->attr); st_u32(p + 44, t->ended ? 0x10 : 1); st_u32(p + 48, t->entry); st_u32(p + 52, t->stack); st_u32(p + 56, t->stacksize);
    st_u32(p + 60, t->prio); st_u32(p + 64, t->prio); st_u32(p + 68, 0x70000); st_u32(p + 72, 0x70000); RET(0);
}
static void delay(CPU *c, u32 us) { SELF->waiting = "delay"; if (us < 1000) { u64 t = now_us() + us; while (now_us() < t) Sleep(0); } else Sleep(us / 1000); SELF->waiting = 0; }
I(ksceKernelDelayThread) { delay(c, A(0)); RET(0); }
I(ksceKernelDelayThreadCB) { delay(c, A(0)); RET(0); }
I(sceKernelSendSignal) { lk(); OBJ *o = obj_get(A(0), O_THREAD); if (o) { o->signals = 1; WakeAllConditionVariable(&o->cv); } ulk(); RET(o ? 0 : E_UID); }
I(sceKernelWaitSignal) { u64 dl = 0; lk(); OBJ *o = obj_get(SELF->uid, O_THREAD); while (!o->signals) if (!obj_wait(c, o, "signal", A(2), &dl)) { ulk(); RET(E_TIMEOUT); } o->signals = 0; ulk(); RET(0); }

/* ---- semaphores, mutexes, event flags */
I(sceKernelCreateSema_16XX) { lk(); OBJ *o = obj_new(O_SEMA, A(0)); o->count = (s32)A(2); o->max = (s32)A(3); ulk(); RET(o->uid); }
I(sceKernelWaitSema) {
    u64 dl = 0; lk(); s32 n = (s32)A(1);
    for (;;) { OBJ *o = obj_get(A(0), O_SEMA); if (!o) { ulk(); RET(E_UID); } if (o->count >= n) { o->count -= n; break; } if (!obj_wait(c, o, "semaphore", A(2), &dl)) { ulk(); RET(E_TIMEOUT); } }
    ulk(); RET(0);
}
I(sceKernelSignalSema) { lk(); OBJ *o = obj_get(A(0), O_SEMA); u32 r = E_UID; if (o) { if (o->count + (s32)A(1) > o->max) r = 0x80028082; else { o->count += (s32)A(1); WakeAllConditionVariable(&o->cv); r = 0; } } ulk(); RET(r); }
#define DEL(n, t) I(n) { lk(); OBJ *o = obj_get(A(0), t); if (o) obj_free(o); ulk(); RET(o ? 0 : E_UID); }
DEL(sceKernelDeleteSema, O_SEMA) DEL(sceKernelCloseSema, O_SEMA) DEL(sceKernelDeleteMutex, O_MUTEX) DEL(sceKernelDeleteEventFlag, O_EVF)

static u32 lock_obj(CPU *c, u32 uid, u32 type, s32 n, u32 tp, int try_, u32 work) {      /* returns an error code */
    u64 dl = 0; lk();
    for (;;) {
        OBJ *o = obj_get(uid, type); if (!o) { ulk(); return E_UID; }
        if (!o->count || o->owner == SELF->uid) { o->owner = SELF->uid; o->count += n; if (work) { st_u32(work, o->owner); st_u32(work + 8, o->count); } ulk(); return 0; }
        if (try_) { ulk(); return type == O_MUTEX ? 0x800280C3 : 0x800280E3; }
        if (!obj_wait(c, o, type == O_MUTEX ? "mutex" : "light mutex", tp, &dl)) { ulk(); return E_TIMEOUT; }
    }
}
static u32 unlock_obj(CPU *c, u32 uid, u32 type, s32 n, u32 work) {
    lk(); OBJ *o = obj_get(uid, type); if (!o) { ulk(); return E_UID; }
    if (!o->count || o->owner != SELF->uid) { ulk(); return type == O_MUTEX ? 0x800280C4 : 0x800280E5; }
    o->count -= n; if (o->count <= 0) { o->count = 0; o->owner = 0; WakeAllConditionVariable(&o->cv); } if (work) { st_u32(work, o->owner); st_u32(work + 8, o->count); } ulk(); return 0;
}
I(sceKernelCreateMutex) { lk(); OBJ *o = obj_new(O_MUTEX, A(0)); o->attr = A(1); o->count = (s32)A(2); if (o->count) o->owner = SELF->uid; ulk(); RET(o->uid); }
I(sceKernelLockMutex) { RET(lock_obj(c, A(0), O_MUTEX, (s32)A(1), A(2), 0, 0)); }
I(sceKernelTryLockMutex) { RET(lock_obj(c, A(0), O_MUTEX, (s32)A(1), 0, 1, 0)); }
I(sceKernelUnlockMutex) { RET(unlock_obj(c, A(0), O_MUTEX, (s32)A(1), 0)); }
/* A light mutex keeps its state in the game's memory: owner, waiters, count, attributes, id. */
I(sceKernelCreateLwMutex) { u32 w = A(0); lk(); OBJ *o = obj_new(O_LWMUTEX, A(1)); o->count = (s32)A(3); if (o->count) o->owner = SELF->uid; o->work = w; memset(G(w), 0, 32); st_u32(w, o->owner); st_u32(w + 8, o->count); st_u32(w + 12, A(2)); st_u32(w + 16, o->uid); ulk(); RET(0); }
I(sceKernelDeleteLwMutex) { lk(); OBJ *o = obj_get(ld_u32(A(0) + 16), O_LWMUTEX); if (o) obj_free(o); ulk(); RET(o ? 0 : E_UID); }
I(sceKernelLockLwMutex) { RET(lock_obj(c, ld_u32(A(0) + 16), O_LWMUTEX, (s32)A(1), A(2), 0, A(0))); }
I(sceKernelTryLockLwMutex) { RET(lock_obj(c, ld_u32(A(0) + 16), O_LWMUTEX, (s32)A(1), 0, 1, A(0))); }
I(sceKernelUnlockLwMutex2) { RET(unlock_obj(c, ld_u32(A(0) + 16), O_LWMUTEX, (s32)A(1), A(0))); }
I(sceKernelCreateLwCond) { u32 w = A(0); lk(); OBJ *o = obj_new(O_LWCOND, A(1)); o->mutex = A(3); st_u32(w, o->uid); st_u32(w + 4, ld_u32(A(3) + 16)); ulk(); RET(0); }
/* A signal belongs to the thread that has waited longest. Until Dec 22 any thread could take it (a count): one that signalled and then waited itself took its own
   signal back, the other one slept on. oldcond.txt = that way. condtest.txt (test aid) = woken threads go on up to 2 ms late. Both read at the start. */
typedef struct CW { struct CW *next; volatile int go; } CW;
static int cond_old = -1, cond_slow; static u32 cond_n, cond_stolen;
static void cond_late(void) { static volatile u32 r = 1; u32 x = r = r * 1664525u + 1013904223u; ulk(); Sleep((x >> 20) % 3); lk(); }
static void cond_wait(CPU *c) {
    int have(const char *); if (cond_old < 0) { cond_slow = have("condtest.txt"); cond_old = have("oldcond.txt"); }
    u64 dl = 0; u32 r = 0; lk(); OBJ *o = obj_get(ld_u32(A(0)), O_LWCOND), *m = o ? obj_get(ld_u32(o->mutex + 16), O_LWMUTEX) : 0;
    if (!m) { ulk(); RET(E_UID); }
    s32 n = m->count; u32 w = o->mutex, mu = m->uid; m->count = 0; m->owner = 0; st_u32(w, 0); st_u32(w + 8, 0); WakeAllConditionVariable(&m->cv);
    cond_n++; if (o->signals && ++cond_stolen <= 12) lg("[cond] %s waits on %s while a woken thread has not gone on yet (%u of %u waits)%s", SELF->name, o->name, cond_stolen, cond_n, cond_old ? ": takes its signal" : "");
    if (cond_old) {
        o->waiters++; while (!o->signals) { if (!obj_wait(c, o, "condition", A(1), &dl)) { r = E_TIMEOUT; break; } if (cond_slow) cond_late(); }
        if (!r) o->signals--; o->waiters--; if (o->signals > o->waiters) o->signals = o->waiters;
    } else {
        CW me = { 0, 0 }, **q = (CW **)&o->p; while (*q) q = &(*q)->next; *q = &me;
        while (!me.go) { if (!obj_wait(c, o, "condition", A(1), &dl)) { r = E_TIMEOUT; break; } if (cond_slow) cond_late(); }
        if (me.go == 1) o->signals--; else if (!me.go) { for (q = (CW **)&o->p; *q; q = &(*q)->next) if (*q == &me) { *q = me.next; break; } }
    }
    ulk(); lock_obj(c, mu, O_LWMUTEX, n, 0, 0, w); RET(r);
}
static void cond_free(OBJ *o) { for (CW *q = o->p, *x; q; q = x) { x = q->next; q->go = 2; } o->p = 0; obj_free(o); }      /* deleted while threads wait: they go on */
I(sceKernelDeleteLwCond) { lk(); OBJ *o = obj_get(ld_u32(A(0)), O_LWCOND); if (o) cond_free(o); ulk(); RET(o ? 0 : E_UID); }
I(sceKernelWaitLwCond) { cond_wait(c); }
I(sceKernelWaitLwCondCB) { cond_wait(c); }
static void cond_signal(CPU *c, int all) { lk(); OBJ *o = obj_get(ld_u32(A(0)), O_LWCOND); if (o) { if (o->p) for (CW *q; (q = o->p) != 0; ) { o->p = q->next; o->signals++; q->go = 1; if (!all) break; } else if (o->waiters) o->signals = all ? o->waiters : o->signals < o->waiters ? o->signals + 1 : o->waiters; WakeAllConditionVariable(&o->cv); } ulk(); RET(o ? 0 : E_UID); }
I(sceKernelSignalLwCond) { cond_signal(c, 0); }
I(sceKernelSignalLwCondAll) { cond_signal(c, 1); }
I(sceKernelCreateEventFlag) { lk(); OBJ *o = obj_new(O_EVF, A(0)); o->bits = A(2); ulk(); RET(o->uid); }
I(sceKernelSetEventFlag) { lk(); OBJ *o = obj_get(A(0), O_EVF); if (o) { o->bits |= A(1); WakeAllConditionVariable(&o->cv); } ulk(); RET(o ? 0 : E_UID); }
I(sceKernelWaitEventFlag) {
    u64 dl = 0; u32 p = A(1), m = A(2), out = A(3), r = 0, b = 0; lk();
    for (;;) { OBJ *o = obj_get(A(0), O_EVF); if (!o) { r = E_UID; break; } b = o->bits; if (m & 1 ? b & p : (b & p) == p) { if (m & 2) o->bits = 0; else if (m & 4) o->bits &= ~p; break; } if (!obj_wait(c, o, "event flag", A(4), &dl)) { r = E_TIMEOUT; break; } }
    ulk(); if (out) st_u32(out, b); RET(r);
}

/* ---- message pipes */
I(sceKernelCreateMsgPipe) { lk(); OBJ *o = obj_new(O_PIPE, A(0)); o->size = A(3) ? (A(3) + 4095) & ~4095u : 4096; o->p = VirtualAlloc(0, o->size, 0x3000, 4); ulk(); RET(o->uid); }
static void pipe(CPU *c, int send) {
    u32 id = A(0), buf = A(1), n = A(2), mode = A(3), res = A(4), r = 0, done = 0; u64 dl = 0; lk();
    while (done < n) {
        OBJ *o = obj_get(id, O_PIPE); if (!o) { r = E_UID; break; }
        u32 k = send ? o->size - o->fill : o->fill; if (k > n - done) k = n - done;
        if (k) {
            u8 *q = o->p; for (u32 i = 0; i < k; i++) if (send) q[(o->rd + o->fill + i) % o->size] = ld_u8(buf + done + i); else st_u8(buf + done + i, q[(o->rd + i) % o->size]);
            if (send) o->fill += k; else { o->rd = (o->rd + k) % o->size; o->fill -= k; }
            done += k; WakeAllConditionVariable(&o->cv); if (!(mode & 1)) break; continue;
        }
        if (mode & 0x10) { r = done ? 0 : send ? 0x80028122 : 0x80028123; break; }
        if (!obj_wait(c, o, send ? "pipe send" : "pipe receive", A(5), &dl)) { r = E_TIMEOUT; break; }
    }
    ulk(); if (res) st_u32(res, done); RET(r);
}
I(sceKernelSendMsgPipe) { pipe(c, 1); }
I(sceKernelReceiveMsgPipe) { pipe(c, 0); }

/* ---- memory blocks */
I(sceKernelAllocMemBlock) {
    u32 type = A(1), size = A(2), op = A(3), al = 0; if (op && ld_u32(op + 4) & 4) al = ld_u32(op + 8);
    int cd = (type >> 24) == 9; if (cd && al < 0x40000) al = 0x40000; u32 a = gmem(size, al, cd);
    lg("memory block %s, type %x, %x bytes -> %x", STR(A(0)), type, size, a); if (!a) RET(0x80024302);
    lk(); OBJ *o = obj_new(O_MEM, A(0)); o->addr = a; o->size = size; o->kind = type; ulk(); RET(o->uid);
}
I(sceKernelFreeMemBlock) { lk(); OBJ *o = obj_get(A(0), O_MEM); if (o) { gmem_free(o->addr, o->size); obj_free(o); } ulk(); RET(o ? 0 : E_UID); }
I(sceKernelGetMemBlockBase) { lk(); OBJ *o = obj_get(A(0), O_MEM); if (o) st_u32(A(1), o->addr); ulk(); RET(o ? 0 : E_UID); }
static OBJ *memat(u32 a) { for (u32 i = 0; i < 8192; i++) if (objs[i].type == O_MEM && a - objs[i].addr < objs[i].size) return &objs[i]; return 0; }
I(sceKernelFindMemBlockByAddr) { lk(); OBJ *o = memat(A(0)); ulk(); RET(o ? o->uid : 0x80024305); }
I(sceKernelGetMemBlockInfoByAddr) { lk(); OBJ *o = memat(A(0)); u32 p = A(1); if (o) { st_u32(p + 4, o->addr); st_u32(p + 8, o->size); st_u32(p + 12, 0xD0); st_u32(p + 16, 6); st_u32(p + 20, o->kind); } ulk(); RET(o ? 0 : 0x80024305); }

/* ---- files. app0: is the game folder, everything else goes below save\ (test runs with timelimit.txt: save_test\, so they never touch the player's progress) */
/* Texts for keyboard and mouse (keytext.h): opening misc\en\ or misc\uk\game.nlu opens a copy written at the first open of the run to
   textcache\game_<language>.nlu, made from the game's own file with the lines of keytext.h replaced. notextfix.txt = the game's file. */
#include "keytext.h"
static u32 kt_len(const char *s) { u32 n = 0; while (s[n]) n++; return n; }
static void kt_put(u16 *o, u32 *m, const char *s) {           /* our text into the UTF-16 copy, {name} = the bound key's name */
    for (; *s; s++) {
        if (*s == '{') { const char *e = s + 1; while (*e && *e != '}') e++; u32 l = (u32)(e - s - 1); int caps = s[1] >= 'A' && s[1] <= 'Z';
            for (u32 a = 0; *e && a < B_N; a++) { u32 j = 0; if (kt_len(in_bind_id[a]) != l) continue; while (j < l && (s[1 + j] | 32) == in_bind_id[a][j]) j++; if (j < l) continue;
                char n[24]; u32 c = in_bind[a][0] ? in_bind[a][0] : in_bind[a][1]; in_keyname(c, n); if (!c) scopy(n, "(no key)", 10);
                for (char *q = n; *q; q++) o[(*m)++] = (u8)(caps && *q >= 'a' && *q <= 'z' ? *q - 32 : *q); s = e; break; }
            if (s == e) continue; }
        o[(*m)++] = (u8)*s;
    }
}
/* New Game+ (Dec 21, user): the main menu's 2nd entry (was View EULA, now "New Game +") opens the Single Player page with every mission, and the
   game's progress switched in memory to its own save folder (save_ngplus\; hooks.c ng_enter / ng_leave). g_ngp_live = New Game+ is in memory now. */
int g_ngp_live; int ngplus(void) { return g_ngp_live; }
static const char *const kt_ngp[][2] = { { "UI_HEADER_SINGLEPLAYER", "New Game +" } };      /* only in New Game+ mode */
/* The same texts for the controller (Dec 23). The game asks for a text by its key (8130E534: r0 = key; a hash table of key -> text). When one of ours is asked for, the key is
   exchanged for our own ("~K012" keyboard, "~P012" controller), whose text is written here from the bindings of the moment and the device used last. So prompts name the right
   buttons at once after a change of device or of a binding; a page that is already up keeps its texts. nopadtext.txt = off. Only while the English copy above is in use. */
static int kt_on;
static u32 kt_word(const char *s, const char *w) { u32 n = 0; while (w[n]) { if (s[n] != w[n]) return 0; n++; } return n; }
static void kt_puts(u16 *o, u32 *m, const char *s) { while (*s) o[(*m)++] = (u8)*s++; }
static void kt_pad(u16 *o, u32 *m, const char *s, const char *from) {
    u16 g[24]; int ps = in_pad_ps(); for (; *s; s++) { u32 n;
        if ((n = kt_word(s, "{forward} {left} {back} {right}"))) { if (in_pad_ps()) o[(*m)++] = 0x25D0; else kt_puts(o, m, "the left stick"); s += n - 1; continue; }
        if ((s == from || s[-1] == ' ') && ((n = kt_word(s, "Enter ")) || (n = kt_word(s, "Backspace ")) || (n = kt_word(s, "Esc ")) || (n = kt_word(s, "Arrows ")))) {
            if (*s == 'A') o[(*m)++] = 0x2195; else { in_padglyph(*s == 'E' && s[1] == 'n' ? 0x1000 : *s == 'B' ? 0x2000 : 0x10, g); for (u16 *q = g; *q; q++) o[(*m)++] = *q; } o[(*m)++] = ' '; s += n - 1; continue; }
        if (*s == '{') { const char *e = s + 1; while (*e && *e != '}') e++; u32 l = (u32)(e - s - 1), a = 0; for (; *e && a < B_N; a++) { u32 j = 0; if (kt_len(in_bind_id[a]) != l) continue; while (j < l && (s[1 + j] | 32) == in_bind_id[a][j]) j++; if (j == l) break; }
            if (*e && a < B_N) { in_padglyph(in_pad[a], g); int caps = s[1] >= 'A' && s[1] <= 'Z'; for (u16 *q = g; *q; q++) o[(*m)++] = (u16)(caps && *q >= 'a' && *q <= 'z' ? *q - 32 : *q); s = e; continue; } }
        o[(*m)++] = (u8)*s; } (void)ps;
}
enum { KT_N = sizeof kt_full / sizeof *kt_full, KT_LEN = 420 }; static u32 kt_buf, kt_key, kt_hash; static u32 kt_gen[KT_N][2];      /* the text's number + 1, 0 = none yet; [1] controller */
void kt_ask(CPU *c) {      /* hooks.c, at the start of 8130E534 */
    static int off = -1; if (off < 0) { char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), "nopadtext.txt", 40); off = GetFileAttributesA(q) != 0xFFFFFFFF; } if (off || !kt_on || !c->r[0]) return;
    const char *k = STR(c->r[0]); u32 i = 0; for (; i < KT_N; i++) { const char *t = kt_full[i][0]; u32 j = 0; while (t[j] && ((k[j] ^ t[j]) & ~32) == 0) j++; if (!t[j] && !k[j]) break; } if (i == KT_N) return;
    if (ngplus()) for (u32 j = 0; j < sizeof kt_ngp / sizeof *kt_ngp; j++) if (streq(kt_full[i][0], kt_ngp[j][0])) return;
    u32 h = ld_u32(0x8187831C); if (!h) return; if (!kt_buf) { kt_buf = gmem((KT_N * 2 * KT_LEN * 2 + 0xFFFF) & ~0xFFFFu, 0, 0); kt_key = gmem(0x10000, 0, 0); if (!kt_buf || !kt_key) { off = 1; return; } }
    if (h != kt_hash) kt_hash = h, memset(kt_gen, 0, sizeof kt_gen);
    int d = in_dev != 0; { extern int sens_pad; const char *w = kt_full[i][0]; if (streq(w, "UI_LABEL_LOOKSENSITIVITY") || streq(w, "UI_LABEL_FLIPANALOGSTICKS") || streq(w, "UI_LABEL_FLIPTRIGGERS")) d = sens_pad; } u32 at = kt_buf + (i * 2 + d) * KT_LEN * 2, key = kt_key + (i * 2 + d) * 8, gen = (in_bind_gen << 1 | (u32)(d && in_pad_ps())) + 1;
    if (kt_gen[i][d] != gen) { int fresh = !kt_gen[i][d]; static SRW lk; AcquireSRWLockExclusive(&lk); u32 m = 0; static u16 o[2048]; const char *s = kt_full[i][1];
        if (d) { for (u32 j = 0; j < sizeof kt_padtext / sizeof *kt_padtext; j++) if (streq(kt_padtext[j][0], kt_full[i][0])) s = kt_padtext[j][1]; kt_pad(o, &m, s, s); } else kt_put(o, &m, s); if (m > KT_LEN - 1) m = KT_LEN - 1; o[m++] = 0; memcpy(G(at), o, m * 2); ReleaseSRWLockExclusive(&lk);
        if (fresh) { char *q = STR(key); q[0] = '~'; q[1] = d ? 'P' : 'K'; q[2] = (char)('0' + i / 100); q[3] = (char)('0' + i / 10 % 10); q[4] = (char)('0' + i % 10); q[5] = 0;
            CPU k2 = *c; c->r[0] = h; c->r[1] = key; c->r[2] = at; guest_call(c, 0x812F8855); u32 ok = c->r[0]; *c = k2; if (!ok) { static u32 n; if (n++ < 5) lg("[text] the game's table did not take %s", q); return; } }
        kt_gen[i][d] = gen; }
    c->r[0] = key;
}
static int kt_copy(const char *src, const char *lang, char *out) {
    scopy(out, g_root, 300); scopy(out + slen(out), "textcache", 20); CreateDirectoryA(out, 0); scopy(out + slen(out), ngplus() ? "\\ngp_game_" : "\\game_", 12); scopy(out + slen(out), lang, 4); scopy(out + slen(out), ".nlu", 8);
    static char made[4][4]; static u32 nmade; for (u32 i = 0; i < nmade; i++) if (!memcmp(made[i], lang, 3)) return 1;
    in_bind_load(); HANDLE h = CreateFileA(src, 0x80000000u, 3, 0, 3, 0x80, 0); if (h == (HANDLE)-1) return 0; s64 sz = 0; GetFileSizeEx(h, &sz); if (sz < 4 || sz > (64 << 20)) { CloseHandle(h); return 0; }
    u16 *in = VirtualAlloc(0, (u64)sz + 4, 0x3000, 4); u32 got = 0; ReadFile(h, in, (u32)sz, &got, 0); CloseHandle(h); u32 n = got / 2;
    u16 *o = VirtualAlloc(0, (u64)sz * 2 + (1 << 20), 0x3000, 4); u32 m = 0, full = 0, part = 0;
    for (u32 a = 0; a < n;) {
        u32 e = a; while (e < n && in[e] != '\r' && in[e] != '\n') e++;              /* one line: in[a..e) */
        u32 k = a; if (k < n && in[k] == 0xFEFF) o[m++] = in[k++]; u32 ks = k; while (k < e && in[k] != ' ') k++; u32 kl = k - ks; int done = 0;
        if (ngplus()) for (u32 i = 0; i < sizeof kt_ngp / sizeof *kt_ngp && !done; i++) { const char *key = kt_ngp[i][0]; if (kt_len(key) != kl || k >= e) continue; u32 j = 0; while (j < kl && in[ks + j] == (u16)key[j]) j++; if (j < kl) continue;
            for (u32 c = a; c <= k; c++) o[m++] = in[c]; kt_put(o, &m, kt_ngp[i][1]); done = 1; full++; }
        for (u32 i = 0; i < sizeof kt_full / sizeof *kt_full && !done; i++) { const char *key = kt_full[i][0]; if (kt_len(key) != kl || k >= e) continue; u32 j = 0; while (j < kl && in[ks + j] == (u16)key[j]) j++; if (j < kl) continue;
            for (u32 c = a; c <= k; c++) o[m++] = in[c]; kt_put(o, &m, kt_full[i][1]); done = 1; full++; }
        for (u32 i = 0; i < sizeof kt_part / sizeof *kt_part && !done; i++) { const char *key = kt_part[i][0], *from = kt_part[i][1], *to = kt_part[i][2]; if (kt_len(key) != kl || k >= e) continue; u32 j = 0; while (j < kl && in[ks + j] == (u16)key[j]) j++; if (j < kl) continue;
            u32 fl = kt_len(from); for (u32 c = a; c < e;) { u32 q = 0; if (c + fl <= e) while (q < fl && in[c + q] == (u16)from[q]) q++; if (fl && q == fl) { kt_put(o, &m, to); c += fl; done = 1; } else o[m++] = in[c++]; }
            if (done) part++; else { m -= e - a; } }
        if (!done) for (u32 c = a; c < e; c++) o[m++] = in[c];
        a = e; while (a < n && (in[a] == '\r' || in[a] == '\n')) o[m++] = in[a++];
    }
    h = CreateFileA(out, 0x40000000u, 0, 0, 2, 0x80, 0); u32 w = 0; if (h != (HANDLE)-1) { WriteFile(h, o, m * 2, &w, 0); CloseHandle(h); }
    VirtualFree(in, 0, 0x8000); VirtualFree(o, 0, 0x8000); if (w != m * 2) return 0;
    if (nmade < 4) memcpy(made[nmade++], lang, 3); lg("text: %s for keyboard and mouse (%u lines, %u pieces changed) -> %s", lang, full, part, out); return 1;
}
static void kt_redirect(char *d) {           /* d: the PC path of a game file; for the English texts, the rewritten copy */
    u32 n = slen(d); static const char w[] = "\\game.nlu"; if (n < 17) return; for (u32 i = 0; i < 9; i++) { char c = d[n - 9 + i]; if (c >= 'A' && c <= 'Z') c += 32; if (c != w[i]) return; }
    char l[3] = { d[n - 11] | 32, d[n - 10] | 32, 0 }; if (d[n - 12] != '\\' || !((l[0] == 'e' && l[1] == 'n') || (l[0] == 'u' && l[1] == 'k'))) return;
    static int off = -1; if (off < 0) { char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), "notextfix.txt", 40); off = GetFileAttributesA(q) != 0xFFFFFFFF; } if (off) return;
    char out[400]; if (kt_copy(d, l, out)) scopy(d, out, 300), kt_on = 1;
}
int hostpath(const char *g, char *d) {
    u32 n = slen(g_root); memcpy(d, g_root, n); const char *p = g; while (*p && *p != ':') p++;
    if (!*p) { scopy(d + n, "game\\", 10); n += 5; p = g; }
    else { int app = p - g == 4 && !memcmp(g, "app0", 4); if (app) scopy(d + n, "game\\", 10), n += 5; else { static const char *dir; if (!dir) { char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), "timelimit.txt", 40); dir = GetFileAttributesA(q) == 0xFFFFFFFF ? "save" : "save_test"; } scopy(d + n, dir, 14); if (g_ngp_live) scopy(d + slen(d), "_ngplus", 10); CreateDirectoryA(d, 0); n = slen(d); d[n++] = '\\'; } if (!app) { memcpy(d + n, g, p - g); n += (u32)(p - g); d[n] = 0; CreateDirectoryA(d, 0); d[n++] = '\\'; } p++; }
    while (*p == '/' || *p == '\\') p++;
    for (; *p && n < 290; p++) { if (*p == '.' && p[1] == '.') return 0; if (*p == '/' && d[n - 1] == '\\') continue; d[n++] = *p == '/' ? '\\' : *p; }
    while (n && d[n - 1] == '\\') n--; d[n] = 0; kt_redirect(d); return 1;
}
static u32 ioerr(void) { u32 e = GetLastError(); return e == 2 || e == 3 ? 0x80010002 : e == 5 ? 0x8001000D : e == 183 || e == 80 ? 0x80010011 : 0x80010005; }
static void hud_seen(const char *s, u32 k){ extern volatile int in_mp; const char *f = s + k; while (f > s && f[-1] != '/') f--; static const char *const nm[3] = { "hud_mp.gfx", "hud_sp.gfx", "menu_main.gfx" }; for (int q = 0; q < 3; q++) { u32 j = 0; for (; nm[q][j]; j++) { char c = f[j]; if (c >= 'A' && c <= 'Z') c += 32; if (c != nm[q][j]) break; } if (!nm[q][j] && !f[j]) { if (in_mp != !q) lg("[hud] %s: the %s HUD is the live one", nm[q], q ? "campaign's" : "online"); in_mp = !q; } } }      /* Dec 22: which of the two HUD objects is in use (hooks.c in_hud_now) */
I(sceIoOpen) {
    char b[320]; u32 f = A(1);
    if (!memcmp(STR(A(0)), "tty", 3)) { lk(); OBJ *o = obj_new(O_FILE, A(0)); ulk(); RET(o->uid); }          /* the console: no handle */
    if (!hostpath(STR(A(0)), b)) RET(0x80010002);
    u32 acc = (f & 1 ? 0x80000000u : 0) | (f & 2 ? 0x40000000u : 0), cr = f & 0x200 ? (f & 0x800 ? 1 : f & 0x400 ? 2 : 4) : f & 0x400 ? 5 : 3;
    HANDLE h = CreateFileA(b, acc, 3, 0, cr, 0x80, 0); u32 e = h == (HANDLE)-1 ? ioerr() : 0; lg("open %s (%x) -> %s", STR(A(0)), f, e ? "not found" : "ok"); if (e) RET(e); { const char *q = STR(A(0)); hud_seen(q, slen(q)); }
    if (f & 0x100) SetFilePointerEx(h, 0, 0, 2);
    lk(); OBJ *o = obj_new(O_FILE, 0); o->h = h; scopy(o->path, b, 300); ulk(); RET(o->uid);
}
static OBJ *file(u32 fd) { lk(); OBJ *o = obj_get(fd, O_FILE); ulk(); return o; }
I(sceIoClose) { lk(); OBJ *o = obj_get(A(0), O_FILE); if (o) { if (o->h) CloseHandle(o->h); obj_free(o); } ulk(); RET(o ? 0 : 0x80010009); }
/* Changes to the main menu's script (Menu_Main.gfx, tools\gfxscript.py shows it), made in memory while the game reads the file. The game itself offers New Game only on an empty save and
   Load Level only after mission 1; with allmissions.txt only (Dec 22, the user: as before; until then always): Continue + Load Level are there as soon as a checkpoint is saved, and Load Level also lists the mission being played (its first checkpoint = start again).
   allmissions.txt: every mission and checkpoint can be chosen. */
static void menu_patch(OBJ *o, u64 off, u32 buf, u32 n) {
    static const struct { u32 at; u8 len, all, was, is; } p[] = { { 0x131A1, 1, 1, 0x00, 0x7F }, { 0x1345D, 1, 1, 0x0C, 0x0D }, { 0x1316B, 1, 1, 0x00, 0x7F }, { 0x13454, 13, 1, 0xD2, 0x02 }, { 0x134A0, 13, 1, 0xD2, 0x02 } };
    const char *s = o->path; u32 k = slen(s); static const char w[] = "menu_main.gfx"; if (k < 13) return; for (u32 i = 0; i < 13; i++) { char c = s[k - 13 + i]; if (c >= 'A' && c <= 'Z') c += 32; if (c != w[i]) return; }
    char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), "allmissions.txt", 40); int all = GetFileAttributesA(q) != 0xFFFFFFFF;      /* New Game+ opens every mission through menuData (hooks.c ng_fill) */ static u8 skip[5]; u32 done = 0;
    for (u32 i = 0; i < 5; i++) { if (p[i].all && !all) continue; for (u32 j = 0; j < p[i].len; j++) { u64 a = p[i].at + j; if (a < off || a >= off + n) continue; u32 g = buf + (u32)(a - off); if (!j) skip[i] = ld_u8(g) != p[i].was; if (skip[i]) { if (!j) lg("menu: byte %x is not what was expected, left alone", (u32)a); continue; } st_u8(g, p[i].is); done++; } }
    if (done) lg("menu: Load Level opened%s (%u bytes)", all ? ", all missions" : "", done);
}
/* Options menu (Main, Pause SP / MP): "View Controls" is now "Graphics" (keytext.h; its popup is replaced by an empty page, see the Key Bindings patch below), and MenuMaster.lala (opens the chosen item) tells
   the game fscommand("lala(", target) in place of its debug trace; hooks.c 811E486E opens the key binding panel for target List_Flip, whose label
   keytext.h renames "Key Bindings". nokeymenu.txt = the game's menu. */
static const struct { const char *f; u32 at; u8 n; const char *was, *is; } kpatch[] = {
    /* The save messages (Error.gfx) and the online agreement (EULA.gfx) draw the cross / circle as a symbol of its own beside the text: none (), the key stands in the text (keytext.h SYS_OK ...) */
    /* The online death screen (KillScreen.gfx setButtons, Dec 23): the same; its "Change Loadout" gets a text key of its own, as the pause menu shows the plain one */
    { "killscreen.gfx", 0x6781, 3, "2cb903", "2c0102" },
    { "killscreen.gfx", 0x67A5, 3, "2cbb03", "2c0102" },
    { "killscreen.gfx", 0x67CD, 3, "2cbb03", "2c0102" },
    { "killscreen.gfx", 0x67F1, 3, "2cb903", "2c0102" },
    { "killscreen.gfx", 0x3FB1, 22, "55495f4c4142454c5f4348414e47454c4f41444f5554", "55495f4c4142454c5f4348414e47454c4f41444f5532" },
    { "error.gfx", 0x1B23, 2, "2c57", "2c01" },
    { "error.gfx", 0x1B30, 2, "2c59", "2c01" },
    { "error.gfx", 0x1B3B, 2, "2c59", "2c01" },
    { "error.gfx", 0x1B48, 2, "2c57", "2c01" },
    { "eula.gfx", 0x2F6A, 3, "2c9d01", "2c0302" },
    { "eula.gfx", 0x2F78, 3, "2c9f01", "2c0302" },
    { "eula.gfx", 0x2F84, 3, "2c9f01", "2c0302" },
    { "eula.gfx", 0x2F92, 3, "2c9d01", "2c0302" },
    { "menu_main.gfx", 0x14DE8, 29, "d0669e05121500005dc806d066a3052caf0ca0d1a02ccb09a04fc80601", "5dd5062caf0cd14fd50602020202020202020202020202020202020202" },
    { "menu_pause_sp.gfx", 0x9FA6, 29, "d066f502121500005d8804d066fa022cc506a0d1a02c8504a04f880401", "5d94042cc506d14f940402020202020202020202020202020202020202" },
    { "menu_pause_mp.gfx", 0x8F26, 29, "d066e402121500005dfa03d066e9022cf405a0d1a02c8105a04ffa0301", "5dfd032cf405d14ffd0302020202020202020202020202020202020202" },
    /* Multiplayer page: "Leaderboards" (they were on Sony's servers) is "Change Gamertag" (keytext.h); its function leaderboard_show -> fscommand("leaderboardRequest"), which hooks.c answers */
    { "menu_main.gfx", 0x108CA, 54, "d030d066c203120f00005dc806d066ca032c850aa04fc80601d066de034fd80900d02400688904d0240068f204d024002a4fed040247", "d0305dd5062c880a4fd50601020202020202020202020202020202020202020202020202020202020202020202020202020202020247" },
    /* "Trophies" taken out of the main menu (4 lists) and the pause menu (the user): their addFolder calls -> nops */
    { "menu_main.gfx", 0xC859, 14, "d0668b012cf3072cf4074fa90702", "0202020202020202020202020202" },
    { "menu_main.gfx", 0xC8D3, 14, "d0668b012cf3072cf4074fa90702", "0202020202020202020202020202" },
    { "menu_main.gfx", 0xC94D, 14, "d0668b012cf3072cf4074fa90702", "0202020202020202020202020202" },
    { "menu_main.gfx", 0xC9C6, 14, "d0668b012cf3072cf4074fa90702", "0202020202020202020202020202" },
    { "menu_pause_sp.gfx", 0x67D1, 13, "d0665a2cd4042cd5044fcd0402", "02020202020202020202020202" },
    /* Look/Aim options: three sliders, Look / ADS / Scope Sensitivity (Dec 22, the user). Made by tools\sensmenu.py, explained there; hooks.c sens_* fills and reads them. The last line: two more locals */
    { "menu_main.gfx", 0x9492, 5, "4500004300", "4500004a00" },
    { "menu_main.gfx", 0xB583, 8, "d05d434a43006845", "d05d4a4a4a006845" },
    { "menu_main.gfx", 0x949C, 5, "4700004300", "4700004a00" },
    { "menu_main.gfx", 0xB58B, 8, "d05d434a43006847", "d05d4a4a4a006847" },
    { "menu_main.gfx", 0xB6F4, 126, "d066452ce40661b901d0664566b80124002cde0661d406d0664566bb0124002c5761d406d0664566b80124012cdf0661d406d0664566bb0124012c5761d406d066472ce50661b901d0664766b80124002cde0661d406d0664766bb0124002c5961d406d0664766b80124012cdf0661d406d0664766bb0124012c5961d406", "d066452ce40661b901d066452ce40661bd01d066472ce50661b901d066472ce50661bd01020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202" },
    { "menu_main.gfx", 0xD0C1, 83, "d0668b01d166c40761a707d0668b01d0668c0166c50766cc074fc70701d0668b01d0668c0166c50766cd074fcb0701d0668b01d0668c0166c50766ce074fcb0701d0668b01d0668c0166c50766cf074fcb0701", "d0668b012ad7d166c40761a707d0668c0166c507d6d3d266cc074fc70701d3d26680084fc70701d3d26681084fc70701d3d266ce074fcb0701d3d266cf074fcb07010202020202020202020202020202020202" },
    { "menu_main.gfx", 0xDA2F, 83, "d0668b01d166c40761a707d0668b01d0668c0166c50766cc074fc70701d0668b01d0668c0166c50766cd074fcb0701d0668b01d0668c0166c50766ce074fcb0701d0668b01d0668c0166c50766cf074fcb0701", "d0668b012ad7d166c40761a707d0668c0166c507d6d3d266cc074fc70701d3d26680084fc70701d3d26681084fc70701d3d266ce074fcb0701d3d266cf074fcb07010202020202020202020202020202020202" },
    { "menu_pause_sp.gfx", 0x4D9B, 5, "3e00003c00", "3e00004300" },
    { "menu_pause_sp.gfx", 0x623F, 8, "d05d3c4a3c00683e", "d05d434a4300683e" },
    { "menu_pause_sp.gfx", 0x4DA5, 5, "4000003c00", "4000004300" },
    { "menu_pause_sp.gfx", 0x6247, 8, "d05d3c4a3c006840", "d05d434a43006840" },
    { "menu_pause_sp.gfx", 0x6392, 116, "d0663e2cc4046161d0663e666324002cbe0461a304d0663e666524002c5261a304d0663e666324012cbf0461a304d0663e666524012c5261a304d066402cc5046161d06640666324002cbe0461a304d06640666524002c5461a304d06640666324012cbf0461a304d06640666524012c5461a304", "d0663e2cc4046161d0663e2cc4046162d066402cc5046161d066402cc5046162020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202" },
    { "menu_pause_sp.gfx", 0x6D4A, 74, "d0665ad166e20461c904d0665ad0665b66e30466ea044fe50401d0665ad0665b66e30466eb044fe90401d0665ad0665b66e30466ec044fe90401d0665ad0665b66e30466ed044fe90401", "d0665a2ad7d166e20461c904d0665b66e304d6d3d266ea044fe50401d3d266ee044fe50401d3d266ef044fe50401d3d266ec044fe90401d3d266ed044fe9040102020202020202020202" },
    { "menu_pause_mp.gfx", 0x45AA, 5, "2500002300", "2500002a00" },
    { "menu_pause_mp.gfx", 0x565A, 8, "d05d234a23006825", "d05d2a4a2a006825" },
    { "menu_pause_mp.gfx", 0x45B4, 5, "2700002300", "2700002a00" },
    { "menu_pause_mp.gfx", 0x5662, 8, "d05d234a23006827", "d05d2a4a2a006827" },
    { "menu_pause_mp.gfx", 0x57AD, 116, "d066252c89046151d06625665324002c8304618404d06625665524002c34618404d06625665324012c8404618404d06625665524012c34618404d066272c8a046151d06627665324002c8304618404d06627665524002c36618404d06627665324012c8404618404d06627665524012c36618404", "d066252c89046151d066252c89046152d066272c8a046151d066272c8a046152020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202" },
    { "menu_pause_mp.gfx", 0x5FAA, 74, "d06644d166c60461c204d06644d0664366c70466cb044fc90401d06644d0664366c70466cc044fcd0401d06644d0664366c70466ce044fcd0401d06644d0664366c70466cf044fcd0401", "d066442ad7d166c60461c204d0664366c704d6d3d266cb044fc90401d3d266d0044fc90401d3d266d1044fc90401d3d266ce044fcd0401d3d266cf044fcd040102020202020202020202" },
    { "menu_pause_mp.gfx", 0x5D8D, 3, "1c0402", "1c0404" },
    /* An empty list page opened by buttons (Dec 23, the user: leaving the key bindings froze): the list highlighted row 0, which is not there, and its script stopped before the page
       was registered, so nothing could leave it. Now only with rows. Made by tools\emptylist.py */
    { "menu_main.gfx", 0x15201, 71, "d066b80566e40a962a120a000029d266e50a2ce308ab962a120a000029d266e50a2ce508ab96121d0000d02400688202d0668d034fe60a00d066b105d066820266e00a4fe70a00", "d066b80566e40a113c0000d266df0a66e10a12310000d266e50a2ce30813260000d266e50a2ce508131b0000d02400688202d0668d034fe60a00d066b105240066e00a4fe70a00" },
    { "menu_pause_sp.gfx", 0xA3BE, 71, "d0668f0366a106962a120a000029d266a2062ccf06ab962a120a000029d266a2062cd006ab96121d0000d02400688601d066f9014fa30600d0668803d0668601669d064fa40600", "d0668f0366a106113c0000d2669c06669e0612310000d02400688601d066f9014fa30600d06688032400669d064fa4060002020202020202020202020202020202020202020202" },
    { "menu_pause_mp.gfx", 0x9916, 69, "d0668903669c06962a120a000029d2669d062c8c06ab962a120a000029d2669d062c8d06ab96121b0000d02400686ad066fd014f9e0600d066f602d0666a6698064f9f0600", "d0668903669c06113a0000d2669706669906122f0000d02400686ad066fd014f9e0600d066f60224006698064f9f0600020202020202020202020202020202020202020202" },
    { "menu_main.gfx", 0x15614, 35, "d066ae05121b00005dc806d066b4052cc30ca0d1a02cff09a0d2a02ccb09a04fc80601", "d066b10566df0611180000d066b805274ff40a01470202020202020202020202020202" },
    { "menu_pause_sp.gfx", 0xA7D1, 35, "d0668503121b00005d8804d0668b032cde06a0d1a02c8404a0d2a02c8504a04f880401", "d066880366990411180000d0668f03274fb10601470202020202020202020202020202" },
    { "menu_pause_mp.gfx", 0x9D24, 35, "d0668303121b00005dfa03d06686032c8706a0d1a02cdd05a0d2a02c8105a04ffa0301", "d066f602668d0511180000d0668903274fac0601470202020202020202020202020202" },
    /* the Key Bindings page (was Flip Control Options): its two addToggle calls are gone, so the game shows the page empty and render.c fills it. In their
       place, and in place of the controls popup's registration (Popup_Controls, a picture of the Vita), a second empty page like it is made under the name
       "Popup_Controls" (header UI_LABEL_VIEWCONTROLS = "Graphics"): the View Controls entry, renamed Graphics, opens it and render.c draws the graphics page on it. */
    { "menu_main.gfx", 0xDABE, 58, "d0668b01d0668c0166c5076680084fcb0701d0668b01d0668c0166c5076681084fcb0701d02c80092cb6084f8d0102d0668b01d1669e0761a707", "d02cb6082caa084f8f0102d0668b012a2cb50861a1072661c307d0668b012cba08619507d0668b012cbb08619607d0668b01d166c40761a70702" },
    { "menu_pause_sp.gfx", 0x6DCA, 52, "d0665ad0665b66e30466ee044fe90401d0665ad0665b66e30466ef044fe90401d02c83052cfd044f5c02d0665ad166ce0461c904", "d02cfd042ced044f5e02d0665a2a2cfc0461c3042661e104d0665a2cff0461ca04d0665a2c800561cb04d0665ad166e20461c904" },
    { "menu_pause_mp.gfx", 0x602A, 52, "d06644d0664366c70466d0044fcd0401d06644d0664366c70466d1044fcd0401d02cc4042cbd044f4102d06644d166d20461c204", "d02cbd042cbe044f3e02d066442a2cbc0461b8042661b904d066442cc00461ba04d066442cc10461bb04d06644d166c60461c204" } };
/* New Game+ menu (Menu_Main, offsets = method Menu() at C4D0 + instruction). mode 0 = normal only, 1 = New Game+ only.
   Main list (15 bytes an entry: label, handler): normal = Single Player, View EULA (shown as "New Game +"), Multiplayer; New Game+ mode = "New Game +" with the Single Player
   handler, "Single Player" with the EULA handler (switches back), Multiplayer (first, so the automatic Enter after the switch can only open the New Game+ page). List_SinglePlayer_E (New Game+ mode) = Continue, New Game, Load Level,
   Options, and the choice of list (130BC + 100: this.unlockAllCheat -> pushtrue) always takes E. */
static const struct { u8 mode; u32 at; u8 n; const char *was, *is; } ngpatch[] = {
    /* Dec 22 (user): Single Player opens a choice page (New Game / New Game +) first, New Game + shows a message (keytext.h), the main menu has no New Game + of its own. Made by tools\menuchoice.py. */
    /* List_MainMenu_Retail: Single Player (choice page), Multiplayer */
    { 0, 0xC544, 45, "d0668b012cc307d16697074f980702d0668b012cc407d1669a074f980702d0668b012cc607d1669b074f980702", "d0668b012cc307d166ac074f980702d0668b012cc407d1669a074f980702020202020202020202020202020202" },
    /* List_MainMenu: the same */
    { 0, 0xC58D, 60, "d0668b012cc307d16697074f980702d0668b012cc407d1669a074f980702d0668b012cc607d1669b074f980702d0668b012cc807d1669c074f980702", "d0668b012cc307d166ac074f980702d0668b012cc407d1669a074f980702020202020202020202020202020202020202020202020202020202020202" },
    /* List_MainMenu_TrialMode (never shown) -> the New Game + message */
    { 0, 0xC4EE, 58, "d02cc0074f8f0101d0668b012cc107619507d0668b012cc207619607d0668b012cc307d16697074f980702d0668b012cc407d16699074f980702", "d02cc9072cc0074f8d0102d0668b012a2cda09619d072a2cdb0961a0072a2c8a08d1669b074f9f07022c8b08d1669e074f9f0702020202020202" },
    /* List_MPLevelSelect (never shown) -> the choice page */
    { 0, 0xCA48, 108, "d02cfc074f8f0101d0668b012cfb0761a107d0668b012c8108d166ad074f980702d0668b012c8208d166ae074f980702d0668b012c8308d166af074f980702d0668b012c8408d166b0074f980702d0668b012c8508d166b1074f980702d0668b012c8608d166b2074f980702", "d02cfc074f8f0101d0668b012ceb0761a107d0668b01d166a20761a307d0668b01d166a40761a507d0668b01d166ad0761a707d0668b012cec07d16697074f980702d0668b012cc607d16699074f980702020202020202020202020202020202020202020202020202020202" },
    /* singlePlayer_demo -> main menu Single Player: go to the choice page */
    { 0, 0x1327B, 57, "d030d066c203120f00005dc806d066ca032cbe04a04fc806015dd5062c960a2c910b4fd50602d066de03d066e1042c8008462e014fdc090147", "d030d066de034fdf0900d066c3042401d0669c074ffc0902020202020202020202020202020202020202020202020202020202020202020247" },
    /* f_unlockAllCheat -> draw the choice page */
    { 0, 0x10C6E, 176, "d0302400d7d066c203120f00005dc806d066ca032cd603a04fc806015dd5062c940a2c014fd50602d066e104661d24066156d066e104661d240561552c702c83012c84012c85012c86012c87012c8b012c880156088010d52400d610390000092400d71019000009d066e1046628d1d266d00966d009d366d0092661eb09c203d3d066e1046628d1d266d00966d00966e40915d1ffffc202d2d166df0615beffffd026689204d066de03274fea090147", "d030d066de034fdf0900d066b0042c294fdd0901d0669a042661c309d066da042c2b4fe10901d066de03d066e1042cfc07462e014fd70901d066c30424ffd066f7034ffc090202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020247" },
    /* mainMenu_multiplayerLocked -> New Game +: show the message */
    { 0, 0x12166, 35, "d030d066c203120f00005dc806d066ca032ccb04a04fc80601d066de03274fea090147", "d030d066de03d066e1042cc007462e014fd70901020202020202020202020202020247" },
    /* f_mpCheat0 -> back from the choice page to the main menu */
    { 0, 0x10DD9, 39, "d030d066c203120f00005dc806d066ca032cb904a04fc806015dd5062cfb012c81084fd5060247", "d030d066c3042401d066a2044ffc09020202020202020202020202020202020202020202020247" },
    /* singlePlayer_backOut: to the choice page */
    { 0, 0x1324A, 40, "d030d066c203120f00005dc806d066ca032ca405a04fc80601d066c3042401d066a2044ffc090247", "d030d066c3042401d0669c074ffc0902020202020202020202020202020202020202020202020247" },
    { 0, 0xC99C, 70, "d0668b012cf6072cf7074fa90702d0668b012cfb072cfc074fa90702d0668b012cf1072cf2074fa907020202020202020202020202020202d0668b012ced072cee074fa90702", "d0668b012cf007d166aa074f980702d0668b012cec07d166a8074f980702d0668b012cf6072cf7074fa90702d0668b012ced072cee074fa90702020202020202020202020202" },
    /* mainMenu_transition and singlePlayer_transition: fscommand(their name) in place of their trace, so that update.h knows when a page is shown */
    { 0, 0x11FAC, 23, "d066c203120f00005dc806d066ca032cca04a04fc80601", "5dd5062cca044fd50601" "02020202020202020202020202" },
    { 0, 0x130BE, 23, "d066c203120f00005dc806d066ca032cd803a04fc80601", "5dd5062cd8034fd50601" "02020202020202020202020202" },
    /* mainMenu_singlePlayer: unlockAllCheat = false (the usual page) and fscommand("mainMenu_singlePlayer") (hooks.c: back to the normal save), in place of its trace */
    { 0, 0x12093, 23, "d066c203120f00005dc806d066ca032ce704a04fc80601", "d027689204" "5dd5062ce7044fd50601" "0202020202020202" },
    /* mainMenu_viewEULA ("New Game +"): unlockAllCheat = true (the page with every mission: Continue, New Game, Load Level, Options), fscommand("ViewEULA")
       (hooks.c: New Game+ save in memory, no EULA), then what mainMenu_singlePlayer does: removeAllMenus and the transition to the Single Player page */
    { 0, 0x12130, 45, "d030d066c203120f00005dc806d066ca032ca005a04fc806015dd5062cda0a4fd50601d066de03274fea090147",
      "d030" "d026689204" "5dd5062cda0a4fd50601" "d066de034fdf0900" "d066c3042401d066a6034ffc0902" "0202020202" "47"  },
    /* singlePlayer_transition (code 0x130BC): New Game+ = menuData.singlePlayer.lastLevelReached above 6 (hooks.c ng_fill makes it 7, so it also holds after a mission is quit and the
       menu starts again): List_SinglePlayer_E (Continue, ...) once lastCheckpointReached is set (0 until its campaign started), else List_SinglePlayer_TrialMode; the trial-mode test is gone (never a trial) */
    { 0, 0x130FE, 64, "d066e104662f664c12160000d066de03d066e1042cfd07462e014fd7090110ae0000d066920412160000d066de03d066e1042cfa07462e014fd7090110900000", "d066e104661d665624060e320000d066de03d066e104d066e104661d6655110700002cfd07100300002cfa07462e014fd7090110990000020202020202020202" },
    /* Single Player lists B, C, D (Dec 21, user: New Game always, with a warning): Continue, New Game (the game's New Game Plus item: its Yes/No popup, texts in
       keytext.h, Yes -> fscommand("newGamePlus") -> hooks.c ng_reset), (Load Level), Intel, Options. Room: "this.o" fetched once and dup'ed (3 bytes less per item). */
    { 0, 0xC83C, 57, "d0668b012cf007d166aa074f980702d0668b012cf1072cf2074fa907020202020202020202020202020202d0668b012ced072cee074fa90702", "d0668b012a2cf007d166aa074f9807022a2cf907d166ab074f9807022a2cf1072cf2074fa907022ced072cee074fa907020202020202020202" },
    { 0, 0xC8A8, 71, "d0668b012cf007d166aa074f980702d0668b012cf6072cf7074fa90702d0668b012cf1072cf2074fa907020202020202020202020202020202d0668b012ced072cee074fa90702", "d0668b012a2cf007d166aa074f9807022a2cf907d166ab074f9807022a2cf6072cf7074fa907022a2cf1072cf2074fa907022ced072cee074fa907020202020202020202020202" },
    { 0, 0xC922, 71, "d0668b012cf907d166ab074f980702d0668b012cf6072cf7074fa90702d0668b012cf1072cf2074fa907020202020202020202020202020202d0668b012ced072cee074fa90702", "d0668b012a2cf007d166aa074f9807022a2cf907d166ab074f9807022a2cf6072cf7074fa907022a2cf1072cf2074fa907022ced072cee074fa907020202020202020202020202" },
    /* List_SinglePlayer_TrialMode: New Game and Load Level (were Play Demo and Options) = the New Game+ page before its campaign started */
    { 0, 0xCA15, 29, "d0668b012cfe07d166ac074f980702d0668b012ced072cee074fa90702", "d0668b012cec07d166a8074f980702d0668b012cf6072cf7074fa90702" } };
static u8 kp_hex(const char *s, u32 i) { u8 v = 0; for (int k = 0; k < 2; k++) { char c = s[2 * i + k]; v = (u8)(v * 16 + (c <= '9' ? c - '0' : c - 'a' + 10)); } return v; }
static void key_menu_patch(OBJ *o, u64 off, u32 buf, u32 n) {
    const char *s = o->path; u32 k = slen(s); static int off_sw = -1; if (off_sw < 0) { char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), "nokeymenu.txt", 40); off_sw = GetFileAttributesA(q) != 0xFFFFFFFF; } if (off_sw) return;
    for (u32 i = 0; i < sizeof kpatch / sizeof *kpatch; i++) {
        u32 l = slen(kpatch[i].f), ok = k >= l; for (u32 j = 0; ok && j < l; j++) { char c = s[k - l + j]; if (c >= 'A' && c <= 'Z') c += 32; if (c != kpatch[i].f[j]) ok = 0; } if (!ok || (!kt_on && kpatch[i].f[0] == 'k')) continue;
        u32 done = 0, bad = 0; for (u32 j = 0; j < kpatch[i].n; j++) { u64 a = kpatch[i].at + j; if (a < off || a >= off + n) continue; u32 g = buf + (u32)(a - off); u8 v = ld_u8(g);
            if (v == kp_hex(kpatch[i].was, j)) { st_u8(g, kp_hex(kpatch[i].is, j)); done++; } else if (v != kp_hex(kpatch[i].is, j)) bad++; }
        if (bad) lg("menu: %s at %x is not what was expected (%u bytes), left as is", kpatch[i].f, kpatch[i].at, bad); else if (done) lg("menu: %s at %x changed for the key binding menu", kpatch[i].f, kpatch[i].at);
    }
    { static const char w[] = "menu_main.gfx"; int is = k >= 13; for (u32 j = 0; is && j < 13; j++) { char c = s[k - 13 + j]; if (c >= 'A' && c <= 'Z') c += 32; if (c != w[j]) is = 0; } if (!is) return; { extern volatile u64 in_main_at; if (now_us() - in_main_at > 2000000) lg("[cursor] the main menu loads: arrow shown again"); in_main_at = now_us(); { extern volatile int in_cursor_off; in_cursor_off = 0; } }
      for (u32 i = 0; i < sizeof ngpatch / sizeof *ngpatch; i++) { if (ngpatch[i].mode) continue; u32 done = 0, bad = 0;
        for (u32 j = 0; j < ngpatch[i].n; j++) { u64 a = ngpatch[i].at + j; if (a < off || a >= off + n) continue; u32 g = buf + (u32)(a - off); u8 v = ld_u8(g);
            if (v == kp_hex(ngpatch[i].was, j)) { st_u8(g, kp_hex(ngpatch[i].is, j)); done++; } else if (v != kp_hex(ngpatch[i].is, j)) bad++; }
        if (bad) lg("[ngplus] menu at %x is not what was expected (%u bytes), left as is", ngpatch[i].at, bad); else if (done) lg("[ngplus] menu at %x changed (%s)", ngpatch[i].at, ngplus() ? "New Game+ mode" : "normal mode"); } }
}
/* The hum while a second fire aims (touch aim on the Vita): the looping sample SFX_WEP_Sniper_Foley_Loop_02 (kl\weapons_sniper.fsb; found by the voice that
   starts with the aim, its pitch sinking while held) is handed to the game as silence: its data (HEVAG; zeros = silence) zeroed as the file is read. The place is
   found by the name in the file's own tables (FSB5). keephum.txt = the game's sound. */
static void hum_patch(OBJ *o, u64 off, u32 buf, u32 n) {
    static int keep = -1; static u64 a0, a1; static int found; if (keep < 0) { char q[400]; scopy(q, g_root, 300); scopy(q + slen(q), "keephum.txt", 40); keep = GetFileAttributesA(q) != 0xFFFFFFFF; } if (keep || !n) return;
    const char *s = o->path; u32 k = slen(s); static const char nm[] = "weapons_sniper.fsb"; u32 l = sizeof nm - 1; if (k <= l || (s[k - l - 1] != '\\' && s[k - l - 1] != '/')) return;
    for (u32 j = 0; j < l; j++) { char c = s[k - l + j]; if (c >= 'A' && c <= 'Z') c += 32; if (c != nm[j]) return; }
    if (!found) {
        found = -1; HANDLE h = CreateFileA(s, 0x80000000u, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) return; s64 fe = 0; SetFilePointerEx(h, 0, &fe, 2); SetFilePointerEx(h, 0, 0, 0); u32 sz = (u32)fe, r = 0; u8 *d = VirtualAlloc(0, sz + 16, 0x3000, 4); if (!d) { CloseHandle(h); return; } ReadFile(h, d, sz, &r, 0); CloseHandle(h);
        u32 cnt, sh, nmz, ds; memcpy(&cnt, d + 8, 4); memcpy(&sh, d + 12, 4); memcpy(&nmz, d + 16, 4); memcpy(&ds, d + 20, 4);
        if (r == sz && !memcmp(d, "FSB5", 4) && cnt < 4096 && 60ull + sh + nmz <= sz) {
            u32 at = 60, want = ~0u; u64 offs[4096]; static const char w[] = "SFX_WEP_Sniper_Foley_Loop_02";
            for (u32 i = 0; i < cnt && at + 8 <= 60 + sh; i++) { u64 v; memcpy(&v, d + at, 8); at += 8; offs[i] = (v >> 7 & 0x7FFFFFF) * 32; int more = v & 1; while (more && at + 4 <= 60 + sh) { u32 c; memcpy(&c, d + at, 4); more = c & 1; at += 4 + (c >> 1 & 0xFFFFFF); } }
            for (u32 i = 0; i < cnt; i++) { u32 no; memcpy(&no, d + 60 + sh + 4 * i, 4); if (60ull + sh + no + sizeof w > sz) continue; if (!memcmp(d + 60 + sh + no, w, sizeof w)) want = i; }
            if (want != ~0u) { u64 base = 60ull + sh + nmz; a0 = base + offs[want]; a1 = base + (want + 1 < cnt ? offs[want + 1] : ds); found = 1; lg("[hum] %s found in %s at %llx, %llu bytes", w, nm, a0, a1 - a0); }
        }
        VirtualFree(d, 0, 0x8000); if (found < 0) lg("[hum] the aiming hum was not found in %s: left as is", nm);
    }
    if (found != 1) return; u32 z = 0; for (u64 a = off; a < off + n; a++) if (a >= a0 && a < a1) { st_u8(buf + (u32)(a - off), 0); z++; }
    if (z) lg("[hum] %u bytes of the aiming hum made silent", z);
}
static void read_note(OBJ *o, u64 off, u32 n, u64 us);
I(sceIoRead) { OBJ *o = file(A(0)); u32 n = 0; if (!o) RET(0x80010009); if (!o->h) RET(0); s64 at = 0; SetFilePointerEx(o->h, 0, &at, 1); u64 t0 = now_us(); if (!ReadFile(o->h, G(A(1)), A(2), &n, 0)) RET(ioerr()); read_note(o, (u64)at, n, now_us() - t0); menu_patch(o, (u64)at, A(1), n); key_menu_patch(o, (u64)at, A(1), n); hum_patch(o, (u64)at, A(1), n); RET(n); }
static void console(u32 a, u32 n) { char b[600]; u32 k = 0; scopy(b, "       game: ", 20); k = slen(b); for (u32 i = 0; i < n && k < 590; i++) b[k++] = (char)ld_u8(a + i); if (b[k - 1] != '\n') { b[k++] = '\r'; b[k++] = '\n'; } lgn(b, k); }
I(sceIoWrite) { OBJ *o = file(A(0)); if (A(0) < 3 || (o && !o->h)) { if (A(2)) console(A(1), A(2)); RET(A(2)); } u32 n = 0; if (!o) RET(0x80010009); if (!WriteFile(o->h, G(A(1)), A(2), &n, 0)) RET(ioerr()); RET(n); }
static int strstr_i(const char *s, const char *w) { for (; *s; s++) { const char *a = s, *b = w; while (*a && *b && (*a | 32) == (*b | 32)) a++, b++; if (!*b) return 1; } return 0; }
/* test aid streamlog.txt: reads from the game's archive build.psa, joined into runs (next offset, within 100 ms). Log "[read] at <ms>: offset .. size .. in .. reads, .. ms".
   tools/psarc_names.py maps the offsets to file names afterwards (the names are not written by the port). */
static void read_note(OBJ *o, u64 off, u32 n, u64 us) {
    static int on = -1; if (on < 0) { int have(const char *); on = have("streamlog.txt"); } if (!on || !strstr_i(o->path, "build.psa")) return;
    static SRW lkr; static u64 r0, rn, rt0, rus, rlast; static u32 rc; u64 now = now_us();
    AcquireSRWLockExclusive(&lkr);
    if (rc && (off != r0 + rn || now - rlast > 100000)) { lg("[read] at %u ms: offset %x%08x size %u in %u reads, %u ms reading", (u32)(rt0 / 1000), (u32)(r0 >> 32), (u32)r0, (u32)rn, rc, (u32)(rus / 1000)); rc = 0; }
    if (!rc) { r0 = off; rn = 0; rt0 = now; rus = 0; } rn += n; rc++; rus += us; rlast = now;
    ReleaseSRWLockExclusive(&lkr);
}
static void pio(CPU *c, int wr) {
    OBJ *o = file(A(0)); u32 n = 0; u64 off = A64(4); if (!o) RET(0x80010009); u32 ov[8] = { 0 }; ov[4] = (u32)off; ov[5] = (u32)(off >> 32);
    u64 t0 = now_us(); int ok = wr ? WriteFile(o->h, G(A(1)), A(2), &n, ov) : ReadFile(o->h, G(A(1)), A(2), &n, ov); if (!wr) read_note(o, off, n, now_us() - t0); if (!ok && GetLastError() != 38) RET(ioerr()); if (!wr) { menu_patch(o, off, A(1), n); key_menu_patch(o, off, A(1), n); hum_patch(o, off, A(1), n); } RET(n);
}
I(sceIoPread) { pio(c, 0); }
I(sceIoPwrite) { pio(c, 1); }
I(sceIoLseek) { OBJ *o = file(A(0)); s64 p = 0; if (!o) RET64((s64)(s32)0x80010009); SetFilePointerEx(o->h, (s64)A64(2), &p, A(4)); RET64(p); }
I(sceIoLseek32) { OBJ *o = file(A(0)); s64 p = 0; if (!o) RET(0x80010009); SetFilePointerEx(o->h, (s32)A(1), &p, A(2)); RET(p); }
static void stat(u32 p, int dir, s64 size) { memset(G(p), 0, 0x58); st_u32(p, dir ? 0x11FF : 0x21FF); st_u32(p + 4, dir ? 0x10 : 0x20); st_u64(p + 8, (u64)size); for (int k = 0; k < 3; k++) { u32 d = p + 16 + 16 * k; st_u16(d, 2012); st_u16(d + 2, 5); st_u16(d + 4, 29); } }
I(sceIoGetstat) {
    char b[320]; if (!hostpath(STR(A(0)), b)) RET(0x80010002); u32 at = GetFileAttributesA(b); if (at == 0xFFFFFFFF) { lg("stat %s -> not found", STR(A(0))); RET(0x80010002); }
    s64 n = 0; if (!(at & 16)) { HANDLE h = CreateFileA(b, 0x80000000u, 3, 0, 3, 0, 0); if (h != (HANDLE)-1) { GetFileSizeEx(h, &n); CloseHandle(h); } } stat(A(1), at & 16, n); RET(0);
}
I(sceIoGetstatByFd) { OBJ *o = file(A(0)); s64 n = 0; if (!o) RET(0x80010009); if (o->h) GetFileSizeEx(o->h, &n); stat(A(1), 0, n); RET(0); }
I(sceIoMkdir) { char b[320]; if (!hostpath(STR(A(0)), b)) RET(0x80010002); RET(CreateDirectoryA(b, 0) ? 0 : ioerr()); }
I(sceIoRmdir) { char b[320]; if (!hostpath(STR(A(0)), b)) RET(0x80010002); RET(RemoveDirectoryA(b) ? 0 : ioerr()); }
I(sceIoRemove) { char b[320]; if (!hostpath(STR(A(0)), b)) RET(0x80010002); RET(DeleteFileA(b) ? 0 : ioerr()); }
I(sceIoRename) { char a[320], b[320]; if (!hostpath(STR(A(0)), a) || !hostpath(STR(A(1)), b)) RET(0x80010002); RET(MoveFileExA(a, b, 1) ? 0 : ioerr()); }
I(sceIoSync) { RET(0); }
I(sceIoSyncByFd) { OBJ *o = file(A(0)); if (o) FlushFileBuffers(o->h); RET(0); }
I(sceIoDopen) { char b[320]; if (!hostpath(STR(A(0)), b)) RET(0x80010002); u32 at = GetFileAttributesA(b); if (at == 0xFFFFFFFF || !(at & 16)) RET(0x80010002); lk(); OBJ *o = obj_new(O_DIR, 0); scopy(o->path, b, 290); scopy(o->path + slen(b), "\\*", 4); ulk(); RET(o->uid); }
I(sceIoDread) {
    lk(); OBJ *o = obj_get(A(0), O_DIR); ulk(); u32 p = A(1); static __thread int dummy; (void)dummy; u8 fd[600]; if (!o) RET(0x80010009);
    for (;;) {
        int ok; if (!o->h) { o->h = FindFirstFileA(o->path, fd); ok = o->h != (HANDLE)-1; } else ok = FindNextFileA(o->h, fd);
        if (!ok) RET(0); char *n = (char *)fd + 44; if (n[0] == '.' && (!n[1] || (n[1] == '.' && !n[2]))) continue;
        stat(p, *(u32 *)fd & 16, (s64)((u64) * (u32 *)(fd + 28) << 32 | *(u32 *)(fd + 32))); memset(G(p + 0x58), 0, 264); scopy(G(p + 0x58), n, 256); RET(1);
    }
}
I(sceIoDclose) { lk(); OBJ *o = obj_get(A(0), O_DIR); if (o) { if (o->h) FindClose(o->h); obj_free(o); } ulk(); RET(o ? 0 : 0x80010009); }

/* ---- time and process */
static u64 wall(void) { u64 f; GetSystemTimeAsFileTime(&f); return f / 10; }                       /* microseconds since 1601 */
#define UNIX1601 11644473600000000ULL
/* fps60.txt: the thread that shows the pictures (g_step_thread, set by gxm.c) reads an even clock: it advances 1/60 s per picture (g_step_time), pulled slowly toward
   real time, plus one microsecond per further read in the same picture (a wait on the clock still ends). Uneven step lengths shook the view at 60. fps60realclock.txt = off. */
int have(const char *); void *volatile g_step_thread; volatile u64 g_step_time; static u64 step_reads, step_seen;
static u64 game_clock(CPU *c) {
    u64 now = now_us(); if (!g_step_thread || c->host != g_step_thread || !g_step_time) return now;
    u64 t = g_step_time; if (t != step_seen) { step_seen = t; step_reads = 0; } u64 r = t + step_reads++; static u64 last; if (r <= last) r = last + 1; last = r; return r;      /* never backwards (many reads in one picture ran past the next picture's time) */
}
I(sceKernelGetProcessTimeWide) { RET64(game_clock(c)); }
I(ksceKernelGetSystemTimeWide) { RET64(now_us()); }
I(sceKernelGetProcessTimeLow) { RET((u32)game_clock(c)); }
I(sceKernelGetProcessTime) { st_u64(A(0), game_clock(c)); RET(0); }
I(sceKernelLibcTime) { u32 t = (u32)((wall() - UNIX1601) / 1000000); if (A(0)) st_u32(A(0), t); RET(t); }
I(sceKernelLibcClock) { RET((u32)now_us()); }
I(sceKernelLibcGettimeofday) { u64 t = wall() - UNIX1601; if (A(0)) { st_u32(A(0), (u32)(t / 1000000)); st_u32(A(0) + 4, (u32)(t % 1000000)); } RET(0); }
I(sceRtcGetCurrentTick) { st_u64(A(0), wall() + 50491123200000000ULL); RET(0); }
I(sceRtcGetCurrentNetworkTick) { st_u64(A(0), wall() + 50491123200000000ULL); RET(0); }
I(sceRtcGetTickResolution) { RET(1000000); }
I(sceKernelGetProcessParam) { RET(0x8185DA84); }
I(sceKernelExitProcess) { lg("the game ended itself, code %x", A(0)); die("exit"); }
I(sceKernelCallAbortHandler) { trap(c, c->r[14], "the game called abort"); }
I(sceKernelGetModuleInfoByAddr) { RET(0x8002D01E); }
I(sceKernelCallModuleExit) { RET(0); }

/* ---- small C helpers */
I(sceClibMemset) { memset(G(A(0)), (int)A(1), A(2)); }
I(sceClibMemcpy) { memcpy(G(A(0)), G(A(1)), A(2)); }
I(sceClibMemmove) { memmove(G(A(0)), G(A(1)), A(2)); }
I(sceClibMemcmp) { RET(memcmp(G(A(0)), G(A(1)), A(2))); }
I(sceClibStrncmp) { const u8 *a = G(A(0)), *b = G(A(1)); u32 n = A(2); for (; n; n--, a++, b++) { if (*a != *b) RET(*a - *b); if (!*a) break; } RET(0); }
I(sceClibStrncpy) { char *d = G(A(0)); const char *s = G(A(1)); u32 n = A(2), i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; }
static int gfmt(CPU *c, char *d, int max, u32 f, int arg, u32 va) {                                 /* printf with arguments from the game */
    int n = 0; const char *p = STR(f);
    for (; *p; p++) {
        if (*p != '%') { P_: if (n < max - 1) d[n] = *p; n++; continue; }
        if (p[1] == '%') { p++; goto P_; }
        char s[24]; int k = 0; s[k++] = '%'; p++; while (k < 16 && *p && !((*p | 32) >= 'a' && (*p | 32) <= 'z' && *p != 'l' && *p != 'h' && *p != 'z')) { if (*p != 'h' && *p != 'z') s[k++] = *p; p++; }
        s[k++] = *p; s[k] = 0; if (!*p) break; int wide = 0; for (int i = 0; i < k; i++) wide += s[i] == 'l'; wide = wide > 1 || *p == 'f' || *p == 'g';
#define NXT (va ? (va += 4, ld_u32(va - 4)) : (arg++, A(arg - 1)))
        if (wide) { if (va) va = (va + 7) & ~7u; else arg = (arg + 1) & ~1; }
        u64 v = NXT; if (wide) v |= (u64)NXT << 32; char t[300]; U64 u; u.u = v; if (*p == 'g') s[k - 1] = 'f';
        extern int fmtv(char *, int, const char *, ...); int q = *p == 's' ? fmtv(t, 300, s, v ? (const char *)G((u32)v) : "(null)") : *p == 'f' || *p == 'g' ? fmtv(t, 300, s, u.d) : *p == 'p' ? fmtv(t, 300, "%x", (u32)v) : wide ? fmtv(t, 300, s, v) : fmtv(t, 300, s, (u32)v);
        for (int i = 0; i < q && i < 299; i++) { if (n < max - 1) d[n] = t[i]; n++; }
    }
    if (max > 0) d[n < max ? n : max - 1] = 0; return n;
}
int fmtv(char *d, int m, const char *f, ...) { __builtin_va_list a; __builtin_va_start(a, f); int n = fmt(d, m, f, a); __builtin_va_end(a); return n; }
I(sceClibPrintf) { char b[600]; gfmt(c, b, 600, A(0), 1, 0); u32 n = slen(b); while (n && (b[n - 1] == '\n' || b[n - 1] == '\r')) b[--n] = 0; lg("game: %s", b); RET(n); }
I(sceClibSnprintf) { RET(gfmt(c, G(A(0)), (int)A(1), A(2), 3, 0)); }
I(sceClibVsnprintf) { RET(gfmt(c, G(A(0)), (int)A(1), A(2), 0, A(3))); }
