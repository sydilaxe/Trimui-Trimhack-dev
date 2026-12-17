/* Trimhack: d-pad popups (see tui_ui.h). */
#include "tui_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char tui_toast_text[128];

void tui_toast(const char *msg)
{
    snprintf(tui_toast_text, sizeof tui_toast_text, "%s", msg);
}

void tui_hintbar(const char *hint)
{
    int s = UI_SIZE_HINT, h = tui_line(s) + 8;
    int w;

    if (!hint || !*hint)
        return;
    w = tui_text_w(s, hint) + 24;
    if (w > tui_W)
        w = tui_W;
    tui_blend(0, tui_H - h, tui_W, h, COL_PANEL, 225);
    tui_fill(0, tui_H - h, tui_W, 1, COL_BORDER);
    tui_text_clip((tui_W - w) / 2 + 12, tui_H - h + 4, s, hint, COL_ACCENT, tui_W - 24);
}

/* ------------------------------------------------------------------ lists */
typedef struct {
    int x, y, w, h;   /* panel */
    int ly, rows;     /* first row's y, rows that fit */
    int line;
} ListGeo;

static void list_geo(TuiList *L, ListGeo *g)
{
    int s = UI_SIZE_MENU, adv = tui_advance(s), i, maxc = 20, hint_h, title_h, n;

    g->line = tui_line(s) + 2;
    for (i = 0; i < L->n; i++) {
        int c = (int) strlen(L->items[i].text) + 6 + (L->items[i].right ? (int) strlen(L->items[i].right) + 2 : 0)
                + (L->items[i].glyph ? 3 : L->items[i].sym ? 2 : 0);
        if (c > maxc)
            maxc = c;
    }
    if (L->title && (int) strlen(L->title) + 2 > maxc)
        maxc = (int) strlen(L->title) + 2;
    if (L->hint) { /* the hint line is in a smaller font */
        int hc = ((int) strlen(L->hint) * tui_advance(UI_SIZE_HINT) + adv - 1) / adv + 1;
        if (hc > maxc)
            maxc = hc;
    }
    g->w = maxc * adv + 40;
    if (L->ntabs) {
        int tw = 0;
        for (i = 0; i < L->ntabs; i++)
            tw += tui_text_w(UI_SIZE_HINT, L->tabs[i]) + 24;
        if (tw + 40 > g->w)
            g->w = tw + 40;
    }
    if (g->w < tui_W / 2)
        g->w = tui_W / 2;
    if (g->w > tui_W - 24)
        g->w = tui_W - 24;
    title_h = (L->title && *L->title ? tui_line(UI_SIZE_TITLE) + 10 : 6) + (L->ntabs ? tui_line(UI_SIZE_HINT) + 12 : 0);
    hint_h = tui_line(UI_SIZE_HINT) + 12;
    n = L->n ? L->n : 1;
    g->rows = (tui_H - 40 - title_h - hint_h - 12) / g->line;
    if (g->rows > n)
        g->rows = n;
    if (g->rows < 1)
        g->rows = 1;
    g->h = title_h + g->rows * g->line + hint_h + 12;
    g->x = (tui_W - g->w) / 2;
    g->y = (tui_H - g->h) / 2;
    g->ly = g->y + title_h + 6;
}

/* wraps a long title onto the panel: only the first line is kept */
void tui_list_draw(TuiList *L)
{
    ListGeo g;
    int i, s = UI_SIZE_MENU, adv = tui_advance(s);
    int show_cursor = L->how != TUI_PICK_NONE || L->cursor_mode;

    list_geo(L, &g);
    tui_draw_scene();
    tui_panel(g.x, g.y, g.w, g.h);
    if (L->title && *L->title)
        tui_text_clip(g.x + 16, g.y + 8, UI_SIZE_TITLE, L->title, COL_TITLE, g.w - 32);
    if (L->ntabs) {
        int tx = g.x + 14, ty = g.y + (L->title && *L->title ? tui_line(UI_SIZE_TITLE) + 10 : 6);
        for (i = 0; i < L->ntabs; i++) {
            int tw = tui_text_w(UI_SIZE_HINT, L->tabs[i]) + 16;
            if (i == L->tab)
                tui_fill(tx, ty, tw, tui_line(UI_SIZE_HINT) + 6, COL_CURSOR);
            else
                tui_fill(tx, ty, tw, tui_line(UI_SIZE_HINT) + 6, COL_PANEL2);
            tui_text(tx + 8, ty + 3, UI_SIZE_HINT, L->tabs[i], i == L->tab ? COL_TITLE : COL_DIM);
            tx += tw + 8;
        }
    }
    for (i = 0; i < g.rows && L->top + i < L->n; i++) {
        TuiItem *it = &L->items[L->top + i];
        int y = g.ly + i * g.line, x = g.x + 16;
        Uint32 c = it->color ? it->color : COL_TEXT;
        char pre[8];

        if (show_cursor && L->top + i == L->cursor) {
            tui_fill(g.x + 6, y - 1, g.w - 12, g.line, COL_CURSOR);
            tui_fill(g.x + 6, y - 1, 4, g.line, COL_TITLE);
        }
        if (it->header) {
            tui_text_clip(x, y, s, it->text, COL_TITLE, g.w - 32);
            continue;
        }
        if (L->how == TUI_PICK_ANY && it->selectable) {
            int bx = x, by = y + g.line / 2 - 9;
            tui_frame(bx, by, 18, 18, it->selected ? COL_SELECTED : COL_DIM, 2);
            if (it->selected)
                tui_fill(bx + 5, by + 5, 8, 8, COL_SELECTED);
            x += 28;
        }
        if (it->accel && it->selectable) {
            snprintf(pre, sizeof pre, "%c -", it->accel);
            tui_text(x, y, s, pre, COL_DIM);
            x += 4 * adv;
        } else if (L->how != TUI_PICK_NONE && !it->selectable)
            x += 0;
        if (it->glyph && tui_draw_icon(it->glyph - 1, x, y + (g.line - 2 - UI_ICON) / 2, UI_ICON)) {
            x += UI_ICON + 10;
        } else if (it->sym) {
            tui_fill(x - 2, y + 1, adv + 4, g.line - 4, COL_BG);
            tui_glyph(x, y, s, it->sym, it->symcolor ? it->symcolor : COL_TEXT);
            x += 2 * adv;
        }
        {
            int maxw = g.x + g.w - 16 - x - (it->right ? tui_text_w(UI_SIZE_HINT, it->right) + 16 : 0);
            char cnt[32] = "";
            if (it->selected && it->count > 0) {
                snprintf(cnt, sizeof cnt, "%ld ", it->count);
                x = tui_text(x, y, s, cnt, COL_SELECTED);
                maxw -= tui_text_w(s, cnt);
            }
            tui_text_clip(x, y, s, it->text, c, maxw);
        }
        if (it->right) {
            int rw = tui_text_w(UI_SIZE_HINT, it->right);
            tui_text(g.x + g.w - 16 - rw, y + (s - UI_SIZE_HINT) / 2, UI_SIZE_HINT, it->right, COL_ACCENT);
        }
    }
    if (L->n > g.rows) {
        int bh = g.rows * g.line, th = bh * g.rows / L->n, ty = bh * L->top / L->n;
        if (th < 12)
            th = 12;
        tui_fill(g.x + g.w - 8, g.ly, 4, bh, COL_PANEL2);
        tui_fill(g.x + g.w - 8, g.ly + ty, 4, th, COL_BORDER);
    }
    if (L->hint) {
        int hy = g.y + g.h - tui_line(UI_SIZE_HINT) - 10;
        tui_fill(g.x + 2, hy - 4, g.w - 4, 1, COL_PANEL2);
        tui_text_clip(g.x + 16, hy, UI_SIZE_HINT, L->hint, COL_ACCENT, g.w - 32);
    }
}

static int next_sel(TuiList *L, int from, int step)
{
    int i;
    for (i = from; i >= 0 && i < L->n; i += step)
        if (L->items[i].selectable)
            return i;
    return -1;
}

static void keep_visible(TuiList *L)
{
    ListGeo g;
    list_geo(L, &g);
    if (L->cursor < L->top)
        L->top = L->cursor;
    if (L->cursor >= L->top + g.rows)
        L->top = L->cursor - g.rows + 1;
    /* show the heading above the first item */
    if (L->top > 0 && L->cursor == next_sel(L, 0, 1))
        L->top = 0;
    if (L->top > L->n - g.rows)
        L->top = L->n - g.rows;
    if (L->top < 0)
        L->top = 0;
}

static void move_cursor(TuiList *L, int step, int wrap)
{
    int c = next_sel(L, L->cursor + step, step > 0 ? 1 : -1);
    if (c < 0 && wrap)
        c = step > 0 ? next_sel(L, 0, 1) : next_sel(L, L->n - 1, -1);
    if (c >= 0)
        L->cursor = c;
    keep_visible(L);
}

static void page(TuiList *L, int dir)
{
    ListGeo g;
    int c;

    list_geo(L, &g);
    if (L->how == TUI_PICK_NONE && !L->cursor_mode) {
        L->top += dir * (g.rows - 1);
        if (L->top > L->n - g.rows)
            L->top = L->n - g.rows;
        if (L->top < 0)
            L->top = 0;
        return;
    }
    c = L->cursor + dir * g.rows;
    if (c >= L->n)
        c = L->n - 1;
    if (c < 0)
        c = 0;
    L->cursor = c;
    if (!L->items[c].selectable) {
        int d = next_sel(L, c, dir > 0 ? 1 : -1);
        if (d < 0)
            d = next_sel(L, c, dir > 0 ? -1 : 1);
        if (d >= 0)
            L->cursor = d;
    }
    keep_visible(L);
}

int tui_list_run(TuiList *L)
{
    Tev ev;
    int i, scroll_only;

    if (L->how == TUI_PICK_NONE && !L->cursor_mode) {
        ListGeo g;
        list_geo(L, &g);
        if (L->top > L->n - g.rows)
            L->top = L->n - g.rows;
        if (L->top < 0)
            L->top = 0;
    } else {
        if (L->cursor < 0 || L->cursor >= L->n || !L->items[L->cursor].selectable) {
            int c = next_sel(L, 0, 1);
            L->cursor = c < 0 ? 0 : c;
        }
        keep_visible(L);
    }
    tui_input_flush();
    for (;;) {
        scroll_only = L->how == TUI_PICK_NONE && !L->cursor_mode;
        tui_list_draw(L);
        tui_present();
        if (!tui_wait(&ev, -1))
            continue;
        if (ev.type == TEV_QUIT)
            return L->how == TUI_PICK_NONE ? 0 : -1;
        if (L->custom) {
            int r = L->custom(L, &ev);
            if (r == TL_EXIT)
                return L->result;
            if (r == TL_HANDLED)
                continue;
        }
        if (ev.type == TEV_DIR) {
            int dx = tui_dx[ev.dir], dy = tui_dy[ev.dir];
            if (dy && !dx) {
                if (scroll_only) {
                    ListGeo g;
                    list_geo(L, &g);
                    L->top += dy;
                    if (L->top > L->n - g.rows)
                        L->top = L->n - g.rows;
                    if (L->top < 0)
                        L->top = 0;
                } else
                    move_cursor(L, dy, !ev.repeat);
            } else if (dx && !dy && !ev.repeat) {
                if (L->ntabs) {
                    L->tab = (L->tab + dx + L->ntabs) % L->ntabs;
                    L->cursor = L->top = 0;
                    if (L->on_tab)
                        L->on_tab(L);
                    i = next_sel(L, 0, 1);
                    L->cursor = i < 0 ? 0 : i;
                    keep_visible(L);
                } else
                    page(L, dx);
            }
            continue;
        }
        if (ev.type == TEV_KEY) {
            int k = ev.key;
            if (k == '>' || k == ' ')
                page(L, 1);
            else if (k == '<')
                page(L, -1);
            else if (k == '\b')
                return L->how == TUI_PICK_NONE ? 0 : -1;
            else
                for (i = 0; i < L->n; i++)
                    if (L->items[i].selectable && L->items[i].accel == k) {
                        L->cursor = i;
                        keep_visible(L);
                        if (L->how == TUI_PICK_ONE)
                            return i;
                        if (L->how == TUI_PICK_ANY)
                            L->items[i].selected = !L->items[i].selected, L->items[i].count = -1;
                        break;
                    }
            continue;
        }
        if (ev.type != TEV_BTN)
            continue;
        switch (ev.btn) {
        case BI_A:
            if (L->how == TUI_PICK_NONE)
                return 0;
            if (!L->n || !L->items[L->cursor].selectable)
                break;
            if (L->how == TUI_PICK_ONE)
                return L->cursor;
            L->items[L->cursor].selected = !L->items[L->cursor].selected;
            L->items[L->cursor].count = -1;
            move_cursor(L, 1, 0);
            break;
        case BI_B:
        case BI_MENU:
            return L->how == TUI_PICK_NONE ? 0 : -1;
        case BI_START:
            if (L->how == TUI_PICK_ONE) {
                if (L->n && L->items[L->cursor].selectable)
                    return L->cursor;
                break;
            }
            return L->how == TUI_PICK_ANY ? 1 : 0;
        case BI_X:
            if (L->how == TUI_PICK_ANY) {
                int any = 0;
                for (i = 0; i < L->n; i++)
                    any |= L->items[i].selectable && !L->items[i].selected;
                for (i = 0; i < L->n; i++)
                    if (L->items[i].selectable)
                        L->items[i].selected = any, L->items[i].count = -1;
            }
            break;
        case BI_Y:
            if (L->how == TUI_PICK_ANY && L->n && L->items[L->cursor].selectable) {
                long v = L->items[L->cursor].count > 0 ? L->items[L->cursor].count : 1;
                if (tui_count_pick("How many?", &v, 0)) {
                    L->items[L->cursor].selected = v > 0;
                    L->items[L->cursor].count = v;
                }
            }
            break;
        case BI_L1:
        case BI_L2:
            page(L, -1);
            break;
        case BI_R1:
        case BI_R2:
            page(L, 1);
            break;
        }
    }
}

/* ------------------------------------------------------------------ text viewer */
void tui_textview(const char *title, char **lines, int n)
{
    TuiItem *items = calloc(n ? n : 1, sizeof *items);
    TuiList L;
    int i;

    for (i = 0; i < n; i++) {
        items[i].text = lines[i];
        items[i].selectable = 0;
    }
    memset(&L, 0, sizeof L);
    L.title = title;
    L.items = items;
    L.n = n;
    L.how = TUI_PICK_NONE;
    L.hint = "Up/Down: scroll   L1/R1: page   A/B: close";
    tui_list_run(&L);
    free(items);
}

/* ------------------------------------------------------------------ choices */
/* split prompt into lines no wider than w; returns the line count */
#define CHOICE_LINES 6
static int choice_wrap(const char *prompt, int w, char out[CHOICE_LINES][256])
{
    int n = 0;
    const char *p = prompt;

    while (*p && n < CHOICE_LINES) {
        int len = 0, brk = 0;
        while (p[len] && len < 255) {
            char t[256];
            memcpy(t, p, len + 1);
            t[len + 1] = 0;
            if (tui_text_w(UI_SIZE_TITLE, t) > w && brk)
                break;
            if (p[len] == ' ' || !p[len + 1])
                brk = len + 1;
            len++;
        }
        if (!p[len])
            brk = len;
        else if (!brk)
            brk = len;
        memcpy(out[n], p, brk);
        out[n][brk] = 0;
        while (brk > 0 && out[n][brk - 1] == ' ')
            out[n][--brk] = 0;
        n++;
        p += brk;
        while (*p == ' ')
            p++;
    }
    return n ? n : 1;
}

int tui_choice(const char *prompt, const char *const *labels, const char *keys, int n, int def)
{
    Tev ev;
    int cur = def < 0 || def >= n ? 0 : def, i;

    tui_input_flush();
    for (;;) {
        int s = UI_SIZE_MENU, bw = 0, bh = tui_line(s) + 14, gap = 16, tw, pw, ph, px, py, x;
        for (i = 0; i < n; i++)
            bw += tui_text_w(s, labels[i]) + 36 + gap;
        bw -= gap;
        char ln[CHOICE_LINES][256];
        int nl, j;
        tw = tui_text_w(UI_SIZE_TITLE, prompt);
        pw = (tw > bw ? tw : bw) + 48;
        if (pw > tui_W - 24)
            pw = tui_W - 24;
        nl = choice_wrap(prompt, pw - 48, ln);
        ph = tui_line(UI_SIZE_TITLE) * (nl + 1) + bh + 40;
        px = (tui_W - pw) / 2;
        py = (tui_H - ph) / 2;
        tui_draw_scene();
        tui_panel(px, py, pw, ph);
        for (j = 0; j < nl; j++)
            tui_text_clip(px + 24, py + 14 + j * tui_line(UI_SIZE_TITLE), UI_SIZE_TITLE, ln[j],
                          COL_TITLE, pw - 48);
        x = px + (pw - bw) / 2;
        if (x < px + 12)
            x = px + 12;
        for (i = 0; i < n; i++) {
            int w = tui_text_w(s, labels[i]) + 36, y = py + ph - bh - 20;
            tui_fill(x, y, w, bh, i == cur ? COL_CURSOR : COL_PANEL2);
            tui_frame(x, y, w, bh, i == cur ? COL_TITLE : COL_BORDER, 2);
            tui_text(x + 18, y + 7, s, labels[i], i == cur ? COL_TITLE : COL_TEXT);
            x += w + gap;
        }
        tui_hintbar("Left/Right: choose   A: OK   B: cancel");
        tui_present();
        if (!tui_wait(&ev, -1))
            continue;
        if (ev.type == TEV_QUIT)
            return -1;
        if (ev.type == TEV_DIR && tui_dx[ev.dir] && !tui_dy[ev.dir])
            cur = (cur + tui_dx[ev.dir] + n) % n;
        else if (ev.type == TEV_DIR && tui_dy[ev.dir] && !tui_dx[ev.dir] && !ev.repeat)
            cur = (cur + tui_dy[ev.dir] + n) % n;
        else if (ev.type == TEV_KEY) {
            for (i = 0; i < n; i++)
                if (keys && keys[i] == ev.key)
                    return i;
        } else if (ev.type == TEV_BTN) {
            if (ev.btn == BI_A || ev.btn == BI_START)
                return cur;
            if (ev.btn == BI_B || ev.btn == BI_MENU)
                return -1;
        }
    }
}

/* ------------------------------------------------------------------ count */
int tui_count_pick(const char *prompt, long *val, long max)
{
    Tev ev;
    long v = *val;

    tui_input_flush();
    for (;;) {
        char buf[64];
        int pw = 420, ph = 170, px = (tui_W - pw) / 2, py = (tui_H - ph) / 2;
        tui_draw_scene();
        tui_panel(px, py, pw, ph);
        tui_text_clip(px + 20, py + 12, UI_SIZE_TITLE, prompt, COL_TITLE, pw - 40);
        snprintf(buf, sizeof buf, "< %ld >", v);
        tui_text(px + (pw - tui_text_w(40, buf)) / 2, py + 70, 40, buf, COL_TEXT);
        tui_hintbar("Up/Down: 1   Left/Right: 10   A: OK   B: cancel");
        tui_present();
        if (!tui_wait(&ev, -1))
            continue;
        if (ev.type == TEV_QUIT)
            return 0;
        if (ev.type == TEV_DIR)
            v += -tui_dy[ev.dir] + 10 * tui_dx[ev.dir];
        else if (ev.type == TEV_KEY && ev.key >= '0' && ev.key <= '9')
            v = (v * 10 + ev.key - '0') % 1000000;
        else if (ev.type == TEV_KEY && ev.key == '\b')
            v /= 10;
        else if (ev.type == TEV_BTN && (ev.btn == BI_A || ev.btn == BI_START)) {
            *val = v;
            return 1;
        } else if (ev.type == TEV_BTN && (ev.btn == BI_B || ev.btn == BI_MENU))
            return 0;
        if (v < 0)
            v = 0;
        if (max > 0 && v > max)
            v = max;
    }
}

/* ------------------------------------------------------------------ keyboard */
static const char *const osk_rows[3][4] = {
    {"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.-"},
    {"!@#$%^&*()", "QWERTYUIOP", "ASDFGHJKL\"", "ZXCVBNM;:?"},
    {"[]{}<>/\\|~", "+=_`$#%&*@", "'\";:!?,.()", "1234567890"},
};
static const char *const osk_special[] = {"Shift", "Space", "Del", "Done"};

int tui_osk(const char *prompt, char *buf, int maxlen, const char *quick)
{
    Tev ev;
    int layer = 0, row = 1, col = 0, len = (int) strlen(buf), i, j;
    char *orig = strdup(buf);

    tui_input_flush();
    for (;;) {
        int s = 30, kw = 70, kh = 60, gap = 8, cols = 10;
        int bw = cols * kw + (cols - 1) * gap, pw = bw + 48;
        int ph = tui_line(UI_SIZE_TITLE) + 70 + 5 * (kh + gap) + 20;
        int px = (tui_W - pw) / 2, py = (tui_H - ph) / 2 - 10, ky;
        char shown[300];

        if (py < 4)
            py = 4;
        tui_draw_scene();
        tui_panel(px, py, pw, ph);
        tui_text_clip(px + 24, py + 10, UI_SIZE_TITLE, prompt, COL_TITLE, pw - 48);
        /* the text so far */
        tui_fill(px + 24, py + tui_line(UI_SIZE_TITLE) + 16, bw, 46, COL_BG);
        tui_frame(px + 24, py + tui_line(UI_SIZE_TITLE) + 16, bw, 46, COL_BORDER, 1);
        snprintf(shown, sizeof shown, "%s_", buf);
        {
            int maxc = (bw - 16) / tui_advance(s), l = (int) strlen(shown);
            tui_text(px + 32, py + tui_line(UI_SIZE_TITLE) + 22, s, l > maxc ? shown + l - maxc : shown, COL_TEXT);
        }
        ky = py + tui_line(UI_SIZE_TITLE) + 76;
        for (j = 0; j < 4; j++)
            for (i = 0; i < cols; i++) {
                int x = px + 24 + i * (kw + gap), y = ky + j * (kh + gap), on = row == j && col == i;
                char k[2] = {osk_rows[layer][j][i], 0};
                tui_fill(x, y, kw, kh, on ? COL_CURSOR : COL_PANEL2);
                if (on)
                    tui_frame(x, y, kw, kh, COL_TITLE, 2);
                tui_text(x + (kw - tui_advance(s)) / 2, y + (kh - s) / 2, s, k, on ? COL_TITLE : COL_TEXT);
            }
        for (i = 0; i < 4; i++) {
            int sw = (bw - 3 * gap) / 4, x = px + 24 + i * (sw + gap), y = ky + 4 * (kh + gap), on = row == 4 && col == i;
            const char *lab = i == 0 && layer ? (layer == 1 ? "Symbols" : "abc") : osk_special[i];
            tui_fill(x, y, sw, kh, on ? COL_CURSOR : COL_PANEL2);
            if (on)
                tui_frame(x, y, sw, kh, COL_TITLE, 2);
            tui_text(x + (sw - tui_text_w(s - 4, lab)) / 2, y + (kh - s) / 2 + 2, s - 4, lab, on ? COL_TITLE : COL_TEXT);
        }
        tui_hintbar(quick ? "A: type  B: delete  Y: space  X: shift  L1: Elbereth  START: done  SELECT: cancel"
                          : "A: type   B: delete   Y: space   X: shift   START: done   SELECT: cancel");
        tui_present();
        if (!tui_wait(&ev, -1))
            continue;
        if (ev.type == TEV_QUIT)
            goto cancel;
        if (ev.type == TEV_DIR) {
            int dx = tui_dx[ev.dir], dy = tui_dy[ev.dir];
            if (dy) {
                int was = row;
                row = (row + dy + 5) % 5;
                if (row == 4 && was != 4)
                    col = col * 4 / 10;
                else if (was == 4 && row != 4)
                    col = col * 10 / 4 + 1;
            }
            if (dx)
                col = (col + dx + (row == 4 ? 4 : 10)) % (row == 4 ? 4 : 10);
            continue;
        }
        if (ev.type == TEV_KEY) {
            if (ev.key == '\b') {
                if (len)
                    buf[--len] = 0;
            } else if (ev.key >= 32 && ev.key < 127 && len < maxlen - 1)
                buf[len++] = (char) ev.key, buf[len] = 0;
            continue;
        }
        if (ev.type != TEV_BTN)
            continue;
        switch (ev.btn) {
        case BI_A:
            if (row < 4) {
                if (len < maxlen - 1)
                    buf[len++] = osk_rows[layer][row][col], buf[len] = 0;
                if (layer == 1)
                    layer = 0; /* one capital, like a phone */
            } else if (col == 0)
                layer = (layer + 1) % 3;
            else if (col == 1) {
                if (len < maxlen - 1)
                    buf[len++] = ' ', buf[len] = 0;
            } else if (col == 2) {
                if (len)
                    buf[--len] = 0;
            } else
                goto done;
            break;
        case BI_B:
            if (len)
                buf[--len] = 0;
            break;
        case BI_Y:
            if (len < maxlen - 1)
                buf[len++] = ' ', buf[len] = 0;
            break;
        case BI_X:
            layer = (layer + 1) % 3;
            break;
        case BI_L1:
            if (quick) {
                snprintf(buf, maxlen, "%s", quick);
                len = (int) strlen(buf);
            }
            break;
        case BI_START:
            goto done;
        case BI_SELECT:
        case BI_MENU:
            goto cancel;
        }
    }
done:
    free(orig);
    return 1;
cancel:
    strcpy(buf, orig);
    free(orig);
    return 0;
}
