/* Everything around the game that is not graphics, files or threads: the online services (answered as "not available"), dialogs, save data. */
#include "rt.h"

/* ---- time conversions. A tick is a microsecond since the year 1 */
#define TICK_1970 62135596800000000ULL
I(sceRtcGetTime_t) { u32 p = A(0); static const u16 cum[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 }; u32 y = ld_u16(p), m = ld_u16(p + 2), d = ld_u16(p + 4), n = y - 1; if (m < 1 || m > 12) m = 1;
    s64 days = (s64)n * 365 + n / 4 - n / 100 + n / 400 + cum[m - 1] + (m > 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0)) + d - 1 - 719162; st_u32(A(1), (u32)(days * 86400 + ld_u16(p + 6) * 3600 + ld_u16(p + 8) * 60 + ld_u16(p + 10))); RET(0); }
I(sceRtcGetTime64_t) { i_sceRtcGetTime_t(c); st_u32(A(1) + 4, 0); }
static void from_tick(u32 p, u64 t) {
    u64 s = t / 1000000; u32 days = (u32)(s / 86400), sec = (u32)(s % 86400), y = days / 146097 * 400 + 1; days %= 146097;
    for (;; y++) { u32 n = 365 + ((y % 4 == 0 && y % 100) || y % 400 == 0); if (days < n) break; days -= n; }
    static const u8 len[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; u32 m = 0; for (;; m++) { u32 n = len[m] + (m == 1 && ((y % 4 == 0 && y % 100) || y % 400 == 0)); if (days < n) break; days -= n; }
    st_u16(p, (u16)y); st_u16(p + 2, (u16)(m + 1)); st_u16(p + 4, (u16)(days + 1)); st_u16(p + 6, (u16)(sec / 3600)); st_u16(p + 8, (u16)(sec / 60 % 60)); st_u16(p + 10, (u16)(sec % 60)); st_u32(p + 12, (u32)(t % 1000000));
}
static u64 utc(void) { u64 f; GetSystemTimeAsFileTime(&f); return f / 10 + 50491123200000000ULL; }
I(sceRtcSetTick) { from_tick(A(0), ld_u64(A(1))); RET(0); }
I(sceRtcGetCurrentClock) { from_tick(A(0), utc()); RET(0); }
I(sceRtcGetCurrentClockLocalTime) { from_tick(A(0), utc()); RET(0); }
I(sceRtcConvertUtcToLocalTime) { st_u64(A(1), ld_u64(A(0))); RET(0); }

/* ---- the PlayStation network and everything that needs it: not available */
#define NO(n, code) I(n) { RET(code); }
NO(sceNetCtlInetGetState, (A(0) ? st_u32(A(0), 0) : (void)0, 0)) NO(sceNetCtlInetGetInfo, 0x80412102) NO(sceNetCtlGetNatInfo, 0x80412102) NO(sceNetCtlInetGetResult, 0)
NO(sceNpManagerGetNpId, 0x80550006) NO(sceNpGetServiceState, (st_u32(A(0), 1), 0)) NO(sceNpTrophyCreateContext, (st_u32(A(0), 1), 0)) NO(sceNpTrophyCreateHandle, (st_u32(A(0), 1), 0))
NO(sceNpTrophySetupDialogGetStatus, 2) NO(sceNearInitialize, 0x80105001) NO(sceNearGetDiscoveredGifts, 0x80105001) NO(sceAppUtilDrmOpen, 0x80100601) NO(sceLiveAreaGetFrameUserData, 0x80800001)
NO(sceAppUtilReceiveAppEvent, 0x80100603) NO(sceAppMgrIsGameProgram, 1)
/* settings of the console: 1 = language (1 = English), 2 = confirm button (1 = cross) */
I(sceAppUtilSystemParamGetInt) { st_u32(A(1), A(0) == 1 ? 1 : A(0) == 2 ? 1 : 0); RET(0); }
I(sceAppUtilAppParamGetInt) { st_u32(A(1), 0); RET(0); }
NO(sceAppMgrReceiveSystemEvent, 0x80803005)                /* no event is waiting */
I(_sceAppMgrGetAppState) { memset(G(A(0)), 0, A(1) < 0x200 ? A(1) : 0x80); RET(0); }
I(sceCommonDialogUpdate) { RET(0); }
/* system dialogs: there is no PlayStation Network here, so the network check ends at once as cancelled; messages count as read */
static u32 dlg_net, dlg_msg;
I(sceNetCheckDialogInit) { dlg_net = 2; RET(0); } I(sceNetCheckDialogGetStatus) { RET(dlg_net); } I(sceNetCheckDialogTerm) { dlg_net = 0; RET(0); } I(sceNetCheckDialogAbort) { RET(0); }
I(sceNetCheckDialogGetResult) { st_u32(A(0), 1); RET(0); }
I(sceMsgDialogInit) { lg("message dialog"); dlg_msg = 2; RET(0); } I(sceMsgDialogGetStatus) { RET(dlg_msg); } I(sceMsgDialogTerm) { dlg_msg = 0; RET(0); } I(sceMsgDialogGetResult) { st_u32(A(0) + 4, 0); st_u32(A(0) + 8, 1); RET(0); }
I(sceImeDialogGetStatus) { RET(0); }
I(sceMotionGetState) { memset(G(A(0)), 0, 0xF8); st_u64(A(0) + 8, now_us()); RET(0); }

/* ---- saves. The game hands over whole files (item: path, data, size, offset +10, mode +18: 2 = folder) and a description of the slot (34C bytes), and reads them back as savedata0: files.
   Each file is written next to the old one and then takes its place, so a crash while saving leaves the old save. */
int hostpath(const char *g, char *d);
static int put_file(const char *to, const void *b, u32 n) {
    char t[340]; scopy(t, to, 320); scopy(t + slen(t), ".new", 8); HANDLE h = CreateFileA(t, 0x40000000u, 0, 0, 2, 0x80, 0); if (h == (HANDLE)-1) return 0; u32 w = 0; int ok = WriteFile(h, b, n, &w, 0) && w == n; FlushFileBuffers(h); CloseHandle(h);
    return ok && MoveFileExA(t, to, 1 | 8);
}
static void save_name(u32 p, char *d) { const char *s = STR(p); char b[300]; int dev = 0; for (const char *q = s; *q; q++) if (*q == ':') dev = 1; b[0] = 0; if (!dev) scopy(b, "savedata0:", 20); scopy(b + slen(b), s, 250); hostpath(b, d); }
static void slot_name(u32 id, char *d) { char b[40]; scopy(b, "savedata0:slot_00.bin", 30); b[15] = (char)('0' + id / 10 % 10); b[16] = (char)('0' + id % 10); hostpath(b, d); }
I(sceAppUtilSaveDataDataSave) {
    u32 slot = A(0), item = A(1), n = A(2), total = 0; char d[340];
    for (u32 i = 0; i < n; i++, item += 0x40) {
        u32 buf = ld_u32(item + 4), size = ld_u32(item + 8), off = ld_u32(item + 16), mode = ld_u32(item + 24); save_name(ld_u32(item), d); int ok;
        if (mode == 2) { CreateDirectoryA(d, 0); ok = 1; }
        else if (off) { HANDLE h = CreateFileA(d, 0x40000000u, 0, 0, 4, 0x80, 0); u32 w = 0; ok = h != (HANDLE)-1 && SetFilePointerEx(h, off, 0, 0) && WriteFile(h, G(buf), size, &w, 0) && w == size; if (h != (HANDLE)-1) CloseHandle(h); }
        else ok = put_file(d, G(buf), size);
        lg("save: %s, %u bytes at %u: %s", STR(ld_u32(item)), size, off, ok ? "written" : "FAILED"); if (!ok) RET(0x80100640); total += size;
    }
    if (slot && ld_u32(slot + 4)) { static u8 b[0x34C]; memcpy(b, G(ld_u32(slot + 4)), sizeof b); slot_name(ld_u32(slot), d); put_file(d, b, sizeof b); } if (A(4)) st_u32(A(4), 0); RET(0);
}
I(sceAppUtilSaveDataSlotGetParam) {
    char d[340]; slot_name(A(0), d); HANDLE h = CreateFileA(d, 0x80000000u, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) RET(0x80100641); u32 n = 0; ReadFile(h, G(A(1)), 0x34C, &n, 0); CloseHandle(h); lg("save: slot %u is there", A(0)); RET(n == 0x34C ? 0 : 0x80100641);
}
