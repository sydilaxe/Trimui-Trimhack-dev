/* Trimhack: a small software 3D renderer, drawn on the CPU: triangles into a
 * picture of colours, normals and depths, then light worked out once for each
 * pixel. Plain C (no SDL, no NetHack), as tools/tileset/lamplit.c also uses it
 * to draw the Lamplit tiles.
 *
 * World: x east, y up, z south; one map square is 1 x 1. */
#ifndef R3D_H
#define R3D_H

#include <stdint.h>

/* the models file (tools/tileset/lamplit.py): Super-duper NetHack's bodies and
 * things as flat-coloured triangles, and which one each tile is */
typedef struct {
    const char *name;
    int nlen;
    int cut;           /* the floor cut away under it: 0 none, 1 round hole, 2 hatch, 3 the square */
    int nv, nf;
    const int16_t *v;  /* x, y, z in 1/2048 of a square */
    const uint8_t *f;  /* 10 bytes: u16 a, b, c; r, g, b, flags */
    float lo[3], hi[3];
} R3Model;
#define R3F_GLOW 1     /* lit by itself */
#define R3F_TWOSIDED 2
#define R3F_THIN 4     /* see-through */

typedef struct {
    unsigned char *data;
    long size;
    int ntiles, nmodels;
    const int16_t *tile; /* tile -> model, or -1 */
    R3Model *m;
} R3Models;
int r3_load(R3Models *ms, const char *path); /* 1 loaded */
void r3_free(R3Models *ms);

/* surfaces */
enum { R3T_FLOOR, R3T_CORR, R3T_WATER, R3T_LAVA, R3T_ICE, R3T_CLOUD, R3T_AIR,
       R3T_WALL,                 /* five kinds: main, mines, Gehennom, Knox, Sokoban */
       R3T_CAP = R3T_WALL + 5,   /* and their tops */
       R3T_COUNT = R3T_CAP + 5 };
#define R3_TS 64
extern uint32_t r3_tex[R3T_COUNT][R3_TS * R3_TS];
void r3_textures(void);
/* the same surfaces in Fendeep's paint (tools/tileset/fendeep3d.py), R3_VARS of each */
#define R3_VARS 4
extern uint32_t r3_paint[R3T_COUNT * R3_VARS][R3_TS * R3_TS];
int r3_load_paint(const char *path); /* 1 loaded */

typedef struct {
    float iz;          /* 1/depth; 0: nothing here */
    uint32_t c;        /* rgb, and R3P_ flags in the top byte */
    int8_t n[3];
    uint8_t seen;      /* 255 in sight .. 0 remembered */
} R3Pix;
#define R3P_FLOOR 1
#define R3P_GLOW 2
#define R3P_SHADOW 4
#define R3P_THING 8       /* part of a model, not of the ground or a wall */
#define R3P_THIN 16       /* see-through, every other point: no line round it, which would fill it in */

typedef struct {
    int w, h;
    R3Pix *px;
    float eye[3], rt[3], up[3], fw[3]; /* camera */
    float foc, cx, cy;
    int outline;       /* a dark line round things and along walls' edges */
    int oblique;       /* flat tiles: square on, things leaning up the picture */
    float ox, oy, ok, os;
} R3View;

/* looks at a point from dist away: turn 0 faces north, a quarter turn east; tilt 0 is level, pi/2 straight down */
void r3_camera(R3View *v, float tx, float ty, float tz, float dist, float turn, float tilt, float foc);
void r3_clear(R3View *v);
int r3_project(const R3View *v, const float p[3], float *sx, float *sy, float *iz);

/* a textured four-sided piece: corners in order, uv at each; the texture is
 * R3_TS square and repeats. flags: R3P_. key: leave magenta out. */
typedef struct {
    const uint32_t *tex;
    int tw, stride;       /* texture size, pixels per row */
    int mul;              /* brightness, 256 = as is */
    uint32_t flags;
    int key;
    int cut;              /* R3Model.cut */
    int seen;
} R3Surf;
void r3_quad(R3View *v, const R3Surf *s, const float p[4][3], const float uv[4][2]);

typedef struct {
    float x, y, z, yaw, scale, pitch; /* pitch: laid back (a corpse) */
    int stone;            /* a statue */
    int seen;
    int tint;             /* 0xRRGGBB to lean towards, or -1 */
    float tintk;
    int bright;           /* 256 = as is */
} R3Inst;
void r3_model(R3View *v, const R3Model *m, const R3Inst *in);
/* its shadow on the floor, thrown from a light */
void r3_shadow(R3View *v, const R3Model *m, const R3Inst *in, const float light[3]);

/* light: a lamp, and a map of coloured light by square (sampled smoothly) */
typedef struct {
    float lamp[3], reach, lampc[3];
    const float *glow;    /* gw * gh * 3, light standing at each square's middle */
    int gw, gh;
} R3Light;
void r3_shade(const R3View *v, const R3Light *l, uint32_t *out);

/* a soft ball of light added to a shaded picture, hidden by what is nearer */
void r3_glow(const R3View *v, uint32_t *pic, const float p[3], float radius, const float rgb[3]);

#endif
