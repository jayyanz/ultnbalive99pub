/*
 * eacsnd.dll for NBA Live 99: the game's sound driver, on SDL3 (release 0.2.0; 3D voices
 * removed in 0.6.0).
 *
 * Replaces EA's eacsnd.dll (42,496 bytes, Watcom, 1998), the game's only user of
 * DirectSound. The exe loads it with LoadLibraryA("eacsnd.dll") (0x56AD31), checks the
 * version and calls 16 stdcall exports. Found by disassembling EA's DLL and the exe
 * (src/README.md "eacsnd.dll on SDL3"):
 *
 *  _iSNDdllversion@0                -> 0x00100003 (the exe refuses anything else)
 *  _iSNDdirectsetfunctions@32       8 callbacks into the game, all stdcall except 3, 4, 6:
 *      1 mixer(dst, frames)         mixes the game's own sounds into the stream
 *      2 voice_ended(voice)         a 3D voice has stopped (EA's stopbuf calls it; ours too)
 *      3 abort(fmt, ...)            cdecl: the game's abort message (EA calls it on errors)
 *      4, 6 message(fmt, ...)       cdecl: debug text
 *      5 tick()                     the game's 100 Hz sound tick (music and speech)
 *      7 position, 8 decode         for 3D voices (not used: see below)
 *  _iSNDdirectcaps@4 (hwnd)         -> format bits: 1 mono8, 2 stereo8, 4 mono16,
 *      8 stereo16; 0x200 11025, 0x400 16000, 0x800 22050, 0x1000 32000, 0x2000 44100 Hz;
 *      0x20000 3D voices (not reported by ours)
 *  _iSNDdirectstart@8 (flags, hwnd) opens the stream: 22050, 16000, 32000, 44100,
 *      11025 Hz and stereo16, stereo8, mono16, mono8 in that order of preference
 *      (the game passes back the caps bits: 22050 Hz stereo 16-bit)
 *  _iSNDdirectstop@0
 *  _iSNDdirectserve@0               called by the game's timer (0x56B174) under its sound
 *      lock: tops up the stream, calling the tick every 1/100 s of sound at the same
 *      sample-accurate spacing as EA's DLL
 *  _iSNDdirectrecordstart@16, recordpacket@4, recordstop@0: stubs, as in EA's DLL
 *      (-1, 0, 0): voice recording for multiplayer was never finished
 *  3D voices: create3dbuf, removebuf, play3d, vol, rate, pos3d, stopbuf. Answered as EA's
 *      DLL answers on a PC without hardware 3D buffers (every PC with Windows 11): no 3D bit
 *      in the caps, create3dbuf -> 0 (failed), play3d and removebuf -> -1. NBA Live 99 never
 *      uses them anyway: it starts in auto mode, where iSNDverifymode drops the 3D bit, and
 *      no sound in the shipped banks is marked 3D (src/README.md). Our 3D mixer of 0.2.0 to
 *      0.5 (and its [sound] Mode3D setting) was removed in 0.6.0 for that reason.
 *
 * All mixing happens inside serve(), on the game's thread and under its lock, as with
 * EA's DLL: the game's mixer and tick are never called from another thread. The game's
 * stereo mix goes to the front left and right speakers. SDL plays the result.
 *
 * Settings in nba99fix.ini [sound]: LatencyMs, DeviceFrames, Device, Volume, Log.
 * Log: logs\<session>\eacsnd.log.
 */
#define WIN32_LEAN_AND_MEAN
#include "nba99_cxx.h"   /* C++ build settings, first */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include "nba99_build.h"

NBA99_C_BEGIN
#define MAXCH 8     /* output channels: the device's, up to 7.1 */

/* ---- the few SDL3 declarations we need (SDL3.dll is loaded at run time) ---- */
typedef uint32_t SDL_AudioDeviceID;
typedef int SDL_AudioFormat;
typedef struct { SDL_AudioFormat format; int channels; int freq; } SDL_AudioSpec;
typedef struct SDL_AudioStream SDL_AudioStream;
#define SDL_INIT_AUDIO 0x00000010u
#define SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ((SDL_AudioDeviceID)0xFFFFFFFFu)
#define SDL_AUDIO_F32LE 0x8120

typedef bool (__cdecl *pSDL_Init)(uint32_t);
typedef bool (__cdecl *pSDL_SetHint)(const char *, const char *);
typedef const char *(__cdecl *pSDL_GetError)(void);
typedef const char *(__cdecl *pSDL_GetCurrentAudioDriver)(void);
typedef SDL_AudioStream *(__cdecl *pSDL_OpenAudioDeviceStream)(SDL_AudioDeviceID, const SDL_AudioSpec *, void *, void *);
typedef bool (__cdecl *pSDL_ResumeAudioStreamDevice)(SDL_AudioStream *);
typedef bool (__cdecl *pSDL_PutAudioStreamData)(SDL_AudioStream *, const void *, int);
typedef int (__cdecl *pSDL_GetAudioStreamQueued)(SDL_AudioStream *);
typedef void (__cdecl *pSDL_DestroyAudioStream)(SDL_AudioStream *);
typedef SDL_AudioDeviceID (__cdecl *pSDL_GetAudioStreamDevice)(SDL_AudioStream *);
typedef bool (__cdecl *pSDL_GetAudioDeviceFormat)(SDL_AudioDeviceID, SDL_AudioSpec *, int *);
typedef SDL_AudioDeviceID *(__cdecl *pSDL_GetAudioPlaybackDevices)(int *);
typedef const char *(__cdecl *pSDL_GetAudioDeviceName)(SDL_AudioDeviceID);
typedef void (__cdecl *pSDL_free)(void *);

static struct {
    HMODULE dll;
    pSDL_Init Init;
    pSDL_SetHint SetHint;
    pSDL_GetError GetError;
    pSDL_GetCurrentAudioDriver GetCurrentAudioDriver;
    pSDL_OpenAudioDeviceStream OpenAudioDeviceStream;
    pSDL_ResumeAudioStreamDevice ResumeAudioStreamDevice;
    pSDL_PutAudioStreamData PutAudioStreamData;
    pSDL_GetAudioStreamQueued GetAudioStreamQueued;
    pSDL_DestroyAudioStream DestroyAudioStream;
    pSDL_GetAudioStreamDevice GetAudioStreamDevice;
    pSDL_GetAudioDeviceFormat GetAudioDeviceFormat;
    pSDL_GetAudioPlaybackDevices GetAudioPlaybackDevices;
    pSDL_GetAudioDeviceName GetAudioDeviceName;
    pSDL_free free;
    int inited, failed;
} sdl;

/* ---- the game's callbacks ------------------------------------------------- */
typedef int (__stdcall *cb_mixer_fn)(void *, int);
typedef int (__stdcall *cb_voice_fn)(int);
typedef int (__stdcall *cb_tick_fn)(void);
static cb_mixer_fn g_cb_mixer;
static cb_voice_fn g_cb_ended;
static cb_tick_fn g_cb_tick;

/* ---- settings ------------------------------------------------------------- */
static char g_dir[MAX_PATH];
static int g_cfg_latency_ms = 40, g_cfg_device_frames, g_cfg_log, g_cfg_volume = 100;
static char g_cfg_device[128];

/* ---- stream state ---------------------------------------------------------- */
static SDL_AudioStream *g_stream;
static int g_running;
/* 0.7.1: no output device (Windows has none, or it cannot be opened): the game runs silent; its sound is
   still mixed at the real rate and dropped, so its sound ticks and voice endings come as usual */
static int g_silent;
static double g_silent_t0, g_silent_done;
static int g_rate, g_channels, g_bits, g_shift;     /* the game's format; shift = log2(bytes per frame) */
static int g_out_ch;                               /* output channels (the device's, up to 8) */
static int g_target_frames;
static int g_tick_counter, g_tick_acc, g_until_tick;
static uint8_t *g_gbuf;                            /* the game's mix */
static float *g_fbuf;                              /* the output mix */
static int g_buf_frames;
static float g_master = 1.0f;

/* ---- log ------------------------------------------------------------------- */
static HANDLE g_logf = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION g_logcs;
static LARGE_INTEGER g_qpf, g_qpc0;
static double g_last_serve_ms, g_max_gap_ms, g_stat_t0;
static long g_serves, g_underruns, g_frames_mixed;

static double now_ms(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)(c.QuadPart - g_qpc0.QuadPart) * 1000.0 / (double)g_qpf.QuadPart;
}

static void write_line(HANDLE f, const char *fmt, va_list ap)
{
    char buf[1024];
    int n;
    DWORD w;
    if (f == INVALID_HANDLE_VALUE) return;
    n = _snprintf(buf, sizeof buf, "[%10.1f] ", now_ms());
    n += _vsnprintf(buf + n, sizeof buf - n - 3, fmt, ap);
    if (n < 0 || n > (int)sizeof buf - 3) n = (int)sizeof buf - 3;
    buf[n++] = '\r';
    buf[n++] = '\n';
    EnterCriticalSection(&g_logcs);
    WriteFile(f, buf, (DWORD)n, &w, NULL);
    LeaveCriticalSection(&g_logcs);
}

static void slog(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    write_line(g_logf, fmt, ap);
    va_end(ap);
}

/* ---- SDL ------------------------------------------------------------------- */
static int load_sdl(void)
{
    char path[MAX_PATH];
    if (sdl.dll) return 1;
    _snprintf(path, sizeof path, "%sSDL3.dll", g_dir);
    sdl.dll = LoadLibraryA(path);
    if (!sdl.dll) { slog("ERROR: %s not found (it comes with the release, next to NBAWIN.EXE)", path); return 0; }
#define GET(n) sdl.n = (p##SDL_##n)GetProcAddress(sdl.dll, "SDL_" #n); \
               if (!sdl.n) { slog("ERROR: SDL3.dll has no SDL_" #n); return 0; }
    GET(Init) GET(SetHint) GET(GetError) GET(GetCurrentAudioDriver) GET(OpenAudioDeviceStream)
    GET(ResumeAudioStreamDevice) GET(PutAudioStreamData) GET(GetAudioStreamQueued)
    GET(DestroyAudioStream) GET(GetAudioStreamDevice) GET(GetAudioDeviceFormat)
    GET(GetAudioPlaybackDevices) GET(GetAudioDeviceName) GET(free)
#undef GET
    return 1;
}

static int init_sdl(void)
{
    if (sdl.inited) return 1;
    if (sdl.failed) return 0;
    if (!load_sdl()) { sdl.failed = 1; return 0; }
    if (g_cfg_device_frames > 0) {
        char v[16];
        _snprintf(v, sizeof v, "%d", g_cfg_device_frames);
        sdl.SetHint("SDL_AUDIO_DEVICE_SAMPLE_FRAMES", v);
    }
    sdl.SetHint("SDL_AUDIO_DEVICE_STREAM_NAME", "NBA Live 99");
    sdl.SetHint("SDL_APP_NAME", "NBA Live 99");
    if (!sdl.Init(SDL_INIT_AUDIO)) {
        slog("ERROR: SDL audio init failed: %s", sdl.GetError());
        sdl.failed = 1;
        return 0;
    }
    slog("SDL audio driver: %s", sdl.GetCurrentAudioDriver() ? sdl.GetCurrentAudioDriver() : "?");
    sdl.inited = 1;
    return 1;
}

/* the output device: [sound] Device= (part of the name, any case), else the system default,
   which SDL follows when Windows switches it */
static SDL_AudioDeviceID pick_device(void)
{
    SDL_AudioDeviceID *ids, pick = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
    int i, n = 0;
    ids = sdl.GetAudioPlaybackDevices(&n);
    for (i = 0; ids && i < n; i++) {
        const char *name = sdl.GetAudioDeviceName(ids[i]);
        int match = 0;
        if (name && g_cfg_device[0]) {
            char a[256], b[128];
            int k;
            for (k = 0; name[k] && k < 255; k++) a[k] = (char)tolower((unsigned char)name[k]);
            a[k] = 0;
            for (k = 0; g_cfg_device[k] && k < 127; k++) b[k] = (char)tolower((unsigned char)g_cfg_device[k]);
            b[k] = 0;
            match = strstr(a, b) != NULL;
        }
        slog("output device %d: %s%s", i + 1, name ? name : "?", match && pick == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ? "  <- Device=" : "");
        if (match && pick == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK) pick = ids[i];
    }
    if (ids) sdl.free(ids);
    if (g_cfg_device[0] && pick == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK)
        slog("Device=%s matches no output device: using the system default", g_cfg_device);
    return pick;
}

/* ---- mixing (serve's thread, under the game's lock) ------------------------ */
static void game_mix(uint8_t *dst, int frames)
{
    if (g_cb_mixer) g_cb_mixer(dst, frames);
    else memset(dst, g_bits == 8 ? 0x80 : 0, (size_t)frames << g_shift);
}

/* the game's part, with the tick every 1/100 s of sound: as EA's DLL (chunk sizes rounded
   down to 16 frames, the rounding carried in an accumulator, counters reset after 30000) */
static void fill_game(uint8_t *dst, int frames)
{
    while (frames > 0) {
        int n;
        if (g_until_tick <= 0) {
            int t;
            g_tick_counter++;
            if (g_cb_tick) g_cb_tick();
            t = (int)(((unsigned)g_tick_counter * (unsigned)g_rate) / 100u) - g_tick_acc;
            t &= 0x0ffffff0;
            g_tick_acc += t;
            g_until_tick = t;
            if (g_tick_counter > 30000) { g_tick_counter = 0; g_tick_acc = 0; }
            continue;
        }
        n = frames < g_until_tick ? frames : g_until_tick;
        g_until_tick -= n;
        game_mix(dst, n);
        dst += n << g_shift;
        frames -= n;
    }
}

/* the game's format into the float output: left and right go to the front pair (channels 0
   and 1 in every SDL layout from stereo up); a mono device gets the two mixed */
static void game_to_float(const uint8_t *src, float *out, int frames)
{
    int i, L = g_out_ch >= 2 ? 0 : -1, R = 1;
    memset(out, 0, sizeof(float) * (size_t)frames * g_out_ch);
    for (i = 0; i < frames; i++) {
        float l, r;
        if (g_bits == 16) {
            const int16_t *s = (const int16_t *)src;
            l = s[i * g_channels] * (1.0f / 32768.0f);
            r = g_channels == 2 ? s[i * 2 + 1] * (1.0f / 32768.0f) : l;
        } else {
            l = (src[i * g_channels] - 128) * (1.0f / 128.0f);
            r = g_channels == 2 ? (src[i * 2 + 1] - 128) * (1.0f / 128.0f) : l;
        }
        if (L < 0) out[i * g_out_ch] = (l + r) * 0.5f;
        else { out[i * g_out_ch + L] = l; out[i * g_out_ch + R] = r; }
    }
}

static void fill(int frames)
{
    int i;
    size_t total = (size_t)frames * g_out_ch;
    fill_game(g_gbuf, frames);
    game_to_float(g_gbuf, g_fbuf, frames);
    for (i = 0; i < (int)total; i++) {
        float s = g_fbuf[i] * g_master;
        g_fbuf[i] = s > 1.0f ? 1.0f : s < -1.0f ? -1.0f : s;
    }
    if (g_stream) sdl.PutAudioStreamData(g_stream, g_fbuf, (int)(total * sizeof(float)));
}

/* ---- exports ----------------------------------------------------------------- */
int __stdcall S_dllversion(void)
{
    return 0x00100003;
}

int __stdcall S_setfunctions(int mixer, int ended, int abortf, int msg4, int tick, int msg6, int position, int decode)
{
    g_cb_mixer = (cb_mixer_fn)(uintptr_t)mixer;
    g_cb_ended = (cb_voice_fn)(uintptr_t)ended;
    g_cb_tick = (cb_tick_fn)(uintptr_t)tick;
    slog("setfunctions: mixer 0x%08x, voice_ended 0x%08x, abort 0x%08x, message 0x%08x and 0x%08x, tick 0x%08x, "
         "position 0x%08x, decode 0x%08x", mixer, ended, abortf, msg4, msg6, tick, position, decode);
    return 0;
}

int __stdcall S_caps(int hwnd)
{
    int caps;
    (void)hwnd;
    if (!init_sdl()) slog("caps: SDL could not start; the game will run silent");
    caps = 0x0F            /* mono8, stereo8, mono16, stereo16 */
         | 0x3E00;         /* 11025, 16000, 22050, 32000, 44100 Hz; no 3D voices (0x20000) */
    slog("caps -> 0x%x", caps);
    return caps;
}

int __stdcall S_stop(void)
{
    if (g_stream) {
        sdl.DestroyAudioStream(g_stream);
        g_stream = NULL;
        slog("stop: %ld serves, %ld underruns, longest gap between serves %.1f ms",
             g_serves, g_underruns, g_max_gap_ms);
    }
    if (g_silent) slog("stop (silent)");
    g_silent = 0;
    g_running = 0;
    return 0;
}

int __stdcall S_start(int flags_in, int hwnd)
{
    SDL_AudioSpec spec, dspec;
    SDL_AudioDeviceID dev;
    int dframes = 0;
    unsigned flags = (unsigned)flags_in, hi = (flags >> 8) & 0xFF, lo = flags & 0xFF;
    (void)hwnd;
    if (g_running) S_stop();
    if (!init_sdl()) {
        slog("no sound: SDL could not start; the game runs silent");
        g_silent = 1;
    }

    if (hi & 0x08) g_rate = 22050;
    else if (hi & 0x04) g_rate = 16000;
    else if (hi & 0x10) g_rate = 32000;
    else if (hi & 0x20) g_rate = 44100;
    else if (hi & 0x02) g_rate = 11025;
    else { slog("start: no sample rate in flags 0x%x", flags); return -1; }
    if (lo & 0x08) { g_channels = 2; g_bits = 16; }
    else if (lo & 0x02) { g_channels = 2; g_bits = 8; }
    else if (lo & 0x04) { g_channels = 1; g_bits = 16; }
    else if (lo & 0x01) { g_channels = 1; g_bits = 8; }
    else { slog("start: no sample format in flags 0x%x", flags); return -1; }
    g_shift = (g_channels == 2 ? 1 : 0) + (g_bits == 16 ? 1 : 0);

    g_out_ch = 2;
    if (!g_silent) {
        dev = pick_device();
        memset(&dspec, 0, sizeof dspec);
        sdl.GetAudioDeviceFormat(dev, &dspec, &dframes);
        g_out_ch = dspec.channels >= 1 ? dspec.channels : 2;
        if (g_out_ch > MAXCH) g_out_ch = MAXCH;

        spec.format = SDL_AUDIO_F32LE;
        spec.channels = g_out_ch;
        spec.freq = g_rate;
        g_stream = sdl.OpenAudioDeviceStream(dev, &spec, NULL, NULL);
        if (!g_stream) {
            slog("no sound: could not open the audio device (%s); the game runs silent", sdl.GetError());
            g_silent = 1;
            g_out_ch = 2;
        }
    }

    g_target_frames = (g_rate * g_cfg_latency_ms / 1000) & ~15;
    if (g_target_frames < 256) g_target_frames = 256;
    if (g_buf_frames < g_target_frames) {
        if (g_gbuf) HeapFree(GetProcessHeap(), 0, g_gbuf);
        if (g_fbuf) HeapFree(GetProcessHeap(), 0, g_fbuf);
        g_buf_frames = g_target_frames;
        g_gbuf = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, (size_t)g_buf_frames * 4);
        g_fbuf = (float *)HeapAlloc(GetProcessHeap(), 0, (size_t)g_buf_frames * MAXCH * sizeof(float));
    }
    g_tick_counter = g_tick_acc = g_until_tick = 0;
    g_serves = g_underruns = g_frames_mixed = 0;
    g_max_gap_ms = 0;
    g_last_serve_ms = 0;
    g_stat_t0 = now_ms();

    /* start with half the queue as silence (EA's DLL starts with a cleared buffer);
       the game's mixer is only ever called from serve() */
    if (g_silent) {
        g_silent_t0 = now_ms();
        g_silent_done = 0;
        g_running = 1;
        slog("start (silent): flags 0x%x -> %d Hz, %d-bit, %s; Volume=%d", flags, g_rate, g_bits,
             g_channels == 2 ? "stereo" : "mono", g_cfg_volume);
        return 0;
    }
    memset(g_fbuf, 0, (size_t)(g_target_frames / 2) * g_out_ch * sizeof(float));
    sdl.PutAudioStreamData(g_stream, g_fbuf, (int)((size_t)(g_target_frames / 2) * g_out_ch * sizeof(float)));
    sdl.ResumeAudioStreamDevice(g_stream);
    g_running = 1;

    memset(&dspec, 0, sizeof dspec);
    dframes = 0;
    sdl.GetAudioDeviceFormat(sdl.GetAudioStreamDevice(g_stream), &dspec, &dframes);
    slog("start: flags 0x%x -> %d Hz, %d-bit, %s; kept %d ms ahead; "
         "device %d Hz, %d channels, %d frames per buffer; output %d channels, Volume=%d",
         flags, g_rate, g_bits, g_channels == 2 ? "stereo" : "mono", g_cfg_latency_ms,
         dspec.freq, dspec.channels, dframes, g_out_ch, g_cfg_volume);
    return 0;
}

int __stdcall S_serve(void)
{
    int queued, need;
    double t;
    if (!g_running) return 0;
    t = now_ms();
    if (g_silent) {   /* mix what a device would have played by now, and drop it */
        double due = (t - g_silent_t0) * g_rate / 1000.0;
        g_serves++;
        if (due - g_silent_done > g_target_frames * 4) g_silent_done = due - g_target_frames;   /* after a long gap */
        while (due - g_silent_done >= 16) {
            int n = (int)(due - g_silent_done) & ~15;
            if (n > g_buf_frames) n = g_buf_frames;
            fill(n);
            g_silent_done += n;
        }
        return 0;
    }
    if (!g_stream) return 0;
    if (g_last_serve_ms > 0 && t - g_last_serve_ms > g_max_gap_ms) g_max_gap_ms = t - g_last_serve_ms;
    g_last_serve_ms = t;
    g_serves++;

    queued = sdl.GetAudioStreamQueued(g_stream);
    if (queued < 0) return 0;
    queued /= (int)(g_out_ch * sizeof(float));
    if (queued == 0) g_underruns++;
    need = (g_target_frames - queued) & ~15;
    if (need >= 16) {
        if (need > g_buf_frames) need = g_buf_frames;
        fill(need);
        g_frames_mixed += need;
    }
    if (t - g_stat_t0 >= 60000.0) {
        slog("last minute: %ld serves, %ld underruns, longest gap between serves %.1f ms",
             g_serves, g_underruns, g_max_gap_ms);
        g_serves = g_underruns = 0;
        g_max_gap_ms = 0;
        g_stat_t0 = t;
    }
    return 0;
}

/* voice recording (multiplayer): stubs, exactly as EA's DLL */
int __stdcall S_recordstart(int a, int b, int c, int d) { (void)a; (void)b; (void)c; (void)d; return -1; }
int __stdcall S_recordpacket(int a) { (void)a; return 0; }
int __stdcall S_recordstop(void) { return 0; }

/* 3D voices: as EA's DLL with no hardware 3D buffers (see the top) */
int __stdcall S_create3dbuf(int a1, int a2, int rate, int frames, int start, int end, int src)
{
    (void)a1; (void)a2; (void)rate; (void)frames; (void)start; (void)end; (void)src;
    return 0;
}
int __stdcall S_removebuf(int id) { (void)id; return -1; }
int __stdcall S_play3d(int id, int vi, int loop, int rate, int vol, int a, int b)
{
    (void)id; (void)vi; (void)loop; (void)rate; (void)vol; (void)a; (void)b;
    return -1;
}
int __stdcall S_stopbuf(int vi)
{
    if (vi >= 0 && vi < 16 && g_cb_ended) g_cb_ended(vi);    /* EA's DLL tells the game every time */
    return 0;
}
int __stdcall S_vol(int vi, int vol) { (void)vi; (void)vol; return 0; }
int __stdcall S_rate(int vi, int rate) { (void)vi; (void)rate; return 0; }
int __stdcall S_pos3d(int vi, int a, int b) { (void)vi; (void)a; (void)b; return 0; }

/* ---- DLL entry ------------------------------------------------------------------ */
static int ini_int(const char *ini, const char *key, int def)
{
    return (int)GetPrivateProfileIntA("sound", key, def, ini);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        char ini[MAX_PATH], path[MAX_PATH], *s;
        SYSTEMTIME st;
        DisableThreadLibraryCalls(inst);
        InitializeCriticalSection(&g_logcs);
        QueryPerformanceFrequency(&g_qpf);
        QueryPerformanceCounter(&g_qpc0);
        GetModuleFileNameA(inst, g_dir, sizeof g_dir);
        s = strrchr(g_dir, '\\');
        if (s) s[1] = 0;
        _snprintf(ini, sizeof ini, "%snba99fix.ini", g_dir);
        g_cfg_latency_ms = ini_int(ini, "LatencyMs", 40);
        if (g_cfg_latency_ms < 10) g_cfg_latency_ms = 10;
        if (g_cfg_latency_ms > 500) g_cfg_latency_ms = 500;
        g_cfg_device_frames = ini_int(ini, "DeviceFrames", 0);
        g_cfg_volume = ini_int(ini, "Volume", 100);
        if (g_cfg_volume < 0) g_cfg_volume = 0;
        if (g_cfg_volume > 100) g_cfg_volume = 100;
        g_master = (float)g_cfg_volume / 100.0f;
        GetPrivateProfileStringA("sound", "Device", "", g_cfg_device, sizeof g_cfg_device, ini);
        g_cfg_log = ini_int(ini, "Log", NBA99_LOG_DEFAULT);
        if (g_cfg_log) {
            nba99_log_path(g_dir, "eacsnd.log", path, sizeof path);
            g_logf = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        }
        GetLocalTime(&st);
        slog("NBA Live 99 eacsnd.dll (SDL3) " NBA99_VERSION_LINE "  %04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth,
             st.wDay, st.wHour, st.wMinute, st.wSecond);
        slog("settings: LatencyMs=%d DeviceFrames=%d Device=%s Volume=%d", g_cfg_latency_ms,
             g_cfg_device_frames, g_cfg_device[0] ? g_cfg_device : "(system default)", g_cfg_volume);
    } else if (reason == DLL_PROCESS_DETACH) {
        /* no SDL calls here: the loader lock is held */
        if (g_logf != INVALID_HANDLE_VALUE) CloseHandle(g_logf);
        g_logf = INVALID_HANDLE_VALUE;
    }
    return TRUE;
}
NBA99_C_END
