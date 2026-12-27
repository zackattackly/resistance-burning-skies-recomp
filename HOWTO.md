# How to install and play the Resistance PC port

This is Resistance: Burning Skies running as a normal Windows program, with no emulator. The download holds only the port's own code. The installer makes the game on your PC from your own game files.

## What you need

- Windows 10 or 11 (64-bit), a processor from about 2013 or later (AVX2), and a graphics card with OpenGL 4.6
- 5 GB of free space, and internet the first time
- Your own copy of the game: the US version (PCSA00008) with update 1.02, as a VPK file or the folder it was unpacked to
- That copy must be **unlocked**, which means without the Vita's copy protection. Files copied straight off a Vita are still locked, even if none are missing. The installer checks this and cannot unlock them
- The free LLVM compiler. The installer offers to install it if it is missing

## Install

1. Download `ResistanceRecomp.zip` from the [Releases page](https://github.com/zackattackly/resistance-burning-skies-recomp/releases/latest) and unpack it (right-click, **Extract All**).
2. Double-click `Install.bat`. If Windows shows a warning, that is because the port is not signed: **More info**, then **Run anyway**.
3. Press Enter to use the folder it suggests, or type another one.
4. When it asks for the game, type V to pick a VPK file, or F to pick a folder. For a folder, pick the one that has `build.psa` in it. Its name does not matter.
5. If it asks for update 1.02, pick that the same way. For a folder, pick the one that has `FrontEnd` in it.
6. If it asks to install the LLVM compiler, type Y.
7. Wait while it makes the game. This takes several minutes the first time.
8. Start **Resistance Burning Skies** from the desktop or the Windows Start menu.

Keep the game files private. They are the game itself, so don't upload or share them.

## Play

| Action | Key |
| --- | --- |
| Move / look | W A S D / mouse |
| Fire / aim | Left / right mouse button |
| Weapon ability | Middle mouse button or X |
| Reload | R |
| Use, set off a Burr charge | F |
| Swap to the previous weapon | 1 or mouse wheel |
| Weapon wheel (all weapons) | Hold 1 |
| Axe attack / axe in hand | V / 2 |
| Grenade / hedgehog | G / H |
| Jump / crouch | Space / C |
| Sprint | Shift |
| Touch prompt | E |
| Grey Tech | Tab |
| Pause | Esc |
| Key Bindings / Graphics | F1 / F2 |
| Performance numbers | F3 |
| Full screen on or off | F11 |

### Controller

Plug in an Xbox or PlayStation controller, or connect it with Bluetooth. You can switch between it and the keyboard at any time: the game's hints show the buttons of whichever you used last.

| Action | Xbox | PlayStation |
| --- | --- | --- |
| Move / look | Left / right stick | Left / right stick |
| Fire / aim | RT / LT | R2 / L2 |
| Weapon ability (press again to set off a Burr charge) | D-pad down | D-pad down |
| Reload, use, touch prompt | X | Square |
| Swap to the last gun / axe in hand | Y / Y twice quickly | Triangle / Triangle twice quickly |
| Weapon wheel | Hold Y | Hold Triangle |
| Axe attack | Right stick click | R3 |
| Grenade / hedgehog | RB / LB | R1 / L1 |
| Jump / crouch | A / B | Cross / Circle |
| Sprint | Left stick click | L3 |
| Grey Tech | View | Share |
| Pause | Menu | Options |
| Skip a movie | A, B or Menu | Cross, Circle or Options |

On the weapon wheel, point either stick at the weapon and let go of the button. Clicking the left stick (L3) there opens Grey Tech. On the Grey Tech screen, A opens the cube, the D-pad or a stick turns it, A unlocks the upgrade, and LB / RB change the weapon.

To change the buttons, open **Options > Key Bindings / Button Layout** and go one page to the right (RB / R1, or click **Controller**). At the bottom of that page you choose Hold or Toggle for the weapon ability and sprint (both start as Toggle: click once to sprint, again to stop; press once to aim an ability, then fire). Sprint always stops when you let go of forward. Look acceleration Off / On is there too: On makes a turn build up over about a second. The controller has its own Look, ADS and Scope sensitivity: open **Options > Control Options** with the controller and the sliders there are the controller's. They start at 60, 50 and 70. 50 is the game's normal speed, 100 about eight times that.

To change how fast the mouse turns, open **Options > Control Options**. Look, ADS (aiming down sights) and Scope each have their own slider. The pause menu has the same options, also in online matches.

Single Player asks which game you want:

- **New Game** opens the normal campaign. Continue is in there too.
- **New Game +** has every weapon and every mission from the start, with its own save. You still assign the Grey Tech upgrades yourself on the first run.

## Play online

1. Click **Multiplayer**. The first time, a page asks you to make a gamertag. You need one to go on, and nobody else can have the same one.
2. Pick **Matchmaking**, then a mode and a game size. You join a game that is waiting for players, or start a new one that others can join.
3. Vote for a map. The match starts when at least 2 players are there, up to 8 can play.

Everyone needs the same version of the port. To meet a friend, both pick Matchmaking at about the same time. If nobody waits in the mode and size you picked, you join any open game instead.

To change your name later, pick **Change Gamertag** in the multiplayer menu.

The game tries to connect the players' PCs directly to each other (hole punching), which gives the least delay. This means the other players' PCs can see your internet address. If a direct connection does not work, the match goes through the port's server instead.

## Speedrun timer (LiveSplit)
The game reports missions and loading to LiveSplit, so splits happen by themselves and loading is taken out of the time.
1. In LiveSplit, right-click and choose **Edit Layout**.
2. Click **+**, then **Control**, then **Scriptable Auto Splitter**.
3. Double-click the new line, click **Browse** and choose `ResistanceBurningSkies.asl` in the game's folder.
4. Right-click LiveSplit, choose **Compare Against**, then **Game Time**. Loading is only taken out of Game Time.
5. Make 6 segments: Staten Island, Bayonne, George Washington Bridge, Ellis Island, Protection Camp, Chimeran Base.

The timer starts with New Game. It stops at the last button prompt (E, or Square on a controller), when the axe goes into the neck, just before the last cutscene. Chapter movies count; only loading is removed.
In the same window you can turn on splits at checkpoints, or a start with any mission from Load Level for runs of one mission.
After a finished run, reset LiveSplit yourself before the next one.

## Update

When a newer version is out, an **UPDATE NOW** button appears at the bottom right of the menus, above the version number. If you have the newest version, it says **You are on the current version** there instead. With no internet it shows only the version number.

Click it or press U. The game closes, downloads the update, makes the new version (usually about a minute) and starts again. Your saves and settings stay. If something goes wrong, the version you had is put back.

## Fix common problems

- **It says files are missing or from another version:** the port only works with PCSA00008 and update 1.02. `eboot.bin` must be the one from the update.
- **It says the files are still locked:** the files it names still have the Vita's copy protection. Often `build.psa` is unlocked but the programs (`eboot.bin` and the three `.suprx` files) are not. Renaming, moving or zipping files does not help; you need a fully unlocked copy of your own game.
- **The game could not be made:** open `elf\make_log.txt` in the install folder. The last lines say which step stopped.
- **The update did not work:** open `update_log.txt` in the install folder, then try again later.
- **No music or voices:** the folder `recomp\run\ffmpeg` is missing. Run the installer again.
- **Something else:** the log of the last session is `recomp\run\resistance.log`.

To reinstall, run `Install.bat` again with the same folder. It asks for your game again. Your saves stay. They are in `recomp\run\save` and `recomp\run\save_ngplus`.

## How it is made

`make.ps1` runs these steps, and skips the ones whose inputs did not change:

1. `link.py` places the game's program and its libraries in memory, as the Vita would.
2. `mapcode.py` finds all the code: about 42,000 functions.
3. `arm2c.py` translates that code from the Vita's processor to C.
4. `gxps.py` and `gxp2glsl.py` translate the graphics programs (shaders) for a PC graphics card.
5. `recomp\build.ps1` compiles it together with `recomp\rt`, our own replacement for the Vita's system: picture, sound, input and files.

To change something, edit the files in `recomp\rt` and run `make.ps1` again.
