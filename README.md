# Resistance: Burning Skies (PCSA00008) - native PC port

An unofficial fan project that runs the PS Vita game as a normal Windows program, with no emulator. It is not made or approved by Sony or the game's developers.

**No game files are included.** You need your own copy of the game (US version PCSA00008 with update 1.02); the installer makes the program on your PC from it.
Download `ResistanceRecomp.zip` from the Releases page and follow [HOWTO.md](HOWTO.md). Please do not ask for game files here.

Online play goes through a small server; players connected directly can see each other's internet address, as in most games without their own servers.

The rest of this file is the project's working notes.

## Notes

Goal (user, Dec 16 2026): decompile, then recompile into a native Windows program. No emulation in the result.
The game is the user's own copy, dumped from their Vita. Never publish anything under game\, elf\, unpacked data or licenses.

- `original dump\PCSA00008` - untouched dump (app, patch, license). Only the license NoNpDrm saved on the Vita opens it, not work.bin.
- `game\base`, `game\updated` - decrypted files, before and after the update. `game\updated` is the one to use.
- `elf\eboot_updated.elf` - the program: code + constants 0x81000000 (0x85CA34), data 0x8185D000 (0x5542C, 0x7DCEA4 in memory). Module "GameNGP".
- `ghidra\` - Ghidra project "Resistance" (loader: VitaLoaderRedux 12.1.3 with its version edited to 12.1.4).
- `tools\self2elf.py` (SELF -> ELF), `tools\survey.py` (imports, strings), `tools\psarc.py` (list / unpack build.psa).
- `tools\vita3k` - used only to decrypt, and as a reference. Not part of the port.

Found: engine by the original studio (source paths d:/Depot_990/resistance/shared/code/Engine), with Havok (2012), FMOD, Bink, Scaleform (AS3).
573 imported Sony functions in 41 libraries; 98 of them SceGxm (graphics). C++ class names (RTTI) are present.
build.psa: 15,997 files, 4.28 GB (.p2t textures, .geo / .smf models, .spk, .cut cutscenes, .nav, .col, .bmx materials, .bfx effects).

This folder stays in C:\ResistanceRecomp, outside OneDrive (user's wish); the desktop only has a shortcut.

## Translator (Dec 16, works)
- `tools\mapcode.py ELF map.pickle` finds all code: 42,510 function starts (from the exception index), 2,580,942 instructions, 915 jump tables, nothing undecodable.
  Jump tables end where their nearest target begins. The program has a fixed address, no relocations.
- `tools\arm2c.py map.pickle recomp\gen 64` writes C (164 MB, 41,965 functions + table.c), 20 s. No instruction form left over.
  Each function is `f_ADDR(CPU *c)`; core registers are locals, saved around calls; VFP / NEON registers stay in c->v. Guest memory = host 0x100000000 + address.
- `recomp\build_gen.ps1` compiles it with clang for x64 (AVX2 needed): 45 s, 38 MB of objects. Not linked or run yet.
- `recomp\test\test.ps1`: a test program built for ARM + translated, against the same source built for the PC. All 9 groups equal (Dec 16).
  Not covered by it: ldrex / strex, half floats, vld1 / vst1 single lanes, some double forms, bkpt.
- Still open: 6 functions in ARM mode (0x81567560, 0x815676E0, 0x81567834, 0x815679B0, 0x81585E30, 0x81585E84 -> x_ADDR), 511 imported Sony functions (i_LIB_NID),
  C++ exceptions / setjmp, and 214 code pointers that are not function starts (probably just numbers).
- Ghidra's first analysis is finished and saved (project "Resistance").

Next: the runtime (load the ELF's data, memory, threads, files, stub the Sony functions, log each first call), then run module_start 0x810BF8CC.
## The Windows side (`recomp\rt`), December 16, 2026
The game's own start-up code runs natively on Windows: it opens its data, starts its threads, loads the front end (`menu_main`, `error`, `eula`)
and runs its main loop at 30 frames/s with about 10 scenes and 25 draws per frame. (The picture came later the same day: next section.)

Build and run (no Windows SDK needed, only LLVM and Python with capstone):
1. `tools\link.py elf elf\linked.pickle elf\image.bin`: places the program and its three own libraries (libc 0x83000000, libfios2 0x83100000,
   libult 0x83200000), applies relocations, connects imports. Those libraries are translated like the game, so only the system functions below them are ours.
2. `tools\mapcode.py linked.pickle map.pickle` (in `elf\`, ~2.5 min), then `tools\arm2c.py map.pickle ..\recomp\gen 64` (20 s).
3. `recomp\build.ps1` -> `recomp\run\resistance.exe`. Every Sony function that `rt\*.c` does not define becomes a stand-in that logs its first call and returns 0.
4. `recomp\runtest.ps1 SECONDS [LINES]`: timed run; log in `recomp\run\resistance.log`. At the end it lists what every thread is doing and which stand-ins were called.
   `recomp\br.ps1 SECONDS PATTERN` builds, runs and shows the log from the first line matching PATTERN. `tools\showcode.py START [END]` shows the game's code.

Files: `rt\main.c` (start, memory, log, crash reports, `call_ind`), `kernel.c` (threads, locks, files, time), `gxm.c` / `gxm.h` (graphics state, shader
registration, display queue; `draw()` is empty), `sound.c` (see Sound), `misc.c` (clock, online services answered as "not available", dialogs, controls: nothing pressed).
`app0:` = `run\game` (a link to `game\updated`), other drives = `run\save\<drive>`.

Learned:
- A library's start function ends its own thread: each one gets a thread of its own.
- Waiting loops: the C compiler moved memory reads out of loops that only read, so they never saw another thread's change. `arm2c.py` (`waits`) adds a barrier there.
- Jump tables: `cmp r, #0; blt` before a table says nothing about its size (`bound_of` looks at the branch after the compare).
- Answering 0 to `sceAppMgrReceiveSystemEvent` means "here is an event": endless loop. Sound output must take as long as the sound lasts.
- Opened and not found: `video\nsi_logo.bik`, `video\ui_mm_legal.bik`, `misc\en\.nlu`. The game goes on without them.
- Never name a script in `tools\` like a Python module (`dis.py` broke capstone).

## The renderer (`recomp\rt\render.c`), December 16, 2026
Menus, the opening movie and the first level (Staten Island) are drawn at 30 frames/s, up to ~770 draws per frame, through the first steps with the axe. Saves are not written.

- OpenGL 4.6 in its own thread and window. The game's calls become commands in a queue; vertices and shader values are copied into a 256 MB mapped buffer at the call.
- Shaders: `tools\gxps.py` collects the 2,163 programs, `tools\gxp2glsl.py gxps.pickle shaders.bin` (in `elf\`) translates them to GLSL. All compile (`shadertest.txt`).
- Textures: all formats seen so far, PVRTC decoded by us (checked by eye only). A texture up to 1 MB is checked completely for changes every frame, a bigger one in 1,024 places.
- Light adaptation: the game averages 64 rows x 128 pixels (from row 128) of its 1024x256 picture on the CPU (810E9406). `light()` copies them back. Without it everything is far too dark.
- `sceGxmTransferCopy` moves new letters into the font texture: without it the menus miss letters.
- Our own code in the game: `HOOK(ADDRESS)` in `rt\hooks.c` runs before that function. After adding one, run `arm2c.py` again (step 2, second half), then `build.ps1`.
- Movies: Space, Enter, Esc or a click skips (hook at 810E02F6; state 818C10D8, open movie [81860484]: +8 frames, +C current). Repeating background movies are left alone.

## Controls (`recomp\rt\input.c`, `rt\hooks.c`)
- Keyboard + mouse: WASD move, mouse look (hook 8118AF3E turns the camera object directly), left = fire, right = aim, middle or X = second fire, wheel or Q = weapon, R = reload, F = use, Space = jump / accept,
  C / Ctrl = crouch, Shift = sprint, V = axe, G (or mouse 5) = grenade, H (or mouse 6) = hedgehog, E = answers a touch prompt (also the round hand on doors and switches, widget BCCB4 in the HUD), Esc = pause, Tab = SELECT. In menus and with Alt the mouse is a finger.
- The game has actions that exist only as touch gestures; a key makes the whole gesture. Grenades: a short press = quick throw, held = the landing reticle sits on the crosshair, release throws.
  Second fire: a held finger, a slide, or two fingers apart (the Auger's shield), whatever the gun in the hands asks for (`in_drag`, three hooks).
- Controller: XInput or PlayStation (raw HID). `sticks()` learns where a stick rests: the PS4 controller here rests 45% up, which made the view creep upward.
- Missions: the menu's script is changed in memory while the game reads it (`menu_patch`, kernel.c): Load Level is there as soon as a checkpoint is saved; with `run\allmissions.txt` all missions are listed.
  A chosen mission starts with the weapons of the game's own table even if the save never found them (hooks 810A7646, 81078AC6). `tools\gfxscript.py FILE` lists a menu's script (ActionScript 3).
- Saves: `run\save\` (level.dat, profile.dat, slot_00.bin). Runs with `timelimit.txt` use `run\save_test\` instead, so tests never touch the real progress.
- `runtest2.ps1` runs a test from `recomp\test\` (own log, own saves, junctions to the big folders: never delete it with rm -rf), so it can run beside a game being played. Test windows take no real keys or mouse.
- Test aids: `args.txt` = the developers' start switches (`-infiniteammo -noplayerdeath -nocutscenes`; `-giveallweapons` does nothing), `looklog.txt` = look angles in the log.

## Sound (`recomp\rt\sound.c`), December 16, 2026
- Output: every `sceAudioOut` port is a waveOut device of its own; about 55 ms wait at Windows. The port blocks as on the Vita, which paces the game's mixer.
- Music and voices are ATRAC9, decoded by FFmpeg's libraries (`avcodec-61`, `avutil-59`, `swresample-5`, LGPL 2.1, taken from the Vita3K download) in `run\ffmpeg`.
  Without that folder the game runs without music and voices. The offsets into FFmpeg's structures in `sound.c` fit exactly these versions.
- Effects are HEVAG or 16-bit samples played by NGS, the Vita's mixer: our own mixer (pitch, loops, buffers, volumes, low-pass, reverb). FMOD takes the mixed sound back with
  `sceNgsVoiceGetStateData` on the master voice. The 128 filter settings in `hevag.h` (facts about the chip) were read out of the Vita3K program on this PC.
- The reverb and the loudness limiter at the end are our own design, not a copy of the Vita's: they will not sound exactly alike.
- Parameters: player 0x01015CE6 (module 0), filter 0x01015CEC and reverb 0x01015CE7 (both module 1).
- Test aids: `sound.txt` writes every port to `port_N.raw` (16 bits, 48000 Hz); runs with `timelimit.txt` are muted.

Faults found on the way (renderer):
- `link.py` took the number of places of a shared variable for a number of bytes: most were not connected, so the C library's character table was missing and the menu's script
  failed ("level" + 0 gave "level").
- `mapcode.py` `bound_of`: a jump table's size comes from the NEAREST compare that limits the register, through moves and subtractions. Four tables were cut short.

Test aids (files in `recomp\run\`): `shots.txt` (a picture every N frames), `clicks.txt` (lines `frame x y` in touch units 1920x1088, or `frame k CODE` for a key), `surfaces.txt` (frame: all pictures),
`capture.txt` (frame: all draws in the log), `gldebug.txt`, `shadertest.txt`, `timelimit.txt` (seconds; `runtest.ps1` writes it: delete it to play).
`build.ps1 -Trace` builds `resistance_trace.exe`: `calls.txt` (frame) writes every called function to `calls.log`, `watch.txt` logs the calls of given functions.
`tools\xref.py` (who uses an address), `tools\ran.py` (what ran), `tools\abc.py` (the menus' ActionScript).
To reach the level quickly: `clicks.txt` = 700 960 750 / 900 960 740 / 1200 540 360 / 1400 540 450 / 1550 960 600 / 1750 k 27.

Touch hand shown as E (Dec 17, done): the two HUD pictures of the hand, the round button on objects (128x128) and the white hand at the screen's edge
(64x64; its arrow is a separate picture and stays), are recognised by their contents (sumup hash B4D08019 / 0C2424B0) when render.c makes them and redrawn
as an E (`e_icon`): the button keeps the game's ring and gets a gold E on its dark face, the edge one a white E with a soft shadow. noekey.txt = the hands.
Test aid: texdump.txt writes every picture up to 512x512 to tex\tex_ADDRESS_WxH.bmp the first time it is made, with its hash in the log (game data: never distribute).
Open: "no sound" was reported on Dec 16; the running game was measured sending sound to the headset, not confirmed by the player (guess: it went to the PS4 controller's headphone output first).
Squares in the smoke and flames (Dec 17, fixed; user: "looks good"): (1) many effect programs blend by reading the picture themselves (flag 4,
FB). Smoke (68cc8a52) draws many overlapping quads in ONE draw, and OpenGL does not promise that a triangle sees earlier ones of the same draw: the
result came out in the card's tiles (squares). render.c draws such triangle draws (up to 3,072 indices) one quad at a time with glTextureBarrier in
between; nofbsplit.txt = in one go. (2) Shadow lookups with four samples (smp sb_mode 3, textureGather): the game weighs sample k with weight 3 - k,
so gxp2glsl.py now stores the samples as .wzyx (the fire light's shadow mask db2b4130 had stair-step edges). Test aids: skipcycle.txt ("FIRST_FRAME
hash hash ...": every 10th frame leaves out one fragment program, with shots.txt 10) and surfaces.txt (frame number: every drawn surface as a picture).
Higher resolution (Dec 17, user: "looks great"): render.c draws every surface the game draws to g_scale times as wide and high (SURF w/h stay in
the game's pixels, the GL texture is w*sc x h*sc; viewport and scissor follow through sx/sy, the window blit and shots use the big size). Not scaled:
the 1024x256 light-adaptation picture (light() reads its rows back). scale.txt in run\ = the factor 1-4; without it, screen height / 544 rounded,
at least 2 (1440-line screen = 3). The G-buffer trap: the game draws RGBA16F and reads it as two RGBA8 pixels side by side, picking one by a
quarter-pixel shift (works only at the Vita's size: 3x lost the colours, 2x striped). Drawn bigger, halfconv() splits it into two full-size
pictures: a read that decodes sRGB gets the colour half (1), others half 0. oldpacked.txt = the side-by-side way. 30 game frames/s at 3x.
Less touch (Dec 17): kernel.c text_patch rewrites 8 English/UK texts of misc\<lang>\game.nlu as it is read: title "Start", main menu "Select with the
mouse or keys", the UI_NAVHELP_*_TOUCH lines "Click to Select". Same file size: filler lines with keys of their own (ZA.., ZB..; a key twice crashed
the game) or trailing spaces. notextfix.txt = originals. The axe button (texture hash 0x0E07C64B, melee by touch) is not drawn (render.c HASH_AXE_BUTTON;
axebutton.txt = drawn). HUD shrinking (render.c hud_shrink, per quad of the Scaleform draws) is OFF: user wants the ammo display full size;
hudsize.txt (percent) turns it on, hudlog.txt logs quads. texdump.txt with a frame number dumps that frame's pictures only.
Keyboard texts, key bindings, performance panel (Dec 17):
- Texts: opening misc\en|uk\game.nlu opens run\textcache\game_<lang>.nlu, written at the first open of each run from the game's file with the lines of
  rt\keytext.h replaced (kernel.c kt_copy / kt_redirect; any length). {name} in keytext.h = the key bound to that action ({NAME} in capitals).
  Covers the tutorials (UI_TUT_*), HUD hints (UI_HUD_SECONDARY_*, vent, crossbow, shield, drone), controls page, menu and dialog button lines.
  notextfix.txt = the game's texts. textcache\ is made from game data: never distribute it.
- Key bindings: F1 in the game window (render.c binds_draw; input.c in_bind*, rt.h B_* actions). Two keys per action, keybinds.txt (hex codes; 0E = wheel).
  Menus keep fixed keys. Opening it in play taps START (pause). Test aid bindstest.txt opens it at frame 300.
- Key Bindings in the game's Options menu (Dec 17; replaces Flip Control Options, View Controls removed). kernel.c kpatch changes Menu_Main /
  Menu_Pause_SP / Menu_Pause_MP.gfx as they are read (AS3 bytecode, tools\gfxabc.py + gfxdis.py read it): the View Controls addFolder call and the Flip
  page's two addToggle calls become nops, and MenuMaster.lala's debug trace becomes fscommand("lala(", target). hooks.c 811E486E (every menu fscommand)
  sees target List_Flip and render.c binds_draw fills the game's now empty page: the picture is read back, the game's own fonts (rt\gamefont.h reads
  FrontEnd\EN\Fonts.gfx: DIN Next, American Typewriter) and cream outline boxes are drawn on it. Esc or the back arrow closes it and taps Back.
  nokeymenu.txt = the game's menu. Test aids: winshot.txt (win_N.bmp without the F3 panel), bindsclose.txt N (closes the page at frame N).
  Checked from the main menu; the pause menu's Options is patched the same way but not yet seen.
- Mouse wheel (input.c wheel_poll): one notch = its binding (switch weapon), 0.2 s late; two notches within 0.2 s = the axe in the hands (user's wish).
  hooks.c axe_now (from the look step 8118B0E8, game thread): sets the weapon wheel's choice (HUD fscommand object 810116CC r0, + 0xA08E4 + 0x668) to
  key 5 (table 8185D0DC: weapon 1 = axe), calls the wheel's "exit" handler 81011448, puts the choice back. Log "[axe]". nowheelaxe.txt = plain wheel.
  Test aid: axetest.txt (axe at frame 2300; seen in the door run). Switch weapon default is now 1 (was Q).
- Frame drops (Dec 17): a 1024x1024 PVRTC texture the game keeps rewriting was unpacked on the CPU each time (120 ms). The PVRTC unpack now runs on 8 cores
  (render.c pv_all, ~22 ms; onecore.txt = one), and a texture costing over 40 ms is remade at most every 10th frame while it changes (texevery.txt = always).
  Log "[hitch]": every gap over 50 ms between pictures with its new shaders / texture time, and textures over 20 ms. The F3 panel shows game frames and drops (> 45 ms).
- E key on prompts drawn in the world (render.c r_eprompt: where the touch hand texture was drawn last). Holding the weapon key keeps the wheel open (input.c: TRI held while the wheel stops play).
- Performance panel: F3 (perf.txt = on at start; render.c perf_draw): fps, frame times, game / renderer thread CPU, whole program CPU, GPU name, draws,
  memory, picture size; [perf] log line every 10 s. With perf.txt and shots.txt, win_N.bmp = the whole window (panels included).
- allweapons.txt (test aid, hooks.c 810A7646): a chosen mission starts with all 12 weapons (in memory only).
- Hunter drone steering: hooks.c HOOK(8108B9CA) = the drone component's update (vtable 81817894 slot 11; owner +0x14, +0x334 bit 0x20) marks a flight
  (in_drone_at, log "[drone]"); while it flies the "Steer drone left / right" bindings (default the arrows, also d-pad left / right on a controller) put a
  finger at x 240 / 1680 and are kept from leaning (the panel lets lean and drone share keys). NOT yet seen with a real drone.
- Auto-lean: holding zoom in cover at a corner leans out by itself (the game's own autopeek; user checked).
- NOT done yet: the Sixeye's detonate button (its tutorial names the touch-prompt key).
- Second fire aims (Dec 18-19, user checked each): no slow motion (hooks.c no_slowmo resets 0x81FE0A2C / 0x81FE0A28 every picture; keepslowmo.txt).
  Sound: the aim's hum (SFX_WEP_Sniper_Foley_Loop_02 in weapons_sniper.fsb) is zeroed as the file is read (kernel.c hum_patch; keephum.txt). The aim lowers
  sounds 5 semitones and halves them; the aim is "on" while the main group 815B2F96 is below 0.75 x its steady value (g_aim_snd; the slow-down is seen only
  once, at the start). Undone in FMOD (hooks 8158C1B8, 815B2F96, 8158E9A6) and where voices play (sound.c duck_hz / duck_vol); keepduck.txt = the game's.
  Orange tint: the last colour pass (fragment program dc39c163) gets other settings during the aim and fades back after; gxm.c tint_fix keeps the settings
  from before the aim (keeptint.txt). Touch ring: any draw of a ring picture is left out unless a grenade is held (render.c; noringfix.txt); it also came
  for 4 frames after a release by another path. The crossed circle 35f642dd and the shell 180af7de at the middle are left out (keepaimsymbols.txt).
  Carbine launcher: the user's crosshair (assets\launcher_src.png -> tools\make_reticle.py -> rt\launcher_reticle.h) drawn by render.c launch_draw while
  the shell symbol is drawn at the middle (nolaunchreticle.txt). Test aids: soundlog.txt, sound.txt (port_N.raw recordings).
  The special's touch button (dark circle 42e369a0 + symbol 8e66644c, round meshes cc5d3b21, after a release for one frame by 521a75bf) is left out on
  every weapon (keepspecialbutton.txt). F8 also lists every picture of its frames in the log ("[F8]": texture hash, address, HUD quad, programs).
### 60 fps (fps60.txt): movement and pictures (Dec 19)
- Standing still: settle() in rt/hooks.c holds the height once the player is still (moved < 4 mm counts as still: the wall shake), after 3 still steps
  over the last 4 heights (settleslow.txt = 8 / 8; settleexact.txt = the old exact rule). Logs "[settle]".
- Falls: per second, gravity and air drag are right at 60 (the physics engine's step is 1/60). The push off a ledge's edge is added per step, in proportion
  to the fall speed, so at 60 a sprint off a 4.8 m ledge peaked at ~14.5 m/s against ~10 at 30. air_fix: while falling (vertical speed < -0.5 and growing
  downward), a rise of the sideways speed counts 30 %, written to the physics body [player +1F0] +1B0 (+6F0 is only a copy, written by f_81150976).
  Closer, NOT exact: speedruns need 30 fps (fps60.txt off). Exact 60 would mean 30 steps a second with in-between pictures. fps60fall.txt = the game's fall.
  Test aids: falllog.txt ("[fall]"), watchfall.txt (hardware watch on the fall speed, "[watch]").
- HUD blinking out: the game uses two picture buffers (64d00000 / 65180000) and at 60 sometimes began the next picture in a buffer whose show was still in
  the display queue; the window then showed it half drawn (world without HUD). The Vita holds it with the scene's fragment sync object. Waiting for it
  (dispwaitold.txt) made the steps uneven (vibration). Now sceGxmDisplayQueueAddEntry copies the finished picture (render.c r_snap / snap, one copy per
  buffer; the buffer is known from the new-buffer sync object, learnt at sceDisplaySetFrameBuf) and the show uses the copy. Taking the copy at the next
  BeginScene instead was wrong (the game draws a 3/4-size picture into the same memory first). nodispwait.txt = off. F8 logs the last 30 shows ("[shown]").
- Missing ground in new areas (seen twice, also before 60 fps; not found yet): the level streams by volumes (Streaming::StreamingVolumesUpdate). Reads from
  build.psa all finish in under 1 ms. streamlog.txt logs every read ("[read]"); tools/psarc_names.py build.psa resistance.log names them. Next time: F8 there.
- Weapons and options (Dec 19): the mouse wheel is previous (up) / next (down) gun, axe left out (hooks.c next_gun, in_axe_req 3 / 2); "Switch to axe" is a
  binding (B_AXESW, default 2; in_axe_req 1). Key bindings page: 2 x 14 rows, the last two are options with Hold / Toggle boxes (in_opt, keybinds.txt lines
  "fire2mode 0|1", "sprintmode 0|1"): input.c in_toggle; a toggled sprint ends after 0.4 s without moving; both end outside play.
Next: play on and fix what turns up.

### Sprint Hold / Toggle (Dec 19, user: "Works")
- The game's sprint runs ~5 s from one press (speed 5.85 m/s, run 4.5) and a second press does not end it. No sprint flag was found in or near the
  player object (sprintrec.txt / sprintfind.txt test aids, rt/input.c). Measured ways to end it (sprintstop.txt tries them in turn): stick let go
  (stopped dead), aim tap (ends it, but the view zooms), crouch tap 2 frames (ends it, keeps running) - the one used.
- Hold (default): letting go of the sprint key mid-sprint sends the crouch tap. Toggle: a press mid-sprint sends it and is not passed on to the game.

### Menus, cursor, crosshair (Dec 19, user: crosshair and symbols "Both right")
- Trophies taken out of the main menu (4 lists) and the SP pause menu: their addFolder calls -> nops (kernel.c kpatch, like View Controls).
- Wheel in menus: each notch is a 120 px finger drag where the mouse is (input.c wheel_finger), so the page moves, not the highlight. Not yet confirmed.
- Outside play the mouse arrow hides after 1.5 s still (render.c cur_idle; alwayscursor.txt = always shown).
- Second fires' weapon symbols are moved from above the crosshair onto it while a second fire is held (render.c sym_dx; aimsymbolsup.txt = off).
- The crosshair is drawn from the same picture as the special's symbol (8e66644c, round meshes cc5d3b21; place = vertex uniforms 11 / 15): only the one at the
  middle (d->mid) is kept. crosslog.txt = log of those meshes. The HUD flicker fix (show uses the copy kept at queue time) had been lost in a cleanup; restored.
- Full screen (Dec 19, user: "Bars gone"): F11 / Alt+Enter = borderless window over the monitor (render.c fullscreen; fullscreen.txt = start so, written by
  the toggle). The 960 x 544 picture fills the width, 4 rows cut top and bottom at 1080 (sidebars.txt = bars). Mouse arrow: fire colours (fire_cursor;
  oldcursor.txt), hidden in a level from play until START (input.c in_cursor_off), else after 1.5 s still. Menu wheel = finger drag at the mouse.

## Burr charge key, Bullseye clicks (Dec 19)
- Detonate Burr charge (Key Bindings, default F, shared with Use): with the Sixeye (weapon 8, hooks.c in_weapon; the Mule is NOT included, user Dec 21) and a placed charge, the key touches the
  detonate button (round icon bottom right, 960x544: 730,490; touch 1460,980) for 150 ms and is not Use for that press (user: works). Dec 21: a press in the first second after placing taps 0.1 s on / 0.1 s off until then (the flying charge ignores taps; the first one after it sticks fires it; user: all go off, quicker); a charge stays out while another gun is held. The icon (HUD widget +0x9C728, 730,490) is shown all the time the Sixeye is held. A charge counts as placed after any second-fire press is let go (was 250 ms+; quick presses place charges too, Dec 21). Log "[burr]".
  Texts: UI_HUD_SECONDARY_SNIPER and UI_TUT_BD_SIXEYESECONDARY name the key. The panel has 15 rows per column now.
- Toggle mode: the click that fires the projectile blocks the gun until it is let go; a new click fires the gun only once the game's aim (in_aim_now) has ended
  (a click in the aim's last moments fired a second Bullseye tag). User: works.
- Aim assist test: the enemies' REFERENCE_ACT_AIM_ASSIST_BOUNDS_PERCENT (id 0x31140, 1.0 for every enemy in misc\Global.ref) was set to 0.25 live
  (scratchpad patchref.py); not in the build yet. Weapon cones (0x28A3) are 0.01-2.5 deg, the Bullseye 0.5.

## Grenades (Dec 19, user checked each)
- No grenade ring (keepgrenadering.txt = the game's). The ring pulsed with the fuse; the frag fuse measured 3.15 s (the game stops drawing the held frag's ring).
- render.c frag_draw: a held frag (input.c r_frag_t0) shows a small copy of the guns' crosshair (four ticks, 22 game px out) beating faster and turning red over
  the fuse (fragfuse.txt ms), gone when the ring stops; a held hedgehog (r_hedge_t0) a circle with 12 spikes at the hour marks (steady). nofragcross.txt = off.
  The gun crosshair (8e66644c) is hidden while either is held.
- The button icon that slid in from the top right (967ddfe3, 180af7de above y 200) is hidden while a grenade is held (keepgrenicon.txt).
- Out of grenades: throw_finger touches only while the grenade's button widget is shown (the drag to the middle fired the gun's special). Log "[grenade]".
- Throws land on the crosshair (user test), so the release point is unchanged.

## Frame drops: texture unpacking (Dec 19, user: "Smoother")
- Cause ([hitch] lines): PVRTC pictures (1024x1024 ~22 ms) unpacked on the render thread as the game streams new ones in. render.c pv_rows_fast (masks
  and shifts, sizes are powers of two) and pv_prep (the block step on all 8 cores too): 512x512 4 ms -> 1.4 ms; the first 3 big pictures are made both ways
  and compared ("[pvrtc] ... 0 bytes differ"). slowpvrtc.txt = old code. Hitch lines in a session: ~80 -> 4.
- Texture reuse by contents (tc_take / tc_put, 1 GB, notexcache.txt) helps little: ~5-24 of 250-780 pictures per 30 s come back.
- Left: two 24 ms "texture at 61d89640" lines in resolve() although texture() itself stayed under 12 ms - not looked into.

## Tunnel noise: reverb cap (Dec 20, user: "Noise gone")
- sound.c reverb (our Schroeder / Moorer reverb for NGS's reverb buss): with a long decay (tunnel: room -400, level +500, decay 2.7 s) the eight comb loops built a
  steady sound (the creatures' crawling) up to ~8x. Its output is now limited by its own peak to 0.25 (release ~40 ms); "[reverb] turned down" lines; noreverblimit.txt = off.

## Level unloading at 60 fps (Dec 19-20, in progress)
- With fps60.txt the game stopped requesting level data after 1-7 min ([stream] counters all 0, no thread stuck in the F7 dump: the game chose to stop) and then
  unloaded. At 30 fps (fps60.txt renamed fps60_off.txt) it streamed for 15 min without a stop. Suspect: the even clock of the picture thread (kernel.c game_clock)
  against real time on the loading threads. Test running: fps60.txt + fps60realclock.txt.

## The shake when standing still at 60 fps, found (Dec 20, user: "Shake gone")
- The whole world shook (most on near textures), the arms did not: the camera. F8 recorder (hooks.c cam_survey, "[shake]": 24 steps of the look object, the player and
  the objects the look object points to; logs every float that swings) + "[settlerec]": the height went 0.500, 0.493, 0.505 m in a 3-step cycle with settle's hold ON.
  The hold wrote +6F8 = 0, but that is a copy: the physics body's vertical speed [pl+1F0]+1B8 kept the bob going. Now zeroed too while held (settleold.txt = old).
  Pressing F8 (a long frame) broke the cycle by itself. Ruled out on the way, by measurement: mouse input, the look angles, full screen, step / picture timing.
- Logs added on the way (5 s each): [mouse], [view], [steps], [present]. The player's health is +5D0, its setter 8114CDFE (the test switch for unlimited health was taken out on Dec 23).
- Crouch-sprint trick (user's no-collision glitch): the Hold sprint stop's crouch tap ended it; after a crouch then sprint, no crouch taps until the next crouch press.
  nosprintfix.txt (read every second) = the sprint key straight to the game.
- Level unloading at 60: after the even-clock change (never behind real time, never backwards; oldevenclock.txt = old) not seen again so far.

## Dec 20: game clock, unloading, the large enemy at 60 fps (in progress)
- The game's frame timer (f_81307E36, main timer at 81FE07A0: +28 last time in us, +10 frame ms as float, +0C / +40 step in WHOLE ms, +44 step in s) cuts each
  60 fps step to 16 ms: game time runs ~4% slow at 60. A fix that carried the leftover into the next step (hooks.c HOOK 81307E36) made the game STOP STREAMING
  level data for good ~60 s after start in both sessions that ran it (area unloaded; [stream] counters all 0). Off by default now (timercarry.txt = on). Without it
  streaming kept going 5+ min. Don't fix the clock that way again.
- Second bob catch rule (settle(), "[settle] bob caught", nobobcatch.txt) and the texture staging ring (render.c stg_put, 64 MB, oldtexupload.txt) are in; the user
  said "looks great runs great" after the ring.
- Large enemy (health 8080, vtable 0x81812d4c) walks slowly at 60 and seemed not to shoot. Speed per step: at 30 it holds ~3.9 m/s; at 60 it speeds up 0.3 m/s per
  step to ~2.4 and gets pulled back to 1-2, often 0. Its speed = physics body [actor+1F0] +1B0 (vtable +58 = 8110A1E2). Store watch (below) on body+1B0: the
  setter f_8122A880 (stores +D0 of the rigid body) writes 0 or tiny values at 60, ~3.4 at 30; other writers f_8122BC18, f_812C622C, f_812C66AC. Next: who calls the setter.
- Store watch: `build.ps1 -Watch` -> run\resistance_watch.exe (guest.h GWATCH: every store checks one range). watch.txt = "<guest addr hex> <len hex>", read every
  second; "[watch]" lines every 5 s: writing place <- 3 callers (host addresses; look up in run\resistance_watch.map, section 0001 symbols), stores, last values.
  To use it, copy resistance_watch.exe over resistance.exe (the normal one is rebuilt by build.ps1).

### Dec 20: the large enemy at 60 fps (fixed)
- Cause: the AI's path steering (0x811C3640, agent = brain [actor+0x5E8] +0x348) sets the wanted speed (+0x88) to the character's real speed plus force / mass (+0x80) x step time;
  0x811C4ED2 turns it into the virtual stick (speed / walk speed, +0xF0), which the brain hands to the character (0x811B509A -> 0x811B133A -> stick table 0x811B2240).
  The character only partly follows the stick, so the speed it settles at grows with the step time: at 60 the large enemy crawled ("start walking" 0x73 / stand 0x60 loop).
- Fix (hooks.c): at steps under 0.03 s the mass is set to mass x step x 30 for that call and put back at 0x811C38A9 (hook 0x811C2B68). noaifix.txt = off (read every second).
  Measured: speed 3.9 m/s and walk loop 0x39D at 60, as at 30 (was 0.3 m/s).
- The enemy logs (enemylog.txt) must check memory before following a remembered actor: a deleted enemy crashed the game in the steering log.

### Dec 20: Graphics settings (rt/gfxset.h)
- Separate pages (user): Options > Key Bindings (F1) and Options > Graphics (F2). "Graphics" is the game's View Controls entry brought back. Its target, the
  controls popup (a picture of the Vita), is no longer registered: in its place (and in the Key Bindings page's two removed toggles) the menu code now makes a
  second empty list page named "Popup_Controls" with header UI_LABEL_VIEWCONTROLS (kernel.c kpatch, 52-58 bytes per menu file; built by reading the List_Flip
  page's own setup). lala("Popup_Controls") sets in_gfx_req and the graphics page is drawn on that page like the key bindings.
- Graphics: display mode, resolution (1x-4x of 960x544, live: every surface is dropped and made again after the shown frame), 30 / 60 fps, V-Sync, FXAA,
  texture filtering (anisotropic 2x-16x, set on the cached samplers), sharpening, brightness (gamma), contrast, saturation, screen shape (fill / black bars /
  stretch), performance panel. (HUD Size was taken out again: hud_shrink only shrinks the right column and ammo corner.) graphics.txt keeps the new ones; the others keep their switch files (fullscreen, scale, fps60, sidebars / stretch, hudsize).
- gs_post: one shader pass over the finished picture when FXAA, sharpening or a colour setting is not neutral. The renderer uses glClipControl(UPPER_LEFT): a
  full-screen quad's texture coordinate is q itself, not 1 - q. Test aid: gfxtest.txt (with timelimit.txt) opens the tab at frame 300 and changes the resolution.
- Dec 21: E (touch prompt) pressed fast fired the gun's special: when a tap prompt (kinds 1 touch, 6 world hand) had no place on the screen (fading out),
  E touched the screen's middle (960,544) = the special. Now no touch ("prompt N has no place on the screen"); "prompt N answered" logged up to 400 times.
- Dec 21: red vertical lines while hurt = sharpening (Medium) + saturation 150 on the damage glow's 8-bit gradient steps; sharpening now skips differences under 3/255.
- Dec 21 (user: far gunshots a "muffled ticking ... right next to me"): a voice restarted with its patch volume ramping from the PREVIOUS sound's
  volume over the first block (5 ms); the game sets the new (far, quiet) volume only after sceNgsVoicePlay, so 3,149 of 3,381 starts began loud (log
  soundlog.txt: start volume vs "after N blocks"). The shot's loud attack played at near volume = a close click. Now the first block of a fresh start
  jumps straight to the current volume (PATCH.fresh). oldvolstart.txt = old.
- Dec 21: the red vertical lines while hurt (30% / 70% of the width) = the damage overlay 01b1e330 (vs 98a2c27b, last two draws) sampled with wrap at its pieces' edges; clamped (render.c, seamwrap.txt = game's mode). Found with the F8 [seam] probe (column colour after every draw).
- Dec 21 (user: sharper, smaller grenade symbols): F8 saves each HUD picture as run\hud\HASH_WxH.raw/.bmp; run\hd\HASH.raw (u32 w, h, RGBA as the texture
  holds it) replaces a picture when it is made (render.c hd_load; nohd.txt = off). tools\hd_icons.py HASH... = Real-ESRGAN x4 (the Brute Force tools copy).
  Done: 5192cfac (mine), c46a9ac7 (frag) 128 -> 512, the count digits 3091517e / d5da365f 32 -> 128. Other grenades / digits: F8 with them shown, then the script.
  Never distribute run\hud or run\hd. Size: 128x128 HUD icons at x 860-940 (not the axe button) and the <= 32 px pictures within 45 px of them are drawn at
  grenadesize.txt percent (default 80) about the icon's middle, through the viewport.
- Dec 21: the count digits (32x32, serif chrome: 0 eaafbc7c, 2 22800b54, 3 d5da365f, 4 3091517e, 5 e3ff991c, 6 551d41d2) were jagged after Real-ESRGAN; redrawn instead as 128x128 Times New Roman Bold paths with a chrome gradient and dark outline (PowerShell System.Drawing, height 100 from y 14) into run\hd. 1, 7, 8, 9 not captured yet (F8 with them shown).
- Dec 21: E tapped fast still fired the special: touches at 930,652 then 909,790 with too short a lift read as one finger sliding down (this gun's second fire). prompt_finger keeps the finger up 0.12 s between E touches.
  Then still (taps 0.22 s apart, 953,561 -> 944,658): an E touch at another place (> 24 px) waits until 0.4 s after the last one; log "waiting 0.4 s".
- Dec 21 (user: menu navigation capped): menus run at 30 frames/s and read keys once a frame; quick taps were lost or merged. input.c mkey: every press reaches the game (one per read, an up read between queued ones, at most 3 waiting; render.c r_keyn counts presses). menutaps_off.txt = off.

## New Game+ with its own progress (Dec 21, user request; being built)
Findings:
- The game has its own NG+ (Menu_Main List_SinglePlayer_D, shown when menuData.singlePlayer.lastLevelReached > 5): fscommand("newGamePlus") -> 8101e546:
  slot = [[0x818612C0]] (8115E124(mgr, 0)); if slot +0x30C (campaign finished) -> 8115DD4A wipes slot +8..+0x30C, +0x30C = 0, +0x310 = 1 (NG+), then 8115E132 saves.
- Save manager [0x818612C0]: 4 slot pointers, only slot 0 is made (boot 8103D056). Slot N is stored in sections N+1 and N+2 (8115D87C), so slot 1 would overlap
  slot 0: the game is made for one slot. Files: savedata0:level.dat and profile.dat (64 KB each); slot_00.bin is only the title header. Boot reads them in ~1 s.
- The 40 places that take the save slot all ask 8115E124 for slot 0.
- Developer switches, 64-bit flags at 0x819724C0: 0x2000000 -purchaseallupgrades (81078DDC buys every upgrade), 0x4000000 -unlockallmissions,
  high word 0x8000 = fscommand setUnlockAllMisssions. The menu's unlockAllCheat (debug list) shows List_SinglePlayer_E.
- Upgrades: UpgradeManager (vtable 81815A9C), saved as its own object (810CD08C section 1); lists +0xC (count +0x1C) and +0x10 (count +0x20), 0xA0 per entry;
  81078998(mgr, entry, state) sets an upgrade's state.
- Grey Tech (the weapon tech) = profile statistic 6 (current), 7 (total collected): int at [0x8186267C] + 0x34 + player x 0x528 + stat x 40 + 8 (read by 811C810E).
- Main menu List_MainMenu: Single Player, Multiplayer, View EULA (fscommand "ViewEULA"). Single Player lists A (new), B (in mission 1), C (Continue, Load Level,
  Intel, Options), D (finished: New Game Plus ...), E (unlockAllCheat: Load Level, MP Level Select, Intel, Options); Trophies entries are nops (kpatch).
Design: NG+ = a separate save folder (run\save_ngplus) chosen at start when run\ngplus_mode.txt exists; the main menu's 2nd entry (was View EULA) switches by
restarting the game. In NG+ mode: List E rewritten to Continue / New Game / Load Level / Options and always shown, all missions, all weapons, Grey Tech kept high.
Built (Dec 21, first version, not yet tried): kernel.c ngplus() / ngpatch / kt_ngp, hooks.c ng_switch (fscommand ViewEULA -> restart with or without
ngplus_mode.txt) and ng_tick (unlock-all-missions flag, Grey Tech >= 99), all weapons at every mission start in New Game+ mode (810A7646). Backup of the normal
save before the first try: run\save_backup_dec21. Not done yet: keeping upgrade choices when a New Game+ campaign is started again (to be checked whether
New Game resets them at all).
- Dec 21: the restart switch looped (the user: "it keeps restarting the game and never goes to a menu", and does not want restarts). Stopped by renaming
  resistance.exe and removing ngplus_mode.txt / ngplus_open.txt. Switching by restart is now off (ngplus_restart.txt = on); the New Game + entry does nothing.
  The game loads its saves once at boot (8103CFFC: 8115E034 files, 8115E0AE slot 0, 8115E1A6), so a live switch must swap what is in memory instead.
- Dec 21, New Game+ without restarts (hooks.c ng_load, kernel.c ngpatch / g_ngp_live): the save storage [0x8185F99C] has 3 sections (+0x188, 0x1C each:
  current stream, other stream, ...; buffer at stream +4, 64 KB): section 0 = level.dat (checkpoint, read at level load; types 2/3), section 1 = profile.dat
  (type 0: campaign slot, statistics incl. Grey Tech, upgrade manager vtable 81815B04 and more). Registered objects at storage +8 (32), types +0x88, sections +0x108
  (ngdump.txt logs them). ng_load copies the other folder's files into the section 0/1 buffers and calls the game's reader 0x810CD2D0(storage, 0, &mask 2);
  kernel.c writes savedata0 to save_ngplus\ while g_ngp_live. Menu (Menu_Main.gfx AS3, same length): mainMenu_singlePlayer = unlockAllCheat false +
  fscommand("mainMenu_singlePlayer"); mainMenu_viewEULA = unlockAllCheat true + fscommand("ViewEULA") + the Single Player transition; List E = Continue,
  New Game, Load Level, Options. The dispatcher hook (8101E08E) renames the ViewEULA command so the EULA does not open. Tested alone (ngtest.txt +
  timelimit.txt, save_test): Grey Tech 5 -> 99 in New Game+, back to 5 in the normal save, no faults. First visit copies the normal save.
  Keys from r_keyn do not reach the menus of a test window. The restart experiment's folder is save_ngplus_restart_experiment (not used).
  Not done: the page's title still says Single Player; whether New Game keeps upgrade choices is to be seen in play (the upgrade resets found, 0x81078A9E,
  belong to the multiplayer loadout commands).
- Dec 21: pause menu closed on letting go of Esc: mkey's tap counts went stale during play and replayed as START; input.c mkey_sync clears them in play.
- Dec 21 (user: Continue shown on an unplayed New Game+): singlePlayer_transition patched (0x130FE, 64 bytes): with unlockAllCheat, List E only when
  menuData.singlePlayer lastLevelReached or lastCheckpointReached is set, else List_SinglePlayer_TrialMode (0xCA15, now New Game + Load Level). The first visit
  writes save_ngplus\fresh.txt; while it exists the copied campaign slot (+8..+0x30C) is cleared after loading; deleted on loadLevel / setLevel.
  The user's unplayed New Game+ folder was moved to save_ngplus_unplayed_dec21.
- Dec 21: menuData.singlePlayer is filled once at menu start (0x8101F324 -> 0x81021E14(menu, menu+0x14B8), from slot +8 and the checkpoint); the dispatcher hook calls it again after each switch.
- Dec 21: all weapons in New Game+ mission 1 broke the start (Auger HUD, no axe, Carbine only): that entry's shares are all 0 and lo_have 0xFFF with 0 ammo. Now each missing weapon gets its largest share anywhere in the table.
- Dec 21: clearing the copied slot +8..+0x30C wiped the found-weapon marks (mission 1: Carbine only with 0 rounds, no axe; F8 picture). Now only +8 (last level) and +0x14 (checkpoint) are cleared; folders without ngp_v2.txt are moved to save_ngplus_old_v1 once.
- Dec 21 (user): Single Player New Game always (lists B, C, D at 0xC83C / 0xC8A8 / 0xC922: Continue, New Game, (Load Level), Intel, Options, "this.o" dup'ed to
  make room); it is the game's New Game Plus item and popup with new texts (keytext.h); Yes -> hooks.c ng_reset: backup to save_before_newgame_N, read
  run\ng_template (the game's own fresh save, from the restart experiment) into the save buffers, Grey Tech 0. allmissions.txt renamed allmissions_off.txt
  (user: no all-missions in Single Player); New Game+ opens every mission through ng_fill (slot +8 = 6 only while 0x81021E14 fills menuData; checkpoint
  0 = fresh -> New Game / Load Level page, else +1 -> Continue page). Patches checked offline against Menu_Main.gfx; not yet run in the game.
- Dec 21 (user: New Game+ "New Game" just continued, not all weapons; quitting a mission landed on Single Player): New Game = setReplay then setDifficulty
  (Load Level sends setLevel / setCheckpoint first); in New Game+ setDifficulty after setReplay zeroes slot +8..+0x14 (start of mission 1; found weapons
  and upgrades kept). The menu restarts after a mission and refills menuData, so New Game+ is now told to the menu by lastLevelReached 7 (hooks 81021E14
  set / 810232AC, 81024F58, ng_tick put back), kernel.c transition: lastLevelReached > 6 = New Game+ page. A checkpoint brings back its saved weapons, so
  "all weapons" applies to starts of missions, not to Continue.
- Dec 21: New Game+ marks every weapon found (upgrade manager entries of type 2 at +0x44; state records at mgr +0x14 + 4 x list, set to 1) at the first 81078AC6 call of a mission; a save that never found them got no weapons.
- Dec 21 (user: New Game+ should have no Grey Tech applied to weapons): first visit copies ng_template (fresh save), folders without ngp_v3.txt moved to save_ngplus_old_v2. Mission 1 checkpoint 1 holds definitions for weapons 0-10 (log line), yet started with none: probably the mission's own script; not solved.
- Dec 21: New Game+ verified in mission 2 (F8): every weapon in the wheel with ammo, 99 Grey Tech, fresh save. Mission 1's opening gives none (its own script); open.
- Dec 21: New Game+ mission 1: g1_tick (look-step hook 8118B0E8) waits until the player holds a weapon (0x810A8276) for 1 s, then calls 0x810A749A(table, player, group 1/0/2, 1) again to give every weapon. Log '[ngplus] mission 1'. Not yet tried.
- Dec 21 (user, Tab upgrade screen): the arrow now comes back on SELECT (Tab) as on START (input.c in_cursor_off); W/A/S/D = up/left/down/right in all menus
  (input.c m[]). The weapon in the middle of the upgrade screen draws as a black square: not solved; F8 now also writes that frame's pictures to run\tex\ (render.c g_f8tex).
- Dec 21 (user: Continue in New Game+ went back to no weapons): loading a checkpoint puts back its saved weapons after 810A7646, so in New Game+ g1_tick gives every weapon again 1 s into play after any start (mission 1 checkpoint 1: once a weapon is held). Log '[ngplus] ... every weapon given again'.
- Dec 21: upgrade screen black cube: its textures decode fine (tex\ via F8: panel 62586fc0, glow 625518c0, normal map 6255c440, icons 62591b40); the cube is drawn into fb 2 (1440x816) by vs c5d4e35a/fs b3240b23 and vs d9810a89/fs e32bf268 (raw 64-bit outputs, likely a G-buffer), then lit in fb 3/5/13. Black = most likely the lighting step. Not solved. New Game+ Continue gives every weapon again (log 'after the checkpoint loaded'), confirmed in the log.
- Dec 21, upgrade screen cube (user: "black, texture off"): traced with F8 ([centre] log: colour at the picture centre after every draw, state, uniforms).
  G-buffer correct (half 0 normal, half 1 albedo, alpha = glow). Lighting fb 7: ambient a5d36d7f (stencil ref 4) gets all-zero ambient colours from the
  GAME on this screen (in play they are set); fill 68eb8977 = (0,0,1,0) on stencil 0; the cube (stencil 32) is shaded by e0ec4f79 = albedo x (light +
  its 2 constants, both 0 + 25 x glow). So only the glow lines show: our renderer follows the game's numbers. Open: whether the Vita shows the same,
  or a CPU-side light for this screen is missing. Cube uniform word 9 (1.956) did not change between two F8s 3 s apart.
- Dec 21: test fix render.c: ambient a5d36d7f with all-zero colours (words 8-19) gets the last non-zero set seen in play (noambfix.txt = off, read at start). Log '[ambient]'. Not yet judged; if the cube's pixels are outside the ambient pass's stencil test it changes nothing.
- Dec 22, upgrade cube: the borrowed level light worked but was dim (night level), replaced by a steady neutral light only when the cube (b3240b23) was drawn and the
  game's ambient is zero (render.c; the light is OUR choice, not the game's; cubelight.txt = %, noambfix.txt = off, both read at start). Texture slots checked: right.
  White line / dots on the icon's edge (user): flat 248 white in 653c0000, G-buffer colour and normal clean there; a lighting pass makes them. F8 on that screen writes
  tex\step_NN_PROGRAM.raw (RGBA8 1440x816, bottom row first), *_ds.raw (depth 24 + stencil 8), step_gbuf.raw (4 x u16). Cause open.

### Upgrade cube: the white line, more light, coloured options (Dec 22; built, not yet seen by the user)
- White dots / line: a border pixel of the cube read the glow value (alpha 255) of the icon pixel beside it, and pass e0ec4f79 adds alpha x 25. The game picks a packed half
  with a quarter-pixel shift; at 2x that lands exactly between two of our pixels. `halfconv` (render.c) now makes the half pictures twice as wide and moved by that shift, so
  both sides of the border are the right pixel (mapping checked by calculation for 2x, 3x, 4x). Affects every level's lighting. oldhalf.txt = as before.
- The cube was still very dark: the ambient picture is 8 bit and stops at 1. The cube's own light pass now gets a constant on top (1.3 x cubelight.txt %), only on the
  upgrade screen and only when the game sends 0 there. My choice of brightness, not the game's.
- Upgrades not bought yet: Menu_GreyTech.gfx paints their icons x 0 + 51 = dark grey (the game's own design). User wants their red / blue: six colour rules changed as the
  file is read (kernel.c kpatch, "menu_greytech.gfx").
  The user saw the white line gone and wanted the panels lit too: the grey panels are now tinted red / blue (tools/greytech_patch.py: RED, BLUE = multiply, add; run it from the
  project folder and paste its rows). The chosen one keeps its white frame and glow. Not yet seen by the user.
- Images on the cube (Dec 22, user: "illuminate the images on the cube that are unchosen"): unchosen ones glow in the G-buffer (stencil 32, alpha 0x0B x 25), a chosen one is
  the colourless one (stencil 16). The exposure pass 83c288e3 turned white into (120, 106, 98). On this screen only its colour rows are now scaled so white is 0.85 of full
  light; the steady light on the body is x 0.75 and the constant in e0ec4f79 is gone. nocubeglow.txt = no scaling. User (Dec 22): "Yes, looks right".
- The wheel's red / blue panels and icons (menu_greytech.gfx rows in kpatch) were a misunderstanding: the user meant the images on the CUBE. Taken out again, the wheel is the
  game's own; tools/greytech_patch.py still makes the rows if ever wanted.

### Upgrades and the look of a weapon (Dec 22; read from the running game, nothing changed)
- Each pair of upgrades is its own weapon template (gamedata/Loadout.xml, `wep_FPSP_<weapon>_A<a>B<b>`). Its property 4 (WEAPON_UPGRADE_MESHES, in misc/Global.not) has one bit per optional
  part of the model: bit n = mesh type 0x20 + n is shown. 0x8104BFE0 puts it at weapon +0xD2C; 0x8104C094 writes the model's mask of HIDDEN types ([weapon +0x4EC] +0x60, 64 bits); 0x81101352 draws.
- Values (no upgrade / with): Carbine 0, B1 Blitz +1, A3 Scope +2. Bullseye 0, B1 +1, B3 +2, A2 +4. Hunter 5, B1 -> 6, A2 -> 9 (both 10). Auger 0, A2 1. Mauler (Chaingun) 5, B1 -> 3, A2 -> 4 (both 2).
  S.W.A.R.M. (RLaunch) 6, A1 -> 10, B2 -> 5, B3 +16. Shotgun and Sniper (Sixeye) have no optional parts: they never change.
- `tools/peekweapons.py PID 0x100000000` lists every weapon in the running game (reads only). Dec 22: all 8 upgraded guns were the right template with the right parts, so the port follows the game's data.
  The user's Carbine was A1B2, a pair without a part of its own. User (Dec 22): the Carbine Scope appears on screen, so nothing needed fixing.
- Dec 22 (user: "the red is illuminating but the blue is dull"): the blue images' art is darker (0, 110, 170) than the red (200, 32, 32), and one gain for both kept that. In the cube's exposure pass
  (83c288e3) blue now gets + 0.6 x (blue - red) and green + 0.3 x (blue - red); greys are unchanged. cubeblue.txt = strength in % (100; 1 = as good as off). Log "[ambient] upgrade cube: row".
  User (Dec 22): "Yes, looks right".

## Line crosshairs for the second fires (Dec 22; drawings checked in a preview, not yet seen in the game)
- User: replace the leftover HUD symbols used as the specials' crosshairs with neat lines, "only the auger hunter and bulls eys and fix the carbine". rt/spec_reticle.h (read its header): the
  symbol is left out in dodraw and its line version drawn over the finished picture (spec_draw), as is the carbine launcher's ladder (the launcher picture is no longer used).
  Log "[spec] symbol H (gun N)": which symbol belongs to the Auger and the Hunter was not known yet; read it there. Other guns keep the game's symbols.
  oldspecialcross.txt = as before; spectest.txt N (1-7) = always draw drawing N.
- Dec 22, later (user: "the carbine one is upside down and lets do the swarm and sixeye"): the drawings came out upside down (glClipControl UPPER_LEFT; fixed in the vertex shader). Icons seen in the
  log: Hunter 72fb24c3 (brackets), Bullseye a69c117d, Sixeye 5d8bb2fc (split ring), bc022050 = probably the S.W.A.R.M. (gun not logged then); the S.W.A.R.M. gets the honeycomb by gun number. An icon not
  known yet is written to run\hud\ once. Not yet seen by the user.
- Dec 22, third round (user: "you used the auger for the swarm", "4 circle in a square"): bc022050 is the S.W.A.R.M.'s (four round dots 2 x 2; log gun 6), drawn as four circles with a dot in the middle (kind 8); the
  honeycomb 3b7592a4 is the Auger's. The objective marker ba92e979 is no longer pulled onto the crosshair during a special.
- Sixeye (same day, user: "didnt detonate on command again"): log: a charge placed, second fire pressed 0.18 s later, the game aimed again and placed another at the release; det_finger had taken that press as
  "charge fired" and did not note the new one, so the key did nothing. Now every release of the second fire counts as a placed charge; if a charge may already have been fired (det_sure 0) the key also stays Use. The
  key taps the button every 0.2 s for at least 0.55 s and until 1.5 s after placing; pressing the second fire stops the taps. Log "[burr]", also when the key finds no charge. User (Dec 22): "Yes, all go off".
- The Auger's special is a shield, not a shot: it needs no crosshair (user, Dec 22: "auger is fine").
- Mouse arrow after quitting to the main menu (Dec 22, user: "i have to press escape to get it to show"): confirming the quit lets the game play on for ~0.6 s, which set in_cursor_off again (hidden until START) with no
  START to follow. Now reading menu_main.gfx clears it (kernel.c, in_main_at) and it can't be set for 2 s. Log "[cursor] the main menu loads". User (Dec 22): "mouse visible".

## Choice page after Single Player (Dec 22; user: "Yes, works")
- User: Single Player should first open a page asking New Game or New Game +, each then its own page as before; no New Game + in the main menu; a message before New Game +; mission select in the normal game
  as it was before, only New Game + has every mission from the start.
- tools\menuchoice.py makes the patches (kernel.c ngpatch) and checks them against Menu_Main.gfx: main lists = Single Player, Multiplayer; the page = List_MPLevelSelect (never shown before), drawn by
  f_unlockAllCheat, opened by singlePlayer_demo, back by f_mpCheat0; New Game = mainMenu_singlePlayer; New Game + = message (List_MainMenu_TrialMode as a popup, texts UI_DIALOG_TRIAL_MODE / _BD in
  keytext.h), Yes = mainMenu_viewEULA; back from either page goes to the choice page.
- menu_patch's two Load Level changes (0x131A1, 0x1345D) are now only made with allmissions.txt: the normal mission select is the game's own (missions before the one being played; none during mission 1).
- A short test run: all patches fit, no faults up to the title screen; the pages themselves were not reached (scripted Enter does not work on the title screen; clicks do: Start = 954 750 after frame 620).

## Installer, updates, private GitHub (Dec 22)
- User: game files in one folder, an installer, an updater with UPDATE NOW in the menus only when there is an update, Cloudflare if needed, a private GitHub, a how-to.
- `Resistance game files\` (2.9 GB; shortcut on the desktop, because the desktop is in OneDrive): game, elf (the four decrypted programs), hd, ng_template, icon. Never upload.
- `make.ps1` makes resistance.exe from game\ and elf\ (stamps in elf\made_*.txt skip finished steps; ~4 min the first time, under 1 min for a change in rt\). arm2c.py only writes changed files. nids.txt replaces the emulator's list.
- `dist\install.ps1` (default C:\Games\ResistanceRecomp; hard links for the game data, private Python in python\), `update.ps1` (backup, SHA-256, puts the old version back on failure), `dist\make_dist.ps1` (packs; refuses game data),
  `dist\publish.ps1 VERSION "notes"` = pack + Cloudflare (`resistance-recomp-updates`, dist\updates) + git push + GitHub release. The key in dist\update.txt / dist\updates\secret.json is not in git: without it an installed copy cannot find updates.
- `rt\update.h`: asks latest.txt at start and hourly when update.txt is there (never in this folder). Bottom right of the menu pages (user's wish): the version number always, UPDATE NOW above it when there is a newer one
  (click or U -> update.bat -> update.ps1). "Menu page" = our own fscommand in mainMenu_transition / singlePlayer_transition (kernel.c ngpatch 0x11FAC, 0x130BE; log "[menu] page shown"), ended by loadLevel / level / startMP.
  updatetest.txt = button always shown, noupdate.txt = off. Tests use save_test: an empty one stops at "There is no saved data" (copy a save into it).
- Antivirus measures as in the Brute Force port: build.ps1 gives the program version details, an asInvoker manifest and the icon (app.rc, llvm-rc), waits up to 20 s for a file an antivirus holds; the game itself starts no hidden PowerShell.
  Defender's scan of the program: no threats. The program is not signed, so this cannot rule out a false alarm.
- Save messages ("There is no saved data") and the online agreement: the cross / circle was a separate symbol (Error.gfx, EULA.gfx Button.setLabel); kpatch empties it, keytext.h SYS_OK ... write "Enter OK" (seen; the agreement page not).
- Dec 22: the update server is online (v0.1.0 first). dist\cloudflare_login.ps1 = approval page (retried) + upload; wrangler and publish.ps1 must run in a real terminal of the user (the login is kept there).
- publish.ps1's last step (GitHub release) fails in the user's terminal: gh is signed in only for Claude's shell. Make the release there: gh release create vX dist\out\ResistanceRecomp.zip. The update itself is online and pushed before that step.
- v0.1.3 (user): "You are on the current version" above the number once the server has answered that nothing is newer (upd_cur); UPDATE NOW in its place otherwise; only the number without an answer. The installer's desktop and Start menu shortcuts were checked with a real install.
- tools\shortcuts.ps1 points the desktop and Start menu shortcuts at the installed game (run it from a real terminal). Since Dec 22 the user plays the installed copy; its saves were copied from here.
- Tested with the real files: a fresh install (translated code, shaders and image identical to this folder's), an update, and an update that does not compile (undone, save untouched). Button and version seen in pictures of test runs. An update from the real server works too (v0.1.0 -> v0.1.2, a real click, ~12 s, saves untouched). NOT yet seen: the installer's own Python download (the test used a copy of this PC's Python).

## Online play (Dec 22)
- User: "lets make online work"; the gamertag page comes when Multiplayer is clicked (not at Start), and Change Gamertag is in the multiplayer menu (the old LEADERBOARDS entry); must work on every map.
- `dist\online\worker.js` = room server on Cloudflare (`resistance-recomp-online`, deploy.ps1 from a terminal of the user): names (one per PC), room list, relay over a WebSocket. Its address and key are in online.txt (not in git; make_dist.ps1 packs it).
- `rt\online.c` answers the Vita's online functions (sign-in, online pass, Matching2 rooms, signaling, sockets, RUDP); `rt\direct.h` = hole punching over UDP with spare copies, the server as fallback; `rt\gamertag.h` = the page.
- Name in run\gamertag.txt. PSNSignIn "0" is the title screen's, "1" the Multiplayer button's: only "1" may ask for a name.
- Lessons: sceNpMatching2RegisterContextCallback has (callback, arg), no context, so the "started" event went nowhere and matchmaking stood still; GetWorldInfoList must report rooms, else the game makes one without searching;
  sceRudpRead must give ONE message per call (each kept with its length): glued together, the game reads only the first. That lost the "map is ..." message (0A: map at +7, type at +8), so the joiner had no map
  and its loading screen went to the campaign's intro (LoadingScreenTransition_Main: unknown map = singlePlayer).
- A match needed 4 (small) / 6 (large) players (RoomQuorumSmall / Large, [81F66EB0 + 0x98 + 0xC0]); the port sets both to 2.
- Test: two copies (run and run2) on one PC with timelimit.txt; testmap.txt = the map's number (6 Docks, 7 Ellis Island, 8 Sewers, 9 SRPA 5, 10 Rooftops, 11 Streets); nodirect.txt = server only; punchloss.txt = drops packets.

### Online: the campaign's HUD fixes (Dec 22, user: "all the reticle and hud fixes and touch screen removals implemented online as well")
- Most came along: HUD.gfx (crosshair, ammo, grenade, ring) is shared. HUD_MP.gfx has its own knife buttons (Human 8c31cc2f, Chimera not seen): render.c axe_place leaves out any picture of that size at the axe button's place (900,357).
- There are two HUD objects with one base (810104E8, widgets below +BBFD0 at the same offsets). in_hud_now took the campaign's always, so the grenade keys were dead online. in_mp (kernel.c hud_seen: hud_mp.gfx opened) picks the live one.
- "Switch to axe" left the hands empty online: ignored there. Seen working online in two-copy tests: quick throw, held grenade, knife, the Carbine's special with its line crosshair, zoom, fire. Not tested: other guns' specials, the wheel with two guns.
- Matchmaking: two players who searched at the same moment each made a room. worker.js /rooms?want=H tells the first to make it and the others to wait (byte 1 at the end); online.c asker looks again every 0.7 s, up to 6 times. Random waits were not enough.
- Leaving the gamertag page said "PSN Sign-in Cancelled": those texts are ours now (keytext.h UI_DIALOUGE_NOTCONNECTED*).
- Test aids (only with timelimit.txt): f8at.txt, wheelat.txt + "frame w 2" in clicks.txt, "-Name" in tagtest.txt. recomp\run2 and run3 hold junctions to real data: never rm -rf them.

## Dec 22, after v0.2.0: three sensitivities, the online pause menu
- Control Options lists Look, ADS and Scope Sensitivity, Invert X, Invert Y (tools\sensmenu.py makes the byte patches in kernel.c kpatch[]; six rows did not fit, so Look
  Acceleration, sticks only, went). ADS = the menu's flipSticks row, Scope = flipTriggers, caught in hooks.c sens_cmd, saved in sens.txt ("ads scope", -1 = as Look).
  Which one counts: sens_mode() (scope picture drawn / aiming / else). Log "[sens]". Leaving with Esc saves too (from the look step).
- The online pause menu does not stop the match, so in_playing() stayed true: mouse caught, Backspace dead. hooks.c in_mpmenu (vtable 818118A8: +10 shown, +14 hidden).
  Esc leaves the whole menu, Backspace goes back one page; both checked in a match of two copies, as were Control Options, Key Bindings and Graphics there.
- Condition variables wake the longest waiter (kernel.c cond_*; oldcond.txt = old count).
- **The loading freeze** (seen twice in ~60 test starts: at the start and while loading mission 1; the game waits for ever, all file threads sleep). Cause: an error in Sony's
  file library, f_83118828: it tries a request without its lock, takes the lock again and adds 1 to its place in the list; a "start again from the first" (place = 0) that came
  in between became 1, so a request that had just become ready was skipped and its thread slept for good. Fix: hooks.c "THE LOADING FREEZE" (HOOKs 83118442, 8311998E, 831183C6),
  log "[fios] a finished file request would have been skipped". nofiosfix.txt = without it.
- How it was found: 400 normal starts did not freeze once. fuzz.txt (random pauses around every kernel object call, main.c fz) froze every start; fuzzload.txt = only from
  the loading of a level on. Use these for any rare hang. Ruled out on the way: the request queues at 8197E62C (other threads use them only once a mission runs), stolen
  condition signals, ldrex/strex lists.

## Dec 22: installing from a VPK (user: "make the installer accept your friend's VPK files directly")
- `tools\gamefiles.py` (in the download; standard library only) looks at a .vpk / .zip / folder, or the game and the update separately, and makes `game\updated` and `elf\*.elf`.
  It only unpacks programs that are not encrypted (VPK dumps); encrypted ones (NoNpDrm folders, `original dump`) are refused on purpose: no keys go into the download.
  Each program's segments are compared by SHA-256 with version 1.02 and written with fixed offsets, so the result is byte-identical to our own elf files.
- `dist\install.ps1`: Python comes first now (it reads the VPK), then the game files: -GameFiles takes "game.vpk|update.vpk" too. The icon is made from the game's icon0.png.
- `ng_template` is no longer needed from outside: hooks.c ng_capture (called after each save) copies the game's own first save when nothing was played yet (level.dat almost empty).
  An install with a played save and no template can't get one. `hd\` (sharper HUD pictures) stays optional and is missing in a VPK install.
- Tests: scratch script mkvpk.py packed test VPKs from our files (plain SELFs, compressed and not). A real dump tool's VPK has not been tried.

### Weapon switching as on the Vita, full controller support (Dec 23; tested by script, not yet with a real controller)
- Switching (replaces the notes above on the wheel going through all guns): a tap of Switch weapon or one scroll = the game's own swap with the previous gun (none at a mission's start); held = the weapon wheel. wheelallguns.txt = the old cycle.
- Button Layout = the page right of Key Bindings (padpage.h, padbinds.txt): 22 actions. Defaults = the user's own layout, options and sensitivity (60 / 50 / 70) since Dec 23: input.c `in_pad_def`, `in_popt_def`, hooks.c `in_psens`.
- The device used last (`in_dev`; connecting a controller counts) decides the names in the game's texts (kernel.c kt_ask, HOOK 8130E534: keys by alias, texts written live) and the touch sign: E, or the button (render.c sg_*: PlayStation signs, or X A B Y).
- The right stick: the game ignores the first 41 % of the way; `look_curve` lays the whole way over 41-100 %. Measured with slider 50: turning starts right past the small dead zone. Sliders 0 / 100: about a quarter / double.
- Screens that know only touch: Start (A, Enter), the weapon wheel (`slot_finger`: either stick), Grey Tech (`cube_finger`: A opens, d-pad / stick / W A S D turn, A unlocks, LB / RB or Q / E change the weapon).
- Test aids in clicks.txt: b / c (buttons short / held), l / r (sticks). sticklog.txt, bindstest.txt, bindspage.txt, pstest.txt (PlayStation signs). Off switches: nopadtext.txt, nolookcurve.txt, nocubekeys.txt, noekey.txt.
- "Opening two" (user): the program was linked as a console program, so Windows opened a text window beside the game; now /subsystem:windows (PowerShell does not wait for it: use Start-Process -Wait).
  A second start brings the running game to the front and ends (render.c r_already; not in test runs). The first start after an update can take ~10 s (files opened 250 ms each, quicker every time: probably the antivirus).
- A paired Bluetooth controller is listed and can be opened while it is off: it counts only after its first report (pad_thread `heard`).
- Sensitivity (user: "in its own page"): Control Options shows the three sliders of the device it was opened with; by controller they are "Controller Look / ADS / Scope" (padsens.txt).
  hooks.c sens_show fills them when the page is chosen, sens_cmd takes the moves (Look's own command, setlooksensitivity, is handled in 810207F2 for every menu), kt_ask names them.
- Freeze on leaving Key Bindings (user): that page has no rows; opened by buttons, the game's List() highlighted row 0, its script stopped and the page was never registered: no "back" worked.
  Second cause: B while the page still slides in is lost, and the d-pad on an empty page locked the menu: circle is now repeated until "saveprofile" (`in_left_at`, log "[page] left"), updateFocus leaves when there are no rows.
  With the mouse nothing is highlighted, so it had always passed. kernel.c kpatch (tools\emptylist.py): highlight only if there are rows; Main, Pause SP and Pause MP. Leaving = one circle press.
- Movies are skipped by A, B or Menu too (HOOK 810E02F6). Scenes played by the level itself cannot be skipped by anything yet.
- Swap (Dec 23, later; replaces "the game's own swap" offline): after a wheel choice the game's swap gave the axe (user log: 0 -> wheel 4, taps 4 <-> 1). input.c wpn_tri: a tap = the gun held before
  (hooks.c last_gun, in_axe_req 4), the wheel opens after 0.2 s. The slot test (810A8276 with 1) always answered -1, so in practice every offline tap goes this way; online the game's swap stays.
- Controller: Switch weapon twice within 0.35 s = axe (in_axe_req 5), held = the wheel; the d-pad's up is free (a wheel button of its own there broke "up" in the menus); L3 on the wheel touches the cube. Look over / lean are gone from the controller (user: aiming peeks by itself).
- Controller sliders: 0-50 as before, 100 = 2.5 on the game's 0-1 scale. Measured, full stick: 680 degrees a second (166 at 50).
- Look Acceleration (profile +324 bit 8): its row went on Dec 22, the setting stayed on, the stick took a second to reach its speed. Cleared for the look step (hooks.c sens_look; since Dec 23 a switch on Button Layout, off by default, padbinds.txt "lookaccel"). Controller 100 = 4.0 on the
  game's scale (~1,050 degrees a second, at once); mouse 100 = 4 x the speed of 50. 50 and below as before.
- Burr charge: the second fire sets a charge off when one is out (input.c det_press), F still does on the keyboard. "Out" = the game draws its red icon (picture 7B19EAB3, render.c r_burr_at), no longer a count of presses
  (empty presses counted too). The widget +0x9C728 does not tell. Detonate / Switch to axe are off the controller page only (user), the keyboard keeps both.
- Weapon wheel: "L3 Click for Grey Tech" / "Tab Grey Tech" beside it (render.c wheel_hint), only while the wheel's cube (picture FC533C32) is drawn. nowheelhint.txt = off.
- cube_finger: a smooth drag was tried and taken out again; the user wants one side per press.
- Stick up / down at 70 % of sideways (hooks.c, the look object's +20 x step time taken back in part; vertlook.txt = percent). During sideways turns the game itself moves the pitch a little at times (+20 is 0 then).
- Button Layout has its own Hold / Toggle for Weapon ability and Sprint (in_popt, padbinds.txt "fire2mode" / "sprintmode"; sprint starts as Toggle). A short click on the controller gave only ~0.5 s of sprint: Toggle now holds
  the button until the next click, forward let go, or the game ending the sprint (log "[sprint]"); Hold = while held. Both end a running sprint with the crouch tap, as the keyboard does.
- Sprint ends the moment forward is let go (user, Dec 23), keyboard and controller, Hold and Toggle: crouch tap (input.c "lost"), and with nothing else pushed the real speed (physics body [player +1F0] +1B0, +1B4) is
  cleared for 0.15 s inside the game's step (hooks.c halt_step): 5.85 -> 0 in one step instead of a 0.33 s slide. Clearing only the copy (+6F0) let the slide come back. Not in the air. sprintslide.txt = the game's slide.
  The crouch-sprint trick is left alone (glitch). Test copies: run at most what is needed, a leftover texdump.txt looks like a 2 s freeze.
- Slow diagonals (user, Dec 23; "Closed" test): the look step puts each stick axis through its own speed curve (8118B02A; curve points at look object +88 up / down, +A8 sideways), and a full diagonal is only 0.71 on each. Its hook now
  gives the curve the whole way of the stick and shares the top speed (s2) out by direction. Sensitivity 50, sideways: full diagonal 48 -> 155 degrees a second (straight 226), a 60 % push 33 (straight 48). nodiagfix.txt = the game's.
  look_curve counts 96 % of the way as all of it. A table of the curve was tried first and was wrong (the speed also depends on the pitch and the whole stick).

## Server limits, public project (Dec 23)
- User: make the GitHub project public. Because the download carries the server's key, dist\online\worker.js now limits one internet connection: 300 requests a minute, 10 new gamertags a day (counter kept as a hash
  of day + address), 4 open rooms, 1,000 packets and 2 MB a second per player in a room (more is dropped); a connection that never says hello closes after 15 s. A match still holds 8.
- Tested: worker on this PC (8 in, the 9th refused, tags, rooms, flood), the live server (300 pass, then 429), and a match of two copies through the server only (nodirect.txt): same map, both armed, no faults.

## Black world in a match, music slider (Dec 23, v0.2.5)
- Turning the Music slider down looked like the start of a second-fire aim (same main volume, 815B2F96), so the "aim" never ended: the slider had no effect and tint_fix kept the colours of the match's fade from black.
  Now the aim starts only within 1 s of the second fire being down (in_f2_at) and ends 3 s after it at the latest; with music at 0 the slow-down starts it. Kept colours near 0 are not put in. oldaimsnd.txt = as before.
- Tested: a match with the music turned to 0 (world drawn), aiming with music on and off (no orange tint), menu sound recorded: Music 0 leaves only the background rumble, Sound 0 silences it, Dialogue's own test clicks go to 0.
  Not tested: dialogue in a mission with its slider down. Test aid: volramp.txt.

## Death screen, weapon wheel, other players' footsteps (Dec 23, after v0.2.5)
- Death screen (killscreen.gfx): with keyboard and mouse "Enter Respawn" / "Backspace Change Loadout" instead of the PlayStation buttons (kernel.c kpatch, keytext.h). Seen; Enter tried, Backspace and mouse clicks not.
- Weapon wheel: pointing at a gun with the arrow picks it. The finger must be let go together with the wheel key (input.c, kbound), else only the first choice counted. Scroll wheel: up = previous gun, down = next, also in the open wheel.
- Footsteps of other players: the game makes step sounds from markers in the own arms' running clip (SoundEvent kind 166, "Step_Walk" / "Step_Run"); the clips other players' bodies use have no markers at all, at 30 as at 60.
  hooks.c steps_frame asks for the same event at the other player (sound manager vfunc +0xD4 = 8126815A) twice per round of his clip while he moves over 2 m/s; the game then picks foley_npc_steps for the ground he is on and
  for the side (foley_chimera_steps for a Chimera), and makes it quieter with distance; over 5 m/s = "Step_Run" (volume 0.12 at 1 m, 0.08 at 7 m, 0 at 88 m). Each PC does this for itself; nothing is sent. nosteps.txt = off. Log "[steps] other player".
- Running animation of other players: 49.8 clip frames a second at 60, 47.3 at 30 (4.3 m/s both): not slowed down by 60 fps.
- The friend's shake at 60: NOT reproduced. Tried: a match at 60, an imitated 144 Hz screen (screenhz.txt; the game still makes an even 60 steps), a slow PC (slowpc.txt N = up to N us more per step; 42-50 pictures a second, steps of 16 and
  33 ms, height steady within 2 mm). Needs his resistance.log (the start-up line now names the screen's Hz). settlelog.txt = the steps written every 3.5 s.
- Test aids: foleylog.txt, nearby.txt (puts the player beside the other one at 97 s).

## The friend's shake (Dec 26): sideways, only while walking forward; NOT found
- User: his picture shook sideways while he moved forward, unlike the user's own (up and down, standing).
- Measured at 60, walking forward: body, aim and camera stay on a straight line within a few mm (no back-and-forth), in a mission, as host, as the joined player, and with fast packets 40-120 ms late and uneven
  (netlag.txt 40, test runs only). Test aids: poslog.txt, camlog.txt N (ms; "[camp]" = every place in memory that follows the player's head).
- Needs his log: F8 while it shakes writes the last 256 steps, 24 steps of every field that swings, and 8 pictures. Also his GPU, screen Hz, V-Sync, mouse or controller.
- Found on the way: a PC that misses a refresh stood 33 ms and moved 72 mm, the next picture stood 17 ms and moved 149 (stutter along the walking direction). gxm.c's even clock reaches only the picture thread; the step's
  length is read by the game's timer 81FE07A0 on the game thread. hooks.c smooth_step (in HOOK 81307E36): average gap, a miss paid back over ~12 steps, total game time kept, even pictures unchanged (16 ms).
  Now at most ~23 mm off (the physics moves in slices of 1/60 s). rawsteps.txt = off. Test aid slowpc.txt N.

## Orange tint with grenades (Dec 26, after v0.2.6)
- v0.2.5 let the aim (tint, quieter sound) start only within 1 s of the second fire (in_f2_at); a held grenade uses the same aim, so its tint came back. The frag and hedgehog keys now count too (input.c f2_note). User: "it's gone".

## Speedrun timer: auto splitter and load remover (Dec 26, after v0.2.7)
- `recomp/rt/timer.c` writes a small record at the fixed address 0x2F0000000 ("RBSTIMER", layout 1) every 4 ms; `ResistanceBurningSkies.asl` (LiveSplit) reads it, so it does not depend on the build.
- Loading = the "LoadScr" thread's state 0x818C0550 = 2 without a movie (0x818C10D8 = 3 / 4): chapter movies count (user), what loads behind them counts as movie. A checkpoint reload has no loading screen.
- Mission 0x81F36A84 (0-based), checkpoint +4, chosen from Load Level +0x10. Finished = event 8 from 0x8103B69C (hook 8111E79A). 6 campaign missions in the list [0x818612B8]
  (records' +0xAC = not in the campaign); chapter_07 is the ending movie. New game = that screen comes up from the menus for mission 1, checkpoint 0, not chosen.
- Tested with LiveSplit 1.8.37's own script engine and timer (its DLLs driven by a small test program, not its window): start, 6 splits, loads out. Test aids: timerlog.txt, endmission.txt N (a mission ends N s after loading),
  jumpmission.txt M, reloadcp.txt.
- The run ends at the last button prompt (user). Prompts belong to cutscenes: 0x811A15CC(manager 0x81F26188, name, actor) starts one; 0x81075460 gets the commands 0x9E open, 0x9F close, 0xA0 branch;
  manager +0x10190 = open, +0x10194 = answered. LV060_CS080 (Gorrell, axe) has exactly one; LV060_CS090 is the closing scene. Without that scene the end of mission 6 counts.
  Test aids: startat.txt MCC (mission M from 0, checkpoint CC), playcut.txt N (plays LV060_CSN).

## Skipped prompts answering from far away (Dec 26)
- User (speedrun, Bayonne): skipped the switch with a glitch, then the tap on the soldier played the switch's scene. A tap on the world hand is one event (kind 0xCA, id 0x7A / 0xE8) for all listeners
  (dispatcher [0x818612FC] + 4, record +8 = list of next, listener, flags). cBodyCarryScript 0x810BBB68 needs < 4 m; cWaypointScript 0x810B53FA has no distance test (the game's own code; the switch was 78 m away).
- Now a waypoint over 8 m away leaves the tap to a nearer waiting script (hooks.c, pt_*). Log: `[tap]`. oldprompts.txt = the game's way. taptest.txt with startat.txt 105 shows both (old: SABR1 then CS020, new: SABR1 only).
- Level scripts are in levels/X.sob and X_cin.sob: a link is 03 00 00 00 + 16-byte id; the id table's entry is id, name (36), offset of the script; an object's position is 0x24 before its label.

## The friend's shake: a 50 Hz screen (Dec 27) - FOUND
- His monitor was set to 50 Hz in Windows; at a higher rate it "plays better". Imitated with screenhz.txt 50 (it now swaps only every 30th picture, else this PC's own 60 Hz leaks in): walking moved 75 111 75 100 75 mm.
- (1) The game's display callback waits for the Vita's 59.94 clock (wait_vbl) while the game thread waits for the screen: steps of 16 16 16 16 33 ms. With V-Sync on a screen of 62 Hz or less (render.c r_paced, asked
  every second, log "[screen]") that wait only keeps pictures 15 ms apart. Faster screens and V-Sync off: the clock as before. gridwait.txt = off.
- (2) The physics step 0x81106F44 cuts a step into slices of 1/60 (settings 0x8196BB10 + 0x120 x world: +10 mode, +14 slice, +18 smallest rest). In play at 60 a step of 17-26 ms is now one slice (HOOK 81106E6C; log "[slices]"; oldslices.txt = off).
  Error against even movement: 28 mm -> 3 mm at 50 Hz; 60 Hz unchanged (3 mm). Jump: 0.885 m at 30, 50 and 60; lands after about 0.52 s (30), 0.55 (50), 0.62 (60).
- (3) The port never asked Windows for a fine timer: Sleep(1) could take 15.6 ms. main.c now asks for 0.5 ms (log "[timer] Sleep(1) takes"; coarsetimer.txt = off).
- Tests: clicks.txt counts in 30ths of a second; run one copy at a time when timing matters (a covered window was slowed down). Mission 1 can be walked from about 53 s. NOT tested on a real 50 Hz screen yet.

## Crash in an online match (Dec 27, v0.2.10) - cause NOT found, guarded
- User's log: 0x810C039E (copies an animation's state into the one it blends from; record +10 data, +14 number of words) copied 0x2014744 bytes. The number was most likely 0xC08051D1 = -4.00999 = the own player's height
  (his record, by the distances seen in a two-copy match), 67 ms after the first "[settle] height held at -4.010" and 32 ms after the first "[steps] other player". Not reproduced in three two-copy matches.
- Checked and not the cause: settle's writes to +328 / +878 (heights online as well; they are now only written when they hold a height near the player's).
- HOOK 810C039E: a number over 4096 is logged with the records around it ("[animguard]") and replaced by the source's. animlog.txt = every blend online. If it shows up: read the lines, find who writes a lone height there.

## The weapon wheel online (Dec 29; installed on the user's PC, not published)
- User: "the weapon wheel in multiplayer didnt work right for mouse and keyboard like in singleplayer", "no mouse". Offline the game stands still for the wheel; online it goes on, so `in_playing()` stayed true:
  the mouse stayed caught (no arrow) and `slot_mouse` never ran. Now 8103529A (the wheel opens) / 81035384 (closes) set `in_wheel_film`; input.c `in_mpwheel` = open online: the mouse is let go, the slot pointed at or
  scrolled to is touched, no shot / aim / look meanwhile, walking goes on; a controller chooses with the right stick only. oldmpwheel.txt = off. Log "[wheel]".
- Two-copy test (mpguns.txt = more guns online, test aid): a scroll in the wheel took Bullseye -> gun 4 on both PCs; the pointed slot was taken by the wheel too. The arrow itself (real mouse) can only be checked by the user.
- The user's match of Dec 27 (over 30 minutes) had no crash and no `[animguard]` line.
