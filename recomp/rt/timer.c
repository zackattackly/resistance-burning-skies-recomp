/* What a speedrun timer needs to know (Dec 26, user: "lets make an auto splitter with a load remover"). LiveSplit reads it from outside through
   dist\download\ResistanceBurningSkies.asl. It lies at a fixed address, so the script needs no change when the program is built again.
   The game's own signals: game object [0x81878310]: +8 its next step (13 = load a level, 8 = mission done), +0x14 a level is there; mission 0x81F36A84,
   checkpoint 0x81F36A88, chosen from Load Level 0x81F36A94; levels [0x818612B8]: +4 how many, then their records (+0xAC not zero = not part of the campaign). */
#include "rt.h"
int have(const char *); int in_playing(void); extern volatile u32 g_frames;
#define TMR ((volatile TIMER *)0x2F0000000ull)
typedef struct { char magic[8]; u32 layout, loading; s32 mission, checkpoint; u32 level, runs, done, finished, replay, movie, play, chosen, beat, done_nr; char name[32]; } TIMER;
static u32 tm_ok, tm_log;
static int tm_state(u32 *v) {
    u32 g = ld_u32(0x81878310), n = 0; v[n++] = ld_u32(0x818C0550); v[n++] = ld_u32(0x818C055C); v[n++] = ld_u32(0x818C0560); v[n++] = ld_u32(0x81F36A84); v[n++] = ld_u32(0x81F36A88); v[n++] = ld_u32(0x81F36A8C); v[n++] = ld_u32(0x81F36A94);
    v[n++] = ld_u32(0x818C10D8); v[n++] = in_playing(); if (g >= 0x81000000u) { v[n++] = ld_u32(g + 8); v[n++] = ld_u32(g + 0x10); v[n++] = ld_u32(g + 0x14); v[n++] = ld_u32(g + 0x18); v[n++] = ld_u32(g + 0x1C); v[n++] = ld_u32(g + 0x21AC); } return n;
}
/* loading: the loading screen's thread (0x818C0550 = 2), but not while a chapter movie plays (0x818C10D8 = 3 or 4; user: "i dont want chapter movies removed").
   A new run: that screen comes up with no level there (from the menus), mission 1, checkpoint 0 and not chosen from Load Level.
   A mission is done: event 8 sent by 0x8103B69C. The number of the mission moves on in the same step, except after the last one. */
static volatile int tm_is_stab; volatile u32 tm_ended; static u32 tm_seen, tm_scr;
static void tm_update(void) {
    volatile TIMER *t = TMR; u32 g = ld_u32(0x81878310), scr = ld_u32(0x818C0550) == 2, mv = ld_u32(0x818C10D8), rep = ld_u32(0x81F36A94), lt = ld_u32(0x818612B8); s32 m = (s32)ld_u32(0x81F36A84);
    if (g < 0x81000000u) return; u32 lvl = ld_u32(g + 0x14), n = lt ? ld_u32(lt + 4) : 0; mv = mv == 3 || mv == 4;
    t->movie = mv && scr; t->loading = scr && !mv; t->mission = m >= 0 ? m + 1 : 0; t->checkpoint = (s32)ld_u32(0x81F36A88); t->level = lvl; t->replay = rep; t->play = in_playing();
    if (m >= 0 && (u32)m < n && n < 64) { u32 r = ld_u32(lt + 8 + 4 * m); if (r) for (u32 i = 0; i < 31; i++) t->name[i] = *(char *)G(r + 4 + i); } else t->name[0] = 0;
    if (scr && !tm_scr && !lvl && m >= 0) { if (rep) t->chosen++; else if (!m && !t->checkpoint) t->runs++; lg("[timer] %s, mission %d", rep ? "a mission chosen from Load Level begins" : !m && !t->checkpoint ? "a new game begins" : "the campaign goes on", m + 1); } tm_scr = scr;
    /* The run ends at the last prompt (user: "after doing the quick time event by stabbing the big bad in the neck"): cutscene LV060_CS080 has exactly one, manager +0x10194 = 1 once it is answered.
       The end of that mission then no longer counts; it does if the scene never played. */
    static u32 stab; if (scr) stab = 0; if (m == 5 && !stab && tm_is_stab && ld_u32(0x81F26188 + 0x10194) == 1) { stab = 1; t->done_nr = 6; __atomic_thread_fence(5); t->done++; t->finished++; lg("[timer] the last prompt is answered: end of the run"); }
    u32 e = tm_ended; if (e != tm_seen) { tm_seen = e; u32 last = e >> 16 & 1; if (last && stab) { lg("[timer] the last mission is over"); return; } t->done_nr = (e >> 17) + 1; __atomic_thread_fence(5); t->done++; if (last) t->finished++; lg("[timer] mission finished%s", last ? ", it was the last one" : ""); }
    static u32 told; if (tm_log && !told && n && n < 64) { told = 1; for (u32 i = 0; i < n; i++) { u32 r = ld_u32(lt + 8 + 4 * i); if (r) lg("[timer] list %u: %s | %s | %s | hidden %u", i + 1, STR(r + 4), STR(r + 0x24), STR(r + 0x8C), *(u8 *)G(r + 0xAC)); } }
    t->beat++;
}
static u32 tm_thread(void *x) {
    u32 was[20] = { 0 }, v[20] = { 0 };
    for (;;) { Sleep(4); if (!ld_u32(0x81878310)) continue; if (tm_ok) tm_update(); if (!tm_log) continue; tm_state(v); if (memcmp(v, was, sizeof v)) { memcpy(was, v, sizeof v); lg("[timer] f %u scr %u %x %x | mission %d cp %d done %u replay %u | movie %u play %u | step %u st %x lvl %u in %u 1c %u ld %u", g_frames, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13], v[14]); } }
    return 0;
}
void tm_start(void) { tm_log = have("timerlog.txt"); if (VirtualAlloc((void *)TMR, 4096, 0x3000, 4)) { TMR->layout = 1; memcpy((void *)TMR->magic, "RBSTIMER", 8); tm_ok = 1; } else lg("[timer] the place for the run timer is taken"); CreateThread(0, 0, tm_thread, 0, 0, 0); }
/* timerlog.txt: the events the game sends itself (0x81165966: object with +4 = kind), the script cutscene start and the prompts. */
void tm_event(u32 e) { if (!tm_log || !gmem_ok(e, 0x40) && e < 0x81000000u) return; u32 k = ld_u32(e + 4); static u32 cnt[256]; if (k > 255 || cnt[k]++ > 25) return; lg("[event] %u: %08x %08x %08x %08x %08x", k, ld_u32(e + 8), ld_u32(e + 12), ld_u32(e + 16), ld_u32(e + 20), ld_u32(e + 24)); }
static char tm_name[32];
void tm_cut(u32 name) { if (!gmem_ok(name, 32) && (name < 0x81000000u || name > 0x83000000u)) return; const char *n = STR(name); int i = 0; for (; i < 31 && n[i]; i++) tm_name[i] = n[i]; tm_name[i] = 0; int same = 1; for (i = 0; i < 12; i++) if ((tm_name[i] & ~32) != ("LV060_CS080"[i] & ~32)) same = 0; tm_is_stab = same; lg("[scene] %s", tm_name); }
void tm_prompt(u32 cmd, u32 arg) { if (tm_log && cmd >= 0x9E && cmd <= 0xA0) lg("[scene] %s: prompt command %x (%u), answered %u, open %u", tm_name, cmd, arg, ld_u32(0x81F26188 + 0x10194), ld_u32(0x81F26188 + 0x10190)); }
