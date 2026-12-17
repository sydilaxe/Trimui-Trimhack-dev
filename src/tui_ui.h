/* Trimhack: popups driven by the d-pad: lists (NetHack's menus, the command
 * popup), a text viewer, a row of choices, an on-screen keyboard. */
#ifndef TUI_UI_H
#define TUI_UI_H

#include "tui.h"

/* font sizes (line heights in pixels) */
#define UI_SIZE_MENU 28
#define UI_SIZE_TITLE 30
#define UI_SIZE_HINT 22
#define UI_SIZE_MSG 26

typedef struct {
    char *text;       /* owned by the list's maker */
    Uint32 color;
    int header;       /* drawn as a heading */
    int selectable;
    int selected;
    long count;       /* PICK_ANY: -1 = all */
    int accel;        /* the letter NetHack gave it, or 0 */
    int sym;          /* a map symbol to show, or 0 */
    Uint32 symcolor;
    int glyph;        /* a NetHack glyph + 1, drawn as its tile in the tile styles, or 0 */
    const char *right; /* small label on the right */
    long data;        /* the maker's */
} TuiItem;

enum { TUI_PICK_NONE, TUI_PICK_ONE, TUI_PICK_ANY };
enum { TL_NO = 0, TL_HANDLED, TL_EXIT };

typedef struct TuiList {
    const char *title;
    TuiItem *items;
    int n;
    int how;
    int cursor, top;
    const char *hint;
    const char *const *tabs; /* optional tab names: left/right change tab */
    int ntabs, tab;
    /* gets every event first: TL_NO (not handled), TL_HANDLED, TL_EXIT (return L->result) */
    int (*custom)(struct TuiList *, const Tev *);
    void (*on_tab)(struct TuiList *); /* refill items after a tab change */
    void *ctx;
    int result;
    int cursor_mode; /* PICK_NONE: show a cursor (else up/down just scroll) */
} TuiList;

/* the game screen under the popups (wintrimui.c) */
void tui_draw_scene(void);
/* draws a glyph's tile size x size at x,y; 0 when the map is text (wintrimui.c) */
int tui_draw_icon(int glyph, int x, int y, int size);
#define UI_ICON 32 /* menu pictures: NetHack's tiles 2x, Fendeep 1:1 */

/* PICK_ONE: the chosen index or -1; PICK_ANY: 1 accepted (items[].selected) or -1;
 * PICK_NONE: 0 when closed. A custom TL_EXIT returns L->result. */
int tui_list_run(TuiList *L);
void tui_list_draw(TuiList *L);
void tui_textview(const char *title, char **lines, int n);
/* a row of buttons; keys[i] typed on a keyboard picks button i. -1 cancelled */
int tui_choice(const char *prompt, const char *const *labels, const char *keys, int n, int def);
/* on-screen keyboard. quick: text L1 types (or NULL). 1 done, 0 cancelled */
int tui_osk(const char *prompt, char *buf, int maxlen, const char *quick);
/* a number with the d-pad; 1 done */
int tui_count_pick(const char *prompt, long *val, long max);
/* a short note shown over the game until the next key */
void tui_toast(const char *msg);
extern char tui_toast_text[128];
/* a hint line along the bottom of the screen */
void tui_hintbar(const char *hint);

#endif
