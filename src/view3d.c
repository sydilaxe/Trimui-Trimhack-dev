/* Trimhack: the 3D map style: NetHack 5.0's map as a lit 3D dungeon, with
 * Super-duper NetHack's models (Trailmarks HQ; see tools/superduper/README.md),
 * drawn by the renderer in r3d.c. It shows what the flat map shows, nothing
 * more: every square's glyph, dim and cool where it is only remembered.
 *
 * It draws only when the map changes or something is gliding, so a quiet
 * dungeon costs no battery. */
#include "tui.h"
#include "view3d.h"

#include "hack.h"
#include "nhcompat.h"

#ifndef TRIMHACK_NH5
int v3d_there(void)
{
    return 0;
}

int v3d_ready(void)
{
    return 0;
}

int v3d_draw(const V3Scene *s)
{
    (void) s;
    return 0;
}
#else
#include "r3d.h"

#include <math.h>
#include <unistd.h>

NH_TILEMAP_DECL;

#define MODELS "lamplit.3d"
#define PAINT "fendeep.3dt"
#define WALL_H .85f
#define LOW_H .26f
#define GLIDE_MS 150.f

static R3Models models;
static int tried;
static R3View vw;
static uint32_t *pic; /* the shaded picture, before it is scaled up */
static int pic_scale;

/* ------------------------------------------------------------------ what moves */
typedef struct {
    int mon, x, y;       /* which monster, and its square */
    float px, pz;        /* where it is shown */
    float x0, z0, t;     /* gliding from there, 0..1 */
    float yaw, yaw_to;
    int hero, live;
} Ent;
#define MAXENT 400
static Ent ents[MAXENT];
static int nents;

typedef struct {
    float p[3], v[3], c[3], size, age, life, fall;
} Spark;
#define MAXSPARK 500
static Spark sparks[MAXSPARK];
static int nsparks;
static int fx_was[COLNO][ROWNO]; /* the effect last seen on each square */

static float cam_x, cam_z, cam_dist, cam_turn, cam_tilt;
static int facing; /* the nearest of the eight ways: 0 north, 1 north-east .. */
static Uint32 last_t, last_sum;
static int last_moving;
static float glow[ROWNO][COLNO][3];

/* its own dice: the game's must not be disturbed */
static unsigned dice = 1;
static int have_paint, painted; /* Fendeep's stone and ground (V3Scene.look) */

/* a square's surface; the painted ones differ a little from square to square */
static const uint32_t *skin(int k, int x, int y)
{
    return painted ? r3_paint[k * R3_VARS + ((x * 7 + y * 13 + (x * y >> 1)) & (R3_VARS - 1))] : r3_tex[k];
}

static float rnd01(void)
{
    dice = dice * 1103515245u + 12345u;
    return (dice >> 16 & 0x7FFF) / 32768.f;
}

static float turn(float a)
{
    while (a > 3.14159f)
        a -= 6.28318f;
    while (a < -3.14159f)
        a += 6.28318f;
    return a;
}

int v3d_there(void)
{
    return access(MODELS, R_OK) == 0;
}

int v3d_ready(void)
{
    if (!tried) {
        tried = 1;
        if (r3_load(&models, MODELS)) {
            r3_textures();
            have_paint = r3_load_paint(PAINT);
            fprintf(stderr, "trimhack: 3D: %d models%s\n", models.nmodels, have_paint ? "" : ", no " PAINT);
        } else
            fprintf(stderr, "trimhack: no %s: no 3D view\n", MODELS);
    }
    return models.nmodels > 0;
}

static const R3Model *model_of(int glyph)
{
    int t = glyph_is_body(glyph) ? -1 : NH_GLYPH2TILE(glyph);
    if (t < 0 || t >= models.ntiles || models.tile[t] < 0)
        return NULL;
    return &models.m[models.tile[t]];
}

static void spark(float x, float y, float z, float vx, float vy, float vz, const float c[3], float size, float life,
                  float fall)
{
    Spark *s;
    if (nsparks >= MAXSPARK)
        return;
    s = &sparks[nsparks++];
    s->p[0] = x, s->p[1] = y, s->p[2] = z;
    s->v[0] = vx, s->v[1] = vy, s->v[2] = vz;
    s->c[0] = c[0], s->c[1] = c[1], s->c[2] = c[2];
    s->size = size, s->age = 0, s->life = life, s->fall = fall;
}

/* follows each monster from square to square: the nearest of its kind that was
 * there before (what the player's eye would take it for) */
static void track(const V3Scene *s, float dt)
{
    static unsigned char took[COLNO][ROWNO];
    int i, x, y, pass, n = nents;
#define CELL(X, Y) (&s->cells[(X) * ROWNO + (Y)])
#define HERO_AT(X, Y) ((X) == u.ux && (Y) == u.uy)

    memset(took, 0, sizeof took);
    if (s->snap)
        n = nents = nsparks = 0;
    for (i = 0; i < n; i++)
        ents[i].live = 0;
    for (pass = 0; pass < 2; pass++) /* those that stayed, then those that stepped */
        for (i = 0; i < n; i++) {
            Ent *e = &ents[i];
            int bx = -1, by = -1, best = 99, dx, dy;
            if (e->live)
                continue;
            for (dx = -2; dx <= 2; dx++)
                for (dy = -2; dy <= 2; dy++) {
                    int g, d = dx * dx + dy * dy;
                    x = e->x + dx, y = e->y + dy;
                    if ((!pass && d) || d >= best || x < 1 || x >= COLNO || y < 0 || y >= ROWNO || took[x][y])
                        continue;
                    g = CELL(x, y)->glyph;
                    if (e->hero ? HERO_AT(x, y) : glyph_is_monster(g) && !HERO_AT(x, y) && glyph_to_mon(g) == e->mon)
                        bx = x, by = y, best = d;
                }
            if (bx < 0)
                continue;
            took[bx][by] = 1;
            e->live = 1;
            if (glyph_is_monster(CELL(bx, by)->glyph))
                e->mon = glyph_to_mon(CELL(bx, by)->glyph);
            if (best) {
                e->yaw_to = atan2f((float) (bx - e->x), (float) (by - e->y));
                e->x0 = e->px, e->z0 = e->pz, e->t = 0;
                e->x = bx, e->y = by;
            }
        }
    for (i = nents = 0; i < n; i++)
        if (ents[i].live)
            ents[nents++] = ents[i];
    for (x = 1; x < COLNO; x++)
        for (y = 0; y < ROWNO; y++)
            if (glyph_is_monster(CELL(x, y)->glyph) && !took[x][y] && nents < MAXENT) {
                Ent *e = &ents[nents++];
                memset(e, 0, sizeof *e);
                e->mon = glyph_to_mon(CELL(x, y)->glyph);
                e->hero = HERO_AT(x, y);
                e->x = x, e->y = y;
                e->px = x + .5f, e->pz = y + .5f;
                e->t = 1;
                e->yaw = e->yaw_to = e->hero ? .35f : u.ux > x ? .5f : -.5f;
            }
    last_moving = 0;
    for (i = 0; i < nents; i++) {
        Ent *e = &ents[i];
        float d;
        if (e->t < 1) {
            float k;
            e->t += dt / GLIDE_MS;
            if (e->t >= 1)
                e->t = 1;
            else
                last_moving = 1;
            k = e->t * e->t * (3 - 2 * e->t);
            e->px = e->x0 + (e->x + .5f - e->x0) * k;
            e->pz = e->z0 + (e->y + .5f - e->z0) * k;
        }
        d = turn(e->yaw_to - e->yaw);
        if (fabsf(d) > .02f) {
            e->yaw += d * fminf(1, dt / 70.f);
            last_moving = 1;
        } else
            e->yaw = e->yaw_to;
    }
}

/* ------------------------------------------------------------------ light */
static void shine(float x, float z, float reach, float r, float g, float b, const V3Scene *s)
{
    int cx, cy, x0 = (int) (x - reach), x1 = (int) (x + reach) + 1, y0 = (int) (z - reach), y1 = (int) (z + reach) + 1;
    for (cx = x0 < 0 ? 0 : x0; cx <= x1 && cx < COLNO; cx++)
        for (cy = y0 < 0 ? 0 : y0; cy <= y1 && cy < ROWNO; cy++) {
            float dx = cx + .5f - x, dz = cy + .5f - z, k = 1 - sqrtf(dx * dx + dz * dz) / reach;
            /* only onto what is in sight: light must not show what the map doesn't */
            if (k <= 0 || s->fade[cx * ROWNO + cy] <= s->fade_dark)
                continue;
            k *= k;
            glow[cy][cx][0] += r * k, glow[cy][cx][1] += g * k, glow[cy][cx][2] += b * k;
        }
}

/* the zaps and explosions, by NetHack's kinds */
static const float zapc[8][3] = {{.55f, .65f, 1}, {1, .45f, .12f}, {.45f, .8f, 1}, {.7f, .45f, 1},
                                 {.55f, .1f, .75f}, {.95f, .95f, .6f}, {.3f, .9f, .25f}, {.75f, .95f, .2f}};
static const float expc[7][3] = {{.4f, .3f, .55f}, {.35f, .9f, .25f}, {.6f, .42f, .2f}, {.25f, .5f, 1},
                                 {.85f, .4f, 1}, {1, .45f, .12f}, {.5f, .85f, 1}};

/* an effect square: its kind (0 none), colour, and for a beam the way it runs */
static int effect(int g, const float **c, float dir[2])
{
    static const float white[3] = {1, .95f, .8f}, shield[3] = {.4f, .9f, 1}, dig[3] = {.9f, .7f, .4f};
    static const float ways[4][2] = {{0, 1}, {1, 0}, {.707f, .707f}, {.707f, -.707f}};
    dir[0] = dir[1] = 0;
    if (glyph_is_cmap_zap(g)) {
        int z = g - GLYPH_ZAP_OFF;
        *c = zapc[(z >> 2) & 7];
        dir[0] = ways[z & 3][0], dir[1] = ways[z & 3][1];
        return 1 + ((z >> 2) & 7);
    }
    if (glyph_is_explosion(g)) {
        *c = expc[((g - GLYPH_EXPLODE_OFF) / MAXEXPCHARS) % 7];
        return 20;
    }
    if (glyph_is_cmap(g))
        switch (glyph_to_cmap(g)) {
        case S_digbeam: *c = dig; return 30;
        case S_flashbeam: *c = white; return 31;
        case S_ss1: case S_ss2: case S_ss3: case S_ss4: *c = shield; return 32;
        }
    return 0;
}

/* ------------------------------------------------------------------ the dungeon */
static int is_wall(int g)
{
    return glyph_is_cmap(g) && glyph_to_cmap(g) >= S_vwall && glyph_to_cmap(g) <= S_trwall;
}

static int wall_kind(int g)
{
    return g >= GLYPH_CMAP_SOKO_OFF ? 4 : g >= GLYPH_CMAP_KNOX_OFF ? 3 : g >= GLYPH_CMAP_GEH_OFF ? 2
           : g >= GLYPH_CMAP_MINES_OFF ? 1 : 0;
}

/* something known here that isn't rock or wall */
static int is_open(const V3Scene *s, int x, int y)
{
    int g;
    if (x < 1 || x >= COLNO || y < 0 || y >= ROWNO)
        return 0;
    g = CELL(x, y)->glyph;
    return g != NO_GLYPH && !is_wall(g) && !glyph_is_unexplored(g) && !glyph_is_nothing(g)
           && !(glyph_is_cmap(g) && glyph_to_cmap(g) == S_stone);
}

/* open, and part of a room: not a corridor or doorway beyond the wall, which hide nothing worth seeing */
static int is_room(const V3Scene *s, int x, int y)
{
    return is_open(s, x, y) && !IS_DOOR(levl[x][y].typ) && levl[x][y].typ != CORR && levl[x][y].typ != SCORR;
}

/* a wall between the viewer and a room is cut low, to see over: there is room just
 * beyond it, the way the view faces. One that runs straight away from the viewer hides nothing */
static float wall_top(const V3Scene *s, int x, int y)
{
    static const signed char ways[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
    int c, i;
    if (x < 1 || x >= COLNO || y < 0 || y >= ROWNO || !is_wall(CELL(x, y)->glyph))
        return 0;
    c = glyph_to_cmap(CELL(x, y)->glyph);
    if ((facing % 4 == 0 && c == S_vwall) || (facing % 4 == 2 && c == S_hwall))
        return WALL_H;
    for (i = facing + 7; i <= facing + 9; i++)
        if (is_room(s, x + ways[i % 8][0], y + ways[i % 8][1]))
            return LOW_H;
    return WALL_H;
}

static void quad(const R3Surf *sf, float ax, float ay, float az, float bx, float by, float bz, float cx, float cy,
                 float cz, float dx, float dy, float dz, float u0, float v0, float u1, float v1)
{
    float p[4][3] = {{ax, ay, az}, {bx, by, bz}, {cx, cy, cz}, {dx, dy, dz}};
    float uv[4][2] = {{u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}};
    r3_quad(&vw, sf, p, uv);
}

static void floor_quad(const R3Surf *sf, float x, float y, float z, float w, int flip)
{
    float e = sf->key ? .999f : 1;
    quad(sf, x, y, z, x, y, z + w, x + w, y, z + w, x + w, y, z, flip & 1 ? e : 0, flip & 2 ? e : 0, flip & 1 ? 0 : e,
         flip & 2 ? 0 : e);
}

/* one side of a wall block, from its top at h down to what is beside it: bricks where
 * that is a room or doorway; plain dark stone where it is rock, a tunnel dug through it, or
 * a lower wall: nobody could see bricks there, it is only where the view cuts the wall away */
static void wall_side(const V3Scene *s, int x, int y, int kind, int seen, float h, int dx, int dy)
{
    float n = wall_top(s, x + dx, y + dy), ax, az, bx, bz;
    int open = is_open(s, x + dx, y + dy) && levl[x + dx][y + dy].typ != CORR && levl[x + dx][y + dy].typ != SCORR;
    R3Surf sf = {skin((open ? R3T_WALL : R3T_CAP) + kind, x, y), R3_TS, R3_TS, open ? 256 : 150, 0, 0, 0, 0};

    if (n >= h)
        return;
    sf.seen = seen;
    /* its left and right ends, seen from outside */
    ax = x + (dx > 0 || dy < 0), az = y + (dy > 0 || dx > 0);
    bx = x + (dx > 0 || dy > 0), bz = y + (dy > 0 || dx < 0);
    quad(&sf, ax, h, az, ax, n, az, bx, n, bz, bx, h, bz, 0, 1 - h, 1, 1 - n);
}

static void draw_wall3(const V3Scene *s, int x, int y, int seen)
{
    int k = wall_kind(CELL(x, y)->glyph);
    float h = wall_top(s, x, y);
    R3Surf sf = {skin(R3T_CAP + k, x, y), R3_TS, R3_TS, 256, 0, 0, 0, 0};
    sf.seen = seen;
    if (vw.eye[2] > y + 1)
        wall_side(s, x, y, k, seen, h, 0, 1);
    if (vw.eye[2] < y)
        wall_side(s, x, y, k, seen, h, 0, -1);
    if (vw.eye[0] > x + 1)
        wall_side(s, x, y, k, seen, h, 1, 0);
    if (vw.eye[0] < x)
        wall_side(s, x, y, k, seen, h, -1, 0);
    floor_quad(&sf, x, h, y, 1, painted ? 0 : x ^ y);
}

/* the ground of a square: its surface, and how bright */
static const uint32_t *ground(int cmap, int x, int y, int *mul, uint32_t *flags)
{
    *mul = 256;
    *flags = R3P_FLOOR;
    switch (cmap) {
    case S_corr: case S_engrcorr: return skin(R3T_CORR, x, y);
    case S_litcorr: *mul = 300; return skin(R3T_CORR, x, y);
    case S_pool: case S_water: case S_vodbridge: case S_hodbridge: *flags = 0; return skin(R3T_WATER, x, y);
    case S_lava: case S_lavawall: *flags = R3P_GLOW; return skin(R3T_LAVA, x, y);
    case S_ice: return skin(R3T_ICE, x, y);
    case S_air: *flags = 0; return skin(R3T_AIR, x, y);
    case S_cloud: *flags = 0; return skin(R3T_CLOUD, x, y);
    }
    return skin(R3T_FLOOR, x, y);
}

static void tile_surf(const V3Scene *s, int glyph, R3Surf *sf)
{
    int t = NH_GLYPH2TILE(glyph);
    memset(sf, 0, sizeof *sf);
    if (!s->tiles || t < 0 || t >= s->tn)
        return;
    sf->tex = s->tiles + (t / s->tper_row) * s->tw * s->tstride + (t % s->tper_row) * s->tw;
    sf->tw = s->tw, sf->stride = s->tstride, sf->mul = 256, sf->key = 1, sf->seen = 255;
}

/* a picture standing up, facing the viewer */
static void board(const R3Surf *sf, float x, float y, float z, float w)
{
    float a = vw.rt[0] * w * .5f, b = vw.rt[2] * w * .5f, ux = vw.up[0] * w, uy = vw.up[1] * w, uz = vw.up[2] * w;
    if (sf->tex)
        quad(sf, x - a + ux, y + uy, z - b + uz, x - a, y, z - b, x + a, y, z + b, x + a + ux, y + uy, z + b + uz, 0, 0,
             .999f, .999f);
}

static void ring(float x, float z, float r, Uint32 c, float y)
{
    static uint32_t one[1];
    R3Surf sf = {one, 1, 1, 256, R3P_GLOW, 0, 0, 255};
    float t = .07f;
    one[0] = c & 0xFFFFFF;
    quad(&sf, x - r, y, z - r, x - r, y, z - r + t, x + r, y, z - r + t, x + r, y, z - r, 0, 0, 0, 0);
    quad(&sf, x - r, y, z + r - t, x - r, y, z + r, x + r, y, z + r, x + r, y, z + r - t, 0, 0, 0, 0);
    quad(&sf, x - r, y, z - r, x - r, y, z + r, x - r + t, y, z + r, x - r + t, y, z - r, 0, 0, 0, 0);
    quad(&sf, x + r - t, y, z - r, x + r - t, y, z + r, x + r, y, z + r, x + r, y, z - r, 0, 0, 0, 0);
}

static Ent *ent_at(int x, int y)
{
    int i;
    for (i = 0; i < nents; i++)
        if (ents[i].x == x && ents[i].y == y)
            return &ents[i];
    return NULL;
}

/* what stands on a square: 1 with *m and *in filled */
static int thing(const V3Scene *s, int x, int y, int seen, const R3Model **m, R3Inst *in)
{
    int g = CELL(x, y)->glyph;
    memset(in, 0, sizeof *in);
    in->x = x + .5f, in->z = y + .5f;
    in->scale = 1, in->tint = -1, in->bright = 256, in->seen = seen;
    if (glyph_is_monster(g)) {
        Ent *e = ent_at(x, y);
        if (!(*m = model_of(g)))
            return 0;
        if (e) {
            in->x = e->px, in->z = e->pz, in->yaw = e->yaw;
            if (e->t < 1)
                in->y = .07f * sinf(3.14159f * e->t);
        }
        in->seen = 255;
        in->bright = 400;
        {   /* a little larger than life, the small ones most, to be made out */
            float h = fmaxf((*m)->hi[1], fmaxf((*m)->hi[0] - (*m)->lo[0], (*m)->hi[2] - (*m)->lo[2]));
            if (h > 0 && h < 1.1f)
                in->scale = fminf(1.8f, h < .55f ? .6f / h : fminf(1.25f, 1.1f / h));
        }
        return 1;
    }
    if (glyph_is_body(g)) {
        int c = glyph_to_body_corpsenm(g);
        if (c < 0 || c >= NUMMONS || !(*m = model_of(monnum_to_glyph(c, MALE))))
            return 0;
        in->pitch = 1.45f; /* on its back, across the square */
        in->yaw = 1.2f + (float) ((x * 7 + y * 3) % 5) * .15f;
        in->scale = .85f;
        in->y = .12f;
        in->tint = 0x8a7f74, in->tintk = .4f, in->bright = 200;
        return 1;
    }
    if (!(*m = model_of(g)))
        return 0;
    if (glyph_is_statue(g))
        in->stone = 1, in->yaw = .3f;
    else if (glyph_is_object(g))
        in->yaw = (float) ((x * 13 + y * 29) % 7) * .16f - .5f, in->bright = 330;
    return 1;
}

static Uint32 sum_up(const V3Scene *s)
{
    const unsigned char *p = (const unsigned char *) s->cells;
    Uint32 h = 2166136261u;
    size_t i;
    int v[] = {s->fx, s->fy, s->zoom, s->cursor, s->cx, s->cy, s->w, s->h, s->look, u.ux, u.uy,
               (int) (s->turn * 1000), (int) (s->tilt * 1000)};
#define MIX(b) (h = (h ^ (b)) * 16777619u)
    for (i = 0; i < sizeof(MapCell) * COLNO * ROWNO; i += 4)
        MIX(*(const Uint32 *) (p + i));
    for (i = 0; i < COLNO * ROWNO; i++)
        MIX(s->fade[i]);
    for (i = 0; i < SIZE(v); i++)
        MIX((Uint32) v[i]);
    return h;
}

/* the picture onto the screen, each of its points pic_scale wide */
static void show(const V3Scene *s)
{
    int x, y, j;
    for (y = 0; y < s->h; y++) {
        Uint32 *d = tui_px + (s->y + y) * tui_W + s->x;
        const uint32_t *p = pic + (y / pic_scale) * vw.w;
        if (pic_scale == 1)
            memcpy(d, p, s->w * 4);
        else if (y % pic_scale)
            memcpy(d, d - tui_W, s->w * 4);
        else
            for (x = 0; x < s->w; p++)
                for (j = 0; j < pic_scale && x < s->w; j++)
                    d[x++] = *p;
    }
}

int v3d_draw(const V3Scene *s)
{
    static const float dists[5] = {25, 18, 14, 11, 8.5f};
    static int have_w, have_h;
    const char *e;
    Uint32 now = SDL_GetTicks(), sum;
    float dt = last_t ? (float) (now - last_t) : 0, tx = s->fx + .5f, tz = s->fy + .5f, d, dir[2];
    const float *c;
    int x, y, i, pass, seen, moving;
    R3Light li;
    R3Inst in;
    const R3Model *m;
    Uint64 t0 = SDL_GetPerformanceCounter(), t1, t2;

    if (!pic_scale) {
        e = getenv("TRIMHACK_3D_SCALE");
        pic_scale = e && atoi(e) >= 1 && atoi(e) <= 4 ? atoi(e) : 2;
    }
    if (!pic || have_w != s->w || have_h != s->h) {
        free(pic), free(vw.px);
        have_w = s->w, have_h = s->h;
        vw.w = (s->w + pic_scale - 1) / pic_scale, vw.h = (s->h + pic_scale - 1) / pic_scale;
        pic = malloc((size_t) vw.w * vw.h * 4);
        vw.px = malloc((size_t) vw.w * vw.h * sizeof *vw.px);
        last_sum = 0;
        if (!pic || !vw.px) {
            free(pic), free(vw.px);
            pic = NULL, vw.px = NULL;
            return 0;
        }
    }
    painted = s->look && have_paint;
    /* nothing new: the same picture (a menu is being moved about over it) */
    sum = sum_up(s);
    if (sum == last_sum && !last_moving && !s->snap) {
        show(s);
        return 0;
    }
    last_sum = sum;
    last_t = now;
    if (dt > 60)
        dt = 60;

    if (s->snap)
        memset(fx_was, 0, sizeof fx_was);
    track(s, dt);

    /* the camera glides after the square it looks at */
    d = dists[s->zoom < 0 || s->zoom > 4 ? 1 : s->zoom];
    if (s->snap || !cam_dist || fabsf(tx - cam_x) + fabsf(tz - cam_z) > 14)
        cam_x = tx, cam_z = tz, cam_dist = d, cam_turn = s->turn, cam_tilt = s->tilt;
    else {
        float a = turn(s->turn - cam_turn), k = 1 - expf(-dt / 90.f);
        cam_x += (tx - cam_x) * k, cam_z += (tz - cam_z) * k, cam_dist += (d - cam_dist) * k;
        cam_turn = turn(cam_turn + a * k), cam_tilt += (s->tilt - cam_tilt) * k;
        if (fabsf(tx - cam_x) + fabsf(tz - cam_z) + fabsf(d - cam_dist) > .02f || fabsf(a) + fabsf(s->tilt - cam_tilt) > .004f)
            last_moving = 1;
        else
            cam_x = tx, cam_z = tz, cam_dist = d, cam_turn = s->turn, cam_tilt = s->tilt;
    }
    r3_camera(&vw, cam_x, .2f, cam_z, cam_dist, cam_turn, cam_tilt, vw.w * 1.3f);
    facing = (int) floorf(cam_turn / .785398f + 8.5f) % 8;
    vw.outline = 1;
    r3_clear(&vw);

    /* light standing on each square */
    memset(glow, 0, sizeof glow);
    for (x = 1; x < COLNO; x++)
        for (y = 0; y < ROWNO; y++) {
            int g = CELL(x, y)->glyph, k;
            seen = s->fade[x * ROWNO + y] - s->fade_dark;
            if (g == NO_GLYPH || seen <= 0)
                continue;
            if (levl[x][y].waslit || is_wall(g)) {
                float l = (float) seen / (s->fade_lit - s->fade_dark) * (is_wall(g) ? .18f : .32f);
                glow[y][x][0] += l * .98f, glow[y][x][1] += l, glow[y][x][2] += l * 1.04f;
            }
            if ((k = effect(g, &c, dir)) != 0)
                shine(x + .5f, y + .5f, k == 20 ? 4.5f : 3.5f, c[0] * .8f, c[1] * .8f, c[2] * .8f, s);
            if (glyph_is_cmap(g))
                switch (glyph_to_cmap(g)) {
                case S_lava: case S_lavawall: shine(x + .5f, y + .5f, 2.6f, .5f, .17f, .04f, s); break;
                case S_magic_portal: case S_teleportation_trap: case S_level_teleporter:
                    shine(x + .5f, y + .5f, 2, .35f, .12f, .5f, s); break;
                }
            else if (glyph_is_monster(g) && !HERO_AT(x, y) && emits_light(&mons[glyph_to_mon(g)]))
                shine(x + .5f, y + .5f, 3, .6f, .42f, .2f, s);
        }
    for (i = 0; i < nsparks; i++)
        if (sparks[i].size > .3f)
            shine(sparks[i].p[0], sparks[i].p[2], 3, sparks[i].c[0] * .25f, sparks[i].c[1] * .25f, sparks[i].c[2] * .25f, s);
    memset(&li, 0, sizeof li);
    li.lamp[0] = u.ux + .5f, li.lamp[1] = 1.25f, li.lamp[2] = u.uy + .8f;
    if (nents)
        for (i = 0; i < nents; i++)
            if (ents[i].hero)
                li.lamp[0] = ents[i].px + .25f, li.lamp[2] = ents[i].pz + .3f;
    li.reach = 6.5f;
    {
        struct obj *o;
        for (o = NH_invent; o; o = o->nobj)
            if (o->lamplit)
                li.reach = 9;
    }
    li.lampc[0] = 2.0f, li.lampc[1] = 1.45f, li.lampc[2] = .88f;
    li.glow = &glow[0][0][0], li.gw = COLNO, li.gh = ROWNO;

    /* the ground, the shadows on it, then what stands there */
    for (pass = 0; pass < 3; pass++)
        for (x = 1; x < COLNO; x++)
            for (y = 0; y < ROWNO; y++) {
                const MapCell *cl = CELL(x, y);
                int g = cl->glyph, bk = cl->bkglyph, cm;
                float at[3] = {x + .5f, 0, y + .5f}, sx, sy, iz, one;
                R3Surf sf;
                uint32_t fl;

                if (!is_open(s, x, y) && !(g != NO_GLYPH && is_wall(g)))
                    continue;
                if (!r3_project(&vw, at, &sx, &sy, &iz))
                    continue;
                one = vw.foc * iz * 1.6f;
                if (sx < -one || sx > vw.w + one || sy < -one || sy > vw.h + one * 1.5f)
                    continue;
                seen = (s->fade[x * ROWNO + y] - s->fade_dark) * 255 / (s->fade_lit - s->fade_dark);
                seen = seen < 0 ? 0 : seen > 255 ? 255 : seen;
                if (is_wall(g)) {
                    if (pass == 2)
                        draw_wall3(s, x, y, seen);
                    continue;
                }
                /* under a creature, a thing or an effect: the ground NetHack says is there */
                if (glyph_is_cmap(g) && !effect(g, &c, dir))
                    cm = glyph_to_cmap(g);
                else {
                    if (bk == NO_GLYPH || !glyph_is_cmap(bk) || glyph_is_unexplored(bk) || glyph_is_nothing(bk)
                        || glyph_to_cmap(bk) == S_stone || is_wall(bk))
                        bk = cmap_to_glyph(levl[x][y].seenv && levl[x][y].typ == CORR ? S_corr : S_room);
                    cm = glyph_to_cmap(bk);
                }
                if (pass == 0) {
                    const R3Model *under = glyph_is_cmap(g) ? model_of(g) : model_of(bk);
                    memset(&sf, 0, sizeof sf);
                    sf.tex = ground(cm, x, y, &sf.mul, &fl);
                    sf.tw = sf.stride = R3_TS;
                    sf.flags = fl;
                    sf.seen = seen;
                    sf.mul += (int) ((x * 31 + y * 17) % 7) * 5 - 15; /* no two flags alike */
                    sf.cut = under ? under->cut : 0;
                    floor_quad(&sf, x, cm == S_lavawall ? .7f : 0, y, 1, painted ? 0 : x * 3 + y);
                    continue;
                }
                if (pass == 1) {
                    if (seen > 60 && thing(s, x, y, seen, &m, &in) && !(HERO_AT(x, y)) && !m->cut)
                        r3_shadow(&vw, m, &in, li.lamp);
                    else if (HERO_AT(x, y) && thing(s, x, y, seen, &m, &in)) {
                        float above[3] = {in.x + .5f, 2.2f, in.z - .4f};
                        r3_shadow(&vw, m, &in, above); /* the lamp is in the hero's hand */
                    }
                    continue;
                }
                if (!glyph_is_cmap(g) && !glyph_is_unexplored(bk) && glyph_is_cmap(bk) && (m = model_of(bk)) != 0) {
                    memset(&in, 0, sizeof in); /* stairs, an altar, a doorway under whoever is on it */
                    in.x = x + .5f, in.z = y + .5f, in.scale = 1, in.tint = -1, in.bright = 256, in.seen = seen;
                    r3_model(&vw, m, &in);
                }
                if (effect(g, &c, dir))
                    continue;
                if (thing(s, x, y, seen, &m, &in)) {
                    r3_model(&vw, m, &in);
                } else if (glyph_is_swallow(g)) {
                    tile_surf(s, g, &sf);
                    if (sf.tex)
                        floor_quad(&sf, x, .03f, y, 1, 0);
                } else if (!glyph_is_cmap(g)) {
                    tile_surf(s, g, &sf); /* a remembered unseen monster, a warning */
                    sf.flags = R3P_GLOW;
                    board(&sf, x + .5f, .05f, y + .5f, .8f);
                } else if (cm > S_grave || cm == S_engroom || cm == S_engrcorr) {
                    if (cm != S_pool && cm != S_ice && cm != S_lava && cm != S_lavawall && cm != S_air && cm != S_cloud
                        && cm != S_water) { /* marks on the floor */
                        tile_surf(s, g, &sf);
                        sf.seen = seen;
                        if (sf.tex)
                            floor_quad(&sf, x, .012f, y, 1, 0);
                    }
                }
                if ((cl->special & MG_PET) && glyph_is_monster(g))
                    ring(in.x, in.z, .34f, TUI_RGB(255, 80, 120), .015f);
                if (cl->special & MG_DETECT)
                    ring(x + .5f, y + .5f, .46f, TUI_RGB(255, 80, 80), .015f);
            }
    if (s->cursor && s->cx >= 1 && s->cx < COLNO && s->cy >= 0 && s->cy < ROWNO
        && (s->cursor == 2 || !HERO_AT(s->cx, s->cy)))
        ring(s->cx + .5f, s->cy + .5f, .5f, s->cursor == 2 ? TUI_RGB(255, 80, 80) : TUI_RGB(255, 230, 120), .02f);
    t1 = SDL_GetPerformanceCounter();
    r3_shade(&vw, &li, pic);
    t2 = SDL_GetPerformanceCounter();

    /* spells: a beam's core and what it throws off, blasts and their sparks */
    for (x = 1; x < COLNO; x++)
        for (y = 0; y < ROWNO; y++) {
            int k = effect(CELL(x, y)->glyph, &c, dir), fresh = k && fx_was[x][y] != k, n;
            fx_was[x][y] = k;
            if (!k)
                continue;
            if (k < 20) { /* a beam runs from edge to edge of its square */
                float len = dir[0] && dir[1] ? .72f : .5f, px = 0;
                for (n = -6; n <= 6; n++) {
                    float t = n / 6.f * len, j = k == 6 ? (n & 1 ? .5f : -.5f) * (.3f + rnd01() * .5f) : k == 2 ? (rnd01() - .5f) * .16f : 0, white[3], halo[3];
                    float p[3] = {x + .5f + dir[0] * t - dir[1] * (j + px) * .5f, .55f + j * .5f, y + .5f + dir[1] * t + dir[0] * (j + px) * .5f};
                    px = j;
                    for (i = 0; i < 3; i++) /* they overlap, so each is faint */
                        halo[i] = c[i] * .3f, white[i] = .13f + c[i] * .3f;
                    r3_glow(&vw, pic, p, k == 2 ? .36f : .28f, halo);
                    if (k != 5) /* death is dark at its heart */
                        r3_glow(&vw, pic, p, k == 6 ? .075f : .09f, white);
                }
                if (fresh)
                    for (n = 0; n < 5; n++) {
                        float t = (rnd01() - .5f) * 2 * len;
                        spark(x + .5f + dir[0] * t, .55f, y + .5f + dir[1] * t, (rnd01() - .5f) * 1.2f, k == 2 ? .8f + rnd01() : rnd01() * .8f,
                              (rnd01() - .5f) * 1.2f, c, .06f + rnd01() * .09f, .3f + rnd01() * .45f, k == 2 ? -.4f : 1.6f);
                    }
            } else if (k == 20) {
                int q = (CELL(x, y)->glyph - GLYPH_EXPLODE_OFF) % MAXEXPCHARS;
                float ox = (float) (q % 3 - 1), oz = (float) (q / 3 - 1), p[3] = {x + .5f, .4f, y + .5f}, soft[3];
                for (i = 0; i < 3; i++)
                    soft[i] = c[i] * (q == 4 ? .7f : q & 1 ? .6f : .38f); /* the corners least */
                r3_glow(&vw, pic, p, .95f, soft);
                if (q == 4)
                    p[1] = .6f, r3_glow(&vw, pic, p, .8f, c);
                if (fresh) {
                    spark(x + .5f, .4f, y + .5f, ox * .5f, .5f, oz * .5f, c, .6f, .35f + rnd01() * .2f, 0);
                    for (n = 0; n < 9; n++)
                        spark(x + .5f, .3f + rnd01() * .5f, y + .5f, ox * 2 + (rnd01() - .5f) * 2.4f, 1 + rnd01() * 2.6f,
                              oz * 2 + (rnd01() - .5f) * 2.4f, c, .05f + rnd01() * .09f, .35f + rnd01() * .6f, 5);
                }
            } else {
                int bits = k == 32 ? 14 : 4;
                for (n = 0; n < bits; n++) {
                    float a = n * 6.28318f / bits + now * .01f;
                    float p[3] = {x + .5f + cosf(a) * .42f, k == 32 ? .2f + (n % 3) * .3f : .5f, y + .5f + sinf(a) * .42f};
                    r3_glow(&vw, pic, p, k == 32 ? .13f : .4f, c);
                }
            }
        }
    for (i = 0; i < nsparks;) {
        Spark *p = &sparks[i];
        float k = dt / 1000.f, f[3];
        p->age += k;
        if (p->age >= p->life) {
            *p = sparks[--nsparks];
            continue;
        }
        p->v[1] -= p->fall * k;
        p->p[0] += p->v[0] * k, p->p[1] += p->v[1] * k, p->p[2] += p->v[2] * k;
        if (p->p[1] < .03f)
            p->p[1] = .03f, p->v[1] *= -.4f, p->v[0] *= .6f, p->v[2] *= .6f;
        k = 1 - p->age / p->life;
        f[0] = p->c[0] * k * 1.2f, f[1] = p->c[1] * k * 1.2f, f[2] = p->c[2] * k * 1.2f;
        r3_glow(&vw, pic, p->p, p->size, f);
        i++;
    }
    if (nsparks)
        last_moving = 1;
    moving = last_moving;
    show(s);
    if (getenv("TRIMHACK_3D_TIME"))
        fprintf(stderr, "3d: %d us, of which light %d\n",
                (int) ((SDL_GetPerformanceCounter() - t0) * 1000000 / SDL_GetPerformanceFrequency()),
                (int) ((t2 - t1) * 1000000 / SDL_GetPerformanceFrequency()));
    return moving;
}
#endif
