# NBA Live 99 PC: rebuild source

Plan and findings: project docs `nba99-plan-and-exe-findings.md` and `nba99-stage1-brief.md`. The method, the
build and most of the code come from ultnbalive98 0.7.19 (its `src/README.md` has the history of each part).
Reference exe: EA's v1.1 `NBAWIN.EXE`, 2,488,320 bytes, SHA-256 `3563b929...fda51287d`, PE timestamp
0x36C878D2. Every address here refers to that file; function names are the game's own (see Function names).

## Building: Main and Debug releases

`./build.sh` (mingw-w64 i686 g++ and gcc, Python 3, zip) builds both releases from the same source and the tools;
`./build.sh main`, `debug` or `tools` builds one. The version is in `VERSION`; every build is stamped with the UTC
build time, e.g. `0.1.0 Debug (20261110.1048)`. Output:
- `dist/Main/` and `dist/Debug/`: the full file set for the game folder (`NBALive99.exe`, `nba99core.dll`,
  `glide2x.dll`, `eacsnd.dll`, `SDL3.dll`, `SDL3-LICENSE.txt`, `nba99fix.ini.default`, `CRT-SHADERS-LICENSE.txt`; Debug also `3rash\voodoologa.dll` and `eacsnd_log.dll`), plus
  `dist/NBALive99Fix-<version>-<build>.zip` (for a hand install), and `dist/NBALive99Setup-<version>-<build>.exe`,
  the installer with all of those files built in (see Installer). A release never contains `nba99fix.ini` or any file not on that
  list (the build refuses), so an update cannot overwrite the user's settings.
- `dist/Tools/glide2x_log/`: the Glide call logger; `dist/Tools/eacsnd_test/sndtest.exe`: sound test for our
  `eacsnd.dll` (neither is part of a release).
- `build/` holds intermediate files only.

| | Main (players) | Debug (testing) |
|---|---|---|
| Logs (`launcher.log`, `nba99core.log`, `glide2x.log`, `timing.log`, `eacsnd.log`) | off (`Log=1` in a section turns one on) | on |
| Crash report | none (normal Windows behaviour) | log entry, `crash\nba99_<date>_<time>.txt` and `.dmp`, game closed cleanly, launcher shows where the report is |
| System report at start (versions of our files, sizes of the game's DLLs, Windows or Wine version, CPUs, RAM, GPUs, displays, nba99fix.ini settings) | no | yes |
| Diagnostics: `CrashTest`, `CrashDumpFull`, `LogFileOpens`, `ThreadDump`, `WatchAddr`, `ProfileStalls`, `ThrashLog`, `EacsndLog`, `Probe07` (0.7.0 probes: `nba99core/probe07.inc`, `glide2x/gl_probe.inc`, `tools/voodooa_strings.py`) | compiled out | available |
| Compiler | -O2, stripped | -O1 -g, frame pointers, symbols kept |

Logs go to a folder per game start, `logs\<YYYY-MM-DD_HHMMSS>_<version>_<Main|Debug>_<computer>\`;
`logs\latest.txt` names the newest (`common/nba99_build.h`, environment variable `NBA99_LOG_SESSION`).

Shared pieces: `common/nba99_build.h` (version, build name, log defaults, log folders), `common/nba99_cxx.h`,
`common/nba99_stats.h` (timing figures shared by the core and glide2x), `common/version.rc.in` (version resource
in every file), `common/nba99fix.ini.in` (one settings template; `;@debug` / `;@main` blocks per build, made by
`tools/make_ini.py`).

The launcher reads the version resource of `nba99core.dll` and `glide2x.dll` and warns (with a choice to start
anyway) if a file is missing or from another version or build.

## C++ rules (from ultnbalive98 0.7.15)

The release code is C++ compiled with mingw-w64 g++ (i686, `g++-mingw-w64-i686`, the win32 thread model), in a
restricted subset so the files stay msvcrt-only and keep the Windows 98 path open:
- `-std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics`, `-static-libgcc`. No `std::thread`, no
  iostreams, little or no STL. The built files must not need libstdc++-6.dll, libgcc_s or libwinpthread-1.dll.
- **Imports must not grow:** every file keeps the same DLL list, and no post-Windows-98 function becomes a static
  import (look newer APIs up at run time). **Exports must not change:** glide2x.dll's Glide names (stdcall
  decoration, `glide2x.def`) and nba99core.dll's names. Compare both tables against the last release after every
  change.
- Every export and every symbol the inline asm thunks use by name has C linkage. Each source file includes
  `common/nba99_cxx.h` first and puts its own code between `NBA99_C_BEGIN` and `NBA99_C_END` (`extern "C"`).
- Files: everything in a release is C++. The compiled sources are `.cpp` (`launcher/launcher.cpp`,
  `nba99core/nba99core.cpp`, `glide2x/gl_api.cpp`, `gl_d3d.cpp`, `gl_win.cpp`, `gl_stubs.cpp` (generated), and
  `thrash_log/thrash_log.cpp` in the Debug build); the files #included into them are `.inc`. Only `glide2x_log/`
  (a tool built to `dist/Tools`, never in a release) and the `test/` programs are C. thrash_log moved to C++ on
  22 Nov 2026 with its 34 exports and its imports (KERNEL32, USER32, msvcrt) unchanged.

Tables in 0.1.0: `NBALive99.exe` imports KERNEL32, USER32, VERSION, msvcrt (no ADVAPI32: the exe check uses our own
SHA-256). `nba99core.dll` imports ADVAPI32, KERNEL32, USER32, VERSION, WINMM, msvcrt and exports
`nba99core_version`, `nba99core_stats`, `nba99core_set_clock_rate`. `glide2x.dll`: 159 Glide exports, imports
unchanged from 98 0.7.19 apart from IsBadReadPtr (judder log, removed). The launcher no longer imports DeleteFileA
(restart loop, removed).

## Function names (tools/watcom_names.py)

The exe was built with Watcom's routine-name option: every function is preceded by its name and one byte with
the name's length (`... check_for_cd 0C | 53 51 52 ...`). `python3 tools/watcom_names.py NBAWIN.EXE` checks the
exe (size and SHA-256), scans the code section (AUTO) and writes to `tools/out/` (not committed):
`nba99_functions.txt` (`0x004013d0 check_for_cd`, one per line) and `nba99_name_functions.py`, a Ghidra script
(Script Manager, run on the loaded exe) that creates and names each function. 4,538 names; the spot checks
(`check_for_cd` 0x4013D0, `camera_setframerate` 0x405890, `drawshadows3rash` 0x4AE0E0) are checked before
anything is written. Two- and three-letter names are only taken after Watcom's padding or the end of the previous
function, because code bytes often look like a short name and its length: the earlier count of 4,558 included
about 20 such false names (`A4`, `Pj`, ...). The runtime library (from about 0x545800) has no names; parts of it
are named in the notes below by what they do.

## Launcher (launcher/launcher.cpp, NBALive99.exe)

Starts `NBAWIN.EXE` from its own folder, suspended, with nba99core.dll loaded by an APC before any game code (as
98). Before that it checks the exe by size and SHA-256 (our own SHA-256, no new imports):
- v1.1 (2,488,320 bytes, `3563b929...`): started.
- v1.0 from the disc (2,478,592 bytes, `bd180729...`): refused, "apply EA's v1.1 patch first".
- The known no-CD copy (`c8a63d26...`): refused. It is the v1.1 exe with one byte changed: `check_for_cd`
  starts with `ret`.
- Anything else: a warning with the choice to start anyway (the core then applies only the general fixes).

Command line (check_commandline, 0x401D00): the arguments are joined and split again, each compared without
case: `NOSOUND`, `WINDOW` (windowed mode flag), `3DFX`, `IDENTIFY` (shows the version), `LOADDUMP[:n]`, or a
driver name `xxx` (if `3rash\xxx.dll` exists it becomes the driver). More arguments can come from the environment
variable `NBALIVE`. With `3dfx` the game does not call getregistry3dsetting and keeps its built-in driver path
`3rash\voodooa.dll` (0x5FD0C4). Without it, the registry value "Thrash Driver" picks `3rash\<value>a.dll`,
falling back to `3rash\softtria.dll`. A driver name starting with `voodoo` is the Voodoo path, `soft` software,
`d3d` Direct3D (getcardtype reads "3D Card" and "Thrash Driver"). The launcher passes `3dfx` (`[launcher] Args`).
`THRASH_DRIVERNAME` cannot choose the driver: main (0x402400) deletes it from the environment at start.

The launcher waits for the game to close and logs its exit code (Debug: a crash message). NBA Live 98's restart
after a settings change was removed on 22 Nov 2026 (98 leftovers audit) and **came back in 0.6.0** for the
Enhanced Options pages: the launcher sets `NBA99_RESTART_OK=1` for the game (the core only offers a restart when
it is set, so a game started some other way is never left closed), and after the game closes it looks for
`%TEMP%\NBALive99\restart_<game process id>.req`. The file is always deleted; with exit code 0 the launcher starts
the game again (new log folder, same checks), otherwise it stops as before.

## Core (nba99core/nba99core.cpp, nba99core.dll)

- **Exe check:** PE timestamp 0x36C878D2, the strings `GLOBALTXT_INSERT_CD` (0x5D3510), `install.dat` (0x5D78DC),
  `3rash\voodooa.dll` (0x5FD0C4) and the first bytes of `check_for_cd`. Only then are code patches applied.
- **CD check:** `check_for_cd` (0x4013D0) has no result: its only caller, init_system (call at 0x40193F), ignores
  EAX and calls startthrash next. It takes the drive letter of the CD folder from install.dat (0x67C425),
  needs GetDriveTypeA = CD-ROM (else GLOBALTXT_INVALID_CDROM_DRIVE and exit) and `<CD folder>nbawin.exe` (else
  GLOBALTXT_INSERT_CD, Retry/Cancel). Its first byte becomes `ret` (it has pushed nothing yet), which is exactly
  "CD found". So the repack's `ret` was a correct fix; what was wrong with the repack is that the exe file was
  changed. No other disc check: GetDriveTypeA is called only there; GetVolumeInformationA and
  GetLogicalDriveStringsA are imported but never called from game code.
- **install.dat:** file_checkinstalldat (0x474770) needs `<exe folder>install.dat` (the install root 0x67C525 is the
  exe's own folder, from argv[0], not the registry), checked with access() (GetFileAttributesA). file_init
  (0x473EA0) then reads `install.dat` from the current folder with `fscanf("%s %s %s")`: whitespace-separated
  tokens, so unlike 98 there are no fixed columns. Each line is `HD|CD name folder`; `END` ends the list and is
  followed by the CD folder (copied to 0x67C425) and the language (GERMAN, FRENCH, SPANISH, ITALIAN, else
  English). The speech `update` folders (`updateplayspch`, `updategamespch` and the g/f/s/i language variants) and
  the text-art `updatetextart` are added by file_init itself, after the file. CD lines are read from
  `<CD folder><folder>` (file_getvpath, 0x474850).
  The core writes `%TEMP%\NBALive99\INSTALL.DAT` (the 28 retail entries as HD lines in the retail layout, then
  `END`, `.\`, `english`) and redirects the exe's CreateFileA, GetFileAttributesA and FindFirstFileA for any
  path ending in `install.dat`. The CD folder must not contain spaces (it is one token): `.\` (the game
  folder, relative) is used, which is also where UserInput_LoadConfig reads `inpdevs.ini` in one of its cases.
  A quoted install root after END, as in the repack's file, is read as the CD folder and a path with spaces
  breaks into several tokens; that only worked because the repack's exe skipped the CD check.
- **Roster sets and saves (0.5.0; saves shared in 0.6.0):** with `[rosters] Set`, the `dbdata` and `origdb` lines
  of install.dat point at `rosters\<set>\dbdata` and `origdb`. Up to 0.5.1 `saves` pointed at `rosters\<set>\saves`;
  since 0.6.0 it stays the game's own `saves`, shared by both sets (a season, playoff or roster
  save carries PLAYERS, TEAMS, CAREER, TMCAREER, SCHEDULE, TRADELOG and INJURLOG, and every other table, SCHOOLS,
  LOCATION, RTGXREF, GMRESULT, PLAYSTAT, INJURY and USERS, is byte for byte the same in both sets' origdb).
  Only `saves\DEFAULT` stays per set: it is the game's current roster (SE_SaveDatabase / SE_LoadDatabase type 3:
  written by trades_exit, playermodify_toolbarexit, CustomTeam_*, resetpopupbuttonclickfunc and rosters_exit; read
  by nbalive_loop, mainloop_initstate and SE_QuitGameMode, when a season ends). `save_redirect` serves any path in
  `saves\DEFAULT` from `rosters\<set>\saves\DEFAULT` in the core's CreateFileA, GetFileAttributesA and
  FindFirstFileA hooks and in `savemap.inc`'s CopyFileA (NBACopyFile 0x401340), MoveFileA, DeleteFileA,
  CreateDirectoryA, RemoveDirectoryA and SetFileAttributesA hooks (in front of the speech-in-memory ones). At
  start, `save_slots_merge` moves 0.5's numbered slots from both sets' `saves` into `saves` (shipped first; a
  taken number gets the lowest free one: a slot's number is only its folder name, save.dat holds the
  description, type and date). Wine check: shipped 000, 001 and patch 000, 002 became 000 to 003, and the
  start-up copy of DEFAULT came from `rosters\patch\saves\DEFAULT`.
- **Registry:** the exe calls the registry in three places: getregistry3dsetting (HKLM `SOFTWARE\EA Sports\NBA
  Live 99`, "Thrash Driver"; skipped with `3dfx`), getcardtype ("3D Card" and "Thrash Driver"; only for a d3d
  driver) and NET_setautodial (HKCU `Software\Microsoft\Windows\CurrentVersion\Internet Settings`, reads and
  writes EnableAutodial). The strings "Install Dir", "CD Drive" and "Thrash Resolution" are not in the exe at all:
  the repack's "Thrash Resolution" = 800x600 did nothing. The core hooks RegOpenKeyExA, RegQueryValueExA,
  RegSetValueExA, RegFlushKey and RegCloseKey in the exe: the game's key (any case, with or without
  WOW6432Node) is a virtual key (Install Dir, CD Drive, Language, Thrash Driver, 3D Card, 3D Device Description,
  Group, Hardware Acceleration, Triple Buffer, D3D Device); writes to it stay in memory for the session. Other
  keys are read normally; writes to them are logged and not made unless `[nba99] RegistryWrites=1`. Every open,
  read and write is logged with its caller.
- **Memory:** GlobalMemoryStatus clamped to 512 MB.
- **DirectDraw (KeepDesktopMode=1):** the exe imports DirectDrawCreate and DirectDrawEnumerateA but never calls
  them. VOODOOA.DLL and CTRLS.DLL (the front-end control library) import DirectDrawCreate. The core hooks the
  exe's LoadLibraryA; every module the game loads gets its DirectDrawCreate import (and its own LoadLibraryA)
  hooked, and the DirectDraw interface is patched as in 98 (normal cooperative level, no SetDisplayMode). Under
  Wine VOODOOA calls SetCooperativeLevel(0x11, fullscreen + exclusive), made normal; no SetDisplayMode call was
  seen.
- **LoadLibrary log:** shows which file each name found, e.g. `LoadLibrary("glide2x.dll") from voodooa.dll+0x1046:
  <game folder>\glide2x.dll`: VOODOOA loads glide2x.dll by name, so the game folder (the exe's folder) is searched
  first and ours is used.
- **Threads:** every CreateThread from the exe and every timeSetEvent callback is logged. The game's threads start
  through the runtime's thread starter (entry 0x566ED0, the real function in the argument block) and
  EACT_CreateThread / Playoff_CreateThread. 98's CPU pinning (`PinGameThreads`, `GameCPU`) and safe
  termination (`SafeTerminate`) were carried over switched off and removed in 0.3.0 (maintainer's decision, 25 Nov 2026): in every
  99 log (both test PCs, up to 7.7 hours) the game never called TerminateThread (its one call site, 0x5671C1,
  is a runtime helper), never set an affinity itself and ran on all CPUs without a freeze. TerminateThread calls
  are still logged, and the process gets all CPUs back if a compatibility setting started it on one (seen on the
  handheld test PC).
- **nbatemp:** the stale `nbatemp\` cleanup from 98 (the game uses the same folder name).
- **Timing:** `timing.inc`: the first timer callback is counted as the game clock (Wine: 120 ticks/s, callback
  0x547E50, EA's timer server as in 98: a one-shot timeSetEvent re-armed from GetTickCount), the per-second sampler
  and `timing.log`, and the machine report. PreciseClock is on by default since 0.3.0 (see Frame pacing below).
  The shared stats struct (`common/nba99_stats.h`) restarted at version 1 on 22 Nov 2026; version 2 (0.3.0) adds
  `r_spf`.
- **Simulation steps and input frames (0.3.0, counting only):** 99's match loop has the same shape as 98's.
  `normalgameloop` (0x4382C0) runs one simulation step, `singleailoop` (0x437C80), for every input frame
  (`ctrlvalsready`, then draws with `drawview`). Its first five bytes (push ebx, ecx, esi, edi, ebp) jump to a thunk
  that counts the step and does the same pushes. The input task `ctrlinterrupt` (0x40D050) counts timer ticks in
  0x5FE4D8 and samples the controllers every 2 ticks (4 online), resetting it to 0, like 98's 0x42E4A0; its
  registration at 0x40CECB and removal at 0x40CF00 (`mov eax, 0x40D050`) load our wrapper, which counts a frame when
  0x5FE4D8 is 0 after the task. Both are checked byte for byte. `timing.log` has `steps` and `inp` per second and
  the frames that showed 0/1/2/3+ new steps; the overlay is three lines again (steps per second; steps per frame)
  with bars coloured by steps (grey 0, green 1, yellow 2, red 3+).
- **File totals (0.3.0, Debug, profile.log):** once a minute a "minute" block with every file call the exe made
  (main thread and other threads, count and time, KB read and written) and the 12 files opened most often, for the
  network-drive measurements. The exe has the same file patterns as 98: EA's file library resolves names with
  GetFullPathName, GetVolumeInformation and FindFirstFile (0x590300), and the game uses `nbatemp\` and the speech
  `*DATA.VIV` / `*HDRS.VIV` banks; the 98 fixes (drive info cache, temp file buffer, speech in memory) are ported only
  if these figures show the same costs.
- **ThrashLog=1 (Debug):** the driver path at 0x5FD0C4 becomes `3rash\voodoologa.dll` (still starting with
  `voodoo`), and the virtual registry answers "Thrash Driver" = `voodoolog`.

## Front-end mouse (nba99core/mouse.inc, MouseMap=1)

The 99 front end is built from real Win32 child windows: eacthdlr_create* (CreateWindowExA, classes such as
NBABUTTON) places each control in the game window's client area in 640x480 game pixels; CTRLS.DLL draws them
(_RenderButton) and hit-tests them (_SetButtonHitFlags, from the message's lParam and wParam). EA's mouse hook,
EACT_MouseHookProc (WH_MOUSE, set in EACT_Initialize), takes the cursor in screen pixels, uses ScreenToClient, keeps
the cursor in 0..636 x 0..476 (MapWindowPoints and SetCursorPos), finds the control with WindowFromPoint and
ChildWindowFromPoint, and tracks the control under the mouse through MOUSEHOOKSTRUCT.hwnd. Button messages it lets
through to the window Windows picked. With the game window desktop-sized and the picture scaled (glide2x), the real
cursor no longer lines up with the controls: the cursor was held in the top-left 640x480 and clicks missed.

The core keeps the game in real screen pixels (as glide2x's ClientToScreen already does for the game window) and
moves points where they cross into the 640x480 world, in the exe and CTRLS.DLL: ScreenToClient, MapWindowPoints from
the screen and WindowFromPoint (picture -> game pixels); ClientToScreen and MapWindowPoints to the screen (game
pixels -> picture). The hook procedure runs through a wrapper: the game's hook sees the real point but, as the
window, the control under the matching picture point (or the control with the capture). If it lets a mouse message
through, the wrapper posts it to that control in its client pixels (wParam from the message itself: the key state
still showed the button down on WM_LBUTTONUP, so the first version never released the button) and drops the
original. Nothing changes with a 640x480 client. Debug: the first 12 hook calls and the first clicks are logged with
the mapped point and the window there; `MouseTrace=N` logs N hook calls after the first click.

Wine (1920x1080, picture 1440x1080 at 240,0): Options, Controller Setup, Starting Lineup, the pause menu, Quit Game,
and Exit Game on the main menu all work by mouse. For comparison, a 640x480 window (glide2x Windowed=1,
Width=640) needs no mapping and gives the same message sequence.

## Front-end labels (nba99core/wintext.inc, WindowTextFix=1)

On Windows 10/11 many menu labels showed garbled words ("P\xC2Q", "I") while Wine drew them correctly (second and
third Windows runs, 11 Nov 2026; not the full-resolution pause feature). The labels are NBATEXTCONTROL and
NBAMULTIBUTTON child windows (EACT_TextControlProc 0x51C250, 0x51E080). The layout code sets their text with
SetWindowTextA (Layman_SetText 0x4C5370) and the string from the CSV language tables (Language_LoadString). On
WM_SETTEXT a label without its own buffer keeps the lParam pointer (0x51D06A: mov [data+0x28], lParam) and draws
from it later. "P\xC2Q" is the bytes of 0x0051C250 (50 C2 51 00): the pointer ends up on memory that later holds
the control's own window procedure address.

The text is set from another thread than the one that owns the controls. Windows 98 and Wine pass the caller's
pointer; Windows NT copies WM_SETTEXT into a temporary buffer for the receiving thread and frees it after the
message, so the label keeps a stale pointer. The core hooks the exe's SetWindowTextA, SendMessageA and
SendNotifyMessageA: a WM_SETTEXT to a window whose procedure is in NBAWIN.EXE or CTRLS.DLL is given to that
procedure with CallWindowProcA and the game's pointer, directly on the same thread, or through a hidden
message-only helper window of the owning thread (WM_APP messages are never copied; the send still waits, like the
original). The exe's CreateWindowExA is hooked to make one helper for each thread that creates windows. Debug logs
the first 8 redirected messages and any passed on unchanged.

### Custom Team screen hang (wintext.inc, ControlLookupFix=1, 0.5.1)

The game hung on the Custom Team screen (29 Nov 2026; ThreadDump log): a deadlock in EA's code. The
main thread, in ColourSelector_RefreshSecondaryBut (0x47F1A0, from CustomTeam_Init), holds the game's drawing lock
[0x5FD1C4] (taken at 0x47F240) and calls Layman_GetControlWindow, whose EACT_GetControlWindow (0x5182F0) sends
0x606 to a control owned by the game's window thread; that thread, painting a logo in EACT_LogoControlProc, waits
for the same lock (0x51F6C1). Every procedure handling 0x606 (0x51C250, 0x51E830, 0x51F2E0) only returns the first
field of the control's data, so the hooked SendMessageA answers a 0x606 to another thread's game window by calling
its procedure with CallWindowProcA on the calling thread. Debug logs the first 4.

## Alt-Tab in the menus (nba99core/alttab.inc, AltTabFix=1)

Alt-Tab froze the game in the menus (desktop test PC, 22 Nov 2026). Focus log: on Alt-Tab Windows minimised the borderless,
top-most game window (WM_WINDOWPOSCHANGED to -32000,-32000 with a state change; no ShowWindow or system command from
the game) and sent WM_ACTIVATEAPP 0; on the way back it was restored and WM_ACTIVATEAPP 1 arrived. Thread dumps: the
window thread idle in its GetMessageA loop (0x54A93E), the main thread waiting from ferender_drawframe+0x186 for good.

ferender_drawframe (0x487780) posts 0x5FE to the game window each frame; the window thread answers in
eacthdlr_renderupdate (0x516400) by setting one of two events (0x6218A0 draw, 0x6218A4 skip) and the main thread
waits for either (WaitForMultipleObjectsEx, INFINITE). When IsIconic(game window) is true or the game is not the
active app (dword 0x6E466C = 0) it skips the post and only waits. The window's WM_ACTIVATEAPP handler (0x549D40,
registered for 0x1C at 0x54AC3C) only sets 0x6E466C to wParam; eacthdlr_activateapp (0x515DA0), which also sets the
skip event, has no reference in the exe. So losing the focus stops the front end for good.

The core hooks the exe's IsIconic and acts on the one call from ferender_drawframe (return address 0x48779B, v1.1
exe only): minimised and active, it answers FALSE so the front end keeps drawing; not the active app, it waits 15 ms,
sets the skip event itself and answers TRUE, so the front end goes straight to its wait and idles until
WM_ACTIVATEAPP 1 (0.5.1; 0.5.0 posted 0x5FE itself and answered the real IsIconic: when the flag went back to 1
between that post and the game's own check, both posted, an extra answer stayed set, the front end ran one frame
ahead of the window thread for good and the menus flickered until exit; seen once the window stopped being
top-most, when Windows sends WM_ACTIVATEAPP 0 and 1 within a millisecond on Alt-Tab). The
other callers keep the real answer: the window thread (0x54AB0B) calls SetForegroundWindow only when the window is
not minimised, which must not pull the game back in front of the player; 0x5504A5 is network code. First build
(IsIconic only) still hung after Alt-Tab back: the main thread had already stopped on 0x6E466C = 0.

**0.5.1, Alt-Tab away and Task Manager (29 Nov 2026).** Alt-Tab could not leave the game, nor Task Manager come up over it or bring up Task Manager. Two
causes: the game creates its window top-most (WS_EX_TOPMOST, seen in the window list: ex 0x00000008), and glide2x's
`SetWindowLongA(GWL_EXSTYLE, 0)` does not take a window out of the top-most band; and after every message the
window thread checks whether the game is the active app (0x54CBB0) and, if not and not minimised, calls
SetForegroundWindow on it (0x54AB21; the paint handler does the same at 0x54A520). Windows 98 mostly refused these
from a background app; on Windows 10/11 they succeed. Now glide2x places the window with HWND_NOTOPMOST
(`[glide] AlwaysOnTop=0`, default; 1 = top-most as made), and the core's SetForegroundWindow hook drops the calls from
those two places while another process's window is in the foreground (the start-up call at 0x54A8F9, made while
the launcher is in front, and calls while the game is in front go through). Debug logs the first 8 dropped.
**0.6.0:** the calls are also dropped while no window is in the foreground, as for a moment mid Alt-Tab (they went
through and, when Windows had let the game take the foreground at start, took it straight back). And Debug builds
now really have the filter: their focus logger (`diag.inc`) wraps the hook, so the hook saw the logger as its
caller and let every call through; both now use `at_refocus_drop()` with the game's own caller. Found with a Debug
stack log in glide2x (`focus_stack`: the call chain on each WM_ACTIVATE / WM_ACTIVATEAPP of the game window).

## Enhanced Options (0.6.0: nba99core/optmenu.inc, wcall.inc; [nba99] OptionsMenu)

Our settings in the game's own menus, as 98's Enhanced Options, but built the 99 way: NBA Live 99 makes every
front-end screen from a text layout (`*.lay`) through its layout manager ("Layman", 0x4C8DF0 and on) and EA's
controls in `CTRLS.DLL`, and is event driven. Our pages use the same calls, so they look and behave like the game's
Rules and Options pop-ups. v1.1 exe only; `OptionsMenu=0` turns it off. 0.7.0 adds the Visuals page (second
on the first page; with more than six rows a page uses 19-pixel rows and puts its notes between the back arrow
and the tick).

- **Button:** ENHANCED, fourth in the row under the main menu (RULES x 53, OPTIONS x 193, DETAILS x 333, ours x 473,
  all y 381). The game's `gsetup.lay` is served by name (the CreateFileA, GetFileAttributesA and FindFirstFileA
  hooks) from `%TEMP%\NBALive99\<hash of the game folder>\menu\`, made at start from the game's own file: the
  three buttons moved and one item added (IDENT `ZNBA99OPT`). Only the disc's file is changed (4933 bytes,
  SHA-256 `a9a14234...`); any other gives no button and no menu. Layman sorts a layout's items by IDENT and a
  control's id is its place in that order, so ours sorts last (id 22). `pre_init_gamesetup` creates DETAILS with
  `Layman_CreateButton` (call at 0x498EAC); that call goes through our thunk, which then creates ours.
- **Screen:** every front-end state 0 to 0x5A is in use, so ours is 0x5B: `mainloop_initstate`'s range check
  (0x4CA04B) jumps to our thunk, which runs our pages for 0x5B and passes the rest on unchanged. Our button does
  what Options does (`ferender_popupenter`, `SetFEState(0x5B)`); leaving does `ferender_popupexit`,
  `SetFEState(GetPrevFEState())`.
- **Pages:** a pop-up panel each (our own layouts `NBA99OP<n>.LAY`, written to the same folder): title, red line,
  back arrow and tick. The first page lists Display, Rosters, Controls, Sound and User Interface and shows the
  version; the others have rows of the game's label and boxed value. A click on either moves the value on, writes
  `nba99fix.ini` at once (98's writer: comments kept, a commented-out key switched on in place, written through a
  `.new` file) and redraws the text. Esc is the back arrow.

| Page | Setting (ini) | Values | Applies |
|---|---|---|---|
| Display | Display mode (`[glide] Windowed`), Resolution (`Width`, `Height`), CRT filter (`CRT`), Frame rate overlay (`Overlay`) | full screen, window; auto, then 4:3 sizes from 640 x 480 to 2880 x 2160 (in a window, none taller than the screen); off, auto, sharp, soft; on, off | restart |
| Rosters | Roster set (`[rosters] Set`) | shipped, EA v1.1 (only the sets installed; NOT INSTALLED when neither is) | restart |
| Controls | Gamepads (`[input] Gamepads`) | on, off | restart |
| | Dead zone, Stick, Rumble (`Deadzone`, `Stick`, `Rumble`) | 10 to 30% in 5s; auto, 8-way, raw; off, low, medium, high | at once |
| Sound | Audio latency, Volume (`[sound] LatencyMs`, `Volume`) | 20, 40, 60, 80 ms; 10 to 100% in 10s | restart |
| User Interface | Skip intro movies, Skip licence screen (`[nba99] SkipIntros`, `SkipLicence`) | on, off | next start |
| User Interface | Menu slides (`[glide] FrontEndSlide`, 0.7.1) | full width, 4:3 area | restart |

- **Restart:** settings marked `*` take effect when the game starts. The core keeps the values the game started
  with; leaving a page (tick or back) whose `*` settings now differ asks "Restart now to apply the changes?" on a
  page of ours (the game's own `nbapopup` cannot open over a pop-up: it draws over a picture of the screen below,
  and our page's controls showed through). Tick: the core writes the request file for the launcher (see Launcher)
  and quits as Exit Game does (`gsetup_exit(0)`); the launcher starts the game again. Cross: back to the first
  page, the changes apply at the next start. Not asked when the game was not started by our launcher.
- **Calling the game:** EA's functions use Watcom's register convention (EAX, EDX, EBX, ECX, then the stack, callee
  pops). `wcall.inc` has the bridge (`nba99_wcall`) and `WCB`, which makes a register-convention entry point for
  a C callback (the game calls our button, text and message functions that way).
- **Tested** (Wine 9.0, 29 Nov 2026): the button, every page, every value written, Esc and back, the restart
  question with tick (the launcher started the game again with the new settings) and cross, Exit Game afterwards.

## Start-up skips (0.6.0: nba99core/skip_screens.inc; [nba99] SkipIntros, SkipLicence)

Start-up runs front-end states 1 (licence screen, `license_screen` 0x4E8450, returns 2), 2 (the EA Sports and NBA
movies), 3 (the title screen, which does not wait for a key) and 4 (the main menu). NBA Live 99 has no exit
credits (View Credits is a button on the quit pop-up), so 98's SkipCredits has nothing to do here.
- `SkipLicence=1` (default): the call at 0x4CA221 goes to a thunk that answers 2 without showing the screen.
- `SkipIntros=1` (default): `mov eax, 'easports.mad'` at 0x4CA25A becomes a jump to a thunk that goes past both
  `play_movie` calls to 0x4CA272, where state 2 carries on. Only on the start-up path: the idle demo also uses
  state 2 (demo flag `[0x63E690]`, in DL there) and keeps its movies.
Both are read at start; with both on, the main menu is up about 7 s after the launcher starts (Wine).

## glide2x.dll (from 98 0.7.19)

Started from 98's code (Glide 2.60 on Direct3D 11, 159 exports, borderless 4:3 output, mouse mapping, overlay, CRT
filter, screenshots), renamed, with the 99 changes below. The wrapper is specific to NBA Live 99.

**98 leftovers audit (22 Nov 2026, project doc `nba99-98-leftovers-audit.md`).** Removed: the judder log and
presentation statistics (`gl_judder.inc`, `JudderLog`; they read 98's camera and object table), widescreen
(`Widescreen`, the 4:3-area layer, the "ws probe"; read 98's screen state byte), the gamepad menu box (`nav_draw`,
`ps_navbox`), the options menu's live CRT switch, the distance detail feed (`render_h`), `game_v11`, `CullInvert`,
the steps line and step colours in the overlay, and `glide2x_log/test/aff_test.c`. Nothing in glide2x reads game
memory now. Kept: the frame pacing locks (`StepLock`, `DisplayLock`, `QueueSkip`, with the core's `PreciseClock`),
switched on in 0.3.0 once the core counted 99's steps and input frames (see Frame pacing below).

Changes for 99:
- **NBA Live 98's full-resolution pause pictures removed (FullResPause).** The 99 front end draws its menus over a
  live 3D arena: every frame the game reads the 640x480 picture back (LFB read of the GPU-rendered buffer) and writes
  the composed menu frame (LFB write). The 98 feature kept the full-resolution frame at the read and, at the write,
  showed it wherever a 640x480 pixel came back unchanged. It cannot work for 99's opaque menus: wherever a menu pixel
  happens to equal the arena pixel under it (black boxes over dark arena, for example) the full-resolution arena shows
  through as moving polygon edges (the shimmer, seen on the handheld test PC and again at 4K on 22 Nov 2026). Its
  darkened-background test added more false matches inside dark panels, and large panels (DETAILS changes 55 to 65% of
  the picture) fell back to 640x480 anyway. The 99 wrapper shows the game's own 640x480 menu picture, scaled; the
  `FullResPause` key is gone.
- **Menu layer (glide2x/gl_menulayer.inc, `[glide] MenuFullRes=1`), 22 Nov 2026.** The 99 replacement: the arena
  stays at full resolution and only the menus come from the game's 640x480 picture. At the LFB read the full-resolution
  frame is kept and the picture handed to the game is marked: the lowest bit of R, G and B is set to a fixed pattern per
  pixel (one of 001 to 110, never all 0 or all 1), so black, white and other plain menu colours always differ from the
  arena under them. The pattern flips to its opposite on every read, so any menu colour comes back changed at least
  every other frame, even over a still arena (with a fixed pattern a few dark menu pixels matched a still, dark roof
  and showed its lights as white dots, 22 Nov 2026). At the LFB write a pixel the game changed counts as menu until
  it has come back unchanged for 30 frames in a row. More than 85% changed
  is a new picture and is shown whole. Debug logs the first 20 writes and every 600th (pixels changed, menu,
  full-resolution).
- **Keys through a keyboard hook.** Page Down (screenshot to `screenshots\NBA99_<date>_<time>.png`), Ctrl+F11
  (overlay) and Ctrl+F10 (Debug draw trace) were caught in the game window's procedure; in the 99 front end the
  focused child control gets the key messages, so they did nothing in the menus. A WH_KEYBOARD hook on the game
  window's thread now catches them for every window of that thread and keeps them from the game. glide2x.dll's
  imports gain SetWindowsHookExA, UnhookWindowsHookEx and CallNextHookEx (USER32, Windows 95 functions).
- **glide2x stays loaded until the game exits.** At quit VOODOOA calls grSstWinClose and grGlideShutdown and
  frees glide2x.dll while the game window still exists and its thread still dispatches messages. In the second
  Windows run (ThrashLog=1, 11 Nov 2026) that crashed after THRASH_restore: access violation in USER32 dispatch to
  an address in the unloaded glide2x (it was missing from the minidump's module list). `win_attach` now takes one
  extra reference on glide2x.dll (LoadLibraryA of its own file, never released; not GetModuleHandleEx with PIN,
  which is Windows XP and later), and `win_detach` puts the original window procedure back if ours is still on
  top; if another procedure was put in front of ours, ours stays in the chain and passes every message straight to
  the original.

Under VOODOOA (Wine): VOODOOA loads glide2x.dll twice (grGlideInit, grGlideShutdown, unload, then load again),
then calls grSstWinOpen with the game's window, res 7 (640x480), and draws. Every Glide name VOODOOA asks for (60,
including grSstScreenWidth/Height, grSstVRetraceOn, grBufferNumPending, grSstControl and
grTexDownloadMipMapLevelPartial) is implemented in glide2x.

## 3D and visuals (0.7.0)

Everything stays on the Glide route (EA's VOODOOA over our glide2x); nothing needed our own THRASH driver. Design
and every address: Project docs `nba99-0.7-research.md`, `nba99-0.7-widescreen.md`, `nba99-0.7-widescreen-gaps.md`
(wins where they differ) and `nba99-0.7-patchpoints.md`; record of the work: `nba99-stage7-progress.md`. Every
0.7.0 code patch is checked byte for byte against v1.1 and is an in-place 5-byte call or jmp or a 4-byte operand,
except the 6-byte entry hook at 0x40BB40 and the 6-byte loop-head patch at 0x4A253E.

- **Picture markers** (`nba99core/markers.inc`; stats version 4): glide2x only sees triangles, so thunks around
  EA's render calls say which part of a frame is drawn: `match_3d` (0x40BFA1 renderworld, 0x40C21F the
  world-only tail jump), `draw_2d` (after the world), `ws_hud` (after draw_arrows 0x40C00D; before
  overlay_updateall 0x40C012 and renderhead 0x40C034; in the front end after the renderfebg call at 0x4889F7
  that returns 0, and before ferender_updateportraits 0x4BC9C0), `fe_over_match` (around pause_overlay 0x42EB54,
  betweenperiods' domainloop 0x42F41C, dogame's go_to_frontend 0x430056). glide2x clears the per-frame ones at
  each swap. The renderworld thunk also makes a C call (`mk_frame`, registers, flags and FPU kept) for settings
  that change on the game thread.
- **Distance detail** (`nba99core/detail.inc`, `[nba99] DistanceDetail`): Full redirects the two Player Detail
  reads in draw3dplayer3rash (whole instructions 0x4AC80C and 0x4ACBEA) to a byte of ours (2) and forces the miplevel
  (0x6144F4 = 0); Auto scales the switch points 0x5DAD60/64 by the render height over 480; Original is as shipped.
  Applied in `mk_frame`; the options page changes it live.
- **Reflections key** (`detail.inc`, `[nba99] ReflectionsKey`): the Details table's entries 3 and 4 share the
  string `glassreflections_fe`; `fixed` points entry 3's key (0x615484) at `reflections_fe` before the game reads
  nba99.ini.
- **Filtering** (glide2x `get_sampler`, `build_texture`; `[glide] Filter`): the game sends one level per texture
  (grTexDownloadMipMapLevelPartial) and asks for bilinear with mipmapping; we make the mip chain ourselves,
  alpha-weighted, and cut-out textures (alpha only 0 or 255) keep their alpha-test coverage (GEQUAL 16) at every
  level. Only 3D draws (markers: not `draw_2d`, `ws_hud` or `ws_flat`) get the chosen mode and all levels;
  everything else is sampled as the game set it.
- **Anti-aliasing** (`[glide] MSAA`, `AlphaToCoverage`, `Supersampling`): multisampled colour and depth
  targets, resolved only when read (present, CRT, menu snapshot); the game's readbacks (start-up tests, replay
  player pick, menus) take sample 0 (`ps_readback_ms`); supersampling draws larger and downscales with a 4x4-tap
  box (`ps_present_ss`), off while the CRT filter is on; targets capped at 16384 pixels and 1.5 GB.
- **Widescreen** (`nba99core/widescreen.inc`; `[glide] Widescreen`, `WideCap`, `WideFrontEnd`, `WidePauseDim`,
  `WideHud`; Debug `HudProbe`):
  Hor+. The entry hook at setrenderwindow 0x40BB40 sets our horizontal multiplier, which the fmul at 0x40BBF9
  reads (its operand 0x40BBFB redirected; the vertical fmul and 0x5D40DC are untouched), to
  atan(tan(old) x r) for r = aspect / (4/3), when the angle is 45.0, the window full height and full width or a
  split-screen half, and it is a match frame or the front end (with WideFrontEnd); the replay inset, the 22
  degree portraits and front ends from a match stay as shipped. renderfebg draws with whatever projection was left,
  so the 0x4889F7 thunk calls setrenderwindow again with the saved arguments (0x63CC58..0x63CC68) when the state
  should change. glide2x draws into a window-shaped target: the wide layer (viewport the whole target) while
  `ws_wide` and not `ws_hud`, else the centred 4:3 layer; a whole-window clear clears the whole target; LFB
  reads and writes and the menu layer use the 4:3 area; frames with nothing wide get black side strips; at the
  start of a front end over a match the last match frame is kept, and drawn at the sides darkened only if that
  screen draws no wide arena (since RC 2 front ends over a match are widened like the main menu). Names, IDs and
  fatigue bars (0x4A6CC2 around drawnames; 0x4A253E, its player loop head, sets the anchor from 0x673830) and edge
  arrows (0x40B4AE, anchor EBX) are squeezed about their own x so they keep their 4:3 width. In split screen the
  HUD of each half is drawn at 4:3 size and moved with its half, and the divider (0x40BEF6, 0x40BF0E) is
  squeezed about x 320. The menus' bottom bar (game rows 435 to 479) is carried across the side strips
  (`band_check`, `band_draw`, `ps_band`) when the menu layer's mask shows the game drew it, or on a
  whole-picture frame when either outer column matches the bar last seen: from the bar's own picture
  (`gl_wsui.inc`: ART\FRONTEND\FOREGRND\MISC\1BOTTOM.FSH read from the game folder at run time, used once its
  left column matches the game's; columns 0 to 110 repeat without a join, the right side starts at the column
  that follows the bar's last column best), else stretched from the outer columns. The CRT source is as wide
  as the picture; glide2x publishes where the picture is shown (`pic_*`, `wpic_*` in the stats; the CRT
  filter's VGA preset draws it smaller), and nba99core's MouseMap uses that. Mouse messages for the game window
  are mapped as they leave its thread's queue (nba99core `WH_GETMESSAGE`, `mouse_pre`), because a pop-up's
  message loop reads them there (EACT_HandleMouse 0x517C30); glide2x then only clamps them. Menu cursor beside
  the 4:3 area: the game's mouse hook (0x5164F0) puts the cursor back in 640x480 with SetCursorPos after every
  move; while glide2x can draw the cursor (`cur_free`) nba99core keeps the real x within the shown picture.
  While the pointer is beside the 4:3 area or the game's cursor would be cut at its edge (`cur_out`), thunks on
  mouse_draw (0x486D40, calls 0x4886BD and 0x488720; with no saved background in this path, skipping is clean)
  skip the game's cursor and glide2x draws NBAMOUSE.FSH (22x23, read at run time) at the pointer.
  Instant replay screen (byte 0x61271C): setrenderwindow widens its window 62..640 x 0..419 to the right edge
  (r = (640r - 62)/578, `ws_wide` = 2, `ws_replay` in the stats); glide2x draws it on layer 2 and maps the 2D
  piecewise (`common/nba99_wsmap.h`, also in the shaders): toolbar x 0..62 at the left edge, the strip below
  y 419 with the camera group left, playback centred under the replay and the clock and tick at the right edge,
  gaps tiled from x 264..272. LFB, readback, menu layer and both mouse paths use the same map. Title: a marker
  thunk at 0x4CA2D2 (call 0x4E82D0) sets `ws_title`; at compose time glide2x crops the picture to fill
  (`ps_title`, centred on the logo) and blends the copyright line back in. The loading screen after a match is
  the same picture (simpleloadscreen 0x4C3890, calls 0x4022EE and 0x4F9FED): `ws_title` = 3, kept after the
  call while the game loads and cleared by glide2x at the next draw once shown; its LOADING caption is blended
  back too. Alpha to coverage: a sample that passes the alpha test is solid (the shader sharpens alpha around
  the test value), so textures with partial alpha are no longer see-through. Match HUD (`WideHud=edges`): each
  frame's HUD draws are grouped by touching boxes; next frame a group wholly in the left or right third moves to
  that edge, others stay centred; a piece steady 15 frames at a side keeps it when grouped with a centre banner.
- **VSync** (`[glide] VSync`, default 0): VSync 1 presents with sync and QueueSkip clears a waiting frame.
- **Options page:** Visuals in Enhanced Options (ten rows with Match HUD, closer row spacing; see below). 0.7.1:
  Menu slides on the User Interface page.
- **Debug:** `Probe07=1` adds the probes of A (`probe07.inc`, `gl_probe.inc`), a miplevel tally, marker tallies,
  and `ws probe` lines for setrenderwindow calls and decisions.

## Menu slides beside the 4:3 area (0.7.1: nba99core/feslide.inc, glide2x/gl_feside.inc; [glide] FrontEndSlide)

The front end slides panels in and out with transitions (`transition_offsets` 0x487BA0, from
`drawlist_drawentry` 0x489450, step [0x66D918] 0..79, type [0x66D91C]): entries of the moving group
(entry +0x24 & [0x66D910]) move 8 game pixels a frame sideways (types 0, 1, 5, 6, 10, 11), 6 up or down
(2, 3, 7, 8) or zoom about the centre (4, 9), from x -640 or +640 to their place. The game composes its 2D
into the locked 640x480 picture (EA's 2D library: descriptor 0x62AE9C, pointer +0x20 at 0x62AEBC and a copy
in the lock descriptor at 0x62AF2C, 1280-byte rows), so a panel showed only once inside the 4:3 area.

- **Extra passes (nba99core):** the call to `drawlist_process` at 0x48871B (ferender_flip, 3D-card branch) is
  followed, while a sideways transition runs ([0x61386C] set) and glide2x asks for strips (`fs_want`), by four
  more passes into 640x480 scratch pictures (both pointers switched, then put back): the moving group only
  (the calls to `drawlist_drawentry` at 0x489810 and 0x489863 go through a filter that skips other entries),
  x and the entry's clip x moved by +640 (what is at -640..0) and -640 (what is at 640..1280), each over black
  and over white. `fs_ready`, `fs_left`, `fs_right` in nba99_stats (version 5).
- **Strips (glide2x):** after the menu layer and the bar tile, the columns beside the 4:3 area (as many game
  pixels as the screen has there) are taken from the pictures: colour and coverage from the black and white
  pair (blended text edges keep their colour), drawn over the wide arena with alpha blending.
- Not changed: EA's clipping and every entry that is not moving, so nothing the game keeps off-screen shows.
  Tried first and dropped: a wider locked picture (most of the draw list assumes 1280-byte rows).
- 0.7.2: not drawn when Screen Transitions is off (Options; byte 0x67E4B4 0). Then `ferender_screenenter` /
  `ferender_screenexit` start the step at 0, not 79, so a transition lasts one frame at its end place, which for
  a leaving panel is x -640: the strips showed it for that frame.

## THRASH call log (thrash_log/, 3rash\voodoologa.dll, Debug)

Sits between the exe and EA's THRASH driver and forwards every call unchanged. `[nba99] ThrashLog=1` selects it; it
loads `3rash\voodooa.dll` (`[thrashlog] Real=`) and writes `thrash_log.txt` in the session's log folder:
- every call to the setup functions (about, init, is, restore, selectdisplay, setvideomode, window, clip) with
  arguments, result and the exe address that called it;
- the first 40 calls of every other function (`[thrashlog] First=`; lockwindow, unlockwindow, readrect, writerect
  200), the same way;
- a TICK line for every second with calls in it (calls per function, pageflip interval min/avg/max ms);
- call counts at exit.
The thunks (`tools/gen_thrash_thunks.py` from `thrash_exports.txt`) log the call, call the real driver with the same
stack, log the result and return to the game; the game's return address is kept on a small per-thread stack.

First Wine log: setstate, about, init, `THRASH_setvideomode(1, 2, 1)` from 0x58B148 (the THRASH library's own
mode numbers, from the call 640, 480, 16 in startthrash at 0x401731/0x401748), window 1/2/0 with lockwindow and
unlockwindow, then clearwindow, settexture, drawtri, flushwindow, sync and readrect (RunAlphaTests at 0x4BFD90).

## Sound DLL call log (eacsnd_log/, eacsnd_log.dll, Debug)

Sits between the exe and the sound DLL and passes every call on unchanged; first step of 0.2.0 (sound on SDL3).
`[nba99] EacsndLog=1` makes the core redirect the exe's `LoadLibraryA("eacsnd.dll")` (0x56AD31, exact name only) to
`eacsnd_log.dll` in the game folder; the proxy loads `eacsnd_ea.dll` (EA's DLL, copied to that name before ours
replaced it) or, without that file, `eacsnd.dll` (`[eacsndlog] Real=`), by full path on the first call, and writes
`eacsnd_log.txt` in the session's log folder:
- every call to dllversion, setfunctions, caps, start, stop and the record functions, with arguments, result, the
  exe address that called and the thread;
- the first 400 calls (`[eacsndlog] First=`) of vol, pos3d, rate, create3dbuf, removebuf, play3d, stopbuf and of the
  callbacks voice_ended, position (with the x y z it returned) and decode, the same way; every message callback;
- a TICK line for every second with calls in it: counts per function and callback, mixer frames, serve gap
  min/avg/max ms;
- call counts at exit.

EA's DLL (99, 42,496 bytes, Watcom, imports only `DSOUND!DirectSoundCreate`) has 16 stdcall exports:
`_iSNDdllversion@0` (returns 0x00100003), `_iSNDdirectsetfunctions@32`, `_iSNDdirectcaps@4` (format probe, bit
0x800 = 22050 Hz), `_iSNDdirectstart@8`, `_iSNDdirectstop@0`, `_iSNDdirectrecordstart@16` / `recordpacket@4` /
`recordstop@0` (stubs: -1, 0, 0), `_iSNDdirectserve@0`, and the 3D set `vol@8`, `pos3d@12`, `rate@8`,
`create3dbuf@28`, `removebuf@4`, `play3d@28`, `stopbuf@4`. serve works as in 98: it fills the stream from callback 1
(the game's mixer) and calls callback 5 (the game's tick) every rate/100 samples. The 3D voices (up to 16) are
DirectSound 3D buffers made from sample sources (up to 64) that the game's decoder (callback 8) writes; pos3d gets
the position from callback 7 and scales it by 1/65536; the listener is never set. Effects played through the
game's own mixer never reach the DLL (the effect log for 0.4.0 needs an exe hook for those).

## eacsnd.dll on SDL3 (eacsnd/, 0.2.0; 3D voices removed in 0.6.0)

Our replacement for EA's `eacsnd.dll`: the same 16 exports, names and ordinals (checked against EA's export table),
on an SDL3 audio stream, so DirectSound is no longer loaded. Needs `SDL3.dll` (32-bit, SDL 3.2.26, zlib licence,
`third_party/`, in both releases) next to the exe. Settings `[sound]`: `LatencyMs` (40), `DeviceFrames` (0),
`Device` (part of a device name; empty = the Windows default, followed when it changes), `Volume` (100), `Log`.
0.7.1: when SDL cannot start or no output device can be opened, the game runs silent (its sound is mixed at
the real rate and dropped, so its sound ticks and voice endings come as usual) instead of EA's sound card error.

- **Stream (as 98):** all mixing happens in `serve()`, which the game calls from its timer (0x56B174) under its sound
  lock. The queue is kept `LatencyMs` ahead with the game's mixer (callback 1), and the game's 100 Hz tick
  (callback 5) is called between mix chunks at EA's sample-accurate spacing (`rate * n / 100`, rounded down to 16
  frames, the rounding carried, counters reset after 30000). Format as the game asks: it passes the caps bits
  back to start (logged with EA's DLL on Windows 11: 0x808), so 22050 Hz stereo 16-bit (EA's order of preference
  is kept). The output is float at the game's rate with the
  device's channel count (up to 8); the game's stereo goes to front left and right; SDL converts to the device.
- **3D voices:** EA's DLL reports 0x20000 only when DirectSound has hardware 3D buffers; on Windows 11 it has
  none, so with EA's DLL the game used no 3D voices (logged: caps 0x3E0F, start 0x808, no 3D call). 0.2.0 to 0.5
  reported 0x20000 and had a 3D mixer of its own, but the first game run with it (25 Nov 2026, caps 0x23E0F)
  still started with 0x808 and made no 3D call. Investigated 25-26 Nov 2026: `snd_init` (0x467BB2) always starts
  sound in auto mode, `iSNDinit(-1, -1)`, and `iSNDverifymode` (`cmn\sinit.c`) drops the 3D bits in auto mode
  (0x56A822: `cmp ecx,-1 / jne / xor esi,esi`), so 3D never came on with any DLL or card. Turning that `xor` into
  nops (an experiment, not kept) made the game start with 0x20808, but it still created no 3D buffer: a sound is
  only made 3D when its bank header has tag 0x92 set to 2 (`iSNDplatformresolve`, `win\sdresolv.c`, 0x5B8207),
  and none of the 118 sound headers in the court, crowd, front-end, three-point, Venice Beach and
  commentary-effect banks has that tag. The shipped data has no 3D sounds, so the game's sound is stereo (with
  the game's own left/right panning). **0.6.0 removed the 3D mixer** (`mix3d.inc`, its test and `[sound]
  Mode3D`), as code the game never reaches: the 3D exports now answer as EA's DLL does with no 3D hardware (no
  0x20000 in the caps, `create3dbuf` 0, `play3d` and `removebuf` -1, `vol`, `rate`, `pos3d` 0; `stopbuf` still
  reports the voice to the game through callback 2, as EA's). The 0.2.0 mixer is in the git history if a 3D
  sound ever turns up.
- **Recording:** `recordstart` -1, `recordpacket` 0, `recordstop` 0, exactly as EA's DLL (never finished by EA).
- **Not ported from EA's DLL:** the abort callback (3) on errors; ours logs the error and returns
  the failure value instead of stopping the game.
- **Logs:** `eacsnd.log` (Debug, or `Log=1`): settings, output devices, device and format, per minute the serve
  calls, underruns and longest gap between serves. (The Debug-only `effects.log`, `LogEffects=1`, logged 3D
  sounds; with none in the game it was removed with the 3D mixer in 0.6.0.)
- **Tests:** `dist/Tools/eacsnd_test/sndtest.exe` (Windows, in the game folder): version, caps (22050 Hz, no 3D),
  start, a tone through the mixer callback on the left, right and both, the 3D calls failing as EA's DLL with no 3D
  hardware, and 100 ticks per second of sound.
- The launcher's version check now includes `eacsnd.dll` (EA's has no version resource, so a release copied
  without it is warned about).

## File speed (0.3.0: CacheDriveInfo, BufferTempFiles, SpeechInMemory)

Ported from NBA Live 98 after measuring 99 (`profile.log` minute blocks, network drive against local drive, 22 Nov
2026). EA's file library opens every file under a per-drive lock (0x590A8D) and asks for the drive's free space
inside it (0x590ADC); the streaming thread reopens the commentary banks for every line; the team load builds
`nbatemp\$nbalst*.tmp` in about 950 small writes. From a network drive that gave a 100 to 1000 ms frame every few
seconds in matches (the main thread waiting on the lock) and a 30 s team load; from a local drive no slow frames in
play. All three default to on in both builds:
- `fscache.inc` (`CacheDriveInfo`): free space kept 5 s per drive root, volume details and drive type for the session.
- `tempbuf.inc` (`BufferTempFiles`): files in `nbatemp\` opened for writing are kept in memory while open and written
  in one go on close (as 98; an overlapped or unbuffered temp open, not seen, is logged once and left alone).
- `spchmem.inc` (`SpeechInMemory`): every file in `speech\<folder>\`, its `update\` and `user\` (about 142 MB for
  the English install) is read by an idle-priority thread 3 s after start; read-only opens of a file in memory get
  an event handle and every file call on it is answered from memory (overlapped reads complete at once; 13 calls
  hooked, as 98 plus GetOverlappedResult). New for 99: read-only opens that Windows answered "not found" under
  `speech\` or of a `.dat`/`.hdr` name in the game folder (the per-player `user\`, `update\` and bare-name look-ups)
  are answered "not found" from a list; any write open, delete or move clears the list.
The counts are logged in `nba99core.log` when the game closes.

NBA Live 99 also maps some speech banks into memory (EA's file library, 0x590BA4: CreateFileMappingA with
`PAGE_READONLY | SEC_COMMIT`, then MapViewOfFile `FILE_MAP_READ` of the whole file), which 98 never did. Refusing
the mapping aborted the match load ("typeofbigfile - NO BIG FILE SET", 23 Nov 2026). The first mapping of a bank
now moves its memory copy into an unnamed page-file section (moved, not doubled) and every mapping gets a duplicate
handle of that section.

## Frame pacing (0.3.0: PreciseClock, StepLock, DisplayLock, QueueSkip)

Measured on 99 before switching on (timing.log, 22 to 25 Nov 2026, handheld test PC at 59 Hz and desktop test PC at 60 Hz): the
game clock ticks about 120 times a second but 1 to 21 ms apart (EA's timer server re-arms a one-shot timeSetEvent
from GetTickCount against a 16.16 deadline at 0x6E4010, as in 98); matches run 60 steps and 60 input frames a second;
the frames shown drift against the steps, so in some seconds every frame showed one step and in others 15 to 20 a
second showed none and as many showed two (one 25 Nov quarter: 11,683 frames with one step, 920 with none, 735 with
two or more). It showed as judder in animation and camera movement. 99's timer and match loop have the same shape
as 98's, so the 98 locks are switched on unchanged, all default 1:
- `[nba99] PreciseClock`: the exe's GetTickCount is a QueryPerformanceCounter millisecond clock, timer resolution
  1 ms; the clock speed can be steered (`nba99core_set_clock_rate`, 0.97 to 1.03).
- `[glide] StepLock`: in a match each swap waits for one more input frame than the last (at most 50 ms), so every
  frame shows exactly one step; 2 shows every other step (30 frames a second).
- `[glide] DisplayLock`: steers the game clock to the display (DWM timing) so presents fall halfway between two
  refreshes: 59.94 Hz runs the game 0.1% slower; 120 Hz shows each frame for two refreshes. Other rates (75, 100,
  144 Hz) leave the lock off: the step lock still presents an even 60 frames a second, which a variable refresh
  screen (G-Sync, FreeSync) shows as they come; a fixed-refresh screen at such a rate shows them unevenly.
  When the lock starts (match start) or the averaged phase drifts more than 0.2 from the middle, it steers 20 times
  harder (at most 1.5%) until the phase is within 0.08: about half a second instead of 1 to 2 s near a refresh.
- `[glide] QueueSkip`: with VSync=1, after 30 blocked presents one frame is not shown to empty the display queue.

## Gamepads (0.4.0: nba99core/pad_input.inc, pad_ini.inc; [input])

How 99 reads controllers (static analysis of the v1.1 exe, 26 to 28 Nov 2026): EA's input library calls WINMM
`joyGetNumDevs` once at start (0x585360), then `joyGetDevCapsA` and `joyGetPosEx` (0x5853B0, 0x585630).
`ControllerUpdater` (0x4EDC90, the game's input thread) keeps 4 device records and re-reads all four every second,
so the game has its own hot-plug. A device's name is the Windows 9x DirectInput name in the registry, else
`szPname`; its config is looked up as `<name>_<buttons>_Slot<n>` / `<name>_<buttons>` in `devcfgs.ini`, then
`inpdevs.ini`, then `DefaultNN` by button count, then a built-in numbered default. Each poll keeps X, Y and the
button bits only (no POV, no Z). Four slots: 1 and 2 pads only, 3 and 4 pad 3/4 or the keyboard sets (the game's
"8 users" are 4 per PC online).

What we do (`Gamepads=1`, default):
- The three joy* imports answer from SDL3 gamepads (SDL3.dll loaded at run time, the one eacsnd.dll uses; gamepad
  subsystem only, never quit). 4 devices from the start; a replugged pad returns to the slot its model last had.
- Names by SDL type through `szPname`: "Xbox controller", "PlayStation controller", "Switch controller",
  "Gamepad" (the registry name lookup answers "not found" while gamepads are on). 12 buttons in the XInput
  joystick order: 1 A/Cross, 2 B/Circle, 3 X/Square, 4 Y/Triangle, 5 LB/L1, 6 RB/R1, 7 Back/Select, 8 Start,
  9 L3, 10 R3, 11 LT/L2, 12 RT/R2 (triggers as buttons). D-pad and left stick on X/Y.
- `inpdevs.ini` is served (GetPrivateProfileIntA/StringA hooked): the user's own file plus our four sections with
  each family's button names and our default layout, the NBA Live 99 PlayStation layout with L1/L2 and R1/R2
  swapped (turbo RT, direct pass/switch LT, shoot/hand check B, pass/switch A, pivot/jump Y, crossover/steal X,
  direct shoot/last man back LB, fake/face up RB, play calling Back, pause Start). A section of the same name in
  the user's file wins. Written to `%TEMP%\NBALive99\inpdevs.ini` at start.
- Menus: the game turns a slot's shoot binding into Enter and its pass binding into Esc in the front end; we make
  A/Cross press the shoot binding and B/Circle the pass binding there (front-end state read, not written), so A
  accepts and B goes back whatever the layout. No menu navigation (the menus have none on the keyboard either).
- `Stick=auto` (default): the game's own Analog Mode per controller (`analogmode` in devcfgs.ini) decides: on =
  the stick as it is, and the game steers between the 8 directions by how far it is pushed
  (`tst_controller_value` 0x4EE250, `convertjoydir` 0x4343B0); off = clean 45 degree sectors. `8way` / `raw`
  force one. `Deadzone` (default 20%).
- Debug: `NBA99_TEST_PAD=<file>` attaches a virtual Xbox-type pad read from a text file; every config look-up is
  logged ("controller config: [section] in file: found / not there").

## Rumble (0.4.0: nba99core/rumble.inc; [input] Rumble, [rumble])

The PC game has no vibration; ours follows the PlayStation version's events (matched to the PC's named events by
EA's shared crowd event strings; reference only) plus three of our own. Events come from the exe's named
`event_*` functions: their call sites are pointed at small thunks that read the players and go on to EA's function
unchanged (15 sites, each changed only if it still calls EA's function). The int16 at +4 of an on-court player's
object (`[0x6417B8 + 4p]`) is the controlling user (-1 = CPU); offline user n reads slot n.

| ini key | Event (EA function) | Who feels it |
|---|---|---|
| Dunk | a dunk's basket (event_startdunk, then event_basket within 3 s) | the dunker, at the slam |
| HangOnRim | hanging on the rim (event_hangrim, empty on PC but still called every step from anewdunk) | that player, for the whole hang |
| Block, Steal | event_block, event_steal | the blocker, the stealer |
| HardContact(By), Contact(By), KnockedDown(By) | event_playerhardhit, event_playerhit, event_playerfall | the player knocked off balance or down, and the one who caused it |
| HitsFloor, Injury, JumpBall, Basket | event_playerhitsground, event_injury, event_tipoff, event_basket | that player |

Engine: 0.1 s steps with a big-motor and a buzz-motor strength each, events mix (capped), `SDL_RumbleGamepad` on
the input thread, no limit on pads; a repeat of the same event for the same player within 150 ms is dropped.
`[input] Rumble` = off, low (60%), medium (100%, default), high (150%) or a percent up to 200; `[rumble] <key>` =
percent of that event (0 = off, up to 200). Debug: every event logged; Ctrl+F9 plays the Dunk pattern on every
pad. Online games (users 4 to 7) never vibrate a pad here (0.8.0). Since 0.6.0 the call sites are hooked whenever
gamepads are on, whatever the strength (with `Rumble=off` each event returns at once), so the Enhanced Options
page can switch Rumble on, off or between strengths without a restart (`rumble_reload_strength`).

## Installer (installer/, NBALive99Setup.exe, 0.5.0 and 0.5.1)

One plain Win32 window (installer.cpp) over an engine shared with the cloud test (inst_engine.inc, inst_fs.inc).
Imports: kernel32, user32, gdi32, comdlg32, shell32, ole32 (CoTaskMemFree), comctl32 (progress bar) and msvcrt,
all present in Windows 95/98. Portable: no registry, nothing outside the chosen folder; the log is
`logs\install.log` there. Released on its own as `dist/NBALive99Setup-<version>-<build>.exe`, beside the zip of
the same files for a hand install. **Self-contained:** everything it installs is built in as RCDATA by build.sh
(built last, from the finished release folder): 101 and 102 our roster data files (src/nba99db/out), 103 the list of
our release files (one name per line), 200 + n the file on line n. So it needs nothing next to it.

- **Checks first, writes after:** the destination is empty or missing (new install) or holds `NBAWIN.EXE`
  (repair); the source has the files the game needs (k_inst_required); the patch is 6,990,336 bytes with SHA-256
  `739f383c...0a0f` and unpacks; our release files (k_inst_ours) are built in; the roster data parses.
- **Sources** (common/isoread.inc, inst_engine.inc src_*): a folder holding `NBA99\NBAWIN.EXE` (a disc in a drive,
  a mounted image) or `NBAWIN.EXE` itself (the NBA99 folder, an extracted copy); or an image file read directly:
  .iso (2,048-byte sectors), raw 2,352-byte sectors Mode 1 or Mode 2 Form 1 (.bin, CloneCD .img), raw with 96
  bytes of subchannel (2,448), or a .cue naming its .bin. The form comes from finding the primary volume
  descriptor in sector 16.
- **Unpacking** (common/inflate.inc, zipread.inc): our own deflate decoder and zip reader, every entry checked by
  CRC-32. Tested against zlib on the patch, the 2000 demo, stored, fixed-Huffman and dynamic streams, and on
  damaged archives (address sanitiser clean).
- **Layout** (inst_run): the disc's `\NBA99\` folder without SHLWAPI.DLL and WININET.DLL, EA's EACSND.DLL written
  as `eacsnd_ea.dll`; the 1998 setup's empty folders; the patch over it (NBAWIN.EXE then checked as v1.1); both
  roster sets; the file fixes (speechfix.inc, jordanbase.inc); our release files; `nba99fix.ini` from
  `nba99fix.ini.default` with `[rosters] Set` filled in.
- **Roster sets:** `rosters\shipped\origdb` = disc ORIGDB + the patch's SEASONA.DBF + nba99_jordan.dat;
  `rosters\shipped\dbdata` = disc DBDATA + nba99_jordan.dat; `rosters\patch\origdb` = disc ORIGDB + the patch's
  origdb tables + nba99_cutplayers.dat (+ nba99_jordan_allstar.dat after the exchange, 0.7.3); `rosters\patch\dbdata` = disc DBDATA with the 11 tables "reset rosters"
  copies (0x6161AC) taken from that origdb; each set's `saves`. Then the free agent exchange
  (common/freeagents.inc, reference nba99db/freeagents.py): each set's origdb (and shipped dbdata) gets the
  other set's players it lacks as free agents (team 29), copied from the user's tables as built so far, with
  new PLAYERIDs under 1000 (the game numbers its own new players from 1000, SE_GetNextPlayerID 0x4D4A60); then every free agent's ROSTERPOS is renumbered in name order (the game lists free agents by it). The game's own DBDATA and ORIGDB are as EA's patch
  leaves them (used when no set is chosen).
- **0.7.3, Jordan on the patch set's East All-Stars:** `nba99_jordan_allstar.dat` (RCDATA 104) is the PLAYERS MODIFY
  of `nba99_jordan.dat` for record 505 alone (no CAREER rows, as every All-Star duplicate). Applied to the patch
  origdb after the free agent exchange, so the ID7 `MIJORDA` on 505 does not keep Jordan (shipped 303) out of the
  patch set's free agents (the exchange skips keys the target has on any team), and only when record 505 is EA's
  Roster Player (NAME "Player", FNAME "Roster") or already ours; otherwise logged and skipped. Patch 505 then equals
  shipped 505 byte for byte. A repair rebuilds the patch origdb with it and keeps the patch dbdata.
- **Repair** (the same run over an install, including one made by the README steps of 0.1.0 to 0.4.0, or the
  installer run from inside a game folder): game files, origdb folders and our files are rebuilt; DBDATA
  and the sets' dbdata are kept if they have their tables; saves are never touched; `nba99fix.ini` keeps every
  setting and only gets `[rosters] Set`. Files are written to `<name>.new` and then renamed over the old one;
  read-only files (copied off a CD by hand) are cleared first.
- **Tests:** `installer/test/run_test.sh GAME_FOLDER` (the file fixes) and `installer/test/inst_run_test.sh
  DISC_NBA99 GAME_FOLDER PATCH_EXE` (the engine on a stand-in disc made from the user's tables and archives:
  installs from a folder, .iso, .bin/.cue and Mode 2 .img give the same files; the roster sets match the Python
  reference; repair keeps working tables, saves and settings; wrong inputs stop before anything is written).
  The test stands in for the built-in files with a folder (inst_test.cpp lists it as the file list).

### Jordan's demo files (0.5.1)

The installer's optional demo fields (`NBADEMOG.EXE`, 34,469,327 bytes, SHA-256 `e0ca86f6...62e9`;
`nbalive2001demo_english.exe`, 55,632,405 bytes, `906c4937...827f`), checked with the rest before anything is
written. `inst_jordan` (inst_engine.inc) runs after the file fixes; a failure here is logged and the install goes
on (Jordan keeps head K, face K and the base speech).

- **2000 demo** (zipread.inc, refpack.inc): `demo/Art/INGAME/PLAYERS/plrdata.viv` and
  `demo/Art/INGAME/ANIMS/uhigh3r.bin`. **headconv.inc** `hc_convert`: Jordan's demo head into 99's head model at
  both detail levels (`2MIJORDA.bin`, `3MIJORDA.bin`) and his face texture traced onto it (`0MIJORDA.fsh`, 192x96,
  our own median-cut quantiser), method in the Jordan doc section 8; reads the install's PLRDATA.VIV, HIGH3R.BIN
  and MAIN3R.BIN. **jordan2000.inc** `j2k_portrait`: `1MIJORDA.fsh`, 142x139, palette over black, zoomed 1.26
  from (11.0, 6.2) to 99's framing. All four in `art\ingame\players\update`.
- **Arena announcer** (jordanspeech.inc `js_build_arena`), always: `speech\gamespch\update\MIJORDA.HDR/.DAT`,
  three takes in EA's order (attr 2, 1, 0), MicroTalk at 56 kbit/s (third_party/utkencode), the take header of
  the user's Reggie Jordan take. Attr 1 and 0: "Michael" from Michael Stewart's take and "Jordan" from Reggie
  Jordan's, cut, shifted and level-matched (k_js_splice), 15 ms crossfade. Attr 2: with the 2001 demo
  (cabread.inc: the MSZIP cabinet at 183,741; XEARPLHR/XEARNDT banks), `mijordaa` resampled 16 to 22.05 kHz
  (Kaiser sinc) with our echo (fixed-seed band-passed noise, RT60 2.2 s, wet energy = dry +0.2 dB); without it,
  the surname alone, cut from Reggie Jordan's own excited take after "Reggie" (JS_FB_CUT_AT, chosen by ear).
  Inputs checked by size and SHA-256.
- **Skin tone (0.7.2):** headconv.inc `hc_tone_fix`, in `hc_bake` after the texture trace and before the median
  cut. From the install's `DBDATA\PLAYERS.DBF` (else `ORIGDB`) COLOR and PLAYERPKG, the 99 faces of Jordan's
  COLOR (5) are read from PLRDATA.VIV; learnt: the median R, G, B share per 8-level luminance band over the face
  area (x 32-159, y 16-95; bands with under 200 texels interpolated) and the median of the bottom 8 rows (the join
  to the neck). Each texel is scaled by the ramp colour at its Gaussian-smoothed luminance (sigma 4, radius 16,
  edges held) over its smoothed colour, then given back its own luminance; the bottom 8 rows (feathered over 6
  more) go to the edge colour. A second "Jordan's art:" log line gives the faces learnt from and the forehead,
  cheeks, sides and bottom colours before and after. Not applied to head and face K (EA's own). Same result as
  the research script, pixel for pixel (`installer/test/tonefix_test.cpp`, native and mingw).
- **Repair:** `[rosters] JordanArt` (demo2000 or base) and `JordanIntro` (demo2001, surname or none) in
  nba99fix.ini record what was built; a repair without a demo keeps the files an earlier run made from it.
  `JordanTone` (0.7.2) is 1 once the demo-built face has the skin tone fix: a repair without the demo gives a kept
  face from an earlier version the fix once (`hc_tone_face`: decode, fix, our median cut again).
- **Tests:** `installer/test/jordanspeech_test.cpp` (the arena entry: same bytes on two runs, takes decode) and
  `inst_run_test.sh ... DEMO2000_EXE DEMO2001_EXE` (heads byte-identical to the approved research heads, the
  portrait and arena entry as tested, kept by a repair without the demos, wrong demo files refused).

## Roster data (nba99db/, 0.5.0)

Python tools and our own data (public facts and fitted values only): `dbtool.py` (dump, diff, apply, info,
layout), `build_jordan99.py` and `build_cutplayers99.py` write `out/nba99_jordan.dat` and
`out/nba99_cutplayers.dat` (NBA99ADD v1, see common/rosterdb.inc), and (0.7.3) `out/nba99_jordan_allstar.dat`. `freeagents.py` (0.5.1) is the free agent
exchange between the sets, a rule with no data (`dbtool.py exchange`). `test/run_test.sh` checks the C++ applier
and the C++ exchange (common/freeagents.inc, test/fa_test.cpp) against the Python ones byte for byte. Details in nba99db/README.md.

## glide2x_log (dist/Tools/glide2x_log)

As in 98: a stand-in glide2x.dll that logs and forwards to `glide2x_real.dll`. Not needed for 0.1 (thrash_log
covers the layer above), kept for comparing with other wrappers.

## Tests (Wine 9.0, Xvfb 1920x1080, software Direct3D)

- Launcher: v1.1 accepted; v1.0 and the no-CD exe refused with their messages.
- Core: all hooks in place, install.dat generated and read (once by file_checkinstalldat, then file_init), CD check
  skipped, VOODOOA loaded, glide2x.dll found in the game folder, DirectDraw cooperative level made normal.
- First light: the game's own error screens drawn through VOODOOA and glide2x, borderless at 1920x1080 with the
  picture at 1440x1080, centred.
- thrash_log: 34 of 34 functions found and forwarded; the call pattern above.
- Full install (from the clean test install): legal screen, intro movie, main menu (Game Setup) centred 4:3,
  Options by mouse, Controller Setup, Starting Lineup, an exhibition match at 1440x1080 (12 fps under software
  rendering), pause menu (Esc), Quit Game, Exit Game: the game closed with exit code 0, `nbatemp` removed, only the
  game's own `nba99.ini` written. Sound ran into a null device (the container has none).
- After the Windows run: 98 full-resolution pause pictures off (later removed), Page Down saves screenshots in the
  intro and in the menus.
- The white bar to the right of screen titles in the Debug screenshots is the game's own title banner, half covered
  by the overlay panel.

## First Windows 11 run (0.1.0, handheld PC, Ryzen Z1 Extreme, 10 Nov 2026)

Install on a network drive. Launcher, exe check, install.dat, CD skip, virtual registry, VOODOOA with our
glide2x.dll and the desktop mode all as under Wine; exit code 0. Menus and matches at 60 fps (59 Hz desktop).
From the stall profile:
- File access on the network drive dominates the waits: database load at start (DBF/CDX reads about 4 ms each,
  about 25 s), the match loading (nbatemp\$nbalst*.tmp writes, opens each followed by GetDiskFreeSpace, about 25 s),
  and deleting nbatemp at the end. These are the costs 98's CacheDriveInfo and BufferTempFiles fixed; the brief's
  condition for bringing them into 99 is met (import-table hooks, no addresses).
- 15 fps stretches are the game's own loops: the instant replay (doreplay, replaytiming, speech_update) and the
  intro movie; 9 s of full CPU on the legal screen (license_screen waiting in any_input) and in
  netspeech_dowelcometogame (event_intro) at the start of a match.
- The game only touched the registry for NET_setautodial (read; no write that session).

## Windows 11 runs at 4K (0.1.0, desktop PC, Ryzen 7 9800X3D, RTX 5090, 3840x2160, 22 Nov 2026)

Install on a network drive, launcher renamed (the name does not matter). Builds 20261111.1218 to
20261122.0118: front-end labels correct (every WM_SETTEXT through the helper window, none passed on); the 98
full-resolution pause pictures shimmered and were removed; the menu layer gives the arena at 2880x2160 behind the
menus, no shimmer or stray pixels in the screenshots, menu area steady at 206,520 pixels a frame on Game Setup
(DETAILS); exit code 0.

Release checks (22 Nov 2026): every file in a release is C++ (thrash_log moved from C); against 98 0.7.19 built from
source, no file imports a new DLL and every new import is a Windows 98 function (glide2x's GetModuleHandleExA from the
quit fix replaced); exports unchanged (nba99core 3, glide2x 159, voodoologa 34).
