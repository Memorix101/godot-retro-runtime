/* Xbox platform layer on nxdk: start-up, files, time, input, sound and saved games. The
 * graphics are in xbox_gl.c.
 *
 * The pads go through nxdk's port of SDL 2. The sound goes to nxdk's AC97 driver directly,
 * 16-bit stereo at 48000 Hz in blocks, mixed in a thread of our own (see audio_feed). Sound
 * effects are 16-bit samples in the package; music is a WAV file that is read while it
 * plays.
 *
 * Files: nxdk makes the folder of the program drive D:, on a disc and on the hard disk
 * alike; the packages are in D:\data. Saved games go to the hard disk, E:\UDATA. Paths
 * on the Xbox are separated by backslashes; the core's slashes are turned round here.
 *
 * The program does not end by itself: an Xbox game runs until the console is switched
 * off or reset. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#include <hal/audio.h>
#include <nxdk/mount.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

#include "../../core/rr_platform.h"
#include "xbox_gfx.h"

#define MAX_SOUNDS   64
#define MIX_RATE     48000
#define MIX_FRAMES   1024 /* per block of the sound output: 21 ms */
#define MUSIC_FRAMES 2048 /* read from the file at a time */
#define AUDIO_BLOCKS 4    /* the output's ring: one playing, AUDIO_AHEAD waiting, one being mixed */
#define AUDIO_AHEAD  2    /* blocks kept waiting behind the one that plays (43 ms) */
#define SAVE_DIR     "E:\\UDATA\\RetroRuntime"

typedef struct {
    const int16_t *samples; /* NULL: free slot */
    uint32_t       frames;
    uint32_t       rate;
    uint8_t        channels;
    bool           playing, loop;
    uint64_t       position; /* in frames, 32.32 fixed point */
    uint64_t       step;     /* frames of the sound per frame that is mixed */
    int32_t        left, right; /* volume, 256 = as recorded */
} Voice;

typedef struct {
    FILE    *file; /* NULL: none */
    uint32_t data_start, data_bytes, data_left;
    uint32_t rate;
    uint8_t  channels;
    bool     loop;
    int32_t  volume;
    int16_t  buffer[MUSIC_FRAMES * 2];
    uint32_t buffered;  /* frames in the buffer */
    uint64_t position;  /* in the buffer, 32.32 */
} Music;

static ULONGLONG g_clock_rate; /* ticks per second of the performance counter */
static ULONGLONG g_last_frame;

static Voice             g_voices[MAX_SOUNDS];
static Music             g_music;
static bool              g_audio; /* the output runs */
static SDL_mutex        *g_audio_lock;
static SDL_Thread       *g_audio_thread;
static volatile int      g_audio_run;
static uint8_t          *g_audio_block[AUDIO_BLOCKS];

/* The pad, read once per frame. */
static SDL_GameController *g_pad;
static uint32_t            g_frame, g_scanned_frame = 0xFFFFFFFFu;
static float               g_rumble_weak, g_rumble_strong;
static uint32_t            g_rumble_frame;

uint8_t rr_plat_id(void)
{
    return RR_PLATFORM_XBOX;
}

/* Copies a path of the core into `out` with backslashes instead of slashes. */
static const char *xbox_path(const char *path, char *out, size_t size)
{
    size_t i;

    for (i = 0; i + 1 < size && path[i] != '\0'; i++) {
        out[i] = path[i] == '/' ? '\\' : path[i];
    }
    out[i] = '\0';
    return out;
}

void rr_plat_boot(void)
{
    /* D: is mounted by nxdk before main. E: is the hard disk's partition for saved
     * games. */
    if (!nxIsDriveMounted('E')) {
        nxMountDrive('E', "\\Device\\Harddisk0\\Partition1\\");
    }
}

/* --- sound --------------------------------------------------------------------------- */

/* Fills the music buffer from the file. False at the end of a piece that does not loop. */
static bool music_fill(Music *m)
{
    const uint32_t frame_bytes = 2u * m->channels;
    uint32_t       want = MUSIC_FRAMES * frame_bytes, got = 0;

    while (got < want) {
        uint32_t chunk = want - got;
        size_t   n;

        if (m->data_left == 0) {
            if (!m->loop || m->data_bytes < frame_bytes) {
                break;
            }
            fseek(m->file, (long)m->data_start, SEEK_SET);
            m->data_left = m->data_bytes;
        }
        if (chunk > m->data_left) {
            chunk = m->data_left;
        }
        n = fread((uint8_t *)m->buffer + got, 1, chunk, m->file);
        if (n == 0) {
            m->data_left = 0;
            if (!m->loop) {
                break;
            }
            m->loop = false; /* a file that cannot be read is not tried again and again */
            continue;
        }
        got += (uint32_t)n;
        m->data_left -= (uint32_t)n;
    }
    m->buffered = got / frame_bytes;
    m->position = 0;
    return m->buffered != 0;
}

static void music_close(Music *m)
{
    if (m->file != NULL) {
        fclose(m->file);
        m->file = NULL;
    }
}

static void mix(int32_t *out, uint32_t frames)
{
    uint32_t i, k;

    memset(out, 0, sizeof(int32_t) * frames * 2u);
    for (i = 0; i < MAX_SOUNDS; i++) {
        Voice *v = &g_voices[i];

        if (v->samples == NULL || !v->playing) {
            continue;
        }
        for (k = 0; k < frames; k++) {
            uint32_t frame = (uint32_t)(v->position >> 32);
            int32_t  l, r;

            if (frame >= v->frames) {
                if (!v->loop) {
                    v->playing = false;
                    break;
                }
                v->position -= (uint64_t)v->frames << 32;
                frame = (uint32_t)(v->position >> 32) % v->frames;
            }
            if (v->channels == 2) {
                l = v->samples[frame * 2];
                r = v->samples[frame * 2 + 1];
            } else {
                l = r = v->samples[frame];
            }
            out[k * 2] += (l * v->left) >> 8;
            out[k * 2 + 1] += (r * v->right) >> 8;
            v->position += v->step;
        }
    }
    if (g_music.file != NULL) {
        Music         *m = &g_music;
        const uint64_t step = ((uint64_t)m->rate << 32) / MIX_RATE;

        for (k = 0; k < frames; k++) {
            uint32_t frame = (uint32_t)(m->position >> 32);

            if (frame >= m->buffered) {
                if (!music_fill(m)) {
                    music_close(m);
                    break;
                }
                frame = 0;
            }
            if (m->channels == 2) {
                out[k * 2] += (m->buffer[frame * 2] * m->volume) >> 8;
                out[k * 2 + 1] += (m->buffer[frame * 2 + 1] * m->volume) >> 8;
            } else {
                const int32_t s = (m->buffer[frame] * m->volume) >> 8;
                out[k * 2] += s;
                out[k * 2 + 1] += s;
            }
            m->position += step;
        }
    }
}

/* The sound output: nxdk's AC97 driver, fed by a thread of our own. SDL's audio device is not
 * used, because nxdk's driver reports a block as done only once both the analog and the
 * S/PDIF output have played it, and xemu does not run the S/PDIF output, so SDL waits there
 * forever after the first block. The thread watches the analog output's own registers
 * instead: which block it plays (CIV), which is the last it was given (LVI), and whether it
 * has run dry (the status register's halted bit). */
#define BLOCK_BYTES  (MIX_FRAMES * 4)

extern AC97_DEVICE ac97Device;

/* Blocks the analog output still has to play after the current one; -1 when it has played
 * everything it was given. */
static int audio_waiting(void)
{
    volatile uint8_t *bus = (volatile uint8_t *)ac97Device.mmio;
    const uint8_t     current = bus[0x114], last = bus[0x115];
    const uint16_t    status = *(volatile uint16_t *)(bus + 0x116);

    if ((status & 1u) != 0u) {
        return -1;
    }
    return (int)((uint8_t)(last - current) & 31u);
}

/* Mixes one block into `block` as 16-bit stereo. Called with the lock held. */
static void audio_mix_block(int16_t *block)
{
    static int32_t mixed[MIX_FRAMES * 2];
    uint32_t       i;

    mix(mixed, MIX_FRAMES);
    for (i = 0; i < MIX_FRAMES * 2u; i++) {
        const int32_t s = mixed[i];
        block[i] = (int16_t)(s < -32768 ? -32768 : (s > 32767 ? 32767 : s));
    }
}

static int audio_feed(void *user)
{
    int next = 0;

    (void)user;
    while (g_audio_run) {
        if (audio_waiting() < AUDIO_AHEAD) {
            SDL_LockMutex(g_audio_lock);
            audio_mix_block((int16_t *)(void *)g_audio_block[next]);
            SDL_UnlockMutex(g_audio_lock);
            XAudioProvideSamples(g_audio_block[next], BLOCK_BYTES, FALSE);
            next = (next + 1) % AUDIO_BLOCKS;
        } else {
            SDL_Delay(4);
        }
    }
    return 0;
}

static void audio_init(void)
{
    int i;

    /* The output reads the blocks by DMA: physically contiguous memory, written through. */
    for (i = 0; i < AUDIO_BLOCKS; i++) {
        g_audio_block[i] = (uint8_t *)MmAllocateContiguousMemoryEx(
            BLOCK_BYTES, 0, 0xFFFFFFFFu, 0, PAGE_READWRITE | PAGE_WRITECOMBINE);
        if (g_audio_block[i] == NULL) {
            printf("retro: no memory for the sound output, the game stays silent\n");
            return;
        }
        memset(g_audio_block[i], 0, BLOCK_BYTES);
    }
    g_audio_lock = SDL_CreateMutex();
    if (g_audio_lock == NULL) {
        printf("retro: no lock for the sound output, the game stays silent (%s)\n", SDL_GetError());
        return;
    }
    XAudioInit(16, 2, NULL, NULL);
    g_audio_run = 1;
    g_audio_thread = SDL_CreateThread(audio_feed, "audio", NULL);
    if (g_audio_thread == NULL) {
        g_audio_run = 0;
        printf("retro: the sound thread did not start, the game stays silent (%s)\n", SDL_GetError());
        return;
    }
    XAudioPlay();
    g_audio = true;
}

static void audio_shutdown(void)
{
    if (g_audio) {
        g_audio_run = 0;
        SDL_WaitThread(g_audio_thread, NULL);
        XAudioPause();
        g_audio = false;
    }
    music_close(&g_music);
}

static void audio_lock(void)
{
    if (g_audio) {
        SDL_LockMutex(g_audio_lock);
    }
}

static void audio_unlock(void)
{
    if (g_audio) {
        SDL_UnlockMutex(g_audio_lock);
    }
}

uint32_t rr_snd_load(const RRPkgSound *sound)
{
    uint32_t i;

    if (sound->format != RR_SOUND_PCM16 || sound->sample_count == 0) {
        return RR_NONE32;
    }
    for (i = 0; i < MAX_SOUNDS; i++) {
        if (g_voices[i].samples == NULL) {
            Voice *v = &g_voices[i];
            audio_lock();
            memset(v, 0, sizeof(*v));
            v->frames = sound->sample_count;
            v->rate = sound->sample_rate;
            v->channels = sound->channels;
            v->samples = (const int16_t *)(const void *)(sound + 1); /* stays in the package */
            audio_unlock();
            return i;
        }
    }
    printf("retro: more than %d sounds, one is missing\n", MAX_SOUNDS);
    return RR_NONE32;
}

void rr_snd_unload(uint32_t handle)
{
    if (handle < MAX_SOUNDS) {
        audio_lock();
        g_voices[handle].playing = false;
        g_voices[handle].samples = NULL;
        audio_unlock();
    }
}

/* Volume, place between the speakers and speed of a voice. The caller holds the lock. */
static void voice_set(Voice *v, float volume, float pan, float pitch)
{
    const float vol = volume < 0.0f ? 0.0f : (volume > 4.0f ? 4.0f : volume);
    const float p = pan < -1.0f ? -1.0f : (pan > 1.0f ? 1.0f : pan);

    v->left = (int32_t)(vol * (p > 0.0f ? 1.0f - p : 1.0f) * 256.0f);
    v->right = (int32_t)(vol * (p < 0.0f ? 1.0f + p : 1.0f) * 256.0f);
    v->step = (uint64_t)((double)v->rate * (double)(pitch > 0.01f ? pitch : 0.01f) *
                         (4294967296.0 / (double)MIX_RATE));
}

void rr_snd_play(uint32_t handle, float volume, float pan, float pitch, bool loop)
{
    if (handle < MAX_SOUNDS && g_voices[handle].samples != NULL) {
        Voice *v = &g_voices[handle];
        audio_lock();
        voice_set(v, volume, pan, pitch);
        v->position = 0;
        v->loop = loop;
        v->playing = true;
        audio_unlock();
    }
}

void rr_snd_set(uint32_t handle, float volume, float pan, float pitch)
{
    if (handle < MAX_SOUNDS && g_voices[handle].samples != NULL) {
        audio_lock();
        voice_set(&g_voices[handle], volume, pan, pitch);
        audio_unlock();
    }
}

void rr_snd_stop(uint32_t handle)
{
    if (handle < MAX_SOUNDS) {
        audio_lock();
        g_voices[handle].playing = false;
        audio_unlock();
    }
}

/* Reads the header of a WAV file up to its samples. */
static bool wav_open(Music *m, const char *path)
{
    uint8_t  head[12], chunk[8], format[16];
    uint32_t size, at = 12;
    bool     have_format = false;
    char     native[300];

    m->file = fopen(xbox_path(path, native, sizeof(native)), "rb");
    if (m->file == NULL) {
        return false;
    }
    if (fread(head, 1, 12, m->file) != 12 || memcmp(head, "RIFF", 4) != 0 || memcmp(head + 8, "WAVE", 4) != 0) {
        return false;
    }
    while (fread(chunk, 1, 8, m->file) == 8) {
        size = (uint32_t)chunk[4] | ((uint32_t)chunk[5] << 8) | ((uint32_t)chunk[6] << 16) | ((uint32_t)chunk[7] << 24);
        at += 8;
        if (memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
            if (fread(format, 1, 16, m->file) != 16) {
                return false;
            }
            m->channels = format[2];
            m->rate = (uint32_t)format[4] | ((uint32_t)format[5] << 8) | ((uint32_t)format[6] << 16);
            /* 16-bit PCM with one or two channels is all the mixer takes. */
            have_format = format[0] == 1 && format[1] == 0 && format[14] == 16 &&
                          (m->channels == 1 || m->channels == 2) && m->rate != 0;
        } else if (memcmp(chunk, "data", 4) == 0) {
            m->data_start = at;
            m->data_bytes = size;
            m->data_left = size;
            return have_format;
        }
        at += size + (size & 1u);
        fseek(m->file, (long)at, SEEK_SET);
    }
    return false;
}

bool rr_music_play(const char *path, float volume, bool loop)
{
    Music *m = &g_music;
    bool   ok;

    if (!g_audio) {
        return false;
    }
    audio_lock();
    music_close(m);
    ok = wav_open(m, path);
    if (ok) {
        m->loop = loop;
        m->volume = (int32_t)((volume < 0.0f ? 0.0f : volume) * 256.0f);
        m->buffered = 0;
        m->position = 0;
    } else {
        music_close(m);
    }
    audio_unlock();
    if (!ok) {
        printf("retro: cannot play music '%s'\n", path);
    }
    return ok;
}

void rr_music_set_volume(float volume)
{
    audio_lock();
    g_music.volume = (int32_t)((volume < 0.0f ? 0.0f : volume) * 256.0f);
    audio_unlock();
}

void rr_music_stop(void)
{
    audio_lock();
    music_close(&g_music);
    audio_unlock();
}

/* --- start-up, time, files ----------------------------------------------------------- */

bool rr_plat_init(const char *title)
{
    (void)title;
    g_clock_rate = KeQueryPerformanceFrequency();
    if (!xbox_gfx_init()) {
        return false;
    }
    /* SDL only for the pads (and the sound thread's lock): the picture is the graphics
     * layer's, the sound output is nxdk's driver. */
    if (SDL_Init(SDL_INIT_GAMECONTROLLER) != 0) {
        printf("retro: no pads: %s\n", SDL_GetError());
    }
    audio_init();
    g_last_frame = KeQueryPerformanceCounter();
    return true;
}

void rr_plat_shutdown(void)
{
    audio_shutdown();
    if (g_pad != NULL) {
        SDL_GameControllerClose(g_pad);
        g_pad = NULL;
    }
    SDL_Quit();
    xbox_gfx_shutdown();
}

bool rr_plat_should_quit(void)
{
    return false;
}

uint32_t rr_plat_time_us(void)
{
    const ULONGLONG ticks = KeQueryPerformanceCounter();
    return (uint32_t)(ticks / g_clock_rate * 1000000u + ticks % g_clock_rate * 1000000u / g_clock_rate);
}

float rr_plat_frame_time(void)
{
    const ULONGLONG now = KeQueryPerformanceCounter();
    const float     dt = (float)(now - g_last_frame) / (float)g_clock_rate;
    g_last_frame = now;
    return dt;
}

void *rr_plat_read_file(const char *path, uint32_t *size)
{
    char  native[300];
    FILE *f = fopen(xbox_path(path, native, sizeof(native)), "rb");
    long  length;
    void *block;

    g_frame++; /* loading takes long: the pad is read again afterwards */
    if (f == NULL) {
        rr_set_error("cannot open '%s'", native);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    length = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (length <= 0) {
        fclose(f);
        rr_set_error("'%s' is empty or unreadable", native);
        return NULL;
    }
    block = malloc((size_t)length);
    if (block == NULL || fread(block, 1, (size_t)length, f) != (size_t)length) {
        free(block);
        fclose(f);
        rr_set_error("cannot read %ld bytes from '%s'", length, native);
        return NULL;
    }
    fclose(f);
    *size = (uint32_t)length;
    return block;
}

bool rr_plat_screenshot(const char *path)
{
    (void)path;
    return false;
}

/* --- input --------------------------------------------------------------------------- */

/* Reads the pad, once per frame. The first pad that is plugged in is the pad. */
static void scan_pads(void)
{
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_CONTROLLERDEVICEREMOVED && g_pad != NULL &&
            event.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pad))) {
            SDL_GameControllerClose(g_pad);
            g_pad = NULL;
        }
    }
    if (g_pad == NULL) {
        int i;
        for (i = 0; i < SDL_NumJoysticks() && g_pad == NULL; i++) {
            if (SDL_IsGameController(i)) {
                g_pad = SDL_GameControllerOpen(i);
            }
        }
    }
    /* Rumble that is on is asked for again before SDL's longest time for it runs out. */
    if (g_pad != NULL && (g_rumble_weak > 0.0f || g_rumble_strong > 0.0f) && g_frame - g_rumble_frame > 1800u) {
        rr_plat_vibrate(g_rumble_weak, g_rumble_strong);
    }
    g_scanned_frame = g_frame;
}

/* Binding codes (see xbox_baker.gd): SDL_GameControllerButton and SDL_GameControllerAxis,
 * which are Godot's joypad buttons and axes by number. */
float rr_plat_binding_value(const RRPkgBinding *binding)
{
    float v = 0.0f;

    if (g_scanned_frame != g_frame) {
        scan_pads();
    }
    if (g_pad == NULL) {
        return 0.0f;
    }
    if (binding->kind == RR_BIND_PAD_BUTTON) {
        return SDL_GameControllerGetButton(g_pad, (SDL_GameControllerButton)binding->code) != 0 ? 1.0f : 0.0f;
    }
    if (binding->kind == RR_BIND_PAD_AXIS) {
        v = (float)SDL_GameControllerGetAxis(g_pad, (SDL_GameControllerAxis)binding->code) * (1.0f / 32767.0f);
        if (binding->code < SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
            v *= (float)binding->sign;
        }
    }
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

/* Called by the graphics layer when a frame is through: the pad is read again for the
 * next one. */
void xbox_frame_done(void)
{
    g_frame++;
}

void rr_plat_vibrate(float weak, float strong)
{
    const float w = weak < 0.0f ? 0.0f : (weak > 1.0f ? 1.0f : weak);
    const float s = strong < 0.0f ? 0.0f : (strong > 1.0f ? 1.0f : strong);

    g_rumble_weak = w;
    g_rumble_strong = s;
    g_rumble_frame = g_frame;
    if (g_pad != NULL) {
        /* SDL's low frequency motor is the heavy one. Its time runs out after a minute
         * at most; scan_pads asks again. */
        SDL_GameControllerRumble(g_pad, (Uint16)(s * 65535.0f), (Uint16)(w * 65535.0f), 60000);
    }
}

/* --- saved games: one file per block, in a folder of the hard disk -------------------- */

bool rr_plat_save_write(const char *name, const void *data, uint32_t size)
{
    char  path[96];
    FILE *f;
    bool  ok;

    CreateDirectoryA("E:\\UDATA", NULL);
    CreateDirectoryA(SAVE_DIR, NULL);
    snprintf(path, sizeof(path), SAVE_DIR "\\%s.sav", name);
    f = fopen(path, "wb");
    if (f == NULL) {
        return false;
    }
    ok = fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && ok;
}

bool rr_plat_save_read(const char *name, void *data, uint32_t size)
{
    char  path[96];
    FILE *f;
    long  length;
    bool  ok;

    snprintf(path, sizeof(path), SAVE_DIR "\\%s.sav", name);
    f = fopen(path, "rb");
    if (f == NULL) {
        return false;
    }
    fseek(f, 0, SEEK_END);
    length = ftell(f);
    fseek(f, 0, SEEK_SET);
    ok = length == (long)size && fread(data, 1, size, f) == size;
    fclose(f);
    return ok;
}

/* --- language ------------------------------------------------------------------------ */

const char *rr_plat_locale(void)
{
    /* The language the console is set to in its dashboard, numbered from 1. */
    static const char *const names[] = { "en", "ja", "de", "fr", "es", "it", "ko", "zh_TW", "pt" };
    ULONG                    type = 0, value = 0, length = 0;

    if (!NT_SUCCESS(ExQueryNonVolatileSetting(XC_LANGUAGE, &type, &value, sizeof(value), &length)) ||
        value < 1 || value > sizeof(names) / sizeof(names[0])) {
        return NULL;
    }
    return names[value - 1];
}
