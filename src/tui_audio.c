/* Trimhack: sound. Two parts, mixed in SDL's audio callback:
 *
 *  - effects: recorded takes in sounds/ (name.wav, name2.wav, ...: one is
 *    picked at random, never the same twice running), started by name.
 *    sounds/sounds.txt says which message plays which sound; the game also
 *    starts some itself (stairs, level up, pickup, gold, eat, drink);
 *  - ambience: recorded loops in ambience/ (Ogg Vorbis, decoded with
 *    stb_vorbis), layered per place (a cave's air and drips, the Mines'
 *    rumble, rivers and fountains, Gehennom's fire and dread, wind in the
 *    quest and the towers, the Planes) and crossfaded when the place changes.
 *
 * All the recordings are CC0, from OpenGameArt (sounds/CREDITS.txt;
 * tools/sounds/make_sounds.py picks, trims and levels them).
 *
 * Settings from the Brick notes (Trimui-Brick-Resources docs/audio.md):
 * 48 kHz float stereo, SDL converting if the device wants otherwise; 1024
 * frames (TRIMHACK_BUFFER, TRIMHACK_RATE); denormals flushed on the audio
 * thread; the device reopened when one comes or goes. */
#include "tui.h"

#include <math.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"

#define MAXVOICES 10
#define MAXTAKES 9
#define MAXSNDS 48
#define MAXRULES 64

static SDL_AudioDeviceID dev;
static SDL_AudioSpec have;
static int audio_ok;

/* ------------------------------------------------------------------ effects */
typedef struct {
    float *pcm; /* stereo, the device's rate */
    int frames;
} Take;
typedef struct {
    char name[32];
    Take take[MAXTAKES]; /* name.wav, name2.wav, ... */
    int ntakes, last;
    Uint32 started; /* SDL_GetTicks() when it last started */
} Snd;
static Snd snds[MAXSNDS];
static int nsnds;

typedef struct {
    const float *pcm;
    int frames, pos;
    float gain;
} Voice;
static Voice voices[MAXVOICES];

static volatile float sfx_gain = 0.5f, amb_gain = 0.2f;
static int sounds_this_turn;

typedef struct {
    char snd[32];
    regex_t re;
} Rule;
static Rule rules[MAXRULES];
static int nrules;

/* NetHack 5.0's sound effects (se_door_open, ...): which sound each plays */
#define MAXEFFECTS 256
typedef struct {
    char se[40], snd[32];
} Effect;
static Effect effects[MAXEFFECTS];
static int neffects;
static Uint32 effect_at; /* when an effect last played: its message stays quiet */
static int sound_log;

/* ------------------------------------------------------------------ ambience */
/* the loops, and how much of each every place has */
enum { L_CAVE, L_DRIPS, L_WATER, L_FIRE, L_WIND, L_RUMBLE, L_ETHER, L_DREAD, NLOOPS };
static const char *const loop_names[NLOOPS] = {"cave", "drips", "water", "fire", "wind", "rumble", "ether", "dread"};
static const float presets[AMB_COUNT][NLOOPS] = {
    /*               cave  drips water fire  wind  rumble ether dread */
    [AMB_NONE] =     {0},
    [AMB_CAVE] =     {1.00, 0.45, 0.00, 0.00, 0.00, 0.00, 0.00, 0.00},
    [AMB_MINES] =    {0.75, 0.20, 0.00, 0.00, 0.00, 0.70, 0.00, 0.00},
    [AMB_TOWN] =     {0.55, 0.25, 0.00, 0.00, 0.10, 0.00, 0.00, 0.00},
    [AMB_SOKOBAN] =  {0.30, 0.00, 0.00, 0.00, 0.35, 0.00, 0.00, 0.00},
    [AMB_ORACLE] =   {0.35, 0.70, 0.35, 0.00, 0.00, 0.00, 0.00, 0.00},
    [AMB_WATER] =    {0.30, 0.20, 0.90, 0.00, 0.00, 0.00, 0.00, 0.00},
    [AMB_GEHENNOM] = {0.00, 0.00, 0.00, 0.60, 0.00, 0.45, 0.00, 0.75},
    [AMB_QUEST] =    {0.25, 0.00, 0.00, 0.00, 0.70, 0.00, 0.00, 0.00},
    [AMB_TOWER] =    {0.00, 0.00, 0.00, 0.00, 1.00, 0.30, 0.00, 0.20},
    [AMB_EARTH] =    {0.45, 0.00, 0.00, 0.00, 0.00, 1.00, 0.00, 0.00},
    [AMB_AIR] =      {0.00, 0.00, 0.00, 0.00, 1.00, 0.00, 0.20, 0.00},
    [AMB_FIRE] =     {0.00, 0.00, 0.00, 1.00, 0.00, 0.40, 0.00, 0.30},
    [AMB_ASTRAL] =   {0.00, 0.00, 0.00, 0.00, 0.20, 0.00, 0.80, 0.00},
};
static volatile int amb_preset = AMB_NONE;

typedef struct {
    short *volatile pcm; /* mono; set only once it is fully decoded */
    int n, rate, tried;
    double pos;
    float g;             /* the audio thread's, slewing to the preset's */
} Loop;
static Loop loops[NLOOPS];

/* decodes a loop (on the game's thread, when a place first needs it) */
static void load_loop(int i)
{
    char path[64];
    int ch = 0, rate = 0, n;
    short *pcm = NULL;

    if (loops[i].pcm || loops[i].tried)
        return;
    loops[i].tried = 1;
    snprintf(path, sizeof path, "ambience/%s.ogg", loop_names[i]);
    n = stb_vorbis_decode_filename(path, &ch, &rate, &pcm);
    if (n <= 0 || !pcm) {
        fprintf(stderr, "trimhack: %s: can't read it\n", path);
        return;
    }
    if (ch > 1) { /* to mono */
        int k;
        for (k = 0; k < n; k++)
            pcm[k] = (short) ((pcm[k * ch] + pcm[k * ch + 1]) / 2);
    }
    loops[i].n = n;
    loops[i].rate = rate;
    loops[i].pos = (double) (rand() % n); /* not always from the start */
    __sync_synchronize();
    loops[i].pcm = pcm;
}

static void ambience(float *out, int frames, int rate)
{
    const float *tg = presets[amb_preset >= 0 && amb_preset < AMB_COUNT ? amb_preset : 0];
    float vol = amb_gain, slew = 1.0f / (2.5f * rate);
    int i, k;

    if (vol <= 0)
        return;
    for (k = 0; k < NLOOPS; k++) {
        Loop *lp = &loops[k];
        short *pcm = lp->pcm;
        float target = tg[k];
        double step;
        if (!pcm || (lp->g < 1e-4f && target <= 0)) {
            lp->g = pcm ? lp->g : 0;
            continue;
        }
        step = (double) lp->rate / rate;
        for (i = 0; i < frames; i++) {
            int a = (int) lp->pos, b = a + 1 < lp->n ? a + 1 : 0;
            float f = (float) (lp->pos - a);
            float v = (pcm[a] * (1 - f) + pcm[b] * f) * (1.0f / 32768.0f) * lp->g * vol;
            out[2 * i] += v;
            out[2 * i + 1] += v;
            lp->g += (target - lp->g) * slew;
            lp->pos += step;
            if (lp->pos >= lp->n)
                lp->pos -= lp->n;
        }
    }
}

/* ------------------------------------------------------------------ the callback */
static void flush_denormals(void)
{
#if defined(__aarch64__)
    unsigned long fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    fpcr |= 1ul << 24; /* FZ */
    __asm__ volatile("msr fpcr, %0" : : "r"(fpcr));
#endif
}

static void callback(void *ud, Uint8 *stream, int len)
{
    float *out = (float *) stream, g = sfx_gain;
    int frames = len / (int) (2 * sizeof(float)), i, v;

    (void) ud;
    flush_denormals();
    memset(stream, 0, len);
    ambience(out, frames, have.freq);
    for (v = 0; v < MAXVOICES; v++) {
        Voice *vc = &voices[v];
        if (!vc->pcm)
            continue;
        for (i = 0; i < frames && vc->pos < vc->frames; i++, vc->pos++) {
            out[2 * i] += vc->pcm[2 * vc->pos] * vc->gain * g;
            out[2 * i + 1] += vc->pcm[2 * vc->pos + 1] * vc->gain * g;
        }
        if (vc->pos >= vc->frames)
            vc->pcm = NULL;
    }
    for (i = 0; i < 2 * frames; i++) { /* soft clip */
        float x = out[i];
        if (x > 3)
            x = 3;
        if (x < -3)
            x = -3;
        out[i] = x * (27 + x * x) / (27 + 9 * x * x);
    }
}

/* ------------------------------------------------------------------ the device */
static int env_int(const char *n, int d)
{
    const char *v = getenv(n);
    return v && *v ? atoi(v) : d;
}

static void open_device(void)
{
    SDL_AudioSpec want;

    memset(&want, 0, sizeof want);
    want.freq = env_int("TRIMHACK_RATE", 48000);
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = (Uint16) env_int("TRIMHACK_BUFFER", 1024);
    want.callback = callback;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0); /* SDL converts if need be */
    if (!dev) {
        fprintf(stderr, "trimhack: no sound: %s\n", SDL_GetError());
        return;
    }
    fprintf(stderr, "trimhack: sound through %s, %d Hz, %d frames\n",
            SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?", have.freq, have.samples);
    SDL_PauseAudioDevice(dev, 0);
}

static void load_rules(void)
{
    FILE *f = fopen("sounds/sounds.txt", "r");
    char line[512];

    if (!f)
        return;
    while (fgets(line, sizeof line, f) && nrules < MAXRULES) {
        char *p = line, *name, *re;
        line[strcspn(line, "\r\n")] = 0;
        while (*p == ' ' || *p == '\t')
            p++;
        if (!*p || *p == '#')
            continue;
        name = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        if (!*p)
            continue;
        *p++ = 0;
        while (*p == ' ' || *p == '\t')
            p++;
        re = p;
        if (!*re || strlen(name) >= sizeof rules[0].snd)
            continue;
        if (*re == '@') { /* "<sound> @effect @effect ...": NetHack 5.0's effects */
            char *tok;
            for (tok = strtok(re, " \t"); tok && neffects < MAXEFFECTS; tok = strtok(NULL, " \t"))
                if (tok[0] == '@' && tok[1] && strlen(tok + 1) < sizeof effects[0].se) {
                    snprintf(effects[neffects].se, sizeof effects[0].se, "%s", tok + 1);
                    snprintf(effects[neffects].snd, sizeof effects[0].snd, "%s", name);
                    neffects++;
                }
            continue;
        }
        if (regcomp(&rules[nrules].re, re, REG_EXTENDED | REG_NOSUB) != 0) {
            fprintf(stderr, "trimhack: sounds.txt: bad pattern %s\n", re);
            continue;
        }
        snprintf(rules[nrules].snd, sizeof rules[nrules].snd, "%s", name);
        nrules++;
    }
    fclose(f);
}

int tui_audio_init(void)
{
    if (env_int("TRIMHACK_SOUND", 1) == 0)
        return 0;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "trimhack: no sound: %s\n", SDL_GetError());
        return 0;
    }
    audio_ok = 1;
    sound_log = env_int("TRIMHACK_SOUNDLOG", 0);
    load_rules();
    open_device();
    tui_audio_volumes();
    return dev != 0;
}

void tui_audio_quit(void)
{
    if (dev)
        SDL_CloseAudioDevice(dev), dev = 0;
}

void tui_audio_event(const SDL_Event *e)
{
    if (!audio_ok)
        return;
    if (e->type == SDL_AUDIODEVICEREMOVED && !e->adevice.iscapture && dev && e->adevice.which == dev) {
        fprintf(stderr, "trimhack: sound device gone, reopening\n");
        SDL_CloseAudioDevice(dev);
        dev = 0;
        memset(voices, 0, sizeof voices);
        open_device();
    } else if (e->type == SDL_AUDIODEVICEADDED && !e->adevice.iscapture && !dev)
        open_device();
}

void tui_audio_volumes(void)
{
    float s = tui_cfg.sfx / 10.0f, a = tui_cfg.amb / 10.0f;
    sfx_gain = s * s;
    amb_gain = a * a * 1.2f; /* the loops are levelled well under the effects */
}

/* ------------------------------------------------------------------ effects */
static int load_take(const char *path, Take *t)
{
    Uint8 *buf;
    Uint32 len;
    SDL_AudioSpec spec;
    SDL_AudioCVT cvt;

    if (!SDL_LoadWAV(path, &spec, &buf, &len))
        return 0;
    if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_F32SYS, 2, have.freq) < 0) {
        SDL_FreeWAV(buf);
        return 0;
    }
    cvt.len = (int) len;
    cvt.buf = (Uint8 *) malloc((size_t) len * cvt.len_mult);
    if (!cvt.buf) {
        SDL_FreeWAV(buf);
        return 0;
    }
    memcpy(cvt.buf, buf, len);
    SDL_FreeWAV(buf);
    if (cvt.needed && SDL_ConvertAudio(&cvt) < 0) {
        free(cvt.buf);
        return 0;
    }
    t->pcm = (float *) cvt.buf;
    t->frames = (cvt.needed ? cvt.len_cvt : cvt.len) / (int) (2 * sizeof(float));
    return 1;
}

/* a sound and its takes, loaded the first time it is played */
static Snd *get_snd(const char *name)
{
    char path[96];
    Snd *s;
    int i;

    for (i = 0; i < nsnds; i++)
        if (!strcmp(snds[i].name, name))
            return &snds[i];
    if (nsnds >= MAXSNDS)
        return NULL;
    s = &snds[nsnds++];
    snprintf(s->name, sizeof s->name, "%s", name);
    s->last = -1;
    for (i = 0; i < MAXTAKES; i++) {
        if (i == 0)
            snprintf(path, sizeof path, "sounds/%s.wav", name);
        else
            snprintf(path, sizeof path, "sounds/%s%d.wav", name, i + 1);
        if (!load_take(path, &s->take[s->ntakes])) {
            if (i == 0)
                fprintf(stderr, "trimhack: %s: %s\n", path, SDL_GetError());
            if (i > 0)
                break;
            continue;
        }
        s->ntakes++;
    }
    return s;
}

static void sfx_gain_at(const char *name, float gain)
{
    Snd *s;
    Take *t;
    int i, best = -1, k;
    Uint32 now = SDL_GetTicks();

    if (!dev || sfx_gain <= 0)
        return;
    s = get_snd(name);
    if (!s || !s->ntakes)
        return;
    if (s->started && now - s->started < 150)
        return; /* an effect and its message: one sound, not two */
    s->started = now;
    if (sound_log)
        fprintf(stderr, "trimhack: sound %s\n", name);
    k = rand() % s->ntakes; /* a take, not the last one again */
    if (s->ntakes > 1 && k == s->last)
        k = (k + 1) % s->ntakes;
    s->last = k;
    t = &s->take[k];
    SDL_LockAudioDevice(dev);
    for (i = 0; i < MAXVOICES; i++) {
        if (voices[i].pcm && voices[i].pos < have.freq / 20 && voices[i].frames == t->frames
            && voices[i].pcm == t->pcm) {
            best = -2; /* the same take just started: don't stack it */
            break;
        }
        if (!voices[i].pcm && best == -1)
            best = i;
    }
    if (best >= 0) {
        voices[best].pcm = t->pcm;
        voices[best].frames = t->frames;
        voices[best].pos = 0;
        voices[best].gain = gain;
        sounds_this_turn++;
    }
    SDL_UnlockAudioDevice(dev);
}

void tui_sfx(const char *name)
{
    sfx_gain_at(name, 1.0f);
}

int tui_sound_effect(const char *se, int volume)
{
    int i;
    if (sound_log)
        fprintf(stderr, "trimhack: effect %s %d\n", se, volume);
    if (!dev)
        return 0;
    for (i = 0; i < neffects; i++)
        if (!strcmp(effects[i].se, se)) {
            /* NetHack's volume is 0-100: quieter for far or soft sounds, never silent */
            float g = volume <= 0 || volume > 100 ? 1.0f : 0.4f + 0.6f * volume / 100.0f;
            sfx_gain_at(effects[i].snd, g);
            effect_at = SDL_GetTicks();
            return 1;
        }
    return 0;
}

void tui_sound_message(const char *msg)
{
    int i;
    if (!dev || !msg || sounds_this_turn >= 4) /* a flood of messages: not a flood of sounds */
        return;
    if (effect_at && SDL_GetTicks() - effect_at < 150)
        return; /* NetHack played this message's sound as an effect */
    for (i = 0; i < nrules; i++)
        if (regexec(&rules[i].re, msg, 0, NULL, 0) == 0) {
            tui_sfx(rules[i].snd);
            return;
        }
}

void tui_sound_turn(void)
{
    sounds_this_turn = 0;
}

void tui_ambience(int preset)
{
    int k;
    if (preset >= 0 && preset < AMB_COUNT && preset != amb_preset) {
        for (k = 0; k < NLOOPS; k++)
            if (presets[preset][k] > 0)
                load_loop(k);
        amb_preset = preset;
        fprintf(stderr, "trimhack: ambience %d\n", preset);
    }
}
