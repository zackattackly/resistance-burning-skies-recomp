/* The Windows side of the port: shared declarations. No Windows SDK is needed. */
#pragma once
#include "../guest.h"
#define W(r) __declspec(dllimport) r __stdcall
typedef void *HANDLE;
typedef struct { void *p; } SRW, CV;
W(void *) VirtualAlloc(void *, u64, u32, u32); W(int) VirtualFree(void *, u64, u32);
W(HANDLE) CreateFileA(const char *, u32, u32, void *, u32, u32, HANDLE); W(int) ReadFile(HANDLE, void *, u32, u32 *, void *); W(int) WriteFile(HANDLE, const void *, u32, u32 *, void *);
W(void *) LoadLibraryExA(const char *, void *, u32); W(void *) GetProcAddress(void *, const char *); W(int) CloseHandle(HANDLE); W(int) GetFileSizeEx(HANDLE, s64 *); W(int) SetFilePointerEx(HANDLE, s64, s64 *, u32); W(int) SetEndOfFile(HANDLE); W(int) FlushFileBuffers(HANDLE);
W(u32) GetFileAttributesA(const char *); W(int) CreateDirectoryA(const char *, void *); W(int) RemoveDirectoryA(const char *); W(int) DeleteFileA(const char *); W(int) MoveFileExA(const char *, const char *, u32);
W(HANDLE) FindFirstFileA(const char *, void *); W(int) FindNextFileA(HANDLE, void *); W(int) FindClose(HANDLE);
W(HANDLE) CreateThread(void *, u64, u32 (*)(void *), void *, u32, u32 *); W(HANDLE) CreateEventA(void *, int, int, const char *); W(int) SetEvent(HANDLE); W(void) ExitThread(u32); W(void) ExitProcess(u32); W(void) Sleep(u32); W(u32) GetLastError(void);
W(void) AcquireSRWLockExclusive(SRW *); W(void) ReleaseSRWLockExclusive(SRW *); W(int) SleepConditionVariableSRW(CV *, SRW *, u32, u32); W(void) WakeAllConditionVariable(CV *);
W(u16) RtlCaptureStackBackTrace(u32, u32, void **, u32 *); W(int) QueryPerformanceCounter(s64 *); W(int) QueryPerformanceFrequency(s64 *); W(void) GetSystemTimeAsFileTime(u64 *); W(void *) AddVectoredExceptionHandler(u32, long (*)(void *));
W(int) GetProcessTimes(HANDLE, u64 *, u64 *, u64 *, u64 *); W(int) GetSystemTimes(u64 *, u64 *, u64 *); W(int) GetThreadTimes(HANDLE, u64 *, u64 *, u64 *, u64 *); W(int) K32GetProcessMemoryInfo(HANDLE, void *, u32); W(HANDLE) OpenThread(u32, int, u32); W(u32) GetCurrentThreadId(void); W(u32) GetThreadId(HANDLE);
W(HANDLE) GetStdHandle(u32); W(u32) WaitForSingleObject(HANDLE, u32); W(u32) SuspendThread(HANDLE); W(u32) ResumeThread(HANDLE); W(int) GetThreadContext(HANDLE, void *); W(int) SetThreadContext(HANDLE, void *); W(u32) GetModuleFileNameA(void *, char *, u32); W(HANDLE) GetCurrentThread(void); W(HANDLE) GetCurrentProcess(void); W(int) SetPriorityClass(HANDLE, u32);

/* An imported Sony function: I(name) { ... RET(value); }. Arguments: A(0)..A(3) in registers, then the stack. */
#define I(n) void i_##n(CPU *__restrict c)
#define A(k) ((k) < 4 ? c->r[(k) & 3] : ld_u32(c->r[13] + 4 * ((k) - 4)))
#define A64(k) (A(k) | (u64)A((k) + 1) << 32)
#define RET(x) do { c->r[0] = (u32)(x); return; } while (0)
#define RET64(x) do { u64 _v = (u64)(x); c->r[0] = (u32)_v; c->r[1] = (u32)(_v >> 32); return; } while (0)
#define PTR(t, a) ((t *)G(a))
#define STR(a) ((const char *)((a) ? G(a) : "(null)"))

typedef struct THREAD THREAD;
struct THREAD { CPU c; u32 uid, entry, stack, stacksize, tlsbase, prio, affinity, attr, arglen, argp, status, started, ended; char name[32]; const char *waiting; u32 waitid; HANDLE h; THREAD *next; u64 hosttop; void (*hostfn)(CPU *); };
#define SELF ((THREAD *)c->host)

enum { O_FREE, O_THREAD, O_SEMA, O_MUTEX, O_LWMUTEX, O_LWCOND, O_EVF, O_PIPE, O_MEM, O_FILE, O_DIR };
typedef struct { u32 type, uid, attr; char name[32]; CV cv; u32 owner; s32 count, max; u32 bits, waiters, signals, work, mutex; void *p; HANDLE h; u32 addr, size, kind, rd, fill; char path[300]; } OBJ;
extern SRW g_lock;
OBJ *obj_new(u32 type, u32 name); OBJ *obj_get(u32 uid, u32 type); void obj_free(OBJ *o);
int obj_wait(CPU *c, OBJ *o, const char *what, u32 timeout_ptr, u64 *deadline);       /* 0 = timed out; call with g_lock held */
void lk(void); void ulk(void);

void lg(const char *fmt, ...); void lgn(const char *s, u32 n);
int fmt(char *d, int max, const char *f, __builtin_va_list a);
u64 now_us(void);                                        /* since the start of the program */
u32 gmem(u32 size, u32 align, int cdram); void gmem_free(u32 a, u32 size); int gmem_ok(u32 a, u32 n);
void guest_call(CPU *c, u32 fn);
THREAD *thread_new(const char *name, u32 entry, u32 prio, u32 stacksize);
void thread_run(THREAD *t, u32 arglen, u32 argp);
void miss(CPU *c, const char *name, u32 *count);
void die(const char *why);
extern char g_root[300];
int streq(const char *a, const char *b); u32 slen(const char *s); void scopy(char *d, const char *s, u32 max);
void *memcpy(void *, const void *, u64); void *memset(void *, int, u64); void *memmove(void *, const void *, u64); int memcmp(const void *, const void *, u64);
#define E_TIMEOUT 0x80028005u
#define E_UID 0x80020008u
/* key bindings (input.c) */
enum { B_FWD, B_BACK, B_LEFT, B_RIGHT, B_FIRE, B_ZOOM, B_FIRE2, B_JUMP, B_CROUCH, B_RELOAD, B_USE, B_WEAPON, B_SPRINT, B_AXE, B_GREN, B_HEDGE, B_TOUCH, B_PAUSE, B_TAB, B_UP, B_LLEFT, B_LRIGHT, B_DOWN, B_DRONEL, B_DRONER, B_AXESW, B_DET, B_N };      /* B_AXESW, B_DET: keys only (Dec 23, the user); on the controller the axe = Switch weapon twice, a Burr charge goes off with the button that shot it */
enum { OPT_FIRE2, OPT_SPRINT, OPT_N }; extern u8 in_opt[OPT_N]; extern const char *const in_opt_name[OPT_N];      /* 0 hold, 1 toggle */
extern const char *const in_bind_name[B_N], *const in_bind_id[B_N]; extern const u8 in_bind_def[B_N][2]; extern u8 in_bind[B_N][2]; extern volatile int in_binds_open, in_binds_req; extern volatile u64 in_pause_tap, in_back_tap, in_binds_closed;
extern const u16 in_pad_def[B_N]; extern u16 in_pad[B_N]; enum { POPT_ACCEL = OPT_N, POPT_N }; extern const u8 in_popt_def[POPT_N]; extern u8 in_popt[POPT_N]; extern volatile int in_dev; extern volatile u32 in_bind_gen; void in_pad_save(void), in_padname(u32 m, char *o), in_padglyph(u32 m, u16 *o), in_dev_key(void), in_dev_mouse(s32 x, s32 y); typedef struct { s32 x, y; } PAD_ST; void in_pad_sticks(PAD_ST *s); int in_pad_ps(void), in_pad_on(void); u32 in_pad_now(void);
void in_bind_load(void); void in_bind_save(void); void in_keyname(u32 c, char *o);
W(int) CreateProcessA(const char *, char *, void *, void *, int, u32, void *, const char *, void *, void *); W(int) TerminateProcess(HANDLE, u32);
W(int) MoveFileA(const char *, const char *);
