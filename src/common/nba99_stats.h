/*
 * Timing statistics shared between nba99core.dll (game clock side) and
 * glide2x.dll (frames). nba99core owns the struct and exports
 * nba99core_stats(); glide2x looks it up at run time and works without it.
 *
 * Totals only ever count up. The "sec_" and "r_" blocks are the last full
 * second, published by the side that measures them; *_seq goes up by one on
 * every publish.
 *
 * Version 1 for NBA Live 99 (22 Nov 2026): NBA Live 98's version 11 struct with
 * the fields for 98-only features taken out (options menu, gamepad menu box,
 * widescreen, distance detail, judder log, pause screens). The frame pacing
 * fields stay until the release 3 check decides whether 99 needs the 98 locks.
 * Version 2 (0.3.0): simulation steps and input frames are counted in 99
 * (nba99core timing.inc); r_spf (steps shown per frame) added at the end.
 * Version 3 (0.3.0): input_qpc_lo and input_tick, when the newest input frame was made (glide2x pace log);
 * tick_event is now also set the moment an input frame is made.
 * Version 4 (0.7.0, one bump for the whole release): picture markers from nba99core (which part of a
 * frame the game is drawing: match 3D, 2D, HUD, a front end over a match), widescreen fields and the
 * picture settings glide2x tells the core about. Fields marked "glide2x clears" are set by the core's
 * thunks and cleared by glide2x at every buffer swap.
 * Version 5 (0.7.1): fs_want, fs_ready, fs_left, fs_right (menu panels sliding in from beside the 4:3 area).
 */
#ifndef NBA99_STATS_H
#define NBA99_STATS_H
#include <stdint.h>

#define NBA99_STATS_VERSION 5

typedef struct nba99_stats {
    uint32_t version;               /* NBA99_STATS_VERSION */
    uint32_t size;                  /* sizeof(nba99_stats) */
    volatile long sim_steps;        /* offset 8: game simulation steps (singleailoop calls), total */
    volatile long ticks;            /* calls of the game's first timer callback, total */
    volatile long presents;         /* frames shown, total (glide2x) */

    /* game side, last full second (nba99core) */
    volatile long sec_seq;
    float sec_len_s;                /* length of the measured window */
    float sec_ticks, sec_steps;     /* per second */
    float sec_gap_min, sec_gap_avg, sec_gap_max;   /* ms between timer callbacks */

    /* frame side, last full second (glide2x) */
    volatile long r_seq;
    float r_fps;
    float r_ft_min, r_ft_avg, r_ft_max;            /* ms between presents */
    long r_long;                    /* frames longer than 50 ms */

    /* frame pacing from NBA Live 98 (StepLock, DisplayLock, QueueSkip, PreciseClock): on since 0.3.0 */
    volatile long ticks_done;       /* game timer callbacks finished */
    void *tick_event;               /* auto-reset event, set after every finished callback and when an input frame is made */
    volatile long precise_clock;    /* 1 when the game's GetTickCount is our high-resolution clock */
    volatile long disp_lock;        /* 1 while the display lock is steering */
    float disp_hz;                  /* display refresh rate (DWM) */
    float clock_rate;               /* game clock speed, 1.0 = real time (set by nba99core_set_clock_rate) */
    float r_ph_min, r_ph_avg, r_ph_max;   /* last second: present time within the refresh interval, 0..1 */
    volatile long input_frames;     /* input frames the game has made (ctrlinterrupt samples), total */
    long r_spf[4];                  /* last second (glide2x): frames that showed 0, 1, 2, 3+ new simulation steps */
    volatile unsigned long input_qpc_lo;   /* low 32 bits of QueryPerformanceCounter when the newest input
                                              frame was made */
    volatile long input_tick;       /* 'ticks' at that callback */

    /* 0.7.0 picture markers (nba99core markers.inc, v1.1 exe only; offsets checked there) */
    volatile long markers;          /* offset 136: hook groups in (NBA99_MK_*), 0 = none: glide2x then
                                       treats every draw as the game left it (no 0.7.0 picture changes) */
    volatile long match_3d;         /* 140: 1 from the match world render until the swap (glide2x clears) */
    volatile long draw_2d;          /* 144: 1 once this frame's 3D is drawn: 2D keeps the game's filtering
                                       (glide2x clears) */
    volatile long ws_hud;           /* 148: 1 from the HUD (match) or the portraits (front end) on: the
                                       centred 4:3 layer (glide2x clears) */
    volatile long fe_over_match;    /* 152: 1 while a front end runs from inside a match (pause, between
                                       periods, end of game) */
    /* widescreen (core) */
    volatile long ws_wide;          /* 156: 1 while the current projection is the widened one */
    float ws_fov;                   /* 160: horizontal half-angle written (turns), 0 = original */
    volatile long ws_flat;          /* 164: 1 while names or edge arrows are drawn (squeezed about ws_anchor) */
    volatile long ws_anchor;        /* 168: x of the name or arrow being drawn, game 640 space pixels */
    volatile long ws_split;         /* 172: 1 while split-screen halves are widened this frame */
    /* picture settings (glide2x) */
    float ws_aspect;                /* 176: aspect matches are drawn at, 0 = widescreen off */
    volatile long ws_fe;            /* 180: 1 when the front end's 3D background is widened too */
    volatile long render_h;         /* 184: height of the 3D picture in pixels (distance detail Auto) */
    /* widescreen screens (nba99core) */
    volatile long ws_replay;        /* 188: the instant replay screen is up and laid out full width */
    volatile long ws_title;         /* 192: 1 = the title screen is up, 3 = the loading screen after a match
                                       (the same picture; glide2x crops both to fill and clears 3 once
                                       the next screen draws) */
    /* 0.7.0 RC 2: the shown picture and the menu cursor (glide2x writes, nba99core reads; client pixels) */
    volatile long pic_x, pic_y;     /* 196, 200: where the game's 640x480 picture is shown */
    volatile long pic_w, pic_h;     /* 204, 208: its size (0 = not known: the core uses the client size) */
    volatile long wpic_x, wpic_w;   /* 212, 216: the whole shown picture with its wide sides */
    volatile long cur_free;         /* 220: glide2x draws the menu cursor beyond the 4:3 area */
    volatile long cur_out;          /* 224: the pointer is beyond it: the game skips its own cursor */
    volatile long cur_addr;         /* 228: nba99core: the game's cursor block (0x665FE0: shown flag,
                                       +4/+8 position, +12 shape), 0 = not hooked */
    volatile long mouse_pre;        /* 232: nba99core maps the game window's mouse messages as they leave
                                       the queue (pop-ups read them there); glide2x then only clamps */
    /* 0.7.1: menu panels moving in from beside the 4:3 area */
    volatile long fs_want;          /* 236: glide2x: game pixels beside the 4:3 area it can show (0 = none) */
    volatile long fs_ready;         /* 240: core: this frame's strips are in fs_left / fs_right (glide2x clears) */
    volatile long fs_left;          /* 244: core: two 640x480 565 pictures (over black, then over white), what is
                                       at x -640..0 drawn at 0..640 */
    volatile long fs_right;         /* 248: core: the same for what is at x 640..1280 */
} nba99_stats;

/* nba99_stats.markers bits */
#define NBA99_MK_MATCH   1          /* match frame: world, arrows, HUD, head (0x40BFA1, 0x40C00D, 0x40C012,
                                       0x40C034, 0x40C21F) */
#define NBA99_MK_FE      2          /* front end: after renderfebg (0x4889F7), portraits (0x4BC9C0) */
#define NBA99_MK_OVER    4          /* front ends from a match (0x42EB54, 0x42F41C, 0x430056) */

/* exported by nba99core: run the game clock at 'rate' x real time from now on */
typedef void (*nba99core_set_clock_rate_fn)(double rate);

typedef nba99_stats *(*nba99core_stats_fn)(void);

#endif
