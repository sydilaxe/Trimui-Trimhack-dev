/* Trimhack: the screen. Everything is drawn into one ARGB8888 canvas in
 * memory and copied to a streaming texture on present, the way the sydilaxe
 * MustardOS apps do it (see Trimui-Brick-Resources docs/mustardos.md):
 *  - every pixel written is opaque (MustardOS shows the alpha channel);
 *  - the renderer is rebuilt when SDL says it was reset, when a draw fails,
 *    and 2.5 s after the Brick Pro's screen wake script ran.
 * Text is drawn with stb_truetype from DejaVuSansMono.ttf. */
#define _GNU_SOURCE
#include "tui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

int tui_W = 1024, tui_H = 768;
Uint32 *tui_px;

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int screen_reset, draw_fails;
static Uint32 last_rebuild;

const Uint32 tui_palette[16] = {
    TUI_RGB(96, 110, 220),  /* black: shown as dark blue, else invisible */
    TUI_RGB(214, 56, 56),   /* red */
    TUI_RGB(40, 180, 70),   /* green */
    TUI_RGB(190, 135, 50),  /* brown */
    TUI_RGB(60, 100, 240),  /* blue */
    TUI_RGB(190, 70, 190),  /* magenta */
    TUI_RGB(30, 170, 190),  /* cyan */
    TUI_RGB(190, 190, 190), /* gray */
    TUI_RGB(190, 190, 190), /* no color */
    TUI_RGB(255, 150, 30),  /* orange */
    TUI_RGB(90, 240, 90),   /* bright green */
    TUI_RGB(255, 240, 70),  /* yellow */
    TUI_RGB(100, 160, 255), /* bright blue */
    TUI_RGB(255, 110, 255), /* bright magenta */
    TUI_RGB(90, 240, 240),  /* bright cyan */
    TUI_RGB(255, 255, 255), /* white */
};

/* ------------------------------------------------------------------ renderer */
static void make_screen(int renderer)
{
    if (tex)
        SDL_DestroyTexture(tex), tex = NULL;
    if (renderer) {
        if (ren)
            SDL_DestroyRenderer(ren);
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
        if (!ren)
            ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    }
    tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, tui_W, tui_H)
              : NULL;
    if (tex)
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
    last_rebuild = SDL_GetTicks();
}

/* MustardOS, Brick Pro: the screen can stay dark once the window opens.
 * Run wake_screen.sh (double fork, never waited for). */
static void screen_wake(void)
{
    const char *cmd = getenv("TRIMHACK_SCREEN_WAKE");
    pid_t p;

    if (!cmd || !*cmd)
        return;
    p = fork();
    if (p == 0) {
        if (fork() == 0) {
            execl("/bin/sh", "sh", cmd, (char *) NULL);
            _exit(127);
        }
        _exit(0);
    }
    if (p > 0)
        waitpid(p, NULL, 0);
}

void tui_gfx_event(const SDL_Event *e)
{
    if (e->type == SDL_RENDER_TARGETS_RESET)
        screen_reset = screen_reset > 1 ? screen_reset : 1;
    else if (e->type == SDL_RENDER_DEVICE_RESET)
        screen_reset = 2;
    else if (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_EXPOSED)
        tui_present();
}

static void present_now(void)
{
    int bad;

    if (!win)
        return;
    if (screen_reset)
        make_screen(screen_reset == 2), screen_reset = 0;
    bad = !tex || SDL_UpdateTexture(tex, NULL, tui_px, tui_W * 4) < 0;
    if (ren) {
        SDL_RenderClear(ren);
        bad |= !tex || SDL_RenderCopy(ren, tex, NULL, NULL) < 0;
        SDL_RenderPresent(ren);
    } else
        bad = 1;
    if (bad && SDL_GetTicks() - last_rebuild > 1000)
        make_screen(++draw_fails > 2 || !ren);
}

void tui_present(void)
{
    present_now();
}

/* The Brick Pro's screen wake, timed from when the window opened (the game
 * draws only when something changes, so counting frames could leave the
 * screen dark until a button was pressed): wake_screen.sh at WAKE_MS, then
 * the renderer rebuilt and the picture shown again 2.5 s later. tui_wait
 * calls this; it returns the ms until it next has work, or -1. */
#define WAKE_MS 400
#define REBUILD_MS (WAKE_MS + 2500)
static Uint32 opened_at;
static int wake_stage; /* 0 not yet, 1 woken, 2 rebuilt (done) */

int tui_gfx_tick(void)
{
    Uint32 t;
    const char *w = getenv("TRIMHACK_SCREEN_WAKE");

    if (!win || !w || !*w || wake_stage >= 2)
        return -1;
    t = SDL_GetTicks() - opened_at;
    if (wake_stage == 0) {
        if (t < WAKE_MS)
            return (int) (WAKE_MS - t);
        present_now(); /* something on screen to wake to */
        screen_wake();
        fprintf(stderr, "trimhack: screen wake run\n");
        wake_stage = 1;
    }
    if (t < REBUILD_MS)
        return (int) (REBUILD_MS - t);
    make_screen(1);
    present_now();
    fprintf(stderr, "trimhack: renderer rebuilt after the screen wake\n");
    wake_stage = 2;
    return -1;
}

/* ------------------------------------------------------------------ fonts */
static stbtt_fontinfo font;
static unsigned char *font_data;
static int f_ascent, f_descent, f_adv;

typedef struct {
    int key_size, cp; /* key_size 0: empty slot */
    short w, h, xoff, yoff;
    unsigned char *bmp;
} Glyph;
#define GCACHE 8192
static Glyph gcache[GCACHE];
static int gcache_used;

static int load_font(void)
{
    const char *path = getenv("TRIMHACK_FONT");
    FILE *f;
    long n;
    int lsb;

    if (!path)
        path = "DejaVuSansMono.ttf";
    f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "trimhack: cannot open font %s\n", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    font_data = malloc(n);
    if (!font_data || fread(font_data, 1, n, f) != (size_t) n) {
        fclose(f);
        return 0;
    }
    fclose(f);
    if (!stbtt_InitFont(&font, font_data, stbtt_GetFontOffsetForIndex(font_data, 0))) {
        fprintf(stderr, "trimhack: bad font %s\n", path);
        return 0;
    }
    stbtt_GetFontVMetrics(&font, &f_ascent, &f_descent, NULL);
    stbtt_GetCodepointHMetrics(&font, 'M', &f_adv, &lsb);
    return 1;
}

static float fscale(int size)
{
    return stbtt_ScaleForPixelHeight(&font, (float) size);
}

int tui_advance(int size)
{
    int a = (int) (f_adv * fscale(size) + 0.5f);
    return a < 1 ? 1 : a;
}

int tui_line(int size)
{
    return size + size / 6 + 1;
}

int tui_size_for_cell(int cw, int ch)
{
    int s;

    for (s = ch; s > 6; s--)
        if (tui_advance(s) <= cw)
            break;
    return s;
}

static Glyph *get_glyph(int size, int cp)
{
    unsigned h = ((unsigned) size * 2654435761u) ^ ((unsigned) cp * 40503u);
    int i, w, hh, xo, yo;
    Glyph *g;
    float sc;

    for (i = 0; i < GCACHE; i++) {
        g = &gcache[(h + i) & (GCACHE - 1)];
        if (!g->key_size)
            break;
        if (g->key_size == size && g->cp == cp)
            return g;
    }
    if (gcache_used > GCACHE * 3 / 4) { /* full: start again */
        for (i = 0; i < GCACHE; i++)
            if (gcache[i].bmp)
                stbtt_FreeBitmap(gcache[i].bmp, NULL);
        memset(gcache, 0, sizeof gcache);
        gcache_used = 0;
        g = &gcache[h & (GCACHE - 1)];
    }
    sc = fscale(size);
    g->key_size = size;
    g->cp = cp;
    if (!stbtt_FindGlyphIndex(&font, cp) && cp != ' ')
        cp = '?';
    g->bmp = stbtt_GetCodepointBitmap(&font, sc, sc, cp, &w, &hh, &xo, &yo);
    g->w = w, g->h = hh, g->xoff = xo, g->yoff = yo;
    gcache_used++;
    return g;
}

int tui_glyph(int x, int y, int size, int cp, Uint32 color)
{
    Glyph *g;
    int base, gx, gy, i, j;
    Uint32 cr = (color >> 16) & 255, cg = (color >> 8) & 255, cb = color & 255;

    if (cp == ' ' || cp == 0)
        return tui_advance(size);
    g = get_glyph(size, cp);
    base = y + (int) (f_ascent * fscale(size) + 0.5f);
    for (j = 0; j < g->h; j++) {
        gy = base + g->yoff + j;
        if (gy < 0 || gy >= tui_H)
            continue;
        for (i = 0; i < g->w; i++) {
            unsigned a = g->bmp[j * g->w + i];
            Uint32 *d, dv;
            gx = x + g->xoff + i;
            if (!a || gx < 0 || gx >= tui_W)
                continue;
            d = &tui_px[gy * tui_W + gx];
            if (a == 255) {
                *d = 0xFF000000u | (cr << 16) | (cg << 8) | cb;
                continue;
            }
            dv = *d;
            *d = 0xFF000000u
                 | (((cr * a + ((dv >> 16) & 255) * (255 - a)) / 255) << 16)
                 | (((cg * a + ((dv >> 8) & 255) * (255 - a)) / 255) << 8)
                 | ((cb * a + (dv & 255) * (255 - a)) / 255);
        }
    }
    return tui_advance(size);
}

int tui_text_clip(int x, int y, int size, const char *s, Uint32 color, int maxw)
{
    int adv = tui_advance(size), x0 = x;

    for (; *s; s++) {
        if (maxw > 0 && x + adv - x0 > maxw)
            break;
        tui_glyph(x, y, size, (unsigned char) *s, color);
        x += adv;
    }
    return x;
}

int tui_text(int x, int y, int size, const char *s, Uint32 color)
{
    return tui_text_clip(x, y, size, s, color, 0);
}

int tui_text_w(int size, const char *s)
{
    return (int) strlen(s) * tui_advance(size);
}

/* ------------------------------------------------------------------ shapes */
void tui_fill(int x, int y, int w, int h, Uint32 c)
{
    int i, j;

    if (x < 0)
        w += x, x = 0;
    if (y < 0)
        h += y, y = 0;
    if (x + w > tui_W)
        w = tui_W - x;
    if (y + h > tui_H)
        h = tui_H - y;
    c |= 0xFF000000u;
    for (j = 0; j < h; j++) {
        Uint32 *row = &tui_px[(y + j) * tui_W + x];
        for (i = 0; i < w; i++)
            row[i] = c;
    }
}

void tui_blend(int x, int y, int w, int h, Uint32 c, int a)
{
    int i, j;
    Uint32 cr = (c >> 16) & 255, cg = (c >> 8) & 255, cb = c & 255;

    if (x < 0)
        w += x, x = 0;
    if (y < 0)
        h += y, y = 0;
    if (x + w > tui_W)
        w = tui_W - x;
    if (y + h > tui_H)
        h = tui_H - y;
    for (j = 0; j < h; j++) {
        Uint32 *row = &tui_px[(y + j) * tui_W + x];
        for (i = 0; i < w; i++) {
            Uint32 d = row[i];
            row[i] = 0xFF000000u
                     | (((cr * a + ((d >> 16) & 255) * (255 - a)) / 255) << 16)
                     | (((cg * a + ((d >> 8) & 255) * (255 - a)) / 255) << 8)
                     | ((cb * a + (d & 255) * (255 - a)) / 255);
        }
    }
}

void tui_frame(int x, int y, int w, int h, Uint32 c, int t)
{
    tui_fill(x, y, w, t, c);
    tui_fill(x, y + h - t, w, t, c);
    tui_fill(x, y, t, h, c);
    tui_fill(x + w - t, y, t, h, c);
}

void tui_panel(int x, int y, int w, int h)
{
    tui_blend(x - 6, y - 6, w + 12, h + 12, 0, 140); /* shadow */
    tui_fill(x, y, w, h, COL_PANEL);
    tui_frame(x, y, w, h, COL_BORDER, 2);
}

/* ------------------------------------------------------------------ init */
/* until the game draws its first screen: the tiles and sounds take a moment */
static void draw_loading(void)
{
    int big = tui_H / 14, small = tui_H / 28, w = tui_text_w(big, "TRIMHACK");
    int x = (tui_W - w) / 2, y = tui_H / 2 - big;

    tui_fill(0, 0, tui_W, tui_H, COL_BG);
    tui_fill(x - big / 2, y, big / 5, big, COL_TITLE);
    tui_text(x, y, big, "TRIMHACK", COL_TEXT);
    tui_text((tui_W - tui_text_w(small, "LOADING...")) / 2, y + big * 2, small, "LOADING...", COL_DIM);
}

/* the loading screen, now */
void tui_loading(void)
{
    draw_loading();
    present_now();
}

int tui_gfx_init(void)
{
    SDL_DisplayMode dm;
    const char *sz = getenv("TRIMHACK_SIZE");
    int windowed = getenv("TRIMHACK_WINDOWED") && atoi(getenv("TRIMHACK_WINDOWED"));

    if (!load_font())
        return 0;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) < 0) {
        fprintf(stderr, "trimhack: SDL_Init: %s\n", SDL_GetError());
        return 0;
    }
    if (sz && sscanf(sz, "%dx%d", &tui_W, &tui_H) == 2)
        ;
    else if (!windowed && SDL_GetCurrentDisplayMode(0, &dm) == 0 && dm.w >= 640 && dm.h >= 480)
        tui_W = dm.w, tui_H = dm.h;
    SDL_ShowCursor(SDL_DISABLE);
    win = SDL_CreateWindow("Trimhack", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, tui_W, tui_H,
                           SDL_WINDOW_SHOWN | (windowed ? 0 : SDL_WINDOW_FULLSCREEN));
    tui_px = calloc((size_t) tui_W * tui_H, 4);
    if (!win || !tui_px) {
        fprintf(stderr, "trimhack: no window: %s\n", SDL_GetError());
        return 0;
    }
    make_screen(1);
    tui_loading();
    opened_at = SDL_GetTicks();
    fprintf(stderr, "trimhack: screen %dx%d\n", tui_W, tui_H);
    return 1;
}

void tui_gfx_quit(void)
{
    if (tex)
        SDL_DestroyTexture(tex), tex = NULL;
    if (ren)
        SDL_DestroyRenderer(ren), ren = NULL;
    if (win)
        SDL_DestroyWindow(win), win = NULL;
    SDL_Quit();
}
