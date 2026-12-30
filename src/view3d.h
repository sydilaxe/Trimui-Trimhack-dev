/* Trimhack: the 3D map style (NetHack 5.0 only). */
#ifndef VIEW3D_H
#define VIEW3D_H

#include <SDL2/SDL.h>

/* one square of the map as NetHack last drew it */
typedef struct {
    int glyph, bkglyph, ch, color;
    unsigned special;
} MapCell;

typedef struct {
    const MapCell *cells;        /* [COLNO][ROWNO] */
    const unsigned char *fade;   /* the same: brightness, dark .. lit */
    int fade_dark, fade_lit;
    int x, y, w, h;              /* where on the screen */
    int fx, fy;                  /* the square to look at */
    int zoom;                    /* 0 (far) .. 4 (near) */
    float turn, tilt;            /* the way it faces (0 north, clockwise), and how far down it looks */
    int look;                    /* 0 plain bricks, 1 Fendeep's painted stone and ground */
    int snap;                    /* a new level: nothing glides there */
    int cursor, cx, cy;          /* 0 none, 1 the hero's square, 2 picking a spot */
    const Uint32 *tiles;         /* the Lamplit sheet, for what has no model */
    int tw, tstride, tper_row, tn;
} V3Scene;

/* are its models here? (they aren't loaded for the asking) */
int v3d_there(void);
/* can it be shown? Loads the models the first time */
int v3d_ready(void);
/* draws it; 1 while something is still moving (draw again soon) */
int v3d_draw(const V3Scene *s);

#endif
