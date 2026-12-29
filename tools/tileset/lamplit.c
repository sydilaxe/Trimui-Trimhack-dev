/* Draws Lamplit, the flat map style made from Super-duper NetHack's models:
 * 64x64 tiles in NetHack's order, 40 to a row, magenta where the floor shows.
 *
 * usage: lamplit MODELS.3d TILES.txt FENDEEP.bmp OUT.bmp
 *   MODELS.3d, TILES.txt  from lamplit.py
 *   FENDEEP.bmp           Trimhack's painted set, for the few tiles not drawn here */
#include "../../src/r3d.c"

#define T 64
#define SS 3
#define PER_ROW 40
#define KEY 0xFF00FFu

static R3View v;
static R3Pix px[T * SS * T * SS];
static uint32_t *sheet;
static int sheet_w, sheet_h;

static const uint32_t nhc[16] = {0x5a5852, 0xd44a3d, 0x4ea84a, 0xb47a2e, 0x4a6be0, 0xb24cba, 0x3fb3b6, 0xa8a69d,
                                 0xa8a69d, 0xe8862e, 0x82dd6f, 0xefd54e, 0x7b95ff, 0xe07ce8, 0x7fe0e2, 0xf1efe6};
static const float zapc[8][3] = {{.55f, .65f, 1}, {1, .45f, .12f}, {.45f, .8f, 1}, {.7f, .45f, 1},
                                 {.55f, .1f, .75f}, {.95f, .95f, .6f}, {.3f, .9f, .25f}, {.75f, .95f, .2f}};
static const float expc[7][3] = {{.4f, .3f, .55f}, {.35f, .9f, .25f}, {.6f, .42f, .2f}, {.25f, .5f, 1},
                                 {.85f, .4f, 1}, {1, .45f, .12f}, {.5f, .85f, 1}};

/* one drawn point's colour in a plain light from the upper left */
static void lit(const R3Pix *p, float o[3])
{
    float n = -.42f * p->n[0] / 127 + .72f * p->n[1] / 127 + .55f * p->n[2] / 127, l = .62f + .8f * (n > 0 ? n : 0);
    int i;
    if (p->c >> 24 & R3P_GLOW)
        l = 1.15f;
    for (i = 0; i < 3; i++)
        o[i] = (float) (p->c >> (16 - i * 8) & 255) * l;
}

/* the big picture down to a tile; keyed: the floor's points are left out, and a dark line drawn round the rest */
static void finish(uint32_t *t, int keyed)
{
    static unsigned char in[T][T];
    int x, y, i, j, k;
    for (y = 0; y < T; y++)
        for (x = 0; x < T; x++) {
            float s[3] = {0, 0, 0}, c[3];
            int n = 0;
            for (j = 0; j < SS; j++)
                for (i = 0; i < SS; i++) {
                    const R3Pix *p = &px[(y * SS + j) * T * SS + x * SS + i];
                    if (p->iz <= 0 || (keyed && p->c >> 24 & R3P_FLOOR))
                        continue;
                    lit(p, c);
                    for (k = 0; k < 3; k++)
                        s[k] += c[k];
                    n++;
                }
            in[y][x] = n * 2 >= SS * SS || (!keyed && n);
            t[y * T + x] = in[y][x] ? rgbf(s[0] / n, s[1] / n, s[2] / n) : keyed ? KEY : 0x0c0a09;
        }
    if (keyed)
        for (y = 0; y < T; y++)
            for (x = 0; x < T; x++)
                if (!in[y][x] && ((x && in[y][x - 1]) || (x < T - 1 && in[y][x + 1]) || (y && in[y - 1][x]) || (y < T - 1 && in[y + 1][x])))
                    t[y * T + x] = 0x120e0c;
}

static void inst(R3Inst *in)
{
    memset(in, 0, sizeof *in);
    in->scale = 1, in->tint = -1, in->bright = 256, in->seen = 255;
}

/* a creature or a thing: seen from the front and above, filling its tile */
static void draw_thing(uint32_t *t, const R3Model *m, int kind, int color)
{
    R3Inst in;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, h, mid[2];
    int i;
    inst(&in);
    in.yaw = kind == 'O' ? 0 : .35f;
    if (kind == 'S')
        in.stone = 1;
    else {
        in.bright = kind == 'O' ? 290 : 330;
        if (kind == 'M')
            in.tint = (int) nhc[color & 15], in.tintk = .22f; /* its colour tells one from another */
    }
    r3_camera(&v, 0, 0, 0, 60, 0, .62f, 60.f * T * SS);
    place(m, &in);
    for (i = 0; i < m->nv; i++) {
        float sx, sy, iz;
        r3_project(&v, tv[i], &sx, &sy, &iz);
        x0 = fminf(x0, sx), x1 = fmaxf(x1, sx), y0 = fminf(y0, sy), y1 = fmaxf(y1, sy);
    }
    h = fmaxf(x1 - x0, y1 - y0) / (T * SS); /* its size in squares */
    mid[0] = (x0 + x1) / 2 - v.w * .5f, mid[1] = (y0 + y1) / 2 - v.h * .5f;
    {
        float k = .93f / fmaxf(h, kind == 'O' ? .5f : .62f);
        v.foc *= k;
        v.cx -= mid[0] * k, v.cy -= mid[1] * k;
    }
    r3_clear(&v);
    r3_model(&v, m, &in);
    finish(t, 1);
}

static void oblique(void)
{
    v.oblique = 1;
    v.os = T * SS, v.ox = v.oy = T * SS * .5f, v.ok = .6f;
    r3_clear(&v);
}

static void flat(int tex, int mul, uint32_t flags, int cut, float x, float y, float z)
{
    R3Surf s = {r3_tex[tex], R3_TS, R3_TS, mul, flags, 0, cut, 255};
    float p[4][3] = {{x, y, z}, {x, y, z + 1}, {x + 1, y, z + 1}, {x + 1, y, z}}, uv[4][2] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
    r3_quad(&v, &s, p, uv);
}

/* a fixture of the dungeon, square on */
static void draw_prop(uint32_t *t, const R3Model *m)
{
    R3Inst in;
    float top = 0, wide = 0;
    int i;
    oblique();
    inst(&in);
    in.bright = 330;
    for (i = 0; i < m->nv; i++) {
        top = fminf(top, m->v[i * 3 + 2] / 2048.f - .6f * m->v[i * 3 + 1] / 2048.f);
        wide = fmaxf(wide, fabsf(m->v[i * 3] / 2048.f));
    }
    if (!m->cut) {
        in.scale = fminf(1, .98f / (.46f - fminf(top, -.5f)));
        if (wide * in.scale > .5f)
            in.scale = .5f / wide;
        if (top * in.scale < -.49f)
            in.z = -.49f - top * in.scale;
    }
    flat(R3T_FLOOR, 256, R3P_FLOOR, m->cut, -.5f, 0, -.5f);
    r3_model(&v, m, &in);
    finish(t, 1);
}

/* a block of wall: its top, and its face where no wall carries on south */
static void draw_wall(uint32_t *t, int kind, int arms)
{
    R3Surf s = {r3_tex[R3T_WALL + kind], R3_TS, R3_TS, 256, 0, 0, 0, 255};
    float h = .85f, p[4][3] = {{-.5f, h, .5f}, {-.5f, 0, .5f}, {.5f, 0, .5f}, {.5f, h, .5f}},
          uv[4][2] = {{0, .15f}, {0, 1}, {1, 1}, {1, .15f}};
    int x, y, face = !(arms & 2);
    oblique();
    r3_quad(&v, &s, p, uv);
    flat(R3T_CAP + kind, 256, 0, 0, -.5f, h, -.5f);
    if (!face)
        flat(R3T_CAP + kind, 256, 0, 0, -.5f, h, .5f);
    finish(t, 0);
    for (y = 0; y < T; y++) /* its edges */
        for (x = 0; x < T; x++) {
            int cap = !face || y < T / 2 - 1, k = 256;
            if (cap && ((!(arms & 4) && x < 2) || (!(arms & 8) && x >= T - 2)))
                k = 120;
            if (face && (y == T / 2 - 1 || y == T / 2 - 2))
                k = 390;
            if (face && y >= T - 3)
                k = 130;
            t[y * T + x] = rgbf((t[y * T + x] >> 16 & 255) * k / 256.f, (t[y * T + x] >> 8 & 255) * k / 256.f, (t[y * T + x] & 255) * k / 256.f);
        }
}

static void draw_zap(uint32_t *t, int type, int way)
{
    const float *c = zapc[type & 7];
    int x, y;
    for (y = 0; y < T; y++)
        for (x = 0; x < T; x++) {
            float a = (x + .5f) / T - .5f, b = (y + .5f) / T - .5f, d, along, r = fbm(x, y, 6, 90 + type);
            d = way == 0 ? a : way == 1 ? b : way == 2 ? (a - b) * .707f : (a + b) * .707f;
            along = way == 0 ? b : a;
            d = fabsf(d + (type == 5 ? .16f * (fabsf(fmodf(along * 4 + 8, 1) - .5f) * 2 - .5f) : (r - .5f) * .1f));
            t[y * T + x] = d < .05f ? (type == 4 ? 0x100812 : rgbf(140 + 115 * c[0], 140 + 115 * c[1], 140 + 115 * c[2]))
                           : d < .1f + .05f * r ? rgbf(255 * c[0], 255 * c[1], 255 * c[2])
                           : d < .17f && ((x ^ y) & 1) ? rgbf(150 * c[0], 150 * c[1], 150 * c[2]) : KEY;
        }
}

static void draw_blast(uint32_t *t, int type, int pos)
{
    const float *c = expc[type];
    int x, y;
    for (y = 0; y < T; y++)
        for (x = 0; x < T; x++) {
            float a = (x + .5f) / T - .5f + pos % 3 - 1, b = (y + .5f) / T - .5f + pos / 3 - 1, r = sqrtf(a * a + b * b);
            float n = fbm(x, y, 4, 70), k = r + (n - .5f) * .9f;
            t[y * T + x] = k < .35f ? rgbf(170 + 85 * c[0], 170 + 85 * c[1], 170 + 85 * c[2])
                           : k < .8f ? rgbf(255 * c[0], 255 * c[1], 255 * c[2])
                           : k < 1.15f ? rgbf(175 * c[0], 175 * c[1], 175 * c[2])
                           : k < 1.4f && ((x ^ y) & 1) ? rgbf(90 * c[0], 90 * c[1], 90 * c[2]) : KEY;
        }
}

/* ------------------------------------------------------------------ pictures */
static uint32_t *read_bmp(const char *path, int *w, int *h)
{
    FILE *f = fopen(path, "rb");
    unsigned char hd[54], *row;
    uint32_t *out;
    int x, y, pitch;
    if (!f || fread(hd, 1, 54, f) != 54 || hd[0] != 'B' || hd[28] != 24)
        return NULL;
    *w = (int) rd32(hd + 18), *h = (int) rd32(hd + 22);
    pitch = (*w * 3 + 3) & ~3;
    row = malloc(pitch);
    out = malloc((size_t) *w * *h * 4);
    fseek(f, (long) rd32(hd + 10), SEEK_SET);
    for (y = *h - 1; y >= 0; y--) {
        if (fread(row, 1, pitch, f) != (size_t) pitch)
            return NULL;
        for (x = 0; x < *w; x++)
            out[y * *w + x] = row[x * 3] | row[x * 3 + 1] << 8 | row[x * 3 + 2] << 16;
    }
    free(row);
    fclose(f);
    return out;
}

static int write_bmp(const char *path, const uint32_t *p, int w, int h)
{
    FILE *f = fopen(path, "wb");
    int x, y, pitch = (w * 3 + 3) & ~3, i;
    unsigned char hd[54] = {'B', 'M'}, *row = calloc(pitch, 1);
    unsigned v_[] = {54u + (unsigned) pitch * h, 0, 54, 40, (unsigned) w, (unsigned) h, 1 | 24 << 16};
    if (!f)
        return 0;
    for (i = 0; i < 7; i++)
        hd[2 + i * 4] = v_[i], hd[3 + i * 4] = v_[i] >> 8, hd[4 + i * 4] = v_[i] >> 16, hd[5 + i * 4] = v_[i] >> 24;
    fwrite(hd, 1, 54, f);
    for (y = h - 1; y >= 0; y--) {
        for (x = 0; x < w; x++)
            row[x * 3] = p[y * w + x], row[x * 3 + 1] = p[y * w + x] >> 8, row[x * 3 + 2] = p[y * w + x] >> 16;
        fwrite(row, 1, pitch, f);
    }
    free(row);
    return fclose(f) == 0;
}

int main(int argc, char **argv)
{
    R3Models ms;
    FILE *f;
    char kind;
    int model, color, a, b, n = 0, x, y, fw, fh, total;
    uint32_t *fen, t[T * T];

    if (argc != 5 || !r3_load(&ms, argv[1]) || !(f = fopen(argv[2], "r")) || !(fen = read_bmp(argv[3], &fw, &fh))) {
        fprintf(stderr, "usage: lamplit MODELS.3d TILES.txt FENDEEP.bmp OUT.bmp\n");
        return 1;
    }
    total = ms.ntiles;
    sheet_w = PER_ROW * T, sheet_h = (total + PER_ROW - 1) / PER_ROW * T;
    sheet = malloc((size_t) sheet_w * sheet_h * 4);
    for (x = 0; x < sheet_w * sheet_h; x++)
        sheet[x] = KEY;
    v.w = v.h = T * SS;
    v.px = px;
    r3_textures();
    while (n < total && fscanf(f, " %c %d %d %d %d", &kind, &model, &color, &a, &b) == 5) {
        switch (kind) {
        case 'M': case 'O': case 'S': draw_thing(t, &ms.m[model], kind, color); break;
        case 'P': draw_prop(t, &ms.m[model]); break;
        case 'W': draw_wall(t, a, b); break;
        case 'G':
            for (x = 0; x < T * T; x++) {
                uint32_t c = r3_tex[a][x];
                t[x] = rgbf((c >> 16 & 255) * b * .9f / 256, (c >> 8 & 255) * b * .9f / 256, (c & 255) * b * .9f / 256);
            }
            break;
        case 'Z': draw_zap(t, a, b); break;
        case 'X': draw_blast(t, a, b); break;
        default: /* Fendeep's, twice the size */
            for (y = 0; y < T; y++)
                for (x = 0; x < T; x++) {
                    int px_ = n % (fw / 32) * 32 + x / 2, py = n / (fw / 32) * 32 + y / 2;
                    t[y * T + x] = py < fh ? fen[py * fw + px_] : KEY;
                }
        }
        for (y = 0; y < T; y++)
            memcpy(sheet + (n / PER_ROW * T + y) * sheet_w + n % PER_ROW * T, t + y * T, T * 4);
        n++;
    }
    if (n != total) {
        fprintf(stderr, "lamplit: %d tiles of %d\n", n, total);
        return 1;
    }
    printf("lamplit: %dx%d\n", sheet_w, sheet_h);
    return write_bmp(argv[4], sheet, sheet_w, sheet_h) ? 0 : 1;
}
