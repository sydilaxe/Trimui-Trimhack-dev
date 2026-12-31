/* Trimhack: NetHack's "trimui" window port, for the TrimUI Brick / Brick Pro
 * under MustardOS: SDL2, played with the d-pad and buttons only.
 *
 *   d-pad / stick   move (two d-pad directions together: diagonal)
 *   B + direction   run;  B alone: cancel / escape
 *   A               context action (stairs, pick up, else search)
 *   X               command popup (tabs; L1/R1/L2/R2/F1/F2 there assigns)
 *   Y               inventory (A on an item: what to do with it)
 *   L1 R1 L2 R2 F1 F2   the commands assigned to them
 *   SELECT          message log
 *   START / MENU    game menu (save, zoom, tiles/text, options, ...)
 *
 * Prompts are popups: item pickers built from NetHack's "[abc or ?*]",
 * a direction prompt, yes/no buttons, an on-screen keyboard for text. */
#include "tui_ui.h"
#include "version.h"
#include "update.h"
#include "net.h"
#include "safefile.h"
#include "view3d.h"
#include <math.h>

#include <ctype.h>
#include <dirent.h>
#include <signal.h>
#include <unistd.h>

#include "hack.h"
#include "dlb.h"
#include "func_tab.h"
#include "patchlevel.h"
#include "nhcompat.h"

extern int trimui_in_getpos; /* do_name.c (patched) */
NH_TILEMAP_DECL; /* tile.c, made by tilemap */
extern const char *status_fieldfmt[MAXBLSTATS];
extern boolean status_activefields[MAXBLSTATS];

/* ------------------------------------------------------------------ state */
#define MAXWIN 40
typedef struct {
    int type, used, is_menu;
    TuiItem *items;
    anything *ids;
    int n, cap;
    char *prompt;
} TWin;
static TWin wins[MAXWIN];

typedef MapCell Cell; /* view3d.h */
static Cell mapc[COLNO][ROWNO];
/* fade to dark: each square's brightness (FADE_LIT in sight), easing towards
 * its target; fade_moving while any square is still on its way */
#define FADE_LIT 255
#define FADE_DARK 100
#define FADE_MS 260
static unsigned char fade_lvl[COLNO][ROWNO];
static boolean fade_moving, fade_snap = TRUE;
static boolean view_snap = TRUE; /* the 3D view: a new level, nothing glides */
static Uint32 fade_at;
static int curs_x = 1, curs_y = 0;
static int cam_x = 1, cam_y = 0;
/* right stick panning (cells off the camera), and the whole-level overview */
static int pan_x, pan_y;
/* the 3D view's angle, on the right stick */
#define TILT .93f
static float view_turn, view_tilt = TILT;
static boolean overview;
static boolean show_cursor;
static boolean gfx_up;

/* messages */
#define HISTN 400
static char *hist[HISTN];
static int hist_n, hist_start; /* ring */
#define MAXVIS 4
static char vis[MAXVIS][BUFSZ];
static int vis_n, fresh, msg_suppress, msg_turn_new = 1;

/* status */
static char st_val[MAXBLSTATS][BUFSZ];
static int st_color[MAXBLSTATS];
static long st_cond;
static unsigned long st_condcolor[BL_MASK_BITS];
static int st_hp_pct = 100;
static long st_raw_hp = 1, st_raw_hpmax = 1;

/* keys waiting for NetHack */
static int kq[128], kq_h, kq_t;
static const char *pending_ext;

/* tiles: the map styles are text (0), NetHack's tiles (1), Fendeep (2),
 * Trimhack's painted set, and Lamplit (3), drawn from Super-duper NetHack's 3D
 * models. The last two are keyed: magenta is see-through, so objects and
 * monsters are drawn over the floor under them. The 3D view (4, view3d.c)
 * draws the map itself; its menus, overview and pictures use Lamplit's tiles. */
typedef struct {
    const char *file, *name;
    int size, keyed;
    Uint32 *px;
    int w, h, per_row, n, tried;
    /* tiles bigger than 32: shrunk ones, made as they are needed (two sizes:
     * the map's and the menus') */
    struct {
        int size;
        Uint32 *px;
        unsigned char *done;
        Uint32 used;
    } small[2];
} Tileset;
#define STYLE_LAMPLIT 3
#define STYLE_3D 4
static Tileset tilesets[] = {
    {NULL, "Text", 0, 0},
    {"nhtiles.bmp", "NetHack tiles", 16, 0},
    {"fendeep.bmp", "Fendeep", 32, 1},
    {"lamplit.bmp", "Lamplit", 64, 1},
    {"lamplit.bmp", "3D", 64, 1},
};
#define NSTYLES 5
#define TILE_KEY 0xFF00FFu
static const int tile_cells[] = {24, 32, 40, 48, 64};
#define NTZOOM 5

static void draw_scene_cursor(void);
static int character_page(void);
static void on_quit(void);
static void slot_write_info(void);
static void trimui_exit_nhwindows(const char *);
extern int trimui_slot;

static char *tui_strdup(const char *s)
{
    char *d = (char *) alloc(strlen(s) + 1);
    return strcpy(d, s);
}

/* ------------------------------------------------------------------ keys queue */
static void kq_push(int k)
{
    int n = (kq_t + 1) % 128;
    if (n != kq_h)
        kq[kq_t] = k, kq_t = n;
}

static int kq_pop(void)
{
    int k;
    if (kq_h == kq_t)
        return -1;
    k = kq[kq_h];
    kq_h = (kq_h + 1) % 128;
    return k;
}

static void kq_clear(void)
{
    kq_h = kq_t = 0;
    pending_ext = 0;
}

/* sends a command's keys ("#name": an extended command) */
static void send_keys(const char *keys)
{
    if (keys[0] == '#' && keys[1]) {
        pending_ext = keys + 1;
        kq_push('#');
        return;
    }
    for (; *keys; keys++)
        kq_push((unsigned char) *keys);
}

/* ------------------------------------------------------------------ tiles */
static Tileset *load_tileset(int style)
{
    Tileset *ts;
    SDL_Surface *s, *c;
    int y;

    if (style <= 0 || style >= NSTYLES)
        return NULL;
    if (style == STYLE_3D) {
        if (!v3d_ready())
            return NULL;
        style = STYLE_LAMPLIT;
    }
    ts = &tilesets[style];
    if (ts->px || ts->tried)
        return ts->px ? ts : NULL;
    ts->tried = 1;
    if (!(s = SDL_LoadBMP(ts->file))) {
        fprintf(stderr, "trimhack: no %s (%s)\n", ts->file, SDL_GetError());
        return NULL;
    }
    c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(s);
    if (!c)
        return NULL;
    ts->w = c->w, ts->h = c->h;
    ts->px = (Uint32 *) malloc((size_t) ts->w * ts->h * 4);
    if (ts->px) {
        SDL_LockSurface(c);
        for (y = 0; y < ts->h; y++)
            memcpy(ts->px + y * ts->w, (Uint8 *) c->pixels + y * c->pitch, ts->w * 4);
        SDL_UnlockSurface(c);
        ts->per_row = ts->w / ts->size;
        ts->n = ts->per_row * (ts->h / ts->size);
        fprintf(stderr, "trimhack: %s: %d tiles\n", ts->name, ts->n);
    }
    SDL_FreeSurface(c);
    return ts->px ? ts : NULL;
}

/* before a style that isn't loaded yet: Lamplit and 3D take a moment */
static void loading_screen(int style)
{
    const Tileset *ts = style == STYLE_3D ? &tilesets[STYLE_LAMPLIT] : &tilesets[style];
    if (ts->size > 32 && !ts->px && !ts->tried && v3d_there())
        tui_loading();
}

static void load_tiles(void)
{
    loading_screen(tui_cfg.tiles);
    /* the chosen style now; the others when switched to */
    if (tui_cfg.tiles > 0 && !load_tileset(tui_cfg.tiles))
        tui_cfg.tiles = load_tileset(1) ? 1 : 0;
}

/* the tileset in use, or NULL for text */
static Tileset *cur_tiles(void)
{
    return tui_cfg.tiles > 0 ? load_tileset(tui_cfg.tiles) : NULL;
}

static boolean tiles_on(void)
{
    return cur_tiles() != NULL;
}

/* a big tile shrunk to size, each point the average of those it covers */
static const Uint32 *shrunk(Tileset *ts, int t, int size)
{
    static Uint32 uses;
    int k = ts->small[0].size == size ? 0 : ts->small[1].size == size ? 1 : -1, x, y, i, j, T = ts->size;
    Uint32 *d;

    if (k < 0) {
        k = ts->small[0].used <= ts->small[1].used ? 0 : 1;
        free(ts->small[k].px), free(ts->small[k].done);
        ts->small[k].px = (Uint32 *) malloc((size_t) ts->n * size * size * 4);
        ts->small[k].done = (unsigned char *) calloc(ts->n, 1);
        ts->small[k].size = ts->small[k].px && ts->small[k].done ? size : 0;
        if (!ts->small[k].size)
            return NULL;
    }
    ts->small[k].used = ++uses;
    d = ts->small[k].px + (size_t) t * size * size;
    if (ts->small[k].done[t])
        return d;
    ts->small[k].done[t] = 1;
    for (y = 0; y < size; y++)
        for (x = 0; x < size; x++) {
            int x0 = x * T / size, x1 = ((x + 1) * T + size - 1) / size, y0 = y * T / size,
                y1 = ((y + 1) * T + size - 1) / size, r = 0, g = 0, b = 0, n = 0;
            for (j = y0; j < y1; j++)
                for (i = x0; i < x1; i++) {
                    Uint32 v = ts->px[((t / ts->per_row) * T + j) * ts->w + (t % ts->per_row) * T + i];
                    if (ts->keyed && (v & 0xFFFFFFu) == TILE_KEY)
                        continue;
                    r += v >> 16 & 255, g += v >> 8 & 255, b += v & 255, n++;
                }
            d[y * size + x] = n * 2 >= (x1 - x0) * (y1 - y0) ? TUI_RGB(r / n, g / n, b / n) : 0xFF000000u | TILE_KEY;
        }
    return d;
}

/* a tile at a size (nearest-neighbour, or shrunk smoothly from a big one); a
 * keyed set leaves its magenta out */
static void draw_tile_in(Tileset *ts, int t, int x, int y, int size)
{
    int tx, ty, i, j, T = ts->size;
    const Uint32 *sm;
    if (t < 0 || t >= ts->n)
        return;
    if (T > 32 && size < T && size > 0 && (sm = shrunk(ts, t, size)) != 0) {
        for (j = 0; j < size; j++)
            for (i = 0; i < size; i++) {
                Uint32 v = sm[j * size + i];
                if (x + i >= 0 && x + i < tui_W && y + j >= 0 && y + j < tui_H
                    && !(ts->keyed && (v & 0xFFFFFFu) == TILE_KEY))
                    tui_px[(y + j) * tui_W + x + i] = v;
            }
        return;
    }
    tx = (t % ts->per_row) * T;
    ty = (t / ts->per_row) * T;
    for (j = 0; j < size; j++) {
        int dy = y + j, sy = ty + j * T / size;
        Uint32 *src, *dst;
        if (dy < 0 || dy >= tui_H)
            continue;
        src = ts->px + sy * ts->w + tx;
        dst = tui_px + dy * tui_W;
        for (i = 0; i < size; i++) {
            int dx = x + i;
            Uint32 v;
            if (dx < 0 || dx >= tui_W)
                continue;
            v = src[i * T / size];
            if (ts->keyed && (v & 0xFFFFFFu) == TILE_KEY)
                continue;
            dst[dx] = v | 0xFF000000u;
        }
    }
}

/* a menu line's picture: the tile on a dark square framed in the panel's
 * colour; Fendeep's see-through things sit on its floor, as on the map */
int tui_draw_icon(int glyph, int x, int y, int size)
{
    Tileset *ts = cur_tiles();
    int t;
    if (!ts || glyph < 0 || glyph >= MAX_GLYPH)
        return 0;
    t = NH_GLYPH2TILE(glyph);
    if (t < 0 || t >= ts->n)
        return 0;
    tui_fill(x - 1, y - 1, size + 2, size + 2, COL_PANEL2);
    tui_fill(x, y, size, size, COL_BG);
    if (ts->keyed && !glyph_is_cmap(glyph))
        draw_tile_in(ts, NH_GLYPH2TILE(cmap_to_glyph(S_room)), x, y, size);
    draw_tile_in(ts, t, x, y, size);
    return 1;
}

/* the next map style that can be shown */
static void next_map_style(void)
{
    int i, s = tui_cfg.tiles;
    for (i = 0; i < NSTYLES; i++) {
        s = (s + 1) % NSTYLES;
        loading_screen(s);
        if (s == 0 || load_tileset(s))
            break;
    }
    tui_cfg.tiles = s;
    if (s != STYLE_3D)
        tui_cfg.flat = s;
    view_snap = TRUE;
    tui_cfg_save();
    tui_toast(tilesets[s].name);
}

/* ------------------------------------------------------------------ geometry */
static int msg_h(void)
{
    return tui_cfg.msglines * tui_line(UI_SIZE_MSG) + 6;
}

static int st_h(void)
{
    return 2 * tui_line(UI_SIZE_MSG) + 8;
}

static void cell_size(int *cw, int *ch)
{
    if (overview) { /* the whole level on the screen */
        int ah = tui_H - msg_h() - st_h(), c = tui_W / (COLNO - 1);
        if (tiles_on()) {
            if (ah / ROWNO < c)
                c = ah / ROWNO;
            *cw = *ch = c;
        } else {
            *cw = c;
            *ch = ah / ROWNO;
        }
        return;
    }
    if (tiles_on()) {
        int z = tui_cfg.tzoom < 0 || tui_cfg.tzoom >= NTZOOM ? 1 : tui_cfg.tzoom;
        *cw = *ch = tile_cells[z];
    } else {
        *cw = tui_zooms[tui_cfg.zoom].cw;
        *ch = tui_zooms[tui_cfg.zoom].ch;
    }
}

/* ------------------------------------------------------------------ walls */
enum { SEG_U = 1, SEG_D = 2, SEG_L = 4, SEG_R = 8 };
static int wall_segs(int glyph)
{
    if (!glyph_is_cmap(glyph))
        return 0;
    switch (glyph_to_cmap(glyph)) {
    case S_vwall: return SEG_U | SEG_D;
    case S_hwall: return SEG_L | SEG_R;
    case S_tlcorn: return SEG_R | SEG_D;
    case S_trcorn: return SEG_L | SEG_D;
    case S_blcorn: return SEG_U | SEG_R;
    case S_brcorn: return SEG_U | SEG_L;
    case S_crwall: return SEG_U | SEG_D | SEG_L | SEG_R;
    case S_tuwall: return SEG_U | SEG_L | SEG_R;
    case S_tdwall: return SEG_D | SEG_L | SEG_R;
    case S_tlwall: return SEG_U | SEG_D | SEG_L;
    case S_trwall: return SEG_U | SEG_D | SEG_R;
    }
    return 0;
}

static void draw_wall(int x, int y, int cw, int ch, int segs, Uint32 c)
{
    int t = cw / 5 < 2 ? 2 : cw / 5, mx = x + (cw - t) / 2, my = y + (ch - t) / 2;
    if (segs & SEG_U)
        tui_fill(mx, y, t, my - y + t, c);
    if (segs & SEG_D)
        tui_fill(mx, my, t, y + ch - my, c);
    if (segs & SEG_L)
        tui_fill(x, my, mx - x + t, t, c);
    if (segs & SEG_R)
        tui_fill(mx, my, x + cw - mx, t, c);
}

/* ------------------------------------------------------------------ context action */
#define IS_STAIRS_HERE() (levl[u.ux][u.uy].typ == STAIRS || levl[u.ux][u.uy].typ == LADDER)
static const char *context_action(char *key)
{
    struct trap *t;
    if (!isok(u.ux, u.uy)) {
        *key = 's';
        return "Search";
    }
    if ((IS_STAIRS_HERE()) && levl[u.ux][u.uy].ladder == LA_UP) {
        *key = '<';
        return "Go up";
    }
    if ((IS_STAIRS_HERE()) && levl[u.ux][u.uy].ladder == LA_DOWN) {
        *key = '>';
        return "Go down";
    }
    if (OBJ_AT(u.ux, u.uy) && !u.uswallow) {
        *key = ',';
        return "Pick up";
    }
    if ((t = t_at(u.ux, u.uy)) != 0 && t->tseen && (t->ttyp == HOLE || t->ttyp == TRAPDOOR)) {
        *key = '>';
        return "Go down";
    }
    if (IS_FOUNTAIN(levl[u.ux][u.uy].typ) || IS_SINK(levl[u.ux][u.uy].typ)
        || IS_ALTAR(levl[u.ux][u.uy].typ) || IS_THRONE(levl[u.ux][u.uy].typ)) {
        *key = ':';
        return "Look here";
    }
    *key = 's';
    return "Search";
}

/* ------------------------------------------------------------------ drawing */
static void follow_camera(int cols, int rows)
{
    int fx = curs_x, fy = curs_y, mx, my;

    if (!isok(fx, fy))
        fx = u.ux, fy = u.uy;
    mx = cols / 4;
    my = rows / 4;
    if (cols >= COLNO - 1)
        cam_x = 1 - (cols - (COLNO - 1)) / 2;
    else {
        if (fx < cam_x + mx)
            cam_x = fx - mx;
        if (fx > cam_x + cols - 1 - mx)
            cam_x = fx - (cols - 1 - mx);
        if (cam_x < 1)
            cam_x = 1;
        if (cam_x > COLNO - cols)
            cam_x = COLNO - cols;
    }
    if (rows >= ROWNO)
        cam_y = -(rows - ROWNO) / 2;
    else {
        if (fy < cam_y + my)
            cam_y = fy - my;
        if (fy > cam_y + rows - 1 - my)
            cam_y = fy - (rows - 1 - my);
        if (cam_y < 0)
            cam_y = 0;
        if (cam_y > ROWNO - rows)
            cam_y = ROWNO - rows;
    }
}

/* is this square's picture what is there now? (else it is remembered) */
static boolean fade_seen(int x, int y, const Cell *c)
{
    if (x == u.ux && y == u.uy)
        return TRUE;
    /* sensed monsters (telepathy, warning, detection) stay bright */
    if (glyph_is_monster(c->glyph) || glyph_is_warning(c->glyph) || glyph_is_invisible(c->glyph))
        return TRUE;
    return NH_viz_array && NH_viz_array[y] && cansee(x, y);
}

/* moves a square's brightness on by a step, and gives it */
static int fade_on(int x, int y, const Cell *c, int step)
{
    int target = (!tui_cfg.fade || fade_seen(x, y, c)) ? FADE_LIT : FADE_DARK, l = fade_lvl[x][y];
    if (l == 0)
        l = target; /* never drawn: no fade in from nothing */
    else if (l < target)
        l = l + step > target ? target : l + step;
    else if (l > target)
        l = l - step < target ? target : l - step;
    fade_lvl[x][y] = (unsigned char) l;
    if (l != target)
        fade_moving = TRUE;
    return l;
}

/* darkens a drawn square by how far it has faded */
static void fade_cell(int x, int y, const Cell *c, int px, int py, int cw, int ch, int step)
{
    int l = fade_on(x, y, c, step);
    if (l < FADE_LIT)
        tui_blend(px, py, cw, ch, 0, FADE_LIT - l);
}

/* how far the squares' brightness moves since the last picture */
static int next_fade_step(void)
{
    Uint32 now = SDL_GetTicks();
    int step = fade_snap ? FADE_LIT : (int) ((now - fade_at) * (FADE_LIT - FADE_DARK) / FADE_MS);
    if (step < 1)
        step = 1;
    fade_at = now;
    fade_snap = FALSE;
    fade_moving = FALSE;
    return step;
}

/* the 3D view (view3d.c) of what the flat map would show */
static void draw_map_3d(void)
{
    V3Scene s;
    Tileset *ts = cur_tiles();
    int x, y, step = next_fade_step();

    for (x = 1; x < COLNO; x++)
        for (y = 0; y < ROWNO; y++)
            (void) fade_on(x, y, &mapc[x][y], step);
    memset(&s, 0, sizeof s);
    s.cells = &mapc[0][0];
    s.fade = &fade_lvl[0][0];
    s.fade_dark = FADE_DARK, s.fade_lit = FADE_LIT;
    s.y = msg_h(), s.w = tui_W, s.h = tui_H - msg_h() - st_h();
    s.fx = u.ux, s.fy = u.uy;
    if (trimui_in_getpos && isok(curs_x, curs_y))
        s.fx = curs_x, s.fy = curs_y;
    if (pan_x) /* no further than the map (the hero may be off it: between levels) */
        pan_x = max(1, min(COLNO - 1, s.fx + pan_x)) - s.fx;
    if (pan_y)
        pan_y = max(0, min(ROWNO - 1, s.fy + pan_y)) - s.fy;
    s.fx += pan_x, s.fy += pan_y;
    s.zoom = tui_cfg.tzoom;
    s.look = tui_cfg.look3d;
    s.turn = view_turn, s.tilt = view_tilt;
    s.snap = view_snap;
    s.cursor = !show_cursor ? 0 : trimui_in_getpos ? 2 : 1;
    s.cx = curs_x, s.cy = curs_y;
    if (ts)
        s.tiles = ts->px, s.tw = ts->size, s.tstride = ts->w, s.tper_row = ts->per_row, s.tn = ts->n;
    view_snap = FALSE;
    if (v3d_draw(&s))
        fade_moving = TRUE;
}

/* the way the 3D view faces, to the nearest of eight: 0 north, 1 north-east .. */
static int view_facing(void)
{
    if (tui_cfg.tiles != STYLE_3D || overview || !tiles_on())
        return 0;
    return (int) floorf(view_turn / .785398f + 8.5f) % 8;
}

/* the key for a pressed direction: in a turned 3D view, up is away from the player */
static char dir_key(int dir)
{
    static const char dirkeys[8] = {'k', 'u', 'l', 'n', 'j', 'b', 'h', 'y'};
        return dirkeys[(dir + view_facing()) % 8];
}

/* the right stick: slides the map about, or in 3D turns and tilts the view (with B held, slides it) */
static void look_around(int dir)
{
    if (tui_cfg.tiles == STYLE_3D && !overview && tiles_on() && !tui_held(BI_B)) {
        view_turn += tui_dx[dir] * .1f;
        if (view_turn > 3.14159f)
            view_turn -= 6.28318f;
        if (view_turn < -3.14159f)
            view_turn += 6.28318f;
        view_tilt += tui_dy[dir] * .06f; /* up: towards the horizon */
        view_tilt = view_tilt < .5f ? .5f : view_tilt > 1.45f ? 1.45f : view_tilt;
        return;
    }
    dir = (dir + view_facing()) % 8;
    pan_x += tui_dx[dir];
    pan_y += tui_dy[dir];
}

static void draw_map(void)
{
    int cw, ch, ay = msg_h(), ah = tui_H - msg_h() - st_h(), cols, rows, ox, oy, x, y, size, fade_step;
    boolean tl = tiles_on();

    if (tui_cfg.tiles == STYLE_3D && tl && !overview) {
        draw_map_3d();
        return;
    }
    cell_size(&cw, &ch);
    cols = tui_W / cw;
    rows = ah / ch;
    follow_camera(cols, rows);
    {
        /* the right stick's panning, kept inside the level */
        int fx = cam_x, fy = cam_y;
        if (cols < COLNO - 1) {
            cam_x += pan_x;
            if (cam_x < 1)
                cam_x = 1;
            if (cam_x > COLNO - cols)
                cam_x = COLNO - cols;
        }
        if (rows < ROWNO) {
            cam_y += pan_y;
            if (cam_y < 0)
                cam_y = 0;
            if (cam_y > ROWNO - rows)
                cam_y = ROWNO - rows;
        }
        pan_x = cam_x - fx;
        pan_y = cam_y - fy;
        cam_x = fx; /* the follow state stays the hero's */
        cam_y = fy;
    }
    cam_x += pan_x;
    cam_y += pan_y;
    ox = (tui_W - cols * cw) / 2;
    oy = ay + (ah - rows * ch) / 2;
    size = tui_size_for_cell(cw, ch);
    fade_step = next_fade_step();
    for (y = 0; y < rows; y++)
        for (x = 0; x < cols; x++) {
            int mx = cam_x + x, my = cam_y + y, px = ox + x * cw, py = oy + y * ch, segs;
            Cell *c;
            Uint32 fg;
            if (mx < 1 || mx >= COLNO || my < 0 || my >= ROWNO)
                continue;
            c = &mapc[mx][my];
            if (c->glyph == NO_GLYPH || c->glyph == cmap_to_glyph(S_stone))
                continue;
            if (tl) {
                Tileset *ts = cur_tiles();
                if (ts->keyed) {
                    /* the floor under the thing, then the thing */
                    int bk = c->bkglyph;
                    if (bk == NO_GLYPH || bk == c->glyph || !glyph_is_cmap(bk))
                        bk = cmap_to_glyph(S_darkroom);
                    if (bk != c->glyph)
                        draw_tile_in(ts, NH_GLYPH2TILE(bk), px, py, cw);
                }
                draw_tile_in(ts, NH_GLYPH2TILE(c->glyph), px, py, cw);
                if (c->special & MG_PET) {
                    tui_fill(px + cw - cw / 4, py + 2, cw / 5, cw / 5, TUI_RGB(255, 80, 120));
                }
                if (c->special & MG_DETECT)
                    tui_frame(px, py, cw, ch, TUI_RGB(255, 80, 80), 1);
                fade_cell(mx, my, c, px, py, cw, ch, fade_step);
                continue;
            }
            fg = tui_palette[c->color & 15];
            if (c->special & MG_PET)
                tui_fill(px, py, cw, ch, TUI_RGB(70, 20, 45));
            if (c->special & MG_DETECT) {
                tui_fill(px, py, cw, ch, fg);
                fg = COL_BG;
            }
            if (c->special & MG_RIDDEN)
                tui_fill(px, py, cw, ch, TUI_RGB(30, 50, 30));
            if (tui_cfg.boxwalls && (segs = wall_segs(c->glyph)) != 0)
                draw_wall(px, py, cw, ch, segs, fg);
            else
                tui_glyph(px + (cw - tui_advance(size)) / 2, py + (ch - size) / 2, size,
                          (unsigned char) c->ch, fg);
            if (c->special & MG_OBJPILE)
                tui_fill(px + cw - 4, py + 2, 3, 3, fg);
            fade_cell(mx, my, c, px, py, cw, ch, fade_step);
        }
    if (show_cursor && isok(curs_x, curs_y)) {
        int px = ox + (curs_x - cam_x) * cw, py = oy + (curs_y - cam_y) * ch;
        Uint32 cc = trimui_in_getpos ? TUI_RGB(255, 80, 80) : TUI_RGB(255, 230, 120);
        tui_frame(px - 1, py - 1, cw + 2, ch + 2, cc, trimui_in_getpos ? 3 : 2);
    }
    cam_x -= pan_x;
    cam_y -= pan_y;
}

static void draw_messages(void)
{
    int i, lh = tui_line(UI_SIZE_MSG), h = msg_h();
    tui_fill(0, 0, tui_W, h, COL_PANEL);
    tui_fill(0, h - 1, tui_W, 1, COL_PANEL2);
    for (i = 0; i < vis_n && i < MAXVIS; i++) {
        Uint32 c = (vis_n - i <= fresh) ? COL_TEXT : COL_DIM;
        tui_text_clip(8, 3 + i * lh, UI_SIZE_MSG, vis[i], c, tui_W - 16);
    }
}

typedef struct {
    char text[BUFSZ];
    Uint32 color;
} Tok;

static Uint32 tui_nhcolor(int c)
{
    return (c >= 0 && c < 16 && c != NO_COLOR) ? tui_palette[c] : COL_TEXT;
}

static const char *const cond_names[BL_MASK_BITS] = {"Stone", "Slime", "Strngl", "FoodPois", "TermIll",
                                                     "Blind", "Deaf", "Stun", "Conf", "Hallu",
                                                     "Lev", "Fly", "Ride"};

static int status_line_tokens(int line, Tok *t)
{
    static const int l1[] = {BL_TITLE, BL_STR, BL_DX, BL_CO, BL_IN, BL_WI, BL_CH, BL_ALIGN, BL_SCORE, -1};
    static const int l2[] = {BL_LEVELDESC, BL_GOLD, BL_HP, BL_ENE, BL_AC, BL_XP, BL_HD, BL_TIME,
                             BL_HUNGER, BL_CAP, -1};
    const int *f = line ? l2 : l1;
    int n = 0, i;

    for (i = 0; f[i] >= 0; i++) {
        int k = f[i];
        if (!status_activefields[k] || !st_val[k][0])
            continue;
        if (k == BL_HP || k == BL_ENE) {
            int mk = k == BL_HP ? BL_HPMAX : BL_ENEMAX;
            snprintf(t[n].text, BUFSZ, "%s%s", st_val[k], st_val[mk]);
            if (k == BL_HP && (st_color[k] < 0 || st_color[k] >= 16 || st_color[k] == NO_COLOR))
                t[n].color = st_hp_pct <= 15 ? tui_palette[CLR_ORANGE]
                             : st_hp_pct <= 33 ? tui_palette[CLR_RED]
                             : st_hp_pct <= 66 ? tui_palette[CLR_YELLOW] : tui_palette[CLR_GREEN];
            else
                t[n].color = tui_nhcolor(st_color[k]);
            if (k == BL_HP && st_hp_pct <= 15)
                t[n].color = TUI_RGB(255, 60, 60);
            n++;
            continue;
        }
        if (k == BL_XP && status_activefields[BL_EXP] && st_val[BL_EXP][0]) {
            snprintf(t[n].text, BUFSZ, "%s%s", st_val[k], st_val[BL_EXP]);
        } else
            snprintf(t[n].text, BUFSZ, "%s", st_val[k]);
        t[n].color = (k == BL_HUNGER || k == BL_CAP) && (st_color[k] >= 16 || st_color[k] == NO_COLOR) ? tui_palette[CLR_YELLOW]
                                                                                : tui_nhcolor(st_color[k]);
        n++;
    }
    if (line) {
        for (i = 0; i < BL_MASK_BITS; i++)
            if (st_cond & (1L << i)) {
                snprintf(t[n].text, BUFSZ, "%s", cond_names[i]);
                t[n].color = st_condcolor[i] != NO_COLOR ? tui_nhcolor((int) st_condcolor[i])
                             : i < 5 ? TUI_RGB(255, 70, 70) : tui_palette[CLR_ORANGE];
                n++;
            }
    }
    return n;
}

static void draw_status(void)
{
    int y0 = tui_H - st_h(), line;
    Tok t[MAXBLSTATS + BL_MASK_BITS];
    tui_fill(0, y0, tui_W, st_h(), COL_PANEL);
    tui_fill(0, y0, tui_W, 1, COL_PANEL2);
    for (line = 0; line < 2; line++) {
        int n = status_line_tokens(line, t), chars = 0, i, size = UI_SIZE_MSG, x = 8;
        int y = y0 + 4 + line * tui_line(UI_SIZE_MSG);
        for (i = 0; i < n; i++)
            chars += (int) strlen(t[i].text) + 1;
        while (size > 14 && chars * tui_advance(size) > tui_W - 16)
            size--;
        y += (UI_SIZE_MSG - size) / 2;
        for (i = 0; i < n; i++) {
            x = tui_text(x, y, size, t[i].text, t[i].color);
            x += tui_advance(size);
        }
    }
}

static void draw_badges(void)
{
    char k, buf[64];
    const char *a;
    int s = UI_SIZE_HINT, w, y = msg_h() + 4;

    if (!gfx_up || !program_state.in_moveloop || trimui_in_getpos)
        return;
    if (overview || pan_x || pan_y || view_facing()) {
        static const char *const ways[8] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
        char face[48];
        const char *m = overview ? (pan_x || pan_y ? "Overview - L3: back to me" : "Overview - R3: close")
                                 : pan_x || pan_y ? "Looking around - L3: back to me" : face;
        int mw;
        snprintf(face, sizeof face, "Facing %s - L3: north", ways[view_facing()]);
        mw = tui_text_w(s, m) + 16;
        tui_blend(6, y, mw, tui_line(s) + 4, COL_PANEL, 190);
        tui_text(14, y + 2, s, m, COL_TITLE);
    }
    a = context_action(&k);
    snprintf(buf, sizeof buf, "A: %s", a);
    w = tui_text_w(s, buf) + 16;
    tui_blend(tui_W - w - 6, y, w, tui_line(s) + 4, COL_PANEL, 190);
    tui_text(tui_W - w + 2, y + 2, s, buf, COL_ACCENT);
}

static void draw_toast(void)
{
    int s = UI_SIZE_MENU, w, h, x, y;
    if (!tui_toast_text[0])
        return;
    w = tui_text_w(s, tui_toast_text) + 40;
    h = tui_line(s) + 20;
    x = (tui_W - w) / 2;
    y = msg_h() + 40;
    tui_panel(x, y, w, h);
    tui_text(x + 20, y + 10, s, tui_toast_text, COL_TITLE);
}

void tui_draw_scene(void)
{
    tui_fill(0, 0, tui_W, tui_H, COL_BG);
    draw_map();
    draw_messages();
    draw_status();
}

static void draw_scene_cursor(void)
{
    tui_draw_scene();
    draw_badges();
    draw_toast();
}

static void refresh_screen(void)
{
    if (!gfx_up)
        return;
    draw_scene_cursor();
    tui_present();
}

/* ------------------------------------------------------------------ messages */
static void hist_add(const char *s)
{
    int i = (hist_start + hist_n) % HISTN;
    if (hist_n == HISTN) {
        free(hist[hist_start]);
        hist_start = (hist_start + 1) % HISTN;
        i = (hist_start + hist_n - 1) % HISTN;
    } else
        hist_n++;
    hist[i] = tui_strdup(s);
}

static const char *hist_get(int i)
{
    return hist[(hist_start + i) % HISTN];
}

static void more(void)
{
    Tev ev;
    if (!gfx_up || msg_suppress)
        return;
    tui_input_flush();
    for (;;) {
        char buf[BUFSZ + 16];
        int lh = tui_line(UI_SIZE_MSG), last = vis_n - 1;
        tui_draw_scene();
        if (last >= 0) {
            int x = 8 + tui_text_w(UI_SIZE_MSG, vis[last]) + tui_advance(UI_SIZE_MSG);
            snprintf(buf, sizeof buf, "--More--");
            if (x + tui_text_w(UI_SIZE_MSG, buf) > tui_W)
                x = tui_W - tui_text_w(UI_SIZE_MSG, buf) - 8;
            tui_fill(x - 4, 3 + last * lh, tui_text_w(UI_SIZE_MSG, buf) + 8, lh, COL_CURSOR);
            tui_text(x, 3 + last * lh, UI_SIZE_MSG, buf, COL_TITLE);
        }
        tui_hintbar("A: continue   B: skip the rest");
        tui_present();
        if (!tui_wait(&ev, -1))
            continue;
        if (ev.type == TEV_QUIT)
            break;
        if (ev.type == TEV_BTN && (ev.btn == BI_B || ev.btn == BI_MENU)) {
            msg_suppress = 1;
            break;
        }
        if (ev.type == TEV_BTN || ev.type == TEV_KEY)
            break;
    }
    fresh = 0;
}

static void msg_line(const char *s)
{
    int maxc = (tui_W - 16) / tui_advance(UI_SIZE_MSG), lines = tui_cfg.msglines;
    char buf[BUFSZ];

    if (lines > MAXVIS)
        lines = MAXVIS;
    /* join short messages onto the last line, as the tty port does */
    if (vis_n > 0 && fresh > 0 && (int) (strlen(vis[vis_n - 1]) + 2 + strlen(s)) <= maxc) {
        snprintf(buf, sizeof buf, "%s  %s", vis[vis_n - 1], s);
        strcpy(vis[vis_n - 1], buf);
        return;
    }
    if (fresh >= lines)
        more();
    if (vis_n >= lines) {
        memmove(vis[0], vis[1], sizeof vis[0] * (MAXVIS - 1));
        vis_n = lines - 1;
    }
    snprintf(vis[vis_n++], BUFSZ, "%s", s);
    fresh++;
}

static void message(const char *s)
{
    int maxc = (tui_W - 16) / tui_advance(UI_SIZE_MSG);
    char buf[BUFSZ];
    const char *p = s;

    if (msg_turn_new) {
        vis_n = 0;
        fresh = 0;
        msg_turn_new = 0;
    }
    if (msg_suppress)
        return;
    /* wrap long messages at spaces */
    while ((int) strlen(p) > maxc) {
        int cut = maxc;
        while (cut > maxc / 2 && p[cut] != ' ')
            cut--;
        if (p[cut] != ' ')
            cut = maxc;
        memcpy(buf, p, cut);
        buf[cut] = 0;
        msg_line(buf);
        p += cut;
        while (*p == ' ')
            p++;
    }
    if (*p)
        msg_line(p);
}

/* ------------------------------------------------------------------ sound */
/* which ambience this level has */
static int pick_ambience(void)
{
    s_level *sl;

    if (!program_state.in_moveloop || program_state.gameover)
        return AMB_NONE;
    if (In_endgame(&u.uz)) {
        if (Is_earthlevel(&u.uz))
            return AMB_EARTH;
        if (Is_airlevel(&u.uz))
            return AMB_AIR;
        if (Is_firelevel(&u.uz))
            return AMB_FIRE;
        if (Is_waterlevel(&u.uz))
            return AMB_WATER;
        return AMB_ASTRAL;
    }
    if (In_V_tower(&u.uz) || Is_knox(&u.uz) || In_W_tower(u.ux, u.uy, &u.uz))
        return AMB_TOWER;
    if (Is_juiblex_level(&u.uz))
        return AMB_WATER;
    if (In_hell(&u.uz))
        return AMB_GEHENNOM;
    if (In_sokoban(&u.uz))
        return AMB_SOKOBAN;
    if (In_quest(&u.uz))
        return AMB_QUEST;
    if (In_mines(&u.uz)) {
        sl = Is_special(&u.uz);
        return sl && !strncmp(sl->proto, "minetn", 6) ? AMB_TOWN : AMB_MINES;
    }
    if (Is_medusa_level(&u.uz) || Is_stronghold(&u.uz))
        return AMB_WATER;
    if (Is_oracle_level(&u.uz))
        return AMB_ORACLE;
    return AMB_CAVE;
}

/* sounds for what changed since the last input: a new level (stairs), a new
 * experience level, things or gold put into the pack */
static struct {
    boolean valid;
    int ledger, ulevel;
    long items, gold;
} snap;

static void game_sounds(void)
{
    struct obj *o;
    long items = 0, gold;
    int led;

    if (!program_state.in_moveloop || program_state.gameover) {
        snap.valid = FALSE;
        tui_ambience(AMB_NONE);
        return;
    }
    for (o = NH_invent; o; o = o->nobj)
        if (o->oclass != COIN_CLASS)
            items += o->quan;
    gold = money_cnt(NH_invent);
    led = ledger_no(&u.uz);
    if (snap.valid) {
        if (led != snap.ledger)
            tui_sfx("stairs");
        else {
            if (items > snap.items)
                tui_sfx("pickup");
            if (gold > snap.gold)
                tui_sfx("coins");
        }
        if (u.ulevel > snap.ulevel)
            tui_sfx("levelup");
    }
    {
        static long info_at = -1000;
        if (!snap.valid || led != snap.ledger || u.ulevel != snap.ulevel || NH_moves - info_at >= 100) {
            slot_write_info();
            info_at = NH_moves;
        }
    }
    snap.valid = TRUE;
    snap.ledger = led;
    snap.ulevel = u.ulevel;
    snap.items = items;
    snap.gold = gold;
    tui_ambience(pick_ambience());
}

/* the player is about to be asked for input: what is shown has been seen */
static void input_starts(void)
{
    game_sounds();
    tui_sound_turn();
    msg_suppress = 0;
    fresh = 0;
    msg_turn_new = 1;
    tui_toast_text[0] = 0;
}

/* ------------------------------------------------------------------ windows */
static winid trimui_create_nhwindow(int type)
{
    int i;
    for (i = 0; i < MAXWIN; i++)
        if (!wins[i].used) {
            memset(&wins[i], 0, sizeof wins[i]);
            wins[i].used = 1;
            wins[i].type = type;
            return i;
        }
    panic("trimui: out of windows");
    return WIN_ERR;
}

static void win_clear_items(TWin *w)
{
    int i;
    for (i = 0; i < w->n; i++)
        free(w->items[i].text);
    w->n = 0;
    if (w->prompt)
        free(w->prompt), w->prompt = 0;
}

static TuiItem *win_add(TWin *w, const char *text)
{
    TuiItem *it;
    if (w->n == w->cap) {
        w->cap = w->cap ? w->cap * 2 : 32;
        w->items = (TuiItem *) realloc(w->items, w->cap * sizeof *w->items);
        w->ids = (anything *) realloc(w->ids, w->cap * sizeof *w->ids);
    }
    it = &w->items[w->n];
    memset(it, 0, sizeof *it);
    it->text = tui_strdup(text);
    it->data = w->n;
    w->ids[w->n].a_void = 0;
    w->n++;
    return it;
}

static void trimui_clear_nhwindow(winid win)
{
    if (win < 0 || win >= MAXWIN || !wins[win].used)
        return;
    switch (wins[win].type) {
    case NHW_MAP: {
        int x, y;
        for (x = 0; x < COLNO; x++)
            for (y = 0; y < ROWNO; y++)
                mapc[x][y].glyph = cmap_to_glyph(S_stone), mapc[x][y].ch = ' ', mapc[x][y].special = 0;
        /* a new level (or a full redraw): squares start at their brightness */
        memset(fade_lvl, 0, sizeof fade_lvl);
        fade_snap = TRUE;
        view_snap = TRUE;
        break;
    }
    case NHW_MESSAGE:
        if (fresh > 0 && vis_n > 0)
            more();
        vis_n = 0;
        fresh = 0;
        break;
    case NHW_STATUS:
        break;
    default:
        win_clear_items(&wins[win]);
        wins[win].is_menu = 0;
    }
}

static void show_text_window(TWin *w)
{
    char **lines;
    int i;
    if (!w->n)
        return;
    lines = (char **) alloc(w->n * sizeof *lines);
    for (i = 0; i < w->n; i++)
        lines[i] = w->items[i].text;
    tui_textview(w->prompt, lines, w->n);
    free(lines);
}

static void trimui_display_nhwindow(winid win, NH_BOOL_P blocking)
{
    if (win < 0 || win >= MAXWIN || !wins[win].used)
        return;
    switch (wins[win].type) {
    case NHW_MESSAGE:
        if (blocking && fresh > 0)
            more();
        refresh_screen();
        break;
    case NHW_MAP:
    case NHW_STATUS:
        refresh_screen();
        break;
    default:
        show_text_window(&wins[win]);
        win_clear_items(&wins[win]);
    }
}

static void trimui_destroy_nhwindow(winid win)
{
    if (win < 0 || win >= MAXWIN || !wins[win].used)
        return;
    if (wins[win].type == NHW_MENU || wins[win].type == NHW_TEXT) {
        win_clear_items(&wins[win]);
        free(wins[win].items);
        free(wins[win].ids);
        memset(&wins[win], 0, sizeof wins[win]);
    }
}

static void trimui_curs(winid win, int x, int y)
{
    if (win >= 0 && win < MAXWIN && wins[win].type == NHW_MAP)
        curs_x = x, curs_y = y;
}

static void trimui_putstr(winid win, int attr, const char *str)
{
    TWin *w;
    if (win < 0 || win >= MAXWIN || !wins[win].used) {
        fprintf(stderr, "%s\n", str);
        return;
    }
    w = &wins[win];
    switch (w->type) {
    case NHW_MESSAGE:
        if (!(attr & ATR_NOHISTORY))
            hist_add(str);
        tui_sound_message(str);
        message(str);
        break;
    case NHW_STATUS:
    case NHW_MAP:
        break;
    default: {
        TuiItem *it = win_add(w, str);
        if (attr & (ATR_BOLD | ATR_INVERSE))
            it->color = COL_TITLE;
    }
    }
}

static void trimui_display_file(const char *fname, NH_BOOL_P complain)
{
    dlb *f = dlb_fopen(fname, "r");
    char line[BUFSZ];
    winid w;

    if (!f) {
        if (complain)
            pline("Cannot open \"%s\".", fname);
        return;
    }
    w = trimui_create_nhwindow(NHW_TEXT);
    while (dlb_fgets(line, sizeof line, f)) {
        char *p, out[BUFSZ];
        int o = 0;
        line[strcspn(line, "\r\n")] = 0;
        /* tabs to spaces */
        for (p = line; *p && o < BUFSZ - 9; p++)
            if (*p == '\t')
                do
                    out[o++] = ' ';
                while (o % 8);
            else
                out[o++] = *p;
        out[o] = 0;
        trimui_putstr(w, 0, out);
    }
    dlb_fclose(f);
    show_text_window(&wins[w]);
    trimui_destroy_nhwindow(w);
}

/* ------------------------------------------------------------------ menus */
static void trimui_start_menu(winid win NH5_ARG(unsigned long mbehavior))
{
    NH5_ONLY((void) mbehavior;)
    if (win < 0 || win >= MAXWIN)
        return;
    win_clear_items(&wins[win]);
    wins[win].is_menu = 1;
}

#ifdef TRIMHACK_NH5
static void trimui_add_menu(winid win, const glyph_info *ginfo, const anything *id, char ch, char gch, int attr,
                            int clr, const char *str, unsigned int itemflags)
{
    int glyph = ginfo ? ginfo->glyph : NO_GLYPH;
    boolean preselected = (itemflags & MENU_ITEMFLAGS_SELECTED) != 0;
#else
static void trimui_add_menu(winid win, int glyph, const anything *id, NH_CHAR_P ch, NH_CHAR_P gch, int attr,
                            const char *str, NH_BOOL_P preselected)
{
#endif
    TWin *w;
    TuiItem *it;
    int color = NO_COLOR, mattr = attr;

    if (win < 0 || win >= MAXWIN)
        return;
    w = &wins[win];
    it = win_add(w, str);
    w->ids[w->n - 1] = *id;
    it->selectable = id->a_void != 0;
    it->accel = ch;
    it->selected = preselected;
    it->count = -1;
    it->header = !it->selectable && (attr & (ATR_BOLD | ATR_INVERSE | ATR_ULINE));
#ifdef TRIMHACK_NH5
    /* 5.0's add_menu has applied the menucolors already */
    if (it->selectable && clr != NO_COLOR)
        it->color = tui_nhcolor(clr);
    (void) color;
    (void) mattr;
#else
    if (it->selectable && iflags.use_menu_color && nh_menu_coloring(str, &color, &mattr))
        it->color = tui_nhcolor(color);
#endif
    if (glyph != NO_GLYPH && it->selectable) {
        int och, oc;
        unsigned os;
        nh_mapglyph(glyph, &och, &oc, &os, 0, 0);
        it->sym = och;
        it->symcolor = tui_nhcolor(oc);
        it->glyph = glyph + 1;
    }
    (void) gch;
}

static void trimui_end_menu(winid win, const char *prompt)
{
    if (win < 0 || win >= MAXWIN)
        return;
    if (wins[win].prompt)
        free(wins[win].prompt), wins[win].prompt = 0;
    if (prompt)
        wins[win].prompt = tui_strdup(prompt);
}

/* letters for items NetHack gave none, as the tty port does */
static void assign_letters(TWin *w)
{
    int i, next = 0;
    static const char letters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    for (i = 0; i < w->n; i++)
        if (w->items[i].selectable && !w->items[i].accel && next < 52)
            w->items[i].accel = letters[next++];
}

/* Y-menu (inventory) item: what to do with it */
static struct obj *obj_by_letter(int c)
{
    struct obj *o;
    for (o = NH_invent; o; o = o->nobj)
        if (o->invlet == c)
            return o;
    return 0;
}

typedef struct {
    const char *label, *keys;
} Act;

static int item_actions(struct obj *o, Act *a)
{
    int n = 0;
    boolean worn = (o->owornmask & (W_ARMOR | W_ACCESSORY)) != 0;

    switch (o->oclass) {
    case FOOD_CLASS: a[n++] = (Act){"Eat", "e"}; break;
    case POTION_CLASS: a[n++] = (Act){"Quaff (drink)", "q"}; a[n++] = (Act){"Dip something into it", "#dip"}; break;
    case SCROLL_CLASS:
    case SPBOOK_CLASS: a[n++] = (Act){"Read", "r"}; break;
    case WEAPON_CLASS:
        if (o != uwep)
            a[n++] = (Act){"Wield", "w"};
        a[n++] = (Act){"Put in quiver", "Q"};
        if (is_pick(o) || is_axe(o) || is_pole(o) || o->otyp == BULLWHIP)
            a[n++] = (Act){"Apply", "a"};
        break;
    case ARMOR_CLASS: a[n++] = worn ? (Act){"Take off", "T"} : (Act){"Wear", "W"}; break;
    case RING_CLASS:
    case AMULET_CLASS: a[n++] = worn ? (Act){"Remove", "R"} : (Act){"Put on", "P"}; break;
    case WAND_CLASS:
        a[n++] = (Act){"Zap", "z"};
        a[n++] = (Act){"Engrave with it", "E"};
        a[n++] = (Act){"Break it (apply)", "a"};
        break;
    case TOOL_CLASS:
        a[n++] = (Act){"Apply / use", "a"};
        if (o->otyp == BLINDFOLD || o->otyp == TOWEL || o->otyp == LENSES)
            a[n++] = worn ? (Act){"Remove", "R"} : (Act){"Put on", "P"};
        if (is_weptool(o) && o != uwep)
            a[n++] = (Act){"Wield", "w"};
        if (Is_container(o))
            a[n++] = (Act){"Tip out", "#tip"};
        break;
    case GEM_CLASS:
        a[n++] = (Act){"Rub on it", "#rub"};
        break;
    }
    if (!worn)
        a[n++] = (Act){"Drop", "d"};
    a[n++] = (Act){"Throw", "t"};
    if (o->oartifact)
        a[n++] = (Act){"Invoke", "#invoke"};
    a[n++] = (Act){"Name / call", "#name"};
    a[n++] = (Act){"Adjust letter", "#adjust"};
    return n;
}

/* what to do with an item, as a popup; 1 when its keys are queued */
static int item_action_popup(struct obj *o, const char *name)
{
    Act acts[16];
    TuiItem items[16];
    TuiList P;
    int n, i, r;
    char title[BUFSZ];

    n = item_actions(o, acts);
    memset(items, 0, sizeof items);
    for (i = 0; i < n; i++) {
        items[i].text = (char *) acts[i].label;
        items[i].selectable = 1;
    }
    memset(&P, 0, sizeof P);
    snprintf(title, sizeof title, "%c - %s", o->invlet, name);
    P.title = title;
    P.items = items;
    P.n = n;
    P.how = TUI_PICK_ONE;
    P.hint = "A: do it   B: back";
    r = tui_list_run(&P);
    tui_input_flush();
    if (r < 0)
        return 0;
    kq_clear();
    send_keys(acts[r].keys);
    kq_push(o->invlet);
    return 1;
}

static int inv_custom(TuiList *L, const Tev *ev)
{
    struct obj *o;

    if (ev->type != TEV_BTN || ev->btn != BI_A || !L->n)
        return TL_NO;
    if (!L->items[L->cursor].selectable || !(o = obj_by_letter(L->items[L->cursor].accel)))
        return TL_HANDLED;
    if (!item_action_popup(o, L->items[L->cursor].text))
        return TL_HANDLED;
    L->result = 0;
    return TL_EXIT;
}

static int trimui_select_menu(winid win, int how, menu_item **menu_list)
{
    TWin *w;
    TuiList L;
    int r, i, n = 0;

    *menu_list = 0;
    if (win < 0 || win >= MAXWIN || !wins[win].used)
        return -1;
    w = &wins[win];
    if (!w->is_menu) {
        show_text_window(w);
        return how == PICK_NONE ? 0 : -1;
    }
    if (how != PICK_NONE)
        assign_letters(w);
    memset(&L, 0, sizeof L);
    L.title = w->prompt;
    L.items = w->items;
    L.n = w->n;
    L.how = how == PICK_ONE ? TUI_PICK_ONE : how == PICK_ANY ? TUI_PICK_ANY : TUI_PICK_NONE;
    for (i = 0; i < w->n; i++)
        if (w->items[i].selected && w->items[i].selectable) {
            L.cursor = i;
            break;
        }
    if (how == PICK_NONE && win == WIN_INVEN && program_state.in_moveloop) {
        L.cursor_mode = 1;
        L.custom = inv_custom;
        L.hint = "A: use item   Up/Down: move   B: close";
    } else if (how == PICK_ONE)
        L.hint = "A: choose   B: cancel   L1/R1: page";
    else if (how == PICK_ANY)
        L.hint = "A: mark   START: done   X: all   Y: count   B: cancel";
    else
        L.hint = "Up/Down: scroll   L1/R1: page   A/B: close";
    r = tui_list_run(&L);
    tui_input_flush();
    if (how == PICK_NONE)
        return 0;
    if (r < 0)
        return -1;
    if (how == PICK_ONE) {
        *menu_list = (menu_item *) alloc(sizeof(menu_item));
        (*menu_list)[0].item = w->ids[r];
        (*menu_list)[0].count = -1L;
        return 1;
    }
    for (i = 0; i < w->n; i++)
        n += w->items[i].selectable && w->items[i].selected;
    if (!n)
        return 0;
    *menu_list = (menu_item *) alloc(n * sizeof(menu_item));
    n = 0;
    for (i = 0; i < w->n; i++)
        if (w->items[i].selectable && w->items[i].selected) {
            (*menu_list)[n].item = w->ids[i];
            (*menu_list)[n].count = w->items[i].count;
            n++;
        }
    return n;
}

/* ------------------------------------------------------------------ popups of our own */
static void controls_help(void)
{
    static char buf[40][BUFSZ];
    char *lines[40];
    int n = 0, i;
    static const char *const fixed[] = {
        "D-pad / stick    Move (press two directions for a diagonal)",
        "B + direction    Run",
        "A                Context action (see the top-right corner)",
        "B                Cancel / escape",
        "X                Command popup (all commands, by tab)",
        "Y                Inventory (A on an item: use it)",
        "SELECT           Message log",
        "START / MENU     Game menu (save, zoom, tiles, sound, options)",
        "Right stick      Look around the map; in 3D, turn and tilt the",
        "                 view (hold B to slide the map) (Brick Pro)",
        "R3 / L3          Whole-level overview / back to me (Brick Pro)",
        "",
        "Assigning buttons: open the command popup with X, move to",
        "a command and press L1, R1, L2, R2, F1 or F2.",
        "",
        "Prompts: item lists, a direction prompt (A = here,",
        "L1 = up <, R1 = down >), and an on-screen keyboard.",
        "",
        "Picking a place on the map (travel, look at...): the",
        "d-pad moves the cursor, A picks, B cancels, L1/R1 jump",
        "to monsters/objects, L2/R2 to stairs, X shows more.",
        "",
        "Assigned now:",
    };
    for (i = 0; i < (int) (sizeof fixed / sizeof fixed[0]); i++)
        snprintf(buf[n++], BUFSZ, "%s", fixed[i]);
    for (i = 0; i < HK_COUNT; i++) {
        const TuiCmd *c = tui_cmd_find(tui_cfg.hotkey[i]);
        snprintf(buf[n++], BUFSZ, "  %-3s  %s", tui_hk_names[i], c ? c->label : "(nothing)");
    }
    for (i = 0; i < n; i++)
        lines[i] = buf[i];
    tui_textview("Trimhack controls", lines, n);
}

/* ------------------------------------------------------------------ self-update */
/* As in the other sydilaxe apps: a check in the background at start (on the device; set
 * TRIMHACK_UPDATE=0 to never check, =1 to check on the desktop too), an "Update" entry on the
 * slot screen when a newer release is out, and START > Check for updates. Installing keeps the
 * player's files (update.c); then the game is saved and Trimhack exits 75, and launch.sh starts
 * the new version. */
static boolean relaunch;

static boolean update_enabled(void)
{
    const char *e = getenv("TRIMHACK_UPDATE");
#ifdef TRIMHACK_DEVICE
    return !e || strcmp(e, "0");
#else
    return e && strcmp(e, "0");
#endif
}

static void update_init(void)
{
    if (!update_enabled())
        return;
    net_init("cacert.pem");
    update_check_start();
    fprintf(stderr, "trimhack: checking for a newer release (%s, %s)\n", UPD_REPO, update_asset());
}

/* a panel with a line or two, drawn over the game */
static void update_panel(const char *l1, const char *l2, int pct)
{
    int s = UI_SIZE_MENU, w = 640, h = 150, x = (tui_W - w) / 2, y = (tui_H - h) / 2;
    tui_draw_scene();
    tui_panel(x, y, w, h);
    tui_text_clip(x + 20, y + 16, UI_SIZE_TITLE, l1, COL_TITLE, w - 40);
    if (l2)
        tui_text_clip(x + 20, y + 62, s, l2, COL_TEXT, w - 40);
    if (pct >= 0) {
        tui_fill(x + 20, y + h - 34, w - 40, 14, COL_PANEL2);
        tui_fill(x + 20, y + h - 34, (w - 40) * pct / 100, 14, COL_ACCENT);
    }
    tui_present();
}

/* installs the update: 1 when it is in place (the caller restarts) */
static int update_install_ui(void)
{
    const UpdateStatus *u = update_status();
    char l1[96], l2[200];
    Tev ev;

    update_install_start(".");
    while (u->state == UP_INSTALLING) {
        snprintf(l1, sizeof l1, "Updating to v%s...", u->latest);
        update_panel(l1, "Downloading and unpacking. Your saves and settings stay.", u->progress);
        tui_wait(&ev, 100);
    }
    if (u->state == UP_INSTALLED) {
        snprintf(l1, sizeof l1, "Updated to v%s", u->latest);
        update_panel(l1, "Trimhack restarts now.", 100);
        SDL_Delay(1200);
        return 1;
    }
    snprintf(l2, sizeof l2, "%s", u->err[0] ? u->err : "unknown error");
    update_panel("The update didn't install", l2, -1);
    tui_input_flush();
    while (tui_wait(&ev, -1) && ev.type != TEV_BTN && ev.type != TEV_QUIT)
        ;
    return 0;
}

/* installed: save the game if one is going, then exit 75 for launch.sh */
static void update_restart(void)
{
    relaunch = TRUE;
    if (program_state.in_moveloop) {
        kq_clear();
        kq_push('S');  /* NetHack's save: "Really save?" */
        kq_push('y');
        return;        /* the save exits through trimui_exit_nhwindows */
    }
    trimui_exit_nhwindows((char *) 0);
    nh_terminate(EXIT_SUCCESS);
}

/* START > Check for updates */
static void update_menu(void)
{
    static const char *const yesno[] = {"Update now", "Not now"};
    UpdateStatus *u = update_status();
    char q[BUFSZ];
    Tev ev;

    if (!update_enabled() && !getenv("TRIMHACK_UPDATE"))
        net_init("cacert.pem"); /* asked by hand on the desktop: allowed */
    if (u->state != UP_AVAILABLE && u->state != UP_CHECKING)
        update_check_start();
    tui_input_flush();
    while (u->state == UP_CHECKING || u->state == UP_IDLE) {
        update_panel("Checking for updates...", "Asking GitHub for the latest release (B: stop)", -1);
        if (tui_wait(&ev, 200) && ev.type == TEV_BTN && ev.btn == BI_B)
            return;
    }
    if (u->state == UP_CHECK_FAILED) {
        update_panel("Couldn't check for updates", u->err[0] ? u->err : "Is Wi-Fi on?", -1);
        tui_input_flush();
        while (tui_wait(&ev, -1) && ev.type != TEV_BTN && ev.type != TEV_QUIT)
            ;
        return;
    }
    if (u->state == UP_CURRENT) {
        snprintf(q, sizeof q, "Trimhack is up to date (v%s)", TRIMHACK_VERSION);
        tui_toast(q);
        return;
    }
    snprintf(q, sizeof q, program_state.in_moveloop ? "Update to v%s? Your game is saved first and Trimhack restarts."
                                                    : "Update to v%s? Trimhack restarts.", u->latest);
    if (tui_choice(q, yesno, "yn", 2, 0) == 0 && update_install_ui())
        update_restart();
}

static void sound_menu(void)
{
    TuiItem items[2];
    TuiList L;
    char r0[16], r1[16];
    int r = 0;

    for (;;) {
        memset(items, 0, sizeof items);
        snprintf(r0, sizeof r0, "%d / 10", tui_cfg.sfx);
        snprintf(r1, sizeof r1, "%d / 10", tui_cfg.amb);
        items[0].text = (char *) "Sound effects";
        items[0].right = r0;
        items[1].text = (char *) "Cave ambience";
        items[1].right = r1;
        items[0].selectable = items[1].selectable = 1;
        memset(&L, 0, sizeof L);
        L.title = "Sound";
        L.items = items;
        L.n = 2;
        L.cursor = r;
        L.how = TUI_PICK_ONE;
        L.hint = "A: change   B: back";
        r = tui_list_run(&L);
        if (r < 0)
            break;
        {
            long v = r ? tui_cfg.amb : tui_cfg.sfx;
            if (tui_count_pick(r ? "Ambience volume (0-10)" : "Effects volume (0-10)", &v, 10)) {
                if (r)
                    tui_cfg.amb = (int) v;
                else
                    tui_cfg.sfx = (int) v;
                tui_audio_volumes();
                tui_cfg_save();
                if (!r)
                    tui_sfx("pickup"); /* a sample at the new level */
            }
        }
    }
    tui_input_flush();
}

static void cycle_zoom(int d)
{
    if (tiles_on())
        tui_cfg.tzoom = (tui_cfg.tzoom + d + NTZOOM) % NTZOOM;
    else
        tui_cfg.zoom = (tui_cfg.zoom + d + tui_nzooms) % tui_nzooms;
    tui_cfg_save();
}

/* runs a command from the list: queues its keys; 1 if NetHack gets keys */
static int run_cmd(const TuiCmd *c)
{
    char k;
    if (!c)
        return 0;
    if (TUI_INTERNAL(c)) {
        if (!strcmp(c->keys, "!ctx")) {
            (void) context_action(&k);
            kq_push(k);
            return 1;
        }
        if (!strcmp(c->keys, "!zoom"))
            cycle_zoom(1);
        else if (!strcmp(c->keys, "!zoomout"))
            cycle_zoom(-1);
        else if (!strcmp(c->keys, "!overview")) {
            overview = !overview;
            pan_x = pan_y = 0;
        } else if (!strcmp(c->keys, "!fade")) {
            tui_cfg.fade = !tui_cfg.fade;
            tui_cfg_save();
        } else if (!strcmp(c->keys, "!walls")) {
            tui_cfg.boxwalls = !tui_cfg.boxwalls;
            tui_cfg_save();
        } else if (!strcmp(c->keys, "!tiles"))
            next_map_style();
        else if (!strcmp(c->keys, "!look3d")) {
            if (v3d_there()) {
                tui_cfg.look3d = !tui_cfg.look3d;
                tui_cfg_save();
                tui_toast(tui_cfg.look3d ? "3D look: Fendeep" : "3D look: plain");
            } else
                tui_toast("No 3D view here");
        } else if (!strcmp(c->keys, "!controls"))
            controls_help();
        else if (!strcmp(c->keys, "!sound"))
            sound_menu();
        else if (!strcmp(c->keys, "!character"))
            return character_page();
        else if (!strcmp(c->keys, "!update")) {
            update_menu();
            return kq_h != kq_t; /* the save keys, after an update */
        }
        return 0;
    }
    send_keys(c->keys);
    return 1;
}


/* ------------------------------------------------------------------ character page */
/* Who the hero is, how they are, and what they wear, on one screen.
 * Up/Down move along the worn things, A offers what to do with one,
 * X shows NetHack's attributes (^X), Y the conduct, B closes. */
typedef struct {
    const char *slot;
    struct obj *o;
} Worn;

static int worn_list(Worn *w)
{
    int n = 0;
#define WORN(label, obj) (w[n].slot = (label), w[n].o = (obj), n++)
    WORN("Weapon", uwep);
    WORN(u.twoweap ? "2nd weapon" : "Alternate", uswapwep);
    WORN("Quiver", uquiver);
    WORN("Shield", uarms);
    WORN("Body armor", uarm);
    WORN("Cloak", uarmc);
    WORN("Shirt", uarmu);
    WORN("Helmet", uarmh);
    WORN("Gloves", uarmg);
    WORN("Boots", uarmf);
    WORN("Amulet", uamul);
    WORN("Left ring", uleft);
    WORN("Right ring", uright);
    WORN("Eyes", ublindf);
#undef WORN
    return n;
}

static void str_text(char *buf, size_t sz)
{
    int st = ACURR(A_STR);
    if (st > 18 && st <= STR18(100)) {
        if (st == STR18(100))
            snprintf(buf, sz, "18/**");
        else
            snprintf(buf, sz, "18/%02d", st - 18);
    } else
        snprintf(buf, sz, "%d", st > 18 ? st - 100 : st);
}

/* "(being worn)" and the like say what the slot already says */
static void worn_trim(char *buf)
{
    static const char *const say[] = {"(being worn)", "(weapon in hand)", "(weapons in hands)",
                                      "(wielded)", "(at the ready)", "(in quiver)", "(in quiver pouch)",
                                      "(alternate weapon; not wielded)", "(wielded in other hand)",
                                      "(on left hand)", "(on right hand)", NULL};
    int i;
    size_t n = strlen(buf);
    for (i = 0; say[i]; i++) {
        size_t k = strlen(say[i]);
        if (n > k && !strcmp(buf + n - k, say[i]) && buf[n - k - 1] == ' ') {
            buf[n - k - 1] = 0;
            return;
        }
    }
}

/* a labelled bar: label, "now(max)" and the fill */
static void char_bar(int x, int y, int w, const char *label, long now, long max, Uint32 col)
{
    char num[48];
    int bh = 14, fw;
    snprintf(num, sizeof num, "%ld(%ld)", now, max);
    tui_text(x, y, UI_SIZE_HINT, label, COL_DIM);
    tui_text(x + w - tui_text_w(UI_SIZE_HINT, num), y, UI_SIZE_HINT, num, COL_TEXT);
    y += tui_line(UI_SIZE_HINT) + 2;
    tui_fill(x, y, w, bh, COL_PANEL2);
    fw = max > 0 ? (int) ((long) (w - 4) * (now < 0 ? 0 : now > max ? max : now) / max) : 0;
    tui_fill(x + 2, y + 2, fw, bh - 4, col);
}

static void char_draw(int cursor)
{
    Worn worn[16];
    int nw = worn_list(worn), i, x0 = 16, y0 = 12, W = tui_W - 32, H = tui_H - 24;
    int lx = x0 + 24, lw = W * 2 / 5, rx = x0 + lw + 44, rw = x0 + W - 24 - rx;
    int y, line = tui_line(UI_SIZE_MENU), small = tui_line(UI_SIZE_HINT), port = 88, body;
    char buf[BUFSZ], buf2[BUFSZ];
    const char *role = flags.female && NH_urole.name.f ? NH_urole.name.f : NH_urole.name.m;
    int hp = Upolyd ? u.mh : u.uhp, hpmax = Upolyd ? u.mhmax : u.uhpmax;

    tui_draw_scene();
    tui_panel(x0, y0, W, H);

    /* portrait and name */
    y = y0 + 16;
    tui_fill(lx - 2, y - 2, port + 4, port + 4, COL_BORDER);
    tui_fill(lx, y, port, port, COL_BG);
    if (!tui_draw_icon(hero_glyph, lx, y, port))
        tui_glyph(lx + (port - tui_advance(72)) / 2, y + (port - 72) / 2, 72, '@', COL_TEXT);
    {
        int tx = lx + port + 20, tw = x0 + W - 24 - tx;
        snprintf(buf, sizeof buf, "%s the %s", NH_plname, rank_of(u.ulevel, Role_switch, flags.female));
        tui_text_clip(tx, y + 2, UI_SIZE_TITLE, buf, COL_TITLE, tw);
        snprintf(buf, sizeof buf, "Level %d %s %s %s", u.ulevel, genders[flags.female].adj, NH_urace.adj, role);
        tui_text_clip(tx, y + 2 + tui_line(UI_SIZE_TITLE) + 4, UI_SIZE_HINT, buf, COL_TEXT, tw);
        snprintf(buf, sizeof buf, "%s, serving %s", aligns[1 - u.ualign.type].adj, u_gname());
        buf[0] = highc(buf[0]);
        tui_text_clip(tx, y + 2 + tui_line(UI_SIZE_TITLE) + 4 + small, UI_SIZE_HINT, buf, COL_DIM, tw);
        if (Upolyd) {
            snprintf(buf, sizeof buf, "Now a %s", NH_MNAME(&mons[u.umonnum]));
            tui_text_clip(tx, y + 2 + tui_line(UI_SIZE_TITLE) + 4 + 2 * small, UI_SIZE_HINT, buf, COL_ACCENT, tw);
        }
    }
    y += port + 16;
    tui_fill(x0 + 2, y, W - 4, 1, COL_PANEL2);
    y += 14;
    body = y;

    /* bars */
    {
        Uint32 hc = hp * 100 <= hpmax * 15 ? COL_WARN
                    : hp * 100 <= hpmax * 50 ? TUI_RGB(240, 200, 60) : TUI_RGB(90, 200, 90);
        long lo = u.ulevel > 1 ? newuexp(u.ulevel - 1) : 0, hi = newuexp(u.ulevel);
        char_bar(lx, y, lw, Upolyd ? "Hit points (polymorphed)" : "Hit points", hp, hpmax, hc);
        y += small + 26;
        char_bar(lx, y, lw, "Power", u.uen, u.uenmax, TUI_RGB(80, 140, 240));
        y += small + 26;
        if (u.ulevel < MAXULEV) {
            char lab[48];
            snprintf(lab, sizeof lab, "Experience to level %d", u.ulevel + 1);
            char_bar(lx, y, lw, lab, u.uexp - lo, hi - lo, TUI_RGB(200, 160, 255));
        } else
            char_bar(lx, y, lw, "Experience", u.uexp, u.uexp, TUI_RGB(200, 160, 255));
        y += small + 30;
    }

    /* the six attributes */
    {
        static const char *const an[6] = {"St", "Dx", "Co", "In", "Wi", "Ch"};
        static const int ai[6] = {A_STR, A_DEX, A_CON, A_INT, A_WIS, A_CHA};
        int bw = (lw - 5 * 8) / 6, bhh = small + line + 8;
        for (i = 0; i < 6; i++) {
            int bx = lx + i * (bw + 8);
            tui_fill(bx, y, bw, bhh, COL_PANEL2);
            tui_text(bx + (bw - tui_text_w(UI_SIZE_HINT, an[i])) / 2, y + 4, UI_SIZE_HINT, an[i], COL_DIM);
            if (ai[i] == A_STR)
                str_text(buf, sizeof buf);
            else
                snprintf(buf, sizeof buf, "%d", ACURR(ai[i]));
            {
                int fs = tui_text_w(UI_SIZE_MENU, buf) <= bw - 6 ? UI_SIZE_MENU : UI_SIZE_HINT;
            tui_text(bx + (bw - tui_text_w(fs, buf)) / 2, y + 4 + small + (UI_SIZE_MENU - fs) / 2, fs, buf,
                     ACURR(ai[i]) > ABASE(ai[i]) ? COL_SELECTED
                     : ACURR(ai[i]) < ABASE(ai[i]) ? COL_WARN : COL_TEXT);
            }
        }
        y += bhh + 16;
    }

    /* the rest, two columns of label: value */
    {
        const char *lab[8];
        static char val[8][BUFSZ];
        int n = 0;
        lab[n] = "Armor class"; snprintf(val[n++], BUFSZ, "%d", u.uac);
        lab[n] = "Gold"; snprintf(val[n++], BUFSZ, "%ld", money_cnt(NH_invent));
        lab[n] = "Turn"; snprintf(val[n++], BUFSZ, "%ld", NH_moves);
        (void) NH_DESCRIBE_LEVEL(buf2);
        if (!strncmp(buf2, "Dlvl:", 5))
            snprintf(buf2, sizeof buf2, "level %d", depth(&u.uz));
        else
            (void) mungspaces(buf2);
        lab[n] = "Where"; snprintf(val[n++], BUFSZ, "%s", buf2);
        lab[n] = "Branch"; snprintf(val[n++], BUFSZ, "%s", NH_dungeons[u.uz.dnum].dname);
        lab[n] = "Deepest"; snprintf(val[n++], BUFSZ, "level %d", deepest_lev_reached(FALSE));
        for (i = 0; i < n; i++) {
            int cy = y + i * (small + 4), vx = lx + tui_text_w(UI_SIZE_HINT, "Armor class") + 16;
            tui_text(lx, cy, UI_SIZE_HINT, lab[i], COL_DIM);
            tui_text_clip(vx, cy, UI_SIZE_HINT, val[i], COL_TEXT, lx + lw - vx);
        }
        y += n * (small + 4) + 12;
    }

    /* how the hero is: hunger, load, conditions */
    {
        int cx = lx, any = 0;
        const char *st[2 + BL_MASK_BITS];
        int ns = 0;
        Uint32 col = COL_WARN;
        if (st_val[BL_HUNGER][0] && strcmp(st_val[BL_HUNGER], " "))
            st[ns++] = st_val[BL_HUNGER];
        if (st_val[BL_CAP][0] && strcmp(st_val[BL_CAP], " "))
            st[ns++] = st_val[BL_CAP];
        for (i = 0; i < BL_MASK_BITS; i++)
            if (st_cond & (1L << i))
                st[ns++] = cond_names[i];
        tui_text(cx, y, UI_SIZE_HINT, "Status", COL_DIM);
        y += small + 2;
        for (i = 0; i < ns; i++) {
            const char *t = st[i];
            int tw;
            while (*t == ' ')
                t++;
            if (!*t)
                continue;
            tw = tui_text_w(UI_SIZE_HINT, t) + 16;
            if (cx + tw > lx + lw)
                cx = lx, y += small + 10;
            tui_fill(cx, y, tw, small + 4, COL_PANEL2);
            tui_text(cx + 8, y + 2, UI_SIZE_HINT, t, col);
            cx += tw + 8;
            any = 1;
        }
        if (!any)
            tui_text(cx, y + 2, UI_SIZE_HINT, "Fine", COL_SELECTED);
    }

    /* what is worn and wielded */
    y = body;
    {
        int rowh = UI_ICON + 4, labw = tui_text_w(UI_SIZE_HINT, "Right ring") + 12;
        for (i = 0; i < nw; i++) {
            int ry = y + i * rowh, ix = rx + labw;
            if (i == cursor) {
                tui_fill(rx - 8, ry - 3, rw + 16, rowh - 2, COL_CURSOR);
                tui_fill(rx - 8, ry - 3, 4, rowh - 2, COL_TITLE);
            }
            tui_text(rx, ry + (UI_ICON - small) / 2 + 2, UI_SIZE_HINT, worn[i].slot, COL_DIM);
            if (!worn[i].o) {
                tui_frame(ix, ry, UI_ICON, UI_ICON, COL_PANEL2, 1);
                tui_text(ix + UI_ICON + 10, ry + (UI_ICON - small) / 2 + 2, UI_SIZE_HINT, "-", COL_DIM);
                continue;
            }
            {
                int gl = obj_to_glyph(worn[i].o, rn2_on_display_rng), och, oc;
                unsigned os;
                int color = NO_COLOR, at = 0;
                Uint32 tc = COL_TEXT;
                if (!tui_draw_icon(gl, ix, ry, UI_ICON)) {
                    nh_mapglyph(gl, &och, &oc, &os, 0, 0);
                    tui_fill(ix, ry, UI_ICON, UI_ICON, COL_BG);
                    tui_glyph(ix + (UI_ICON - tui_advance(UI_SIZE_MENU)) / 2, ry + 2, UI_SIZE_MENU, och,
                              tui_nhcolor(oc));
                }
                snprintf(buf, sizeof buf, "%s", doname(worn[i].o));
                worn_trim(buf);
                if (iflags.use_menu_color && nh_menu_coloring(buf, &color, &at))
                    tc = tui_nhcolor(color);
                tui_text_clip(ix + UI_ICON + 10, ry + (UI_ICON - small) / 2 + 2, UI_SIZE_HINT, buf, tc,
                              rx + rw - (ix + UI_ICON + 10));
            }
        }
    }
    tui_fill(x0 + 2, y0 + H - small - 18, W - 4, 1, COL_PANEL2);
    tui_text_clip(lx, y0 + H - small - 12, UI_SIZE_HINT,
                  "Up/Down: equipment   A: use it   X: attributes   Y: conduct   B: close", COL_ACCENT,
                  W - 48);
}

static int character_page(void)
{
    Worn worn[16];
    int nw = worn_list(worn), cursor = 0;
    Tev ev;

    while (cursor < nw - 1 && !worn[cursor].o)
        cursor++;
    if (!worn[cursor].o)
        cursor = 0;

    for (;;) {
        char_draw(cursor);
        tui_present();
        if (!tui_wait(&ev, -1))
            continue;
        if (ev.type == TEV_QUIT)
            return 0;
        if (ev.type == TEV_DIR && (ev.dir == TDIR_N || ev.dir == TDIR_S)) {
            cursor = (cursor + (ev.dir == TDIR_S ? 1 : nw - 1)) % nw;
            continue;
        }
        if (ev.type != TEV_BTN)
            continue;
        switch (ev.btn) {
        case BI_B:
        case BI_START:
        case BI_MENU:
            tui_input_flush();
            return 0;
        case BI_A:
            if (worn[cursor].o) {
                char name[BUFSZ];
                snprintf(name, sizeof name, "%s", doname(worn[cursor].o));
                if (item_action_popup(worn[cursor].o, name))
                    return 1;
            }
            break;
        case BI_X:
            tui_input_flush();
            send_keys("\030");
            return 1;
        case BI_Y:
            tui_input_flush();
            send_keys("#conduct");
            return 1;
        }
    }
}

/* the X popup */
static char cmd_right[256][24];
static TuiItem cmd_items[256];
static int cmd_index[256];

static void cmd_fill(TuiList *L)
{
    int i, n = 0, h;
    for (i = 0; i < tui_ncmds && n < 256; i++) {
        if (tui_cmds[i].cat != L->tab)
            continue;
        memset(&cmd_items[n], 0, sizeof cmd_items[n]);
        cmd_items[n].text = (char *) tui_cmds[i].label;
        cmd_items[n].selectable = 1;
        cmd_right[n][0] = 0;
        for (h = 0; h < HK_COUNT; h++)
            if (!strcmp(tui_cfg.hotkey[h], tui_cmds[i].id)) {
                if (cmd_right[n][0])
                    strncat(cmd_right[n], " ", sizeof cmd_right[n] - strlen(cmd_right[n]) - 1);
                strncat(cmd_right[n], tui_hk_names[h], sizeof cmd_right[n] - strlen(cmd_right[n]) - 1);
            }
        cmd_items[n].right = cmd_right[n][0] ? cmd_right[n] : NULL;
        cmd_index[n] = i;
        n++;
    }
    L->items = cmd_items;
    L->n = n;
}

static int cmd_custom(TuiList *L, const Tev *ev)
{
    int h;
    if (ev->type != TEV_BTN)
        return TL_NO;
    if (ev->btn == BI_X) {
        L->result = -1;
        return TL_EXIT;
    }
    for (h = 0; h < HK_COUNT; h++)
        if (ev->btn == tui_hk_button[h] && L->n) {
            const TuiCmd *c = &tui_cmds[cmd_index[L->cursor]];
            char msg[96];
            snprintf(tui_cfg.hotkey[h], sizeof tui_cfg.hotkey[h], "%s", c->id);
            tui_cfg_save();
            cmd_fill(L);
            snprintf(msg, sizeof msg, "%s = %s", tui_hk_names[h], c->label);
            tui_toast(msg);
            return TL_HANDLED;
        }
    return TL_NO;
}

static int last_cmd_tab;
static int command_popup(void)
{
    TuiList L;
    int r;
    memset(&L, 0, sizeof L);
    L.title = "Commands";
    L.tabs = tui_cat_names;
    L.ntabs = tui_ncats;
    L.tab = last_cmd_tab;
    L.how = TUI_PICK_ONE;
    L.custom = cmd_custom;
    L.on_tab = cmd_fill;
    L.hint = "A: run   Left/Right: tab   L1 R1 L2 R2 F1 F2: put on that button";
    cmd_fill(&L);
    r = tui_list_run(&L);
    last_cmd_tab = L.tab;
    tui_toast_text[0] = 0;
    tui_input_flush();
    if (r < 0)
        return 0;
    return run_cmd(&tui_cmds[cmd_index[r]]);
}

static int game_menu(void)
{
    static const char *const labels[] = {
        "Resume", "Character", "Save and exit", "Controls and buttons", "Map zoom in", "Map zoom out",
        "Map style", "3D look", "Line-drawn walls (text)", "Fade to dark", "Sound volumes", "Message log", "NetHack options",
        "NetHack help", "Check for updates", "Quit game (no save)",
    };
    static const char *const ids[] = {
        "", "character", "save", "controls", "zoom", "zoomout", "tiles", "look3d", "walls", "fade", "sound", "msglog", "options", "help", "update", "quit",
    };
    TuiItem items[sizeof labels / sizeof labels[0]];
    int which[sizeof labels / sizeof labels[0]];
    TuiList L;
    int i, n = 0, r;
    char title[64];

    memset(items, 0, sizeof items);
    for (i = 0; i < (int) (sizeof labels / sizeof labels[0]); i++) {
        static char ver[48];
        if (!strcmp(ids[i], "look3d") && !v3d_there())
            continue; /* NetHack 3.6.7: no 3D view */
        if (!strcmp(ids[i], "tiles"))
            items[n].right = tilesets[tiles_on() ? tui_cfg.tiles : 0].name;
        else if (!strcmp(ids[i], "look3d"))
            items[n].right = tui_cfg.look3d ? "Fendeep" : "plain";
        else if (!strcmp(ids[i], "walls"))
            items[n].right = tui_cfg.boxwalls ? "on" : "off";
        else if (!strcmp(ids[i], "fade"))
            items[n].right = tui_cfg.fade ? "on" : "off";
        else if (!strcmp(ids[i], "update")) {
            const UpdateStatus *u = update_status();
            if (u->state == UP_AVAILABLE)
                snprintf(ver, sizeof ver, "v%s is out", u->latest);
            else
                snprintf(ver, sizeof ver, "v%s", TRIMHACK_VERSION);
            items[n].right = ver;
        }
        items[n].text = (char *) labels[i];
        items[n].selectable = 1;
        which[n++] = i;
    }
    memset(&L, 0, sizeof L);
    snprintf(title, sizeof title, "Trimhack %s - slot %d", TRIMHACK_VERSION, trimui_slot);
    L.title = title;
    L.items = items;
    L.n = n;
    L.how = TUI_PICK_ONE;
    L.hint = "A: choose   B: back";
    r = tui_list_run(&L);
    tui_input_flush();
    if (r <= 0)
        return 0;
    return run_cmd(tui_cmd_find(ids[which[r]]));
}

/* getpos: the X popup there */
static int getpos_popup(void)
{
    static const char *const labels[] = {
        "Pick this spot (.)", "Next monster (m)", "Previous monster (M)", "Next object (o)",
        "Previous object (O)", "Next door (d)", "Next interesting thing (a)", "Stairs up (<)",
        "Stairs down (>)", "Altar (_)", "Back to me (@)", "Help (?)",
    };
    static const char keys[] = ".mMoOda<>_@?";
    TuiItem items[16];
    TuiList L;
    int i, r;
    memset(items, 0, sizeof items);
    for (i = 0; i < (int) (sizeof labels / sizeof labels[0]); i++) {
        items[i].text = (char *) labels[i];
        items[i].selectable = 1;
    }
    memset(&L, 0, sizeof L);
    L.title = "Pick a position";
    L.items = items;
    L.n = i;
    L.how = TUI_PICK_ONE;
    L.hint = "A: choose   B: back";
    r = tui_list_run(&L);
    tui_input_flush();
    return r < 0 ? 0 : keys[r];
}

static void message_log(void)
{
    char **lines;
    TuiItem *items;
    TuiList L;
    int i;

    if (!hist_n) {
        tui_toast("No messages yet");
        return;
    }
    lines = (char **) alloc(hist_n * sizeof *lines);
    items = (TuiItem *) alloc(hist_n * sizeof *items);
    memset(items, 0, hist_n * sizeof *items);
    for (i = 0; i < hist_n; i++)
        items[i].text = (char *) hist_get(i);
    memset(&L, 0, sizeof L);
    L.title = "Message log";
    L.items = items;
    L.n = hist_n;
    L.how = TUI_PICK_NONE;
    L.top = hist_n; /* the newest at the bottom */
    L.hint = "Up/Down: scroll   L1/R1: page   A/B: close";
    {
        /* tui_list_run keeps top in range; start at the end */
        L.cursor = 0;
    }
    tui_list_run(&L);
    free(items);
    free(lines);
}

/* ------------------------------------------------------------------ key input */

static int get_key(void)
{
    Tev ev;
    int k, h;

    if ((k = kq_pop()) >= 0)
        return k;
    if (program_state.done_hup)
        return '\033';
    input_starts();
    tui_input_flush();
    for (;;) {
        /* closed while one of Trimhack's popups was up: the popup took the event */
        if (program_state.done_hup) {
            show_cursor = FALSE;
            return '\033';
        }
        show_cursor = TRUE;
        draw_scene_cursor();
        if (trimui_in_getpos)
            tui_hintbar("Move: d-pad   A: pick   B: cancel   L1/R1: monsters/objects   L2/R2: < >   X: more");
        tui_present();
        if (!tui_wait(&ev, fade_moving ? 16 : -1))
            continue;
        tui_toast_text[0] = 0;
        switch (ev.type) {
        case TEV_QUIT:
            show_cursor = FALSE;
            on_quit();
            return '\033';
        case TEV_DIR:
            show_cursor = FALSE;
            k = dir_key(ev.dir);
            if (tui_held(BI_B))
                k = toupper(k); /* run, or in getpos: move 8 */
            return k;
        case TEV_KEY:
            show_cursor = FALSE;
            return ev.key;
        case TEV_PAN:
            look_around(ev.dir);
            continue;
        case TEV_BTN:
            break;
        default:
            continue;
        }
        if (trimui_in_getpos) {
            switch (ev.btn) {
            case BI_A: k = '.'; break;
            case BI_B: case BI_MENU: k = '\033'; break;
            case BI_X: k = getpos_popup(); break;
            case BI_Y: k = '@'; break;
            case BI_L1: k = 'm'; break;
            case BI_R1: k = 'o'; break;
            case BI_L2: k = '<'; break;
            case BI_R2: k = '>'; break;
            case BI_SELECT: k = '?'; break;
            default: k = 0;
            }
            if (k) {
                show_cursor = FALSE;
                return k;
            }
            continue;
        }
        switch (ev.btn) {
        case BI_R3:
            overview = !overview;
            pan_x = pan_y = 0;
            continue;
        case BI_L3:
            pan_x = pan_y = 0;
            view_turn = 0, view_tilt = TILT;
            continue;
        case BI_A: {
            char c;
            (void) context_action(&c);
            show_cursor = FALSE;
            return c;
        }
        case BI_B:
            continue; /* B alone does nothing here: it is the run button */
        case BI_X:
            if (command_popup() && (k = kq_pop()) >= 0) {
                show_cursor = FALSE;
                return k;
            }
            continue;
        case BI_Y:
            show_cursor = FALSE;
            return 'i';
        case BI_SELECT:
            message_log();
            continue;
        case BI_START:
        case BI_MENU:
            if (game_menu() && (k = kq_pop()) >= 0) {
                show_cursor = FALSE;
                return k;
            }
            continue;
        }
        for (h = 0; h < HK_COUNT; h++)
            if (ev.btn == tui_hk_button[h]) {
                if (run_cmd(tui_cmd_find(tui_cfg.hotkey[h])) && (k = kq_pop()) >= 0) {
                    show_cursor = FALSE;
                    return k;
                }
                break;
            }
    }
}

static int trimui_nhgetch(void)
{
    int k = get_key();
    /* acting brings the view back to the hero (not in getpos: that moves a cursor) */
    if (!trimui_in_getpos)
        overview = FALSE, pan_x = pan_y = 0;
    return k == 0 ? '\033' : k;
}

static int trimui_nh_poskey(NH_COORD *x, NH_COORD *y, int *mod)
{
    *x = *y = *mod = 0;
    return trimui_nhgetch();
}

/* ------------------------------------------------------------------ prompts */
/* "In what direction?" */
static char ask_direction(const char *query)
{
    Tev ev;
    tui_input_flush();
    for (;;) {
        draw_scene_cursor();
        {
            int s = UI_SIZE_TITLE, w = tui_text_w(s, query) + 40, x = (tui_W - w) / 2, y = msg_h() + 30;
            tui_panel(x, y, w, tui_line(s) + 16);
            tui_text(x + 20, y + 8, s, query, COL_TITLE);
        }
        tui_hintbar("D-pad: direction   A: here (.)   L1: up (<)   R1: down (>)   B: cancel");
        tui_present();
        if (!tui_wait(&ev, -1))
            continue;
        if (ev.type == TEV_QUIT)
            return '\033';
        if (ev.type == TEV_DIR)
            return dir_key(ev.dir);
        if (ev.type == TEV_KEY)
            return (char) ev.key;
        if (ev.type == TEV_BTN)
            switch (ev.btn) {
            case BI_A: return '.';
            case BI_L1: case BI_L2: return '<';
            case BI_R1: case BI_R2: return '>';
            case BI_B: case BI_MENU: case BI_SELECT: return '\033';
            }
    }
}

/* parses "[$a-cf or ?*]" into the letters it offers */
static int parse_choices(const char *query, char *out, int max, char *title, int tmax)
{
    const char *lb = strrchr(query, '['), *rb, *p;
    int n = 0;

    if (!lb || !(rb = strchr(lb, ']')))
        return 0;
    snprintf(title, tmax, "%.*s", (int) (lb - query), query);
    for (p = lb + 1; p < rb && n < max - 1; p++) {
        if (*p == ' ')
            continue;
        if (!strncmp(p, "or", 2) && (p[2] == ' ' || p[2] == '?' || p[2] == '*')) {
            p++;
            continue;
        }
        if (p[1] == '-' && p + 2 < rb && isalpha((uchar) p[0]) && isalpha((uchar) p[2])) {
            char c;
            for (c = p[0]; c <= p[2] && n < max - 1; c++)
                out[n++] = c;
            p += 2;
            continue;
        }
        if (!strchr(out, *p) || n == 0)
            out[n++] = *p;
    }
    out[n] = 0;
    return n;
}

static char pick_item(const char *query, const char *letters)
{
    TuiItem items[80];
    char texts[80][BUFSZ], title[BUFSZ];
    TuiList L;
    int i, n = 0, r;
    char dummy[80];

    parse_choices(query, dummy, sizeof dummy, title, sizeof title);
    memset(items, 0, sizeof items);
    for (i = 0; letters[i] && n < 80; i++) {
        char c = letters[i];
        struct obj *o = obj_by_letter(c);
        if (c == '?' )
            continue; /* the list is already here */
        if (c == '*')
            snprintf(texts[n], BUFSZ, "Choose from everything I carry...");
        else if (c == '-')
            snprintf(texts[n], BUFSZ, "Nothing / bare hands");
        else if (o) {
            snprintf(texts[n], BUFSZ, "%s", doname(o));
            {
                int oc, och;
                unsigned os;
                int gl = obj_to_glyph(o, rn2_on_display_rng);
                nh_mapglyph(gl, &och, &oc, &os, 0, 0);
                items[n].sym = och;
                items[n].symcolor = tui_nhcolor(oc);
                items[n].glyph = gl + 1;
            }
        } else if (isalpha((uchar) c))
            continue; /* a letter with nothing on it */
        else
            snprintf(texts[n], BUFSZ, "%c", c);
        items[n].text = texts[n];
        items[n].accel = c;
        items[n].selectable = 1;
        if (o && iflags.use_menu_color) {
            int col = NO_COLOR, at = 0;
            if (nh_menu_coloring(texts[n], &col, &at))
                items[n].color = tui_nhcolor(col);
        }
        items[n].data = c;
        n++;
    }
    if (!n)
        return '\033';
    memset(&L, 0, sizeof L);
    L.title = title;
    L.items = items;
    L.n = n;
    L.how = TUI_PICK_ONE;
    L.hint = "A: choose   B: cancel";
    r = tui_list_run(&L);
    tui_input_flush();
    return r < 0 ? '\033' : (char) items[r].data;
}

static char trimui_yn_function(const char *query, const char *resp, NH_CHAR_P def)
{
    char res, choices[BUFSZ], title[BUFSZ], letters[80], hbuf[BUFSZ * 2];
    int k;

    if ((k = kq_pop()) >= 0) {
        res = (char) k;
        goto done;
    }
    if (program_state.done_hup)
        return resp && strchr(resp, 'q') ? 'q' : resp && strchr(resp, 'n') ? 'n' : '\033';
    input_starts();
    if (resp) {
        const char *labels[32];
        char keys[33];
        int n = 0, i, d = 0;
        char *e;
        snprintf(choices, sizeof choices, "%s", resp);
        if ((e = strchr(choices, '\033')) != 0)
            *e = 0;
        for (i = 0; choices[i] && n < 32; i++) {
            char c = choices[i];
            static char single[32][2];
            switch (c) {
            case 'y': labels[n] = "Yes"; break;
            case 'n': labels[n] = "No"; break;
            case 'q': labels[n] = "Cancel"; break;
            case 'a': labels[n] = "All"; break;
            case '#': continue;
            default:
                single[n][0] = c, single[n][1] = 0;
                labels[n] = single[n];
            }
            if (c == def)
                d = n;
            keys[n++] = c;
        }
        keys[n] = 0;
        i = tui_choice(query, labels, keys, n, d);
        if (i < 0)
            res = strchr(choices, 'q') ? 'q' : strchr(choices, 'n') ? 'n' : def ? def : '\033';
        else
            res = keys[i];
    } else if (strstri(query, "direction")) {
        res = ask_direction(query);
    } else if (parse_choices(query, letters, sizeof letters, title, sizeof title)) {
        res = pick_item(query, letters);
    } else {
        char buf[BUFSZ] = "";
        res = tui_osk(query, buf, 2, NULL) && buf[0] ? buf[0] : '\033';
    }
done:
    tui_input_flush();
    if (res != '\033' && res != '?' && res != '*' && res != '-' && !resp) {
        if (!strncmp(query, "What do you want to eat", 23))
            tui_sfx("eat");
        else if (!strncmp(query, "What do you want to drink", 25))
            tui_sfx("drink");
    } else if (res == 'y' && resp && strstri(query, "; eat it?"))
        tui_sfx("eat"); /* "There is a food ration here; eat it?" */
    else if (res == 'y' && resp && strstri(query, "Drink from the"))
        tui_sfx("drink"); /* a fountain or sink */
    snprintf(hbuf, sizeof hbuf, "%s %c", query, res == '\033' ? ' ' : res);
    hist_add(hbuf);
    return res;
}

static void trimui_getlin(const char *query, char *bufp)
{
    char buf[BUFSZ] = "", hbuf[BUFSZ * 2];
    const char *quick = (strstri(query, "write") || strstri(query, "engrave")) ? "Elbereth" : NULL;

    if (program_state.done_hup) {
        Strcpy(bufp, "\033");
        return;
    }
    input_starts();
    if (!tui_osk(query, buf, BUFSZ - 1, quick))
        Strcpy(bufp, "\033");
    else
        Strcpy(bufp, buf);
    tui_input_flush();
    snprintf(hbuf, sizeof hbuf, "%s %s", query, bufp[0] == '\033' ? "" : bufp);
    hist_add(hbuf);
}

static int trimui_get_ext_cmd(void)
{
    TuiItem items[200];
    int idx[200], n = 0, i, r;
    TuiList L;

    if (pending_ext) {
        const char *want = pending_ext;
        pending_ext = 0;
        for (i = 0; extcmdlist[i].ef_txt; i++)
            if (!strcmp(extcmdlist[i].ef_txt, want))
                return i;
        return -1;
    }
    memset(items, 0, sizeof items);
    for (i = 0; extcmdlist[i].ef_txt && n < 200; i++) {
        if ((extcmdlist[i].flags & CMD_NOT_AVAILABLE) || ((extcmdlist[i].flags & WIZMODECMD) && !wizard))
            continue;
        if (!strcmp(extcmdlist[i].ef_txt, "#") || !strcmp(extcmdlist[i].ef_txt, "?"))
            continue;
        items[n].text = (char *) extcmdlist[i].ef_txt;
        items[n].right = extcmdlist[i].ef_desc;
        items[n].selectable = 1;
        idx[n++] = i;
    }
    memset(&L, 0, sizeof L);
    L.title = "Extended command";
    L.items = items;
    L.n = n;
    L.how = TUI_PICK_ONE;
    L.hint = "A: run   B: cancel   L1/R1: page";
    r = tui_list_run(&L);
    tui_input_flush();
    return r < 0 ? -1 : idx[r];
}

static int trimui_doprev_message(void)
{
    message_log();
    return 0;
}

/* ------------------------------------------------------------------ status */
static void trimui_status_init(void)
{
    int i;
    genl_status_init();
    for (i = 0; i < MAXBLSTATS; i++)
        st_val[i][0] = 0, st_color[i] = NO_COLOR;
    for (i = 0; i < BL_MASK_BITS; i++)
        st_condcolor[i] = NO_COLOR;
}

static void trimui_status_update(int fld, genericptr_t ptr, int chg, int percent, int color,
                                 unsigned long *colormasks)
{
    char *text = (char *) ptr, goldbuf[40], buf[BUFSZ];
    const char *fmt;
    char *p;
    int i, c;

    (void) chg;
    if (fld == BL_FLUSH || fld == BL_RESET) {
        if (gfx_up && fld == BL_RESET)
            refresh_screen();
        return;
    }
    if (fld < 0 || fld >= MAXBLSTATS)
        return;
    if (fld == BL_CONDITION) {
        st_cond = *(long *) ptr;
        for (i = 0; i < BL_MASK_BITS; i++) {
            st_condcolor[i] = NO_COLOR;
            if (colormasks)
                for (c = 0; c < CLR_MAX; c++)
                    if (colormasks[c] & (1UL << i))
                        st_condcolor[i] = c;
        }
        return;
    }
    if (fld == BL_GOLD)
        text = decode_mixed(goldbuf, text);
    fmt = status_fieldfmt[fld] ? status_fieldfmt[fld] : "%s";
    snprintf(buf, sizeof buf, fmt, text);
    for (p = buf; *p == ' '; p++)
        ;
    snprintf(st_val[fld], BUFSZ, "%s", p);
    for (p = eos(st_val[fld]); p > st_val[fld] && p[-1] == ' ';)
        *--p = 0;
    st_color[fld] = color & 0xFF;
    (void) percent;
    if (fld == BL_HP)
        st_raw_hp = atol(text);
    if (fld == BL_HPMAX)
        st_raw_hpmax = atol(text);
    if (fld == BL_HP || fld == BL_HPMAX)
        st_hp_pct = st_raw_hpmax > 0 ? (int) (st_raw_hp * 100 / st_raw_hpmax) : 100;
}

/* ------------------------------------------------------------------ the rest */
#ifdef TRIMHACK_NH5
static void trimui_print_glyph(winid win, coordxy x, coordxy y, const glyph_info *gi, const glyph_info *bkgi)
{
    int glyph = gi->glyph, bkglyph = bkgi ? bkgi->glyph : NO_GLYPH;
    int ch = gi->ttychar, color = gi->gm.sym.color;
    unsigned special = gi->gm.glyphflags;
    (void) win;
    if (x < 0 || x >= COLNO || y < 0 || y >= ROWNO)
        return;
#else
static void trimui_print_glyph(winid win, XCHAR_P x, XCHAR_P y, int glyph, int bkglyph)
{
    int ch, color;
    unsigned special;
    (void) win;
    if (x < 0 || x >= COLNO || y < 0 || y >= ROWNO)
        return;
    nh_mapglyph(glyph, &ch, &color, &special, x, y);
#endif
    mapc[x][y].glyph = glyph;
    mapc[x][y].bkglyph = bkglyph;
    mapc[x][y].ch = ch;
    mapc[x][y].color = color;
    mapc[x][y].special = special;
}

static void trimui_raw_print(const char *str)
{
    fprintf(stderr, "%s\n", str);
    if (gfx_up && str && *str) {
        hist_add(str);
        message(str);
        refresh_screen();
    }
}

static void trimui_raw_print_bold(const char *str)
{
    trimui_raw_print(str);
}

static void trimui_nhbell(void)
{
}

static void trimui_number_pad(int state)
{
    (void) state;
}

static void trimui_delay_output(void)
{
    if (!gfx_up)
        return;
    refresh_screen();
    SDL_Delay(35);
}

static void trimui_mark_synch(void)
{
    refresh_screen();
}

static void trimui_wait_synch(void)
{
    refresh_screen();
}

#ifdef CLIPPING
static void trimui_cliparound(int x, int y)
{
    (void) x;
    (void) y; /* the map follows the cursor by itself */
}
#endif

static void trimui_get_nh_event(void)
{
}

static void trimui_update_inventory(NH5_ARG1(int arg))
{
    NH5_ONLY((void) arg;)
}

static void trimui_suspend_nhwindows(const char *s)
{
    (void) s;
}

static void trimui_resume_nhwindows(void)
{
}

#ifndef TRIMHACK_NH5
static void trimui_start_screen(void)
{
}

static void trimui_end_screen(void)
{
}
#endif

static char *trimui_getmsghistory(NH_BOOL_P init)
{
    static int at;
    if (init)
        at = 0;
    if (at < hist_n)
        return (char *) hist_get(at++);
    return (char *) 0;
}

static void trimui_putmsghistory(const char *msg, NH_BOOL_P restoring)
{
    (void) restoring;
    if (msg)
        hist_add(msg);
}

static void trimui_outrip(winid w, int how, time_t when)
{
    genl_outrip(w, how, when);
}

/* MustardOS closing the game (SIGTERM: SDL turns it into a quit event, which
 * wakes whatever is waiting for a button): NetHack saves and exits */
static void on_quit(void)
{
    if (!program_state.done_hup) {
        slot_write_info(); /* now: between a new hero's first words and the first turn, NetHack saves and exits at once */
        hangup(SIGHUP);
    }
}

static void trimui_init_nhwindows(int *argcp, char **argv)
{
    (void) argcp;
    (void) argv;
    fprintf(stderr, "Trimhack %s (NetHack %d.%d.%d)\n", TRIMHACK_VERSION, VERSION_MAJOR, VERSION_MINOR, PATCHLEVEL);
    tui_cfg_load();
    if (!tui_gfx_init()) {
        fprintf(stderr, "trimhack: no screen\n");
        nh_terminate(EXIT_FAILURE);
    }
    tui_input_init();
    tui_audio_init();
    update_init();
    gfx_up = TRUE;
    {
        int x, y;
        for (x = 0; x < COLNO; x++)
            for (y = 0; y < ROWNO; y++)
                mapc[x][y].glyph = NO_GLYPH, mapc[x][y].ch = ' ';
    }
    tui_quit_hook = on_quit;
    iflags.window_inited = TRUE;
    iflags.num_pad = FALSE;
    refresh_screen();
}

static void trimui_exit_nhwindows(const char *str)
{
    int i;
    slot_write_info(); /* the latest turn, when saving */
    if (str && *str)
        fprintf(stderr, "%s\n", str);
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && (wins[i].type == NHW_MENU || wins[i].type == NHW_TEXT))
            trimui_destroy_nhwindow(i);
    if (gfx_up) {
        tui_cfg_save();
        tui_audio_quit();
        tui_gfx_quit();
        gfx_up = FALSE;
    }
    iflags.window_inited = FALSE;
    if (relaunch) { /* updated: launch.sh starts the new version */
        fprintf(stderr, "trimhack: updated, restarting\n");
        fflush(NULL);
        exit(RELAUNCH_STATUS);
    }
}

/* ------------------------------------------------------------------ save slots */
/* The game is saved in save/slot1..slot5 (patched set_savefile_name), so
 * any hero can have any name. slotN.info, written while playing, describes
 * the hero for the start screen. */
#define NSLOTS 5
int trimui_slot = 1;

typedef struct {
    boolean used;
    boolean old; /* saved by another NetHack version: it can't be loaded */
    char name[PL_NSIZ], desc[BUFSZ], nhver[16];
} SlotInfo;

/* the NetHack version this game is, as slot infos record it */
static const char *nh_version_str(void)
{
    static char v[16];
    snprintf(v, sizeof v, "%d.%d.%d", VERSION_MAJOR, VERSION_MINOR, PATCHLEVEL);
    return v;
}

/* whether this NetHack loads a save written by version ver: its own, and those
 * back to VERSION_COMPATIBILITY (5.0.1 loads 5.0.0's) */
static boolean nh_loads_version(const char *ver)
{
#ifdef VERSION_COMPATIBILITY
    int a, b, c;
    long v;

    if (sscanf(ver, "%d.%d.%d", &a, &b, &c) == 3) {
        v = ((long) a << 24) | ((long) b << 16) | ((long) c << 8);
        return v >= (VERSION_COMPATIBILITY & ~0xffL)
               && v <= (((long) VERSION_MAJOR << 24) | ((long) VERSION_MINOR << 16) | ((long) PATCHLEVEL << 8));
    }
#endif
    return strcmp(ver, nh_version_str()) == 0;
}

static boolean slot_saved(int n)
{
    char path[64];
    snprintf(path, sizeof path, "save/slot%d", n);
    return access(path, F_OK) == 0;
}

static void slot_read(int n, SlotInfo *si)
{
    char path[64], line[BUFSZ];
    char role[64] = "", race[64] = "", where[64] = "", xl[16] = "", turn[24] = "";
    FILE *f;

    memset(si, 0, sizeof *si);
    si->used = slot_saved(n);
    if (!si->used)
        return;
    snprintf(si->name, sizeof si->name, "Hero");
    snprintf(si->nhver, sizeof si->nhver, "3.6.7"); /* infos from before 5.0 don't say */
    snprintf(path, sizeof path, "save/slot%d.info", n);
    if ((f = fopen(path, "r")) != 0) {
        while (fgets(line, sizeof line, f)) {
            char *v = strchr(line, '=');
            line[strcspn(line, "\r\n")] = 0;
            if (!v)
                continue;
            *v++ = 0;
            if (!strcmp(line, "name"))
                snprintf(si->name, sizeof si->name, "%s", v);
            else if (!strcmp(line, "role"))
                snprintf(role, sizeof role, "%s", v);
            else if (!strcmp(line, "race"))
                snprintf(race, sizeof race, "%s", v);
            else if (!strcmp(line, "where"))
                snprintf(where, sizeof where, "%s", v);
            else if (!strcmp(line, "xl"))
                snprintf(xl, sizeof xl, "%s", v);
            else if (!strcmp(line, "turn"))
                snprintf(turn, sizeof turn, "%s", v);
            else if (!strcmp(line, "nethack"))
                snprintf(si->nhver, sizeof si->nhver, "%s", v);
        }
        fclose(f);
    }
    if (role[0])
        snprintf(si->desc, sizeof si->desc, "%s the %s %s, XL %s, %s, T:%s", si->name, race, role, xl, where,
                 turn);
    else
        snprintf(si->desc, sizeof si->desc, "%s", si->name);
    si->old = !nh_loads_version(si->nhver);
    if (si->old) {
        size_t l = strlen(si->desc);
        snprintf(si->desc + l, sizeof si->desc - l, " (NetHack %s)", si->nhver);
    }
}

/* while playing: what the start screen shows for this slot */
static void slot_write_info(void)
{
    char path[64];
    SafeFile sf;
    FILE *f;

    if (!(program_state.in_moveloop || program_state.something_worth_saving) || program_state.gameover)
        return;
    snprintf(path, sizeof path, "save/slot%d.info", trimui_slot);
    if (!(f = safe_open(&sf, path)))
        return;
    fprintf(f, "nethack=%s\n", nh_version_str());
    fprintf(f, "name=%s\nrole=%s\nrace=%s\nxl=%d\nwhere=%s %d\nturn=%ld\n", NH_plname,
            (flags.female && NH_urole.name.f) ? NH_urole.name.f : NH_urole.name.m, NH_urace.adj, u.ulevel,
            In_endgame(&u.uz) ? "the Planes" : NH_dungeons[u.uz.dnum].dname, depth(&u.uz), NH_moves);
    safe_close(&sf, 0);
}

static void slot_delete(int n)
{
    char path[64];
    snprintf(path, sizeof path, "save/slot%d", n);
    (void) unlink(path);
    snprintf(path, sizeof path, "save/slot%d.info", n);
    (void) unlink(path);
}

static boolean slots_show_update;

static int slots_custom(TuiList *L, const Tev *ev)
{
    static const char *const yesno[] = {"Delete", "Keep"};
    char q[BUFSZ];
    int n;

    /* the background check found a newer release while the screen was up: draw it again */
    if (ev->type == TEV_NONE && !slots_show_update && update_status()->state == UP_AVAILABLE) {
        L->result = -2;
        return TL_EXIT;
    }
    if (ev->type != TEV_BTN || ev->btn != BI_X || L->cursor >= NSLOTS)
        return TL_NO;
    n = L->cursor + 1;
    if (!slot_saved(n))
        return TL_HANDLED;
    snprintf(q, sizeof q, "Delete the game in slot %d for good?", n);
    if (tui_choice(q, yesno, "yn", 2, 1) == 0) {
        slot_delete(n);
        L->result = -2; /* draw the list again */
        return TL_EXIT;
    }
    tui_input_flush();
    return TL_HANDLED;
}

/* "How do you want to play?", once each time Trimhack starts: the flat map, in
 * the style last used, or the 3D view. START > Map style changes it any time. */
static void ask_view(void)
{
    static const char *const labels[] = {"Traditional", "3D"};
    int r;

    if (!v3d_there()) { /* nothing to ask */
        if (tui_cfg.tiles == STYLE_3D)
            tui_cfg.tiles = tui_cfg.flat;
        load_tiles();
        return;
    }
    r = tui_choice("How do you want to play?", labels, "t3", 2, tui_cfg.tiles == STYLE_3D);
    tui_input_flush();
    if (r >= 0) {
        tui_cfg.tiles = r ? STYLE_3D : tui_cfg.flat;
        tui_cfg_save();
    }
    load_tiles();
}

static void trimui_askname(void)
{
    SlotInfo si[NSLOTS];
    TuiItem items[NSLOTS + 2];
    char updtext[64];
    int upd_at = -1, exit_at;
    char texts[NSLOTS][BUFSZ], buf[BUFSZ];
    char labels[NSLOTS][16];
    TuiList L;
    int i, r, cur = 0;

    ask_view();
again:
    memset(items, 0, sizeof items);
    for (i = 0; i < NSLOTS; i++) {
        slot_read(i + 1, &si[i]);
        snprintf(labels[i], sizeof labels[i], "Slot %d", i + 1);
        snprintf(texts[i], BUFSZ, "%s", si[i].used ? si[i].desc : "- empty: new game -");
        items[i].text = texts[i];
        items[i].right = labels[i];
        items[i].color = si[i].used && !si[i].old ? COL_TEXT : COL_DIM;
        items[i].selectable = 1;
    }
    exit_at = NSLOTS;
    slots_show_update = update_status()->state == UP_AVAILABLE;
    if (slots_show_update) {
        upd_at = NSLOTS;
        exit_at = NSLOTS + 1;
        snprintf(updtext, sizeof updtext, "Update to v%s", update_status()->latest);
        items[upd_at].text = updtext;
        items[upd_at].color = COL_ACCENT;
        items[upd_at].right = "new";
        items[upd_at].selectable = 1;
    }
    items[exit_at].text = (char *) "Exit";
    items[exit_at].selectable = 1;
    memset(&L, 0, sizeof L);
    L.title = "Trimhack - pick a save slot";
    L.items = items;
    L.n = exit_at + 1;
    L.cursor = cur;
    L.how = TUI_PICK_ONE;
    L.custom = slots_custom;
    L.hint = "A: play this slot   X: delete the saved game";
    r = tui_list_run(&L);
    tui_input_flush();
    if (r == -2) {
        cur = L.cursor;
        goto again;
    }
    if (r >= 0 && r == upd_at) {
        static const char *const yesno[] = {"Update now", "Not now"};
        char q[BUFSZ];
        snprintf(q, sizeof q, "Update to v%s? Trimhack restarts.", update_status()->latest);
        if (tui_choice(q, yesno, "yn", 2, 0) == 0 && update_install_ui())
            update_restart();
        cur = r;
        goto again;
    }
    if (r == exit_at || r < 0) {
        if (r < 0 && !program_state.done_hup)
            goto again;
        trimui_exit_nhwindows((char *) 0);
        nh_terminate(EXIT_SUCCESS);
    }
    trimui_slot = r + 1;
    if (si[r].used && si[r].old) {
        /* a save from another NetHack version (3.6.7 under 5.0): it can't be
         * loaded, so the slot can only start again */
        static const char *const ny[] = {"New game", "Back"};
        char q[BUFSZ];
        snprintf(q, sizeof q, "%s was saved by NetHack %s, which this NetHack %s can't load. "
                 "Start a new game in slot %d?", si[r].name, si[r].nhver, nh_version_str(), r + 1);
        if (tui_choice(q, ny, "yn", 2, 1) != 0)
            goto again;
        slot_delete(r + 1);
        si[r].used = FALSE;
    }
    if (si[r].used) { /* continue: NetHack restores save/slotN */
        snprintf(NH_plname, PL_NSIZ, "%s", si[r].name);
        return;
    }
    snprintf(buf, sizeof buf, "%s", tui_cfg.lastname[0] ? tui_cfg.lastname : "Hero");
    if (!tui_osk("Who are you?", buf, PL_NSIZ - 1, NULL) || !buf[0]) {
        if (program_state.done_hup)
            snprintf(buf, sizeof buf, "Hero");
        else
            goto again;
    }
    tui_input_flush();
    snprintf(NH_plname, PL_NSIZ, "%s", buf);
    snprintf(tui_cfg.lastname, sizeof tui_cfg.lastname, "%s", NH_plname);
    tui_cfg_save();
}

/* a list of choices for one part of the character; -1 cancelled */
static int pick_part(const char *title, const char **names, const int *ok, int n)
{
    TuiItem items[40];
    int map[40], m = 0, i, r;
    TuiList L;
    memset(items, 0, sizeof items);
    for (i = 0; i < n; i++)
        if (ok[i]) {
            items[m].text = (char *) names[i];
            items[m].selectable = 1;
            map[m++] = i;
        }
    if (m == 1)
        return map[0];
    items[m].text = (char *) "Random";
    items[m].selectable = 1;
    map[m++] = ROLE_RANDOM;
    memset(&L, 0, sizeof L);
    L.title = title;
    L.items = items;
    L.n = m;
    L.how = TUI_PICK_ONE;
    L.hint = "A: choose   B: start over";
    r = tui_list_run(&L);
    tui_input_flush();
    return r < 0 ? -2 - 1000 : map[r];
}

static void bail_out(void)
{
    clearlocks();
    trimui_exit_nhwindows((char *) 0);
    nh_terminate(EXIT_SUCCESS);
}

static void trimui_player_selection(void)
{
    static const char *const first[] = {"Pick for me", "Let me choose", "Exit"};
    const char *names[40];
    int ok[40], i, r, chosen = 0;

again:
    rigid_role_checks();
    if (flags.initrole < 0 || flags.initrace < 0 || flags.initgend < 0 || flags.initalign < 0) {
        r = tui_choice("Shall I pick your character's role, race, gender and alignment?", first, "ynq", 3, 0);
        if (r == 2 || r < 0)
            bail_out();
        if (r == 0) {
            if (flags.initrole == ROLE_NONE)
                flags.initrole = ROLE_RANDOM;
            if (flags.initrace == ROLE_NONE)
                flags.initrace = ROLE_RANDOM;
            if (flags.initgend == ROLE_NONE)
                flags.initgend = ROLE_RANDOM;
            if (flags.initalign == ROLE_NONE)
                flags.initalign = ROLE_RANDOM;
        } else
            chosen = 1;
    }
    /* role */
    if (flags.initrole == ROLE_NONE) {
        for (i = 0; roles[i].name.m; i++) {
            names[i] = (flags.initgend == 1 && roles[i].name.f) ? roles[i].name.f : roles[i].name.m;
            ok[i] = ok_role(i, flags.initrace, flags.initgend, flags.initalign);
        }
        r = pick_part("Pick a role", names, ok, i);
        if (r < -1000)
            goto restart;
        flags.initrole = r;
    }
    if (flags.initrole == ROLE_RANDOM) {
        flags.initrole = pick_role(flags.initrace, flags.initgend, flags.initalign, PICK_RANDOM);
        if (flags.initrole < 0)
            flags.initrole = randrole(FALSE);
    }
    /* race */
    if (flags.initrace == ROLE_NONE) {
        for (i = 0; races[i].noun; i++) {
            names[i] = races[i].noun;
            ok[i] = ok_race(flags.initrole, i, flags.initgend, flags.initalign);
        }
        r = pick_part("Pick a race", names, ok, i);
        if (r < -1000)
            goto restart;
        flags.initrace = r;
    }
    if (flags.initrace == ROLE_RANDOM || !validrace(flags.initrole, flags.initrace)) {
        flags.initrace = pick_race(flags.initrole, flags.initgend, flags.initalign, PICK_RANDOM);
        if (flags.initrace < 0)
            flags.initrace = randrace(flags.initrole);
    }
    /* gender */
    if (flags.initgend == ROLE_NONE) {
        for (i = 0; i < ROLE_GENDERS; i++) {
            names[i] = genders[i].adj;
            ok[i] = ok_gend(flags.initrole, flags.initrace, i, flags.initalign);
        }
        r = pick_part("Pick a gender", names, ok, i);
        if (r < -1000)
            goto restart;
        flags.initgend = r;
    }
    if (flags.initgend == ROLE_RANDOM || !validgend(flags.initrole, flags.initrace, flags.initgend)) {
        flags.initgend = pick_gend(flags.initrole, flags.initrace, flags.initalign, PICK_RANDOM);
        if (flags.initgend < 0)
            flags.initgend = randgend(flags.initrole, flags.initrace);
    }
    /* alignment */
    if (flags.initalign == ROLE_NONE) {
        for (i = 0; i < ROLE_ALIGNS; i++) {
            names[i] = aligns[i].adj;
            ok[i] = ok_align(flags.initrole, flags.initrace, flags.initgend, i);
        }
        r = pick_part("Pick an alignment", names, ok, i);
        if (r < -1000)
            goto restart;
        flags.initalign = r;
    }
    if (flags.initalign == ROLE_RANDOM || !validalign(flags.initrole, flags.initrace, flags.initalign)) {
        flags.initalign = pick_align(flags.initrole, flags.initrace, flags.initgend, PICK_RANDOM);
        if (flags.initalign < 0)
            flags.initalign = randalign(flags.initrole, flags.initrace);
    }
    {
        static const char *const conf[] = {"Play", "Start over", "Exit"};
        char q[BUFSZ];
        const char *rn = (flags.initgend == 1 && roles[flags.initrole].name.f) ? roles[flags.initrole].name.f
                                                                                 : roles[flags.initrole].name.m;
        snprintf(q, sizeof q, "%s the %s %s %s %s", NH_plname, aligns[flags.initalign].adj,
                 genders[flags.initgend].adj, races[flags.initrace].adj, rn);
        r = tui_choice(q, conf, "ynq", 3, 0);
        if (r == 2)
            bail_out();
        if (r != 0)
            goto restart;
    }
    (void) chosen;
    return;
restart:
    flags.initrole = flags.initrace = flags.initgend = flags.initalign = ROLE_NONE;
    goto again;
}

static char trimui_message_menu(NH_CHAR_P let, int how, const char *mesg)
{
    return genl_message_menu(let, how, mesg);
}

static void trimui_putmixed(winid w, int attr, const char *str)
{
    genl_putmixed(w, attr, str);
}

/* ------------------------------------------------------------------ the procs */
#ifdef TRIMHACK_NH5
static win_request_info *trimui_ctrl_nhwindow(winid w, int req, win_request_info *wri)
{
    (void) w;
    (void) req;
    return wri;
}

struct window_procs trimui_procs = {
    "trimui", wp_trimui,
    WC_COLOR | WC_HILITE_PET | WC_INVERSE,
    WC2_HILITE_STATUS | WC2_FLUSH_STATUS | WC2_RESET_STATUS | WC2_SUPPRESS_HIST,
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 },
    trimui_init_nhwindows, trimui_player_selection, trimui_askname, trimui_get_nh_event,
    trimui_exit_nhwindows, trimui_suspend_nhwindows, trimui_resume_nhwindows, trimui_create_nhwindow,
    trimui_clear_nhwindow, trimui_display_nhwindow, trimui_destroy_nhwindow, trimui_curs, trimui_putstr,
    trimui_putmixed, trimui_display_file, trimui_start_menu, trimui_add_menu, trimui_end_menu,
    trimui_select_menu, trimui_message_menu, trimui_mark_synch, trimui_wait_synch,
#ifdef CLIPPING
    trimui_cliparound,
#endif
#ifdef POSITIONBAR
    0,
#endif
    trimui_print_glyph, trimui_raw_print, trimui_raw_print_bold, trimui_nhgetch, trimui_nh_poskey,
    trimui_nhbell, trimui_doprev_message, trimui_yn_function, trimui_getlin, trimui_get_ext_cmd,
    trimui_number_pad, trimui_delay_output,
#ifdef CHANGE_COLOR
    0,
#ifdef MACOS9
    0, 0,
#endif
    0,
#endif
    trimui_outrip, genl_preference_update, trimui_getmsghistory, trimui_putmsghistory,
    trimui_status_init, genl_status_finish, genl_status_enablefield, trimui_status_update,
    genl_can_suspend_no, trimui_update_inventory, trimui_ctrl_nhwindow,
};
#else
struct window_procs trimui_procs = {
    "trimui",
    WC_COLOR | WC_HILITE_PET | WC_INVERSE,
    WC2_HILITE_STATUS | WC2_FLUSH_STATUS | WC2_RESET_STATUS | WC2_SUPPRESS_HIST,
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 },
    trimui_init_nhwindows, trimui_player_selection, trimui_askname, trimui_get_nh_event,
    trimui_exit_nhwindows, trimui_suspend_nhwindows, trimui_resume_nhwindows, trimui_create_nhwindow,
    trimui_clear_nhwindow, trimui_display_nhwindow, trimui_destroy_nhwindow, trimui_curs, trimui_putstr,
    trimui_putmixed, trimui_display_file, trimui_start_menu, trimui_add_menu, trimui_end_menu,
    trimui_select_menu, trimui_message_menu, trimui_update_inventory, trimui_mark_synch,
    trimui_wait_synch,
#ifdef CLIPPING
    trimui_cliparound,
#endif
#ifdef POSITIONBAR
    0,
#endif
    trimui_print_glyph, trimui_raw_print, trimui_raw_print_bold, trimui_nhgetch, trimui_nh_poskey,
    trimui_nhbell, trimui_doprev_message, trimui_yn_function, trimui_getlin, trimui_get_ext_cmd,
    trimui_number_pad, trimui_delay_output,
#ifdef CHANGE_COLOR
    0, 0,
#ifdef MAC
    0, 0,
#endif
    0,
#endif
    trimui_start_screen, trimui_end_screen, trimui_outrip, genl_preference_update,
    trimui_getmsghistory, trimui_putmsghistory, trimui_status_init, genl_status_finish,
    genl_status_enablefield, trimui_status_update, genl_can_suspend_no,
};
#endif
