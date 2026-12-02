/* Trimhack: sound. Two parts, mixed in SDL's audio callback:
 *
 *  - effects: WAV files from sounds/ (made by tools/gensounds.py; replace any
 *    of them), started by name. sounds/sounds.txt says which message plays
 *    which sound; the game also starts some itself (stairs, level up, ...);
 *  - ambience: made live, never the same twice, no files: a cave's rumble and
 *    drips, the Mines' distant picks, Minetown's bells, Sokoban's chimes, the
 *    Oracle's fountains, Medusa's and the castle's water, Gehennom's fire and
 *    drone, wind in the quest and the towers, and the Planes. tui_ambience()
 *    picks one; the change fades over a couple of seconds.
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

#define MAXVOICES 10
#define MAXSNDS 48
#define MAXRULES 64
#define TAU 6.28318530718f

static SDL_AudioDeviceID dev;
static SDL_AudioSpec have;
static int audio_ok;

/* ------------------------------------------------------------------ effects */
typedef struct {
    char name[32];
    float *pcm; /* stereo, the device's rate; NULL: no such file */
    int frames;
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

/* ------------------------------------------------------------------ ambience */
enum { C_RUMBLE, C_WIND, C_WATER, C_DRONE, C_FIRE, C_PAD, C_DRIPS, C_CLINKS, C_BELLS, C_CRACKS, NC };
/* continuous parts: loudness 0..1; events (drips..cracks): how many a second */
static const float presets[AMB_COUNT][NC] = {
    /*               rumble wind water drone fire  pad  drips clinks bells cracks */
    [AMB_NONE] =     {0},
    [AMB_CAVE] =     {0.55, 0.00, 0.00, 0.00, 0.00, 0.00, 0.45, 0.00, 0.00, 0.0},
    [AMB_MINES] =    {0.70, 0.00, 0.00, 0.05, 0.00, 0.00, 0.20, 0.22, 0.00, 0.0},
    [AMB_TOWN] =     {0.35, 0.05, 0.00, 0.00, 0.00, 0.00, 0.10, 0.06, 0.10, 0.0},
    [AMB_SOKOBAN] =  {0.15, 0.20, 0.00, 0.00, 0.00, 0.08, 0.00, 0.00, 0.22, 0.0},
    [AMB_ORACLE] =   {0.25, 0.00, 0.45, 0.00, 0.00, 0.05, 0.40, 0.00, 0.03, 0.0},
    [AMB_WATER] =    {0.30, 0.05, 0.80, 0.00, 0.00, 0.00, 0.15, 0.00, 0.00, 0.0},
    [AMB_GEHENNOM] = {0.60, 0.00, 0.00, 0.45, 0.50, 0.00, 0.00, 0.00, 0.00, 7.0},
    [AMB_QUEST] =    {0.20, 0.50, 0.00, 0.05, 0.00, 0.00, 0.05, 0.00, 0.00, 0.0},
    [AMB_TOWER] =    {0.10, 0.75, 0.00, 0.25, 0.00, 0.00, 0.00, 0.00, 0.00, 0.0},
    [AMB_EARTH] =    {1.00, 0.00, 0.00, 0.20, 0.00, 0.00, 0.10, 0.10, 0.00, 0.0},
    [AMB_AIR] =      {0.00, 1.00, 0.00, 0.00, 0.00, 0.10, 0.00, 0.00, 0.05, 0.0},
    [AMB_FIRE] =     {0.30, 0.00, 0.00, 0.20, 0.90, 0.00, 0.00, 0.00, 0.00, 14.0},
    [AMB_ASTRAL] =   {0.00, 0.15, 0.00, 0.10, 0.00, 0.55, 0.00, 0.00, 0.15, 0.0},
};
static volatile int amb_preset = AMB_NONE;

typedef struct {
    int type; /* 0 free, 1 drip, 2 clink, 3 bell, 4 crack */
    float t, dur, f, ph[4], amp, pan, env;
} Ev;
#define MAXEV 20
static struct {
    float g[NC];
    unsigned rng;
    float br, rl1, rl2, rph;           /* rumble */
    float wl, wb, wph1, wph2, wph3;    /* wind (state-variable filter) */
    float al1, al2, aph1, aph2;        /* water */
    float dph[3], dph_am;              /* drone */
    float fl1, fph;                    /* fire's roar */
    float pph[8], pph_am;              /* pad */
    Ev ev[MAXEV];
    float *echo;
    int echo_n, echo_at;
    float elp;
} A;

static float frand(void) /* -1..1 */
{
    A.rng ^= A.rng << 13;
    A.rng ^= A.rng >> 17;
    A.rng ^= A.rng << 5;
    return (float) (A.rng & 0xFFFFFF) / 8388608.0f - 1.0f;
}

static float urand(void) /* 0..1 */
{
    return (frand() + 1.0f) * 0.5f;
}

static void ev_start(int type)
{
    static const float penta[] = {330.0f, 370.0f, 415.3f, 494.0f, 554.4f, 660.0f};
    int i;
    Ev *e = NULL;
    for (i = 0; i < MAXEV; i++)
        if (!A.ev[i].type) {
            e = &A.ev[i];
            break;
        }
    if (!e)
        return;
    memset(e, 0, sizeof *e);
    e->type = type;
    e->pan = urand();
    switch (type) {
    case 1: e->f = 1300 + 1500 * urand(); e->dur = 0.25f; e->amp = 0.20f + 0.15f * urand(); break;
    case 2: e->f = 850 + 600 * urand(); e->dur = 0.6f; e->amp = 0.10f + 0.06f * urand(); break;
    case 3: e->f = penta[(int) (urand() * 5.99f)] * (urand() < 0.3f ? 0.5f : 1.0f); e->dur = 3.0f;
            e->amp = 0.08f + 0.04f * urand(); break;
    case 4: e->dur = 0.03f; e->amp = 0.25f + 0.35f * urand(); break;
    }
}

/* one event's sample; *send: what goes to the echo */
static float ev_sample(Ev *e, float dt)
{
    float v = 0, env;
    int k;
    switch (e->type) {
    case 1: { /* a drip: a quick upward plink */
        float f = e->f * (1.0f + 0.5f * (e->t < 0.03f ? e->t / 0.03f : 1.0f));
        env = expf(-e->t / 0.05f);
        e->ph[0] += TAU * f * dt;
        v = sinf(e->ph[0]) * env;
        break;
    }
    case 2: { /* a clink: metal, inharmonic */
        static const float r[3] = {1.0f, 2.76f, 5.4f}, g[3] = {1.0f, 0.45f, 0.2f};
        env = expf(-e->t / 0.12f);
        for (k = 0; k < 3; k++) {
            e->ph[k] += TAU * e->f * r[k] * dt;
            v += sinf(e->ph[k]) * g[k] * expf(-e->t * r[k] * 3.0f);
        }
        v *= env;
        break;
    }
    case 3: { /* a bell */
        static const float r[4] = {1.0f, 2.0f, 3.01f, 4.2f}, g[4] = {1.0f, 0.5f, 0.3f, 0.15f};
        for (k = 0; k < 4; k++) {
            e->ph[k] += TAU * e->f * r[k] * dt;
            v += sinf(e->ph[k]) * g[k] * expf(-e->t * (0.6f + r[k] * 0.5f));
        }
        v *= e->t < 0.005f ? e->t / 0.005f : 1.0f;
        break;
    }
    case 4: /* a crackle */
        v = frand() * expf(-e->t / 0.004f);
        break;
    }
    for (k = 0; k < 4; k++)
        if (e->ph[k] > TAU)
            e->ph[k] -= TAU;
    e->t += dt;
    if (e->t >= e->dur)
        e->type = 0;
    return v * e->amp;
}

static void ambience(float *out, int frames, int rate)
{
    const float *tg = presets[amb_preset >= 0 && amb_preset < AMB_COUNT ? amb_preset : 0];
    float dt = 1.0f / rate, slew = 1.0f / (2.5f * rate), vol = amb_gain;
    float arum = 1 - expf(-TAU * 90.0f / rate), awat = 1 - expf(-TAU * 650.0f / rate);
    float afire = 1 - expf(-TAU * 220.0f / rate);
    int i, k, any = 0;

    for (k = 0; k < NC; k++)
        any |= A.g[k] > 1e-4f || tg[k] > 0;
    if (!any || vol <= 0)
        return;
    for (i = 0; i < frames; i++) {
        float m = 0, l = 0, r = 0, send = 0, w = frand();
        for (k = 0; k < NC; k++)
            A.g[k] += (tg[k] - A.g[k]) * slew;
        if (A.g[C_RUMBLE] > 1e-4f) { /* low rumble, slowly breathing */
            A.br = A.br * 0.996f + w * 0.05f;
            A.rl1 += arum * (A.br - A.rl1);
            A.rl2 += arum * (A.rl1 - A.rl2);
            A.rph += TAU * 0.07f * dt;
            m += A.rl2 * 5.0f * (0.75f + 0.25f * sinf(A.rph)) * A.g[C_RUMBLE];
        }
        if (A.g[C_WIND] > 1e-4f) { /* wind: a band of noise wandering in pitch */
            float fc, f, amp;
            A.wph1 += TAU * 0.09f * dt;
            A.wph2 += TAU * 0.23f * dt;
            A.wph3 += TAU * 0.05f * dt;
            fc = 520 + 330 * sinf(A.wph1) + 140 * sinf(A.wph2);
            f = 2 * sinf(3.14159f * fc / rate);
            A.wl += f * A.wb;
            A.wb += f * (w - A.wl - 0.35f * A.wb);
            amp = 0.35f + 0.65f * sinf(A.wph3) * sinf(A.wph3);
            m += A.wb * 0.5f * amp * A.g[C_WIND];
        }
        if (A.g[C_WATER] > 1e-4f) { /* water lapping */
            float lap;
            A.al1 += awat * (w - A.al1);
            A.al2 += awat * (A.al1 - A.al2);
            A.aph1 += TAU * 0.19f * dt;
            A.aph2 += TAU * 0.31f * dt;
            lap = sinf(A.aph1) + 0.6f * sinf(A.aph2);
            lap = lap > 0 ? lap * lap * 0.45f : 0;
            m += A.al2 * 2.2f * (0.25f + lap) * A.g[C_WATER];
        }
        if (A.g[C_DRONE] > 1e-4f) { /* a deep drone, a fifth and an octave */
            A.dph[0] += TAU * 55.0f * dt;
            A.dph[1] += TAU * 82.65f * dt;
            A.dph[2] += TAU * 110.4f * dt;
            A.dph_am += TAU * 0.11f * dt;
            m += (0.5f * sinf(A.dph[0]) + 0.3f * sinf(A.dph[1]) + 0.15f * sinf(A.dph[2]))
                 * (0.7f + 0.3f * sinf(A.dph_am)) * 0.35f * A.g[C_DRONE];
        }
        if (A.g[C_FIRE] > 1e-4f) { /* the roar of fire */
            A.fl1 += afire * (w - A.fl1);
            A.fph += TAU * 0.4f * dt;
            m += A.fl1 * 2.5f * (0.6f + 0.4f * sinf(A.fph)) * A.g[C_FIRE];
        }
        if (A.g[C_PAD] > 1e-4f) { /* a high, slow chord */
            static const float pf[8] = {220.0f, 220.9f, 329.6f, 330.4f, 493.9f, 494.6f, 659.3f, 660.5f};
            float p = 0;
            for (k = 0; k < 8; k++) {
                A.pph[k] += TAU * pf[k] * dt;
                if (A.pph[k] > TAU)
                    A.pph[k] -= TAU;
                p += sinf(A.pph[k]);
            }
            A.pph_am += TAU * 0.06f * dt;
            m += p * 0.05f * (0.6f + 0.4f * sinf(A.pph_am)) * A.g[C_PAD];
        }
        /* events: started at random, at the preset's rate */
        if (urand() * rate < A.g[C_DRIPS])
            ev_start(1);
        if (urand() * rate < A.g[C_CLINKS])
            ev_start(2);
        if (urand() * rate < A.g[C_BELLS])
            ev_start(3);
        if (urand() * rate < A.g[C_CRACKS])
            ev_start(4);
        for (k = 0; k < MAXEV; k++)
            if (A.ev[k].type) {
                float v = ev_sample(&A.ev[k], dt);
                l += v * (1 - A.ev[k].pan);
                r += v * A.ev[k].pan;
                send += v;
            }
        /* a cave's echo: dark and a little long */
        if (A.echo) {
            float d = A.echo[A.echo_at];
            A.elp += 0.25f * (d - A.elp);
            A.echo[A.echo_at] = send + A.elp * 0.45f;
            if (++A.echo_at >= A.echo_n)
                A.echo_at = 0;
            m += A.elp * 0.5f;
        }
        for (k = 0; k < 3; k++) /* keep the phases small */
            if (A.dph[k] > TAU)
                A.dph[k] -= TAU;
        if (A.rph > TAU) A.rph -= TAU;
        if (A.wph1 > TAU) A.wph1 -= TAU;
        if (A.wph2 > TAU) A.wph2 -= TAU;
        if (A.wph3 > TAU) A.wph3 -= TAU;
        if (A.aph1 > TAU) A.aph1 -= TAU;
        if (A.aph2 > TAU) A.aph2 -= TAU;
        if (A.dph_am > TAU) A.dph_am -= TAU;
        if (A.fph > TAU) A.fph -= TAU;
        if (A.pph_am > TAU) A.pph_am -= TAU;
        out[2 * i] += (m + l) * vol;
        out[2 * i + 1] += (m + r) * vol;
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
    if (!A.echo) {
        A.echo_n = have.freq * 31 / 100;
        A.echo = (float *) calloc(A.echo_n, sizeof(float));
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
    A.rng = 0x9E3779B9u;
    if (env_int("TRIMHACK_SOUND", 1) == 0)
        return 0;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "trimhack: no sound: %s\n", SDL_GetError());
        return 0;
    }
    audio_ok = 1;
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
    amb_gain = a * a * 0.4f; /* under the effects */
}

/* ------------------------------------------------------------------ effects */
static Snd *get_snd(const char *name)
{
    char path[96];
    Uint8 *buf;
    Uint32 len;
    SDL_AudioSpec spec;
    SDL_AudioCVT cvt;
    Snd *s;
    int i;

    for (i = 0; i < nsnds; i++)
        if (!strcmp(snds[i].name, name))
            return &snds[i];
    if (nsnds >= MAXSNDS)
        return NULL;
    s = &snds[nsnds++];
    snprintf(s->name, sizeof s->name, "%s", name);
    snprintf(path, sizeof path, "sounds/%s.wav", name);
    if (!SDL_LoadWAV(path, &spec, &buf, &len)) {
        fprintf(stderr, "trimhack: %s: %s\n", path, SDL_GetError());
        return s;
    }
    if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_F32SYS, 2, have.freq) < 0) {
        SDL_FreeWAV(buf);
        return s;
    }
    cvt.len = (int) len;
    cvt.buf = (Uint8 *) malloc((size_t) len * cvt.len_mult);
    if (!cvt.buf) {
        SDL_FreeWAV(buf);
        return s;
    }
    memcpy(cvt.buf, buf, len);
    SDL_FreeWAV(buf);
    if (cvt.needed && SDL_ConvertAudio(&cvt) < 0) {
        free(cvt.buf);
        return s;
    }
    s->pcm = (float *) cvt.buf;
    s->frames = (cvt.needed ? cvt.len_cvt : cvt.len) / (int) (2 * sizeof(float));
    return s;
}

void tui_sfx(const char *name)
{
    Snd *s;
    int i, best = -1;

    if (!dev || sfx_gain <= 0)
        return;
    s = get_snd(name);
    if (!s || !s->pcm)
        return;
    SDL_LockAudioDevice(dev);
    for (i = 0; i < MAXVOICES; i++) {
        if (voices[i].pcm == s->pcm && voices[i].pos < have.freq / 20) {
            best = -2; /* the same sound just started: don't stack it */
            break;
        }
        if (!voices[i].pcm && best == -1)
            best = i;
    }
    if (best >= 0) {
        voices[best].pcm = s->pcm;
        voices[best].frames = s->frames;
        voices[best].pos = 0;
        voices[best].gain = 1.0f;
        sounds_this_turn++;
    }
    SDL_UnlockAudioDevice(dev);
}

void tui_sound_message(const char *msg)
{
    int i;
    if (!dev || !msg || sounds_this_turn >= 4) /* a flood of messages: not a flood of sounds */
        return;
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
    if (preset >= 0 && preset < AMB_COUNT && preset != amb_preset) {
        amb_preset = preset;
        fprintf(stderr, "trimhack: ambience %d\n", preset);
    }
}
