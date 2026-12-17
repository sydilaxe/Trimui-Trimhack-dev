/* Trimhack: input. The TrimUI's buttons come from brick_input (MustardOS's
 * muOS-Keys, raw joystick numbers, so A stays A whatever the layout setting).
 * A keyboard works too (desktop builds, or a USB keyboard on the device),
 * and any other game controller when no muOS-Keys pad is there.
 *
 * The d-pad and the Brick Pro's left stick give 8 directions: two d-pad
 * directions pressed together (within CHORD_MS) make a diagonal. A held
 * direction repeats. */
#include "tui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHORD_MS 55
#define REPEAT_FIRST_MS 330
#define REPEAT_MS 115

const int tui_dx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
const int tui_dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

enum { DB_U = 1, DB_D = 2, DB_L = 4, DB_R = 8 };

static int held[BI_COUNT];
static int pad_bits, stick_bits, key_bits, gc_bits;
static int dir_pending;      /* pressed, not yet sent (waiting for a chord) */
static Uint32 chord_at, repeat_at;
static int last_bits;
/* the Brick Pro's right stick pans the map: TEV_PAN, faster when pushed further */
static int rs_dir = -1, rs_fast;
static Uint32 pan_at;

#define QN 64
static Tev q[QN];
static int qh, qt;

static SDL_GameController *gcs[4];
void (*tui_quit_hook)(void);

static void qpush(Tev e)
{
    int n = (qt + 1) % QN;
    if (n != qh) {
        q[qt] = e;
        qt = n;
    }
}

static int bits_dir(int b)
{
    switch (b) {
    case DB_U: return TDIR_N;
    case DB_U | DB_R: return TDIR_NE;
    case DB_R: return TDIR_E;
    case DB_D | DB_R: return TDIR_SE;
    case DB_D: return TDIR_S;
    case DB_D | DB_L: return TDIR_SW;
    case DB_L: return TDIR_W;
    case DB_U | DB_L: return TDIR_NW;
    }
    return -1;
}

static int all_bits(void)
{
    return pad_bits | stick_bits | key_bits | gc_bits;
}

static void emit_dir(int bits, int rep)
{
    Tev e;
    int d = bits_dir(bits);
    if (d < 0)
        return;
    memset(&e, 0, sizeof e);
    e.type = TEV_DIR;
    e.dir = d;
    e.repeat = rep;
    qpush(e);
}

static void dir_changed(int before)
{
    int now = all_bits();
    Uint32 t = SDL_GetTicks();

    if (!now) {
        if (dir_pending && before)
            emit_dir(before, 0); /* a quick tap */
        dir_pending = 0;
        return;
    }
    if (!before) {
        dir_pending = 1;
        chord_at = t + CHORD_MS;
        last_bits = now;
        return;
    }
    last_bits = now;
    if (dir_pending && bits_dir(now) >= 0 && (now & (DB_U | DB_D)) && (now & (DB_L | DB_R))) {
        dir_pending = 0; /* the diagonal is complete: send it now */
        emit_dir(now, 0);
        repeat_at = t + REPEAT_FIRST_MS;
    }
}

static void timers(void)
{
    Uint32 t = SDL_GetTicks();
    int now = all_bits();

    if (rs_dir >= 0 && SDL_TICKS_PASSED(t, pan_at)) {
        Tev e;
        memset(&e, 0, sizeof e);
        e.type = TEV_PAN;
        e.dir = rs_dir;
        qpush(e);
        pan_at = t + (rs_fast ? 45 : 120);
    }

    if (!now)
        return;
    if (dir_pending) {
        if (SDL_TICKS_PASSED(t, chord_at)) {
            dir_pending = 0;
            emit_dir(now, 0);
            repeat_at = t + REPEAT_FIRST_MS;
        }
    } else if (SDL_TICKS_PASSED(t, repeat_at)) {
        emit_dir(now, 1);
        repeat_at = t + REPEAT_MS;
    }
}

static int next_deadline(void)
{
    Uint32 t = SDL_GetTicks();
    Sint32 d = -1, p;

    if (all_bits()) {
        d = (Sint32) ((dir_pending ? chord_at : repeat_at) - t);
        if (d < 0)
            d = 0;
    }
    if (rs_dir >= 0) {
        p = (Sint32) (pan_at - t);
        if (p < 0)
            p = 0;
        if (d < 0 || p < d)
            d = p;
    }
    return d;
}

static void right_stick(float x, float y)
{
    float m = sqrtf(x * x + y * y);
    int was = rs_dir;

    if (m > 0.3f) {
        float a = atan2f(y, x);
        int sector = (int) floorf((a + (float) M_PI / 8) / ((float) M_PI / 4));
        static const int sd[8] = {TDIR_E, TDIR_NE, TDIR_N, TDIR_NW, TDIR_W, TDIR_SW, TDIR_S, TDIR_SE};
        rs_dir = sd[((sector % 8) + 8) % 8];
        rs_fast = m > 0.85f;
        if (was < 0)
            pan_at = SDL_GetTicks(); /* move at once */
    } else
        rs_dir = -1;
}

static void button(int b, int down)
{
    int before = all_bits();
    Tev e;

    if (b < 0 || b >= BI_COUNT)
        return;
    held[b] = down;
    switch (b) {
    case BI_UP: pad_bits = down ? pad_bits | DB_U : pad_bits & ~DB_U; dir_changed(before); return;
    case BI_DOWN: pad_bits = down ? pad_bits | DB_D : pad_bits & ~DB_D; dir_changed(before); return;
    case BI_LEFT: pad_bits = down ? pad_bits | DB_L : pad_bits & ~DB_L; dir_changed(before); return;
    case BI_RIGHT: pad_bits = down ? pad_bits | DB_R : pad_bits & ~DB_R; dir_changed(before); return;
    }
    if (!down)
        return;
    memset(&e, 0, sizeof e);
    e.type = TEV_BTN;
    e.btn = b;
    qpush(e);
}

static void stick(float x, float y)
{
    int before = all_bits(), b = 0;
    float m = sqrtf(x * x + y * y);

    if (m > 0.5f) {
        float a = atan2f(y, x); /* y up */
        int sector = (int) floorf((a + (float) M_PI / 8) / ((float) M_PI / 4));
        sector = ((sector % 8) + 8) % 8; /* 0 = east, counter-clockwise */
        static const int sb[8] = {DB_R, DB_U | DB_R, DB_U, DB_U | DB_L, DB_L, DB_D | DB_L, DB_D, DB_D | DB_R};
        b = sb[sector];
    } else if (m > 0.35f) {
        b = stick_bits; /* hysteresis */
    }
    if (b != stick_bits) {
        stick_bits = b;
        dir_changed(before);
    }
}

static void key(int k)
{
    Tev e;
    memset(&e, 0, sizeof e);
    e.type = TEV_KEY;
    e.key = k;
    qpush(e);
}

static void keyboard(const SDL_KeyboardEvent *k, int down)
{
    int sym = k->keysym.sym, before = all_bits(), bit = 0;

    switch (sym) {
    case SDLK_UP: bit = DB_U; break;
    case SDLK_DOWN: bit = DB_D; break;
    case SDLK_LEFT: bit = DB_L; break;
    case SDLK_RIGHT: bit = DB_R; break;
    }
    if (bit) {
        key_bits = down ? key_bits | bit : key_bits & ~bit;
        dir_changed(before);
        return;
    }
    {
        static const struct { int sym, b; } km[] = {
            {SDLK_RETURN, BI_A}, {SDLK_KP_ENTER, BI_A}, {SDLK_ESCAPE, BI_B}, {SDLK_TAB, BI_X},
            {SDLK_INSERT, BI_Y}, {SDLK_PAGEUP, BI_L1}, {SDLK_PAGEDOWN, BI_R1}, {SDLK_HOME, BI_L2},
            {SDLK_END, BI_R2}, {SDLK_F1, BI_F1}, {SDLK_F2, BI_F2}, {SDLK_F9, BI_SELECT},
            {SDLK_F10, BI_START}, {SDLK_F12, BI_MENU},
        };
        size_t i;
        for (i = 0; i < sizeof km / sizeof km[0]; i++)
            if (km[i].sym == sym) {
                button(km[i].b, down);
                return;
            }
    }
    if (!down || k->repeat > 1)
        return;
    if (sym == SDLK_BACKSPACE)
        key('\b');
    else if ((k->keysym.mod & KMOD_CTRL) && sym >= 'a' && sym <= 'z')
        key(sym - 'a' + 1);
    else if ((k->keysym.mod & KMOD_ALT) && sym >= 'a' && sym <= 'z')
        key(0x80 | sym);
}

/* another game controller (desktop, other devices): only when no muOS-Keys */
static void gamecontroller(const SDL_Event *e)
{
    int before = all_bits(), b = -1, bit = 0, down;
    static int trig[2];

    if (bi_pad_kind() >= 0)
        return;
    if (e->type == SDL_CONTROLLERAXISMOTION) {
        int ax = e->caxis.axis, v = e->caxis.value;
        static float lx, ly;
        if (ax == SDL_CONTROLLER_AXIS_TRIGGERLEFT || ax == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
            int i = ax == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
            int on = trig[i] ? v > 8192 : v > 16384;
            if (on != trig[i]) {
                trig[i] = on;
                button(i ? BI_R2 : BI_L2, on);
            }
        } else if (ax == SDL_CONTROLLER_AXIS_RIGHTX || ax == SDL_CONTROLLER_AXIS_RIGHTY) {
            static float rx, ry;
            if (ax == SDL_CONTROLLER_AXIS_RIGHTX)
                rx = v / 32767.0f;
            else
                ry = -v / 32767.0f;
            right_stick(rx, ry);
        } else if (ax == SDL_CONTROLLER_AXIS_LEFTX || ax == SDL_CONTROLLER_AXIS_LEFTY) {
            if (ax == SDL_CONTROLLER_AXIS_LEFTX)
                lx = v / 32767.0f;
            else
                ly = -v / 32767.0f;
            stick(lx, ly);
        }
        return;
    }
    down = e->type == SDL_CONTROLLERBUTTONDOWN;
    switch (e->cbutton.button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: bit = DB_U; break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: bit = DB_D; break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: bit = DB_L; break;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: bit = DB_R; break;
    case SDL_CONTROLLER_BUTTON_A: b = BI_B; break; /* Nintendo-style: A on the right */
    case SDL_CONTROLLER_BUTTON_B: b = BI_A; break;
    case SDL_CONTROLLER_BUTTON_X: b = BI_Y; break;
    case SDL_CONTROLLER_BUTTON_Y: b = BI_X; break;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: b = BI_L1; break;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: b = BI_R1; break;
    case SDL_CONTROLLER_BUTTON_BACK: b = BI_SELECT; break;
    case SDL_CONTROLLER_BUTTON_START: b = BI_START; break;
    case SDL_CONTROLLER_BUTTON_GUIDE: b = BI_MENU; break;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: b = BI_L3; break;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: b = BI_R3; break;
    }
    if (bit) {
        gc_bits = down ? gc_bits | bit : gc_bits & ~bit;
        dir_changed(before);
    } else if (b >= 0)
        button(b, down);
}

static void open_gamecontrollers(void)
{
    int i, n = 0;

    for (i = 0; i < 4; i++)
        if (gcs[i])
            SDL_GameControllerClose(gcs[i]), gcs[i] = NULL;
    for (i = 0; i < SDL_NumJoysticks() && n < 4; i++)
        if (SDL_IsGameController(i))
            gcs[n++] = SDL_GameControllerOpen(i);
}

static void handle(const SDL_Event *e)
{
    BiEvent be[8];
    int i, n;

    tui_gfx_event(e);
    if (e->type == SDL_AUDIODEVICEADDED || e->type == SDL_AUDIODEVICEREMOVED) {
        tui_audio_event(e);
        return;
    }
    switch (e->type) {
    case SDL_QUIT: {
        Tev t;
        static int once;
        if (!once++ && tui_quit_hook)
            tui_quit_hook();
        memset(&t, 0, sizeof t);
        t.type = TEV_QUIT;
        qpush(t);
        return;
    }
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        keyboard(&e->key, e->type == SDL_KEYDOWN);
        return;
    case SDL_TEXTINPUT: {
        const unsigned char *s = (const unsigned char *) e->text.text;
        for (; *s; s++)
            if (*s >= 32 && *s < 127)
                key(*s);
        return;
    }
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
    case SDL_CONTROLLERAXISMOTION:
        gamecontroller(e);
        return;
    case SDL_JOYDEVICEADDED:
    case SDL_JOYDEVICEREMOVED:
        n = bi_event(e, be, 8);
        open_gamecontrollers();
        return;
    }
    n = bi_event(e, be, 8);
    for (i = 0; i < n; i++) {
        if (be[i].type == BI_EV_BUTTON)
            button(be[i].button, be[i].down);
        else if (be[i].stick == 0)
            stick(be[i].x, be[i].y);
        else
            right_stick(be[i].x, be[i].y);
    }
}

void tui_input_init(void)
{
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    bi_init("TRIMHACK");
    bi_open_joysticks();
    open_gamecontrollers();
    SDL_StartTextInput();
}

/* Testing without a device: TRIMHACK_SCRIPT=file plays a list of inputs,
 * one per word: A B X Y L1 R1 L2 R2 F1 F2 SELECT START MENU, N NE E SE S SW
 * W NW (directions), k:c (a key; k:^F a control key), shot:name (canvas to name.bmp), quit,
 * hold (stop reading: wait for real input), pan:<dir> (right stick), wait:ms. */
static FILE *script;
static int script_next(Tev *ev)
{
    static const char *const dn[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    char w[128];
    int i;

    if (!script) {
        const char *p = getenv("TRIMHACK_SCRIPT");
        static int tried;
        if (tried || !p)
            return 0;
        tried = 1;
        if (!(script = fopen(p, "r")))
            return 0;
    }
    for (;;) {
        if (fscanf(script, "%127s", w) != 1) {
            /* the end: as if MustardOS closed the game (SIGTERM becomes this) */
            SDL_Event q;
            fclose(script);
            script = NULL;
            memset(&q, 0, sizeof q);
            q.type = SDL_QUIT;
            SDL_PushEvent(&q);
            return 0;
        }
        memset(ev, 0, sizeof *ev);
        if (!strncmp(w, "shot:", 5)) {
            char path[160];
            SDL_Surface *s = SDL_CreateRGBSurfaceFrom(tui_px, tui_W, tui_H, 32, tui_W * 4, 0x00FF0000,
                                                      0x0000FF00, 0x000000FF, 0);
            snprintf(path, sizeof path, "%s.bmp", w + 5);
            if (s) {
                SDL_SaveBMP(s, path);
                SDL_FreeSurface(s);
            }
            continue;
        }
        if (!strncmp(w, "wait:", 5)) { /* let time pass (a background check, say) */
            SDL_Delay((Uint32) atoi(w + 5));
            ev->type = TEV_NONE;
            return 1;
        }
        if (!strncmp(w, "pan:", 4)) {
            for (i = 0; i < 8; i++)
                if (!strcmp(w + 4, dn[i])) {
                    ev->type = TEV_PAN;
                    ev->dir = i;
                    return 1;
                }
        }
        if (!strncmp(w, "k:", 2)) {
            ev->type = TEV_KEY;
            ev->key = (unsigned char) w[2];
            if (w[2] == '^' && w[3]) /* k:^F: a control key */
                ev->key = w[3] & 0x1f;
            return 1;
        }
        if (!strcmp(w, "hold")) { /* stop here: wait for real input (or a signal) */
            fclose(script);
            script = NULL;
            return 0;
        }
        if (!strcmp(w, "quit")) {
            ev->type = TEV_QUIT;
            return 1;
        }
        for (i = 0; i < 8; i++)
            if (!strcmp(w, dn[i])) {
                ev->type = TEV_DIR;
                ev->dir = i;
                return 1;
            }
        for (i = 0; i < BI_COUNT; i++)
            if (!strcmp(w, bi_button_names[i])) {
                ev->type = TEV_BTN;
                ev->btn = i;
                return 1;
            }
        fprintf(stderr, "script: what is %s?\n", w);
    }
}

int tui_wait(Tev *ev, int timeout_ms)
{
    Uint32 start = SDL_GetTicks();
    SDL_Event e;

    static int script_done;
    if (!script_done && getenv("TRIMHACK_SCRIPT")) {
        if (script_next(ev))
            return 1;
        script_done = 1;
    }
    if (0)
        return 1;

    for (;;) {
        int wait, dl, idle;
        timers();
        if (qh != qt) {
            *ev = q[qh];
            qh = (qh + 1) % QN;
            return 1;
        }
        wait = timeout_ms;
        if (timeout_ms >= 0) {
            Sint32 left = (Sint32) (start + timeout_ms - SDL_GetTicks());
            if (left <= 0)
                return 0;
            wait = left;
        }
        dl = next_deadline();
        if (dl >= 0 && (wait < 0 || dl < wait))
            wait = dl;
        dl = tui_gfx_tick();
        if (dl >= 0 && (wait < 0 || dl < wait))
            wait = dl;
        idle = wait < 0;
        if (idle)
            wait = 1000; /* wake now and then anyway */
        if (SDL_WaitEventTimeout(&e, wait)) {
            handle(&e);
            while (SDL_PollEvent(&e))
                handle(&e);
        } else if (idle && qh == qt) {
            /* a second with nothing: a tick, so screens can show what changed
             * meanwhile (the update check, say); everyone ignores TEV_NONE */
            memset(ev, 0, sizeof *ev);
            ev->type = TEV_NONE;
            return 1;
        }
    }
}

int tui_held(int b)
{
    return b >= 0 && b < BI_COUNT && held[b];
}

void tui_input_flush(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e))
        handle(&e);
    qh = qt = 0;
    dir_pending = 0;
    /* a direction still held must be pressed again before it repeats */
    repeat_at = SDL_GetTicks() + 100000;
}
