# ultnbalive99: NBA Live 99 (PC) on modern Windows

NBA Live 99 for Windows (1998) was built for Windows 95/98, DirectX 6 and 3dfx Voodoo cards, and installs
with a 16-bit setup program that no longer runs on 64-bit Windows. This project keeps the game playable on
current PCs without changing any of its files: a launcher and a set of DLLs sit next to the game and fix it
in memory as it runs.

Release 0.7.3: the game runs as shipped on Windows 10 and 11, with our own sound driver, fast loading from
network drives, smooth 60 fps matches, modern gamepads with rumble, two roster sets (the shipped rosters
with Michael Jordan, and EA's patch rosters with the players it left out), a portable installer, our
settings in the game's own menus, and in 0.7 sharper 3D (anti-aliasing, texture filtering, full player
detail) and widescreen.

- **Portable installer (0.5):** `NBALive99Setup.exe` builds the game folder from your disc (or an image of
  it) and EA's v1.1 patch. Nothing is written to the registry or outside the folder; to remove the game,
  delete the folder. No disc is needed to play: the CD check is skipped in memory, the install paths the
  game expects are supplied by our core, and the game's registry key is answered from memory.
- **Graphics:** the game's own 3dfx driver (EA's `3rash\voodooa.dll`) draws through our Glide 2 replacement
  on Direct3D 11, in borderless full screen at the desktop resolution. The 3D is drawn at full resolution,
  including the arena behind the menus. The desktop display mode is never changed.
- **Widescreen (0.7):** on a wide screen, matches show more of the court and arena at the sides at the same
  height (Hor+: nothing is stretched), and so does the 3D arena behind the menus. The menus, the
  portraits and every menu picture the game draws in 2D stay 4:3 in the centre (the menus' bottom bar runs the full
  width, built from the bar's own picture, and the menu cursor can move into the sides); the instant replay screen
  fills the width (its toolbar at the left edge, its buttons spread along the bar), the title picture and the
  loading screen after a match are cropped to fill the screen, and in a match the score box and clocks move out to
  the screen edges (Visuals, Match HUD: or keep the whole HUD centred); player names, fatigue bars
  and the arrows to off-screen players keep their shape. The pause menu and the other screens entered from a
  match show the arena wide behind them, like the main menu. In the 3-Point
  Shootout's split screen each half gets the wider view. Aspects up to 21:9 by default. Since 0.7.1 menu panels
  that slide in or out sideways do so all the way from the screen edge, not from the edge of the 4:3 centre
  (with Screen Transitions off in the game's Options, nothing is drawn beside the centre, as the menus do not move).
- **Picture quality (0.7):** 4x multisample anti-aliasing by default (2x and 8x, alpha to coverage for
  cut-out textures, and supersampling at 1.5x to 4x as options); 16x anisotropic texture filtering for the 3D
  (with Original, Point, Bilinear, Trilinear and lower anisotropic settings), while text, menus and the HUD keep
  the game's own look; every player with the best model and largest texture at any distance (Distance detail
  Full, with Auto and Original). VSync can be switched on. EA's Details screen bug where the menus'
  Reflections row was saved under the Glass Reflections setting is fixed (switchable).
- **Menus on Windows 10 and 11:** the menu labels show their proper words (Windows 10 and 11 garbled them),
  and Alt-Tab out of the game and back no longer freezes it. In 0.5.1 the game window is no longer kept above
  every other window and no longer pulls itself back in front, so Alt-Tab and Task Manager work while it runs,
  and the Custom Team screen no longer hangs now and then.
- **Sound (0.2):** our `eacsnd.dll` replaces EA's DirectSound driver and plays the game's sound through SDL3
  on any output device (stereo, 5.1 or 7.1 outputs), with no DirectSound needed.
- **Fast loading from network drives (0.3):** drive information is cached, the game's temporary roster files
  stay in memory and the commentary banks are read into memory once, so a network drive plays as smoothly as
  a local one.
- **Smooth frame pacing (0.3):** every frame of a match shows exactly one step of the game, and the game clock
  is matched to the screen, so animation and camera movement are even. Works on 60 Hz and 120 Hz screens, and
  with G-Sync or FreeSync at other rates.
- **Gamepads (0.4):** Xbox, PlayStation, Nintendo and other pads work through SDL3, up to the game's four
  controllers, and can be plugged in and out while the game runs. Each pad shows its own button names in the
  game's Configure Controller screen, and starts with the PlayStation version's layout (turbo on the right
  trigger). The D-pad, left stick and both triggers work; the game's own Analog Mode setting steers with the
  stick between the eight directions. In the menus A (Cross) accepts and B (Circle) goes back; Start skips the
  intro movies and auto replays. Your button changes are kept as usual in `devcfgs.ini`.
- **Rumble (0.4):** the pad of the player concerned vibrates on dunks, blocks, steals, contact, knock-downs,
  hanging on the rim, injuries, jump balls and baskets; never in the menus or for players the computer
  controls. Medium strength by default, with low, high and off, and a strength for each event.
- **Keys:** Page Down saves a screenshot to `screenshots\` in the game folder; Ctrl+F11 shows or hides the
  frame rate.
- **Rosters (0.5):** two roster sets: the disc's shipped 1998-99 rosters
  with Michael Jordan in place of the Roster Player, and EA's v1.1 patch rosters with 12 players the patch left
  out added as free agents. Each set also has the other set's players as free agents. See [Rosters](#rosters).
- **Enhanced Options (0.6):** an ENHANCED button on the main menu, next to DETAILS, opens our settings in
  the game's own style: display mode, resolution, CRT filter and frame rate overlay; the 0.7 picture settings;
  roster set; gamepads, dead zone, stick and rumble; sound latency and volume; and the start-up skips. Changes are saved at once.
  Settings that need a new start offer to restart the game for you. See [Settings](#settings).
- **Faster start (0.6):** the licence screen and the intro movies are skipped by default, so the main menu
  is up a few seconds after you start the game. Either can be switched back on.
- **Settings:** `nba99fix.ini` (the game keeps its own settings in `nba99.ini`).

A later release is planned to add multiplayer.

**Unofficial.** Not affiliated with or endorsed by Electronic Arts. You need your own copy of the
game. No EA code, data or art is included in this project or its downloads.

## Screenshots

![A match in widescreen](https://jayyanz.github.io/shots/nbalive99/match-widescreen.jpg)
*A match in widescreen, captured at 3840x2160.*

| | |
|---|---|
| ![A dunk with the CRT filter](https://jayyanz.github.io/shots/nbalive99/dunk-crt.jpg) | ![Controller setup with the CRT filter](https://jayyanz.github.io/shots/nbalive99/controller-setup-crt.jpg) |
| *A dunk, with the CRT filter.* | *Controller setup, with the CRT filter.* |

![Player of the game screen in widescreen](https://jayyanz.github.io/shots/nbalive99/player-of-the-game-widescreen.jpg)
*Player of the game, in widescreen at 3840x2160.*

## Requirements

- Windows 10 or 11 (also runs under Wine).
- An NBA Live 99 for Windows disc, or an image of it (.iso, .bin/.cue, .img).
- EA's public v1.1 patch for NBA Live 99, `nbalive99patch_english.exe` (6,990,336 bytes). The v1.1
  `NBAWIN.EXE` is 2,488,320 bytes, SHA-256 `3563b929b75379df3d93468d1c957b742f17b2a708098b7cfbeeac3fda51287d`.
  The launcher refuses the disc's v1.0 exe and changed (no-CD) copies, and says what to do.
- A graphics card with Direct3D 11.

## Install

1. Download the installer of a release: **`NBALive99Setup-<version>-Main.exe`** for playing, or the Debug one
   for testing and bug reports. It carries every file it installs, so it runs on its own from any folder.
2. Run it and fill in:
   - the NBA Live 99 disc or a mounted image (found by itself if it is in a drive), or an image file (.iso,
     .bin, .cue, .img), or a folder holding the game;
   - EA's v1.1 patch, `nbalive99patch_english.exe` (found by itself if it is next to the installer);
   - optional: your copies of EA's NBA Live 2000 demo (`NBADEMOG.EXE`) and NBA Live 2001 demo
     (`nbalive2001demo_english.exe`), for Michael Jordan's own head, face, portrait and arena call (see
     [Michael Jordan](#michael-jordan); found by themselves if they are next to the installer);
   - the folder to install to: a new or empty folder (for example `C:\Games\NBA Live 99`);
   - the roster set to start with (you can change it later, see [Rosters](#rosters)).
3. Press **Install**. The installer checks the disc and the patch before writing anything, then copies the
   game, applies the patch, builds both roster sets, adds Michael Jordan's files, and copies our files.
   Copying from a disc can take a few minutes; the log is in `logs\install.log` in the game folder.
4. Start the game with **`NBALive99.exe`** in that folder.

**Repair:** run the installer again (the same release or a newer one) and choose the existing game folder:
the button says Repair. The game
files and the rosters' starting tables are rebuilt; your saves, seasons, current rosters and settings are kept.
This also takes in an install made by hand with the steps of releases 0.1 to 0.4 (below): it adds the roster
sets and Jordan. Give a demo to a repair to add what it makes for Jordan; a repair without a demo keeps what
an earlier run made from it.

**Uninstall:** delete the game folder. Nothing else was written.

### Installing by hand (fallback)

The disc's `SETUP\ENGLISH\SETUP.EXE` is a 16-bit InstallShield launcher and does not run on 64-bit Windows.
It is not needed: the disc's `\NBA99\` folder is the complete game, so the install is a copy. Installed this
way the game uses its own rosters folders (no roster sets and no Jordan; running the installer on the folder
later adds them).

1. **Copy from the disc** (or the mounted image) the folder `\NBA99\` to a folder of your choice, for example
   `C:\Games\NBA Live 99`. If the disc folder also has `SHLWAPI.DLL` or `WININET.DLL`, do not copy them
   (they are 1998 Windows files the installer put in the Windows folder).
2. **Make the empty folders** the installer would have made, inside the game folder:
   `saves`, `art\ingame\players\user`, `art\frontend\foregrnd\logos\user`, `speech\gamespch\user` and
   `speech\playspch\user`.
3. **Apply EA's v1.1 patch:** open `nbalive99patch_english.exe` with 7-Zip (or run it) and extract it into
   the game folder, replacing the files there. Check that `NBAWIN.EXE` is now 2,488,320 bytes.
4. **Keep EA's sound driver:** rename the game's `EACSND.DLL` to `eacsnd_ea.dll`. Our `eacsnd.dll` takes its
   place; EA's copy is only used by the Debug build's sound log.
5. **Copy our release files** into the game folder: everything in the release zip
   `NBALive99Fix-<version>-Main.zip` (or Debug). Then start the game with `NBALive99.exe`.

## Rosters

### The two sets

| Set | What it is | Folder |
|---|---|---|
| `shipped` | The 1998-99 rosters on the disc, made before the 1998 lockout: no 1998 rookies. Michael Jordan plays for Chicago and the East All-Stars in place of EA's "Roster Player". | `rosters\shipped` |
| `patch` | EA's v1.1 rosters (February 1999, after the lockout), with the 1998 rookies, plus 12 players the patch left out (below). Since 0.7.3 Michael Jordan also plays for the East All-Stars in place of EA's "Roster Player". | `rosters\patch` |

Each set has its own `dbdata` and `origdb` folders and its own current rosters, so trades and edits in one set
never touch the other, and "reset rosters" in the game goes back to that set's own starting rosters. Saved
seasons, playoffs and rosters (Files, Load & Save) are shared by both sets **since 0.6**: a save holds its own
players and teams, so it loads the same with either set. They are in the game's `saves` folder; on the first
start of 0.6, saves made with 0.5 are moved there from `rosters\shipped\saves` and `rosters\patch\saves` (a
slot whose number is already used gets the next free number). Your
game settings (`nba99.ini`), controller settings (`devcfgs.ini`) and the `user` art and speech folders are
shared by both sets. Both sets offer the 82-game and 50-game seasons; the 50-game schedule is EA's, from the
v1.1 patch.

Choose the set in `nba99fix.ini`:

```
[rosters]
Set=shipped        ; or patch
```

### Free agents from the other set

Each set has every player of the other set it lacks, as a free agent you can sign:

- the **shipped set** gets the 1998 rookies and signings EA added in the patch, and the 12 players below;
- the **patch set** gets the players EA's patch took off its rosters (some had retired, some were unsigned
  or played elsewhere after the lockout), and Michael Jordan.

Each player keeps the details of the set he comes from: EA's ratings, bio and NBA seasons (ours for Jordan and
the 12). Brian Williams (shipped) and Bison Dele (patch) are the same man, who changed his name in 1998, so
neither is added to the other set. The art and speech folders are shared, so every player looks and sounds the
same in both sets.

The installer writes the set you picked there. With no `Set` line, or without the `rosters` folders (an
install made by hand), the game uses its own `DBDATA`, `ORIGDB` and `SAVES` folders as before. The `rosters`
folders are made by the installer from your own disc and patch files; nothing of EA's is in our downloads.

### Michael Jordan

The disc's Bulls and East All-Stars carry an unnamed "Roster Player 99", EA's stand-in because Jordan's
likeness was not licensed for the game. In the shipped set he is Michael Jordan, number 23: his height,
weight, birth date, college, draft and nickname ("His Airness"), and his 13 NBA seasons from 1984-85 to
1997-98 on his player card. These are public facts (Basketball-Reference, Stats Crew). EA's ratings for the
Roster Player are kept as they are.

His face, head and name speech are not in NBA Live 99, so they are made on your machine at install, from
the game's own files and, if you give them to the installer, your copies of EA's NBA Live 2000 and 2001 demos:

| | Without the demos | With the demo |
|---|---|---|
| Head and face | The Create Player head and face that fit him best | NBA Live 2000 demo: his own head (both detail levels), converted to NBA Live 99's head model, and his face texture traced onto it |
| Menu portrait | The game's silhouette | NBA Live 2000 demo: his portrait, framed like NBA Live 99's |
| Play-by-play | Reggie Jordan's calls (each says the surname alone) | The same |
| Arena announcer, plain calls | "Michael Jordan", joined from the same announcer's "Michael" (Michael Stewart) and "Jordan" (Reggie Jordan) | The same |
| Arena announcer, excited call | "Jordan", from Reggie Jordan's excited call | NBA Live 2001 demo: "Michael ... Jordan", with the arena echo of NBA Live 99's calls |

Since 0.7.2 the face from the 2000 demo is given the skin colours of NBA Live 99's own players of the same skin
tone (the 2000 demo's darker faces are less red than 99's, so his face looked grey beside his arms and neck). The
colours are learnt at install from your own game files. **If you installed with the 2000 demo before 0.7.2, run
the 0.7.2 installer over your game folder (a repair) to update his face;** the demo is not needed again, and your
saves and settings are kept.

The demos are checked by size and SHA-256 and read as they are (nothing is unpacked to disk). Jordan is in
the shipped set's Bulls and East All-Stars. In the patch set he is a free agent (see above) and, since 0.7.3,
he is on the East All-Stars in place of EA's Roster Player there, with the same details as in the shipped set
(EA's ratings for that record kept; the Bulls are as EA's patch has them). This is in the patch set's starting
rosters: **an install made before 0.7.3 shows it after "reset rosters" in the game with the patch set chosen,
or after a fresh install;** running the 0.7.3 installer over your folder updates the starting rosters but keeps
your current rosters and saves as they are.

### Players added to the patch set

EA made art and speech for 24 1998-99 players in the v1.1 patch but left them off its rosters: most were
waived a few days before the patch was finished. The 12 of them who played in the 1998-99 NBA season are
added to the patch set as free agents, with their real bio, draft and NBA seasons, and ratings fitted to
EA's own ratings of similar players:

Peter Aluma, Anthony Avent, LaMark Baker, Earl Boykins, William Cunningham, Mark Macon, Mikki Moore,
Jason Sasser, Jeff Sheppard, Tyson Wheeler, Shammond Williams, Korleone Young.

They use EA's own art and speech from the patch, so they look and sound as EA made them.

### The hidden EA teams

The game has five teams of EA Canada staff, hidden behind an easter egg. To unlock one, create a custom
team and give it one of these names:

| City | Team |
|---|---|
| Hitmen | Coders |
| Hitmen | Pixels |
| Hitmen | Idlers |
| Hitmen | Rebounds |
| EA | Europals |

The game then fills the team with its staff players. Two of them, Rob Krajcarski and Darrell Olthuis, had
their names spelt wrongly in EA's speech files, so the commentators only gave their numbers; a correctly
named copy of your own speech files fixes that (made at install, nothing shipped).

## Known limitations in 0.7.3

- The installer reads a disc's data track only as the first track (as on the NBA Live 99 disc); .mdf/.mds,
  .nrg and other image formats are not read (mount them, or convert them to .iso).

- Screens whose refresh rate is not a multiple of 60 Hz (75, 100, 144 Hz) without G-Sync or FreeSync show
  matches unevenly; set the desktop to 60 or 120 Hz, or turn on variable refresh.
- Auto replays run at 15 frames a second, as the game was made.
- With the licence screen switched back on (Skip licence screen off), it waits about 8 seconds unless a key
  or a pad button is pressed.
- Gamepads: the menus cannot be moved through with the pad (the game's menus are mouse driven; A and B accept
  and go back). Up to four controllers, as the game was made: pads 3 and 4 take the places of the two keyboard
  players. Movement follows the stick in the game's own steps, not fully analogue.
- Gamepads: tested on an Xbox Wireless Controller; PlayStation, Nintendo, Bluetooth and several pads at once are
  supported but not yet tested on real hardware.
- The menus themselves are the game's own 640x480 pictures, scaled, and stay 4:3 on a wide screen.
- The Details screen's Advanced page (Z-buffer and texture formats) has no effect with our graphics: EA's
  3dfx driver does not read those settings.
- With no sound playback device in Windows (for example a receiver on HDMI that is switched off), the game runs
  silent since 0.7.1 (0.7.0 stopped at EA's "Error initializing sound card" message). Turn the device on, or choose
  another default playback device, and start the game again for sound.
- A click on a menu or pop-up while it is still moving into place is ignored, as in the original game; click
  again once it has settled.
- The game mixes all its sound to stereo (the shipped game has no positioned 3D sounds); on surround
  speakers it plays from the front left and right.
- Two rare stops in the game's own code were seen in testing before the 0.5.1 fixes: a hang at the end of a
  playoff run, and one crash during a match. Both came while the game's threads could run out of step, which
  0.5.1 fixes (the Custom Team screen lock-up and the Alt-Tab timing), and neither has been seen since; we
  believe those fixes cover them. If the game does stop, the Debug release writes a crash report and a log
  (the `crash` and `logs` folders in the game folder); please attach them to an issue.

## Settings

The main settings can be changed in the game: click ENHANCED on the main menu (Game Setup), next to RULES,
OPTIONS and DETAILS. The first page lists six pages; click a page, then click a setting (its name or its
box) to step through its values. Each change is saved straight away. The tick or the back arrow (or Esc)
goes back.

| Page | Settings |
|---|---|
| Display | Display mode (full screen or window), resolution, CRT filter, frame rate overlay |
| Visuals | Anti-aliasing, alpha to coverage, supersampling, texture filtering, distance detail, the menus' Reflections row fix, VSync, widescreen, widest aspect, match HUD |
| Rosters | Roster set (shipped or EA v1.1) |
| Controls | Gamepads on or off, dead zone, stick (auto, 8-way, raw), rumble strength |
| Sound | Audio latency, volume |
| User Interface | Skip intro movies, skip licence screen, menu slides (full width or the 4:3 area) |

Settings marked `*` take effect when the game starts. When you leave a page after changing one, the game
asks "Restart now to apply the changes?": the tick closes the game and starts it again with the new
settings; the cross keeps playing, and the changes apply the next time you start. Dead zone, stick and
rumble apply at once, and so does distance detail (from the next match picture); the two skips apply at the
next start.

All settings, including those not on the pages, are in `nba99fix.ini`; each setting is described there.
Releases ship `nba99fix.ini.default`, and the launcher makes your `nba99fix.ini` from it on the first start,
so copying a newer release over the old one keeps your settings. Delete `nba99fix.ini` to go back to the
defaults. `OptionsMenu=0` in `[nba99]` removes the ENHANCED button.

## Building

The sources are in `src/`. You need mingw-w64 (i686), Python 3 and zip. On Linux or WSL:

```
cd src
./build.sh            # both releases and the tools; ./build.sh main, debug or tools for one
```

The releases are written to `src/dist/` (`dist/Main`, `dist/Debug` and a zip of each). `src/README.md`
has the technical notes for every part.

## What we ship

We do not ship EA assets or EA intellectual property: no game files, art, audio, video, text or database
records, and nothing made from them. Anything that needs the game's own material is generated on the
user's machine from their own files. See [CONTRIBUTING.md](CONTRIBUTING.md) for the full rule.

## Third-party components

| Component | Licence | Licence file |
|---|---|---|
| DOSBox Staging CRT shaders crt-hyllian and vga-1080p, ported to HLSL (in `glide2x.dll`) | MIT | `src/third_party/CRT-SHADERS-LICENSE.txt` |
| SDL 3.2.26 (`SDL3.dll`, used by `eacsnd.dll` for sound and `nba99core.dll` for gamepads and rumble) | zlib | `src/third_party/SDL3-LICENSE.txt` |
| utkencode and utkdecode by Andrew D'Addesio (MicroTalk encoder and decoder, in `NBALive99Setup.exe`, for Jordan's arena call) | Public domain (Unlicense) | `src/third_party/utkencode/UNLICENSE` |

## Licence

CC0 1.0 Universal (public domain dedication). See LICENSE.
