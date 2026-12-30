/* Trimhack: NetHack for the TrimUI Brick / Brick Pro under MustardOS.
 * Shared declarations of the "trimui" window port: drawing (tui_gfx.c),
 * input (tui_input.c), settings and the command list (tui_cfg.c) and the
 * popups (tui_ui.c). The NetHack window procedures are in wintrimui.c.
 *
 * Nothing here includes NetHack's headers, so these files stay plain C/SDL. */
#ifndef TUI_H
#define TUI_H

#include <SDL2/SDL.h>
#include "brick_input.h"

/* ------------------------------------------------------------------ colors */
/* NetHack's 16 colors (CLR_BLACK..CLR_WHITE), as shown on the screen */
extern const Uint32 tui_palette[16];
#define TUI_RGB(r, g, b) (0xFF000000u | ((Uint32) (r) << 16) | ((Uint32) (g) << 8) | (Uint32) (b))
#define COL_BG        TUI_RGB(0, 0, 0)
#define COL_PANEL     TUI_RGB(20, 22, 32)
#define COL_PANEL2    TUI_RGB(32, 36, 52)
#define COL_BORDER    TUI_RGB(95, 110, 150)
#define COL_CURSOR    TUI_RGB(52, 86, 160)
#define COL_TEXT      TUI_RGB(220, 220, 220)
#define COL_DIM       TUI_RGB(140, 145, 160)
#define COL_TITLE     TUI_RGB(255, 214, 90)
#define COL_ACCENT    TUI_RGB(120, 200, 255)
#define COL_SELECTED  TUI_RGB(120, 230, 120)
#define COL_WARN      TUI_RGB(255, 110, 90)

/* ------------------------------------------------------------------ drawing */
extern int tui_W, tui_H; /* the screen, 1024x768 on the Brick */
extern Uint32 *tui_px;   /* the canvas, ARGB8888, tui_W per row */

int tui_gfx_init(void);
void tui_loading(void);     /* the loading screen, shown at once */
void tui_gfx_quit(void);
void tui_present(void);     /* canvas to the screen */
int tui_gfx_tick(void);     /* timed screen work; ms until the next, or -1 */
void tui_gfx_event(const SDL_Event *e); /* render resets */
void tui_fill(int x, int y, int w, int h, Uint32 c);
void tui_blend(int x, int y, int w, int h, Uint32 c, int alpha);
void tui_frame(int x, int y, int w, int h, Uint32 c, int thick);
/* fonts: 'size' is the line height in pixels the font is drawn for */
int tui_advance(int size);       /* width of one character cell */
int tui_line(int size);          /* recommended line spacing */
int tui_size_for_cell(int cw, int ch); /* largest size whose glyphs fit the cell */
/* draws a code point with its cell's top-left at x,y; returns the advance */
int tui_glyph(int x, int y, int size, int cp, Uint32 color);
/* Latin-1 / ASCII text; returns the x after it. maxw > 0 clips */
int tui_text(int x, int y, int size, const char *s, Uint32 color);
int tui_text_clip(int x, int y, int size, const char *s, Uint32 color, int maxw);
int tui_text_w(int size, const char *s);
/* rounded panel with border */
void tui_panel(int x, int y, int w, int h);

/* ------------------------------------------------------------------ input */
typedef enum { TEV_NONE, TEV_DIR, TEV_BTN, TEV_KEY, TEV_QUIT, TEV_PAN } TevType;
enum { TDIR_N, TDIR_NE, TDIR_E, TDIR_SE, TDIR_S, TDIR_SW, TDIR_W, TDIR_NW };
typedef struct {
    TevType type;
    int dir;    /* TEV_DIR, TEV_PAN (right stick): TDIR_N.. */
    int repeat; /* TEV_DIR: 1 if an auto-repeat */
    int btn;    /* TEV_BTN: BiButton (presses only) */
    int key;    /* TEV_KEY: a character typed on a keyboard */
} Tev;

void tui_input_init(void);
/* called once when the game is told to close (SIGTERM, window closed) */
extern void (*tui_quit_hook)(void);
/* waits for the next event; timeout_ms < 0 waits forever; returns 0 on timeout */
int tui_wait(Tev *ev, int timeout_ms);
int tui_held(int btn);            /* is this button down now */
void tui_input_flush(void);       /* forget held directions (after a popup) */
/* the dx,dy of a direction */
extern const int tui_dx[8], tui_dy[8];

/* ------------------------------------------------------------------ settings */
enum { HK_L1, HK_R1, HK_L2, HK_R2, HK_F1, HK_F2, HK_COUNT };
extern const char *const tui_hk_names[HK_COUNT];
extern const int tui_hk_button[HK_COUNT];

typedef struct {
    char hotkey[HK_COUNT][24]; /* command ids */
    int zoom;                  /* text: index into the zoom table */
    int tiles;                 /* map style: 0 text, 1 NetHack tiles, 2 Fendeep, 3 Lamplit, 4 3D */
    int flat;                  /* the flat style last used (0..3): "Traditional" */
    int look3d;                /* 3D: 0 plain bricks, 1 Fendeep's stone and ground */
    int tzoom;                 /* tiles: zoom step */
    int boxwalls;              /* line-drawing walls */
    int fade;                  /* what is out of sight fades to dark */
    int msglines;              /* message lines above the map */
    int sfx, amb;              /* sound effects, ambience: 0..10 */
    char lastname[32];
} TuiCfg;
extern TuiCfg tui_cfg;
void tui_cfg_load(void);
void tui_cfg_save(void);

/* the command list the X popup shows */
enum { CMDF_NONE = 0, CMDF_INTERNAL = 1 };
typedef struct {
    const char *id;    /* stable name, saved in trimhack.cfg */
    const char *label; /* shown */
    const char *keys;  /* NetHack keys to send ("#name" = extended command) */
    int cat;           /* tab */
} TuiCmd;
extern const TuiCmd tui_cmds[];
extern const int tui_ncmds;
extern const char *const tui_cat_names[];
extern const int tui_ncats;
const TuiCmd *tui_cmd_find(const char *id);
/* internal commands: keys start with '!' */
#define TUI_INTERNAL(c) ((c)->keys[0] == '!')

/* ------------------------------------------------------------------ sound */
enum { AMB_NONE, AMB_CAVE, AMB_MINES, AMB_TOWN, AMB_SOKOBAN, AMB_ORACLE, AMB_WATER, AMB_GEHENNOM,
       AMB_QUEST, AMB_TOWER, AMB_EARTH, AMB_AIR, AMB_FIRE, AMB_ASTRAL, AMB_COUNT };
int tui_audio_init(void);
void tui_audio_quit(void);
void tui_audio_event(const SDL_Event *e);
void tui_audio_volumes(void);          /* after tui_cfg.sfx / amb change */
void tui_sfx(const char *name);        /* plays sounds/<name>.wav */
void tui_sound_message(const char *m); /* sounds/sounds.txt: the first pattern that matches */
int tui_sound_effect(const char *se, int volume); /* NetHack 5.0's se_<name>: sounds.txt's @lines */
void tui_sound_turn(void);             /* a new turn: the cap on message sounds starts again */
void tui_ambience(int preset);         /* AMB_*: fades to it */

/* ------------------------------------------------------------------ zoom */
typedef struct {
    int cw, ch;
    const char *name;
} TuiZoom;
extern const TuiZoom tui_zooms[];
extern const int tui_nzooms;

#endif
