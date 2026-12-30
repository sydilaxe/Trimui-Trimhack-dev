/* Trimhack: a small software 3D renderer. See r3d.h. */
#include "r3d.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ models */
static unsigned rd32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (unsigned) p[3] << 24;
}

/* "L3D1", u32 tiles, i16 model of each tile (padded to 4 bytes), then the
 * exporter's file (tools/superduper/export.html) with its parts aligned to 2 */
int r3_load(R3Models *ms, const char *path)
{
    FILE *f = fopen(path, "rb");
    unsigned char *p, *end;
    int i, k, j;

    memset(ms, 0, sizeof *ms);
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    ms->size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (ms->size < 16 || ms->size > (64L << 20) || !(ms->data = malloc(ms->size))
        || fread(ms->data, 1, ms->size, f) != (size_t) ms->size) {
        fclose(f);
        r3_free(ms);
        return 0;
    }
    fclose(f);
    p = ms->data;
    end = p + ms->size;
    if (memcmp(p, "L3D1", 4))
        goto bad;
    ms->ntiles = (int) rd32(p + 4);
    p += 8;
    if (ms->ntiles < 0 || ms->ntiles > 100000 || p + ms->ntiles * 2 + 8 > end)
        goto bad;
    ms->tile = (const int16_t *) p;
    p += (ms->ntiles * 2 + 3) & ~3;
    if (p + 4 > end)
        goto bad;
    ms->nmodels = (int) rd32(p);
    p += 4;
    if (ms->nmodels < 0 || ms->nmodels > 20000 || !(ms->m = calloc(ms->nmodels + 1, sizeof *ms->m)))
        goto bad;
    for (i = 0; i < ms->nmodels; i++) {
        R3Model *m = &ms->m[i];
        if (p + 1 > end || p + 1 + p[0] + 11 > end)
            goto bad;
        m->nlen = p[0];
        m->name = (const char *) p + 1;
        p += 1 + m->nlen;
        m->cut = p[0];
        m->nv = (int) rd32(p + 1);
        m->nf = (int) rd32(p + 5);
        p += 9;
        if ((p - ms->data) & 1)
            p++;
        if (m->nv < 0 || m->nv > 65536 || m->nf < 0 || m->nf > 200000
            || (long) (end - p) < (long) m->nv * 6 + (long) m->nf * 10)
            goto bad;
        m->v = (const int16_t *) p;
        p += m->nv * 6;
        m->f = p;
        p += m->nf * 10;
        for (k = 0; k < 3; k++)
            m->lo[k] = 1e9f, m->hi[k] = -1e9f;
        for (j = 0; j < m->nv; j++)
            for (k = 0; k < 3; k++) {
                float c = m->v[j * 3 + k] / 2048.f;
                if (c < m->lo[k])
                    m->lo[k] = c;
                if (c > m->hi[k])
                    m->hi[k] = c;
            }
        for (j = 0; j < m->nf; j++) {
            const uint16_t *ix = (const uint16_t *) (m->f + j * 10);
            if (ix[0] >= m->nv || ix[1] >= m->nv || ix[2] >= m->nv)
                goto bad;
        }
    }
    for (i = 0; i < ms->ntiles; i++)
        if (ms->tile[i] >= ms->nmodels)
            goto bad;
    return 1;
bad:
    r3_free(ms);
    return 0;
}

void r3_free(R3Models *ms)
{
    free(ms->data);
    free(ms->m);
    memset(ms, 0, sizeof *ms);
}

/* ------------------------------------------------------------------ surfaces */
uint32_t r3_tex[R3T_COUNT][R3_TS * R3_TS];
/* the same at a half and a quarter, for what is small on the screen: without
 * them far bricks and flags break up into specks */
static uint32_t tex2[R3T_COUNT][R3_TS * R3_TS / 4], tex4[R3T_COUNT][R3_TS * R3_TS / 16];
uint32_t r3_paint[R3T_COUNT * R3_VARS][R3_TS * R3_TS];
static uint32_t paint2[R3T_COUNT * R3_VARS][R3_TS * R3_TS / 4], paint4[R3T_COUNT * R3_VARS][R3_TS * R3_TS / 16];

static void halve(const uint32_t *s, int n, uint32_t *d)
{
    int x, y, k;
    for (y = 0; y < n / 2; y++)
        for (x = 0; x < n / 2; x++) {
            const uint32_t *q = s + y * 2 * n + x * 2;
            uint32_t o = 0;
            for (k = 0; k < 24; k += 8)
                o |= ((q[0] >> k & 255) + (q[1] >> k & 255) + (q[n] >> k & 255) + (q[n + 1] >> k & 255) + 2) / 4 << k;
            d[y * n / 2 + x] = o;
        }
}

static float hash2(int x, int y, int s)
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + (uint32_t) s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFFFF) / 16777216.f;
}

/* smooth noise that repeats every 'per' cells across the texture */
static float vnoise(float x, float y, int per, int s)
{
    int xi = (int) floorf(x), yi = (int) floorf(y);
    float fx = x - xi, fy = y - yi, a, b;
#define W_(t) ((((t) % per) + per) % per)
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    a = hash2(W_(xi), W_(yi), s) * (1 - fx) + hash2(W_(xi + 1), W_(yi), s) * fx;
    b = hash2(W_(xi), W_(yi + 1), s) * (1 - fx) + hash2(W_(xi + 1), W_(yi + 1), s) * fx;
#undef W_
    return a * (1 - fy) + b * fy;
}

static float fbm(int x, int y, int per, int s)
{
    float u = (float) x / R3_TS, v = (float) y / R3_TS;
    return vnoise(u * per, v * per, per, s) * .5f + vnoise(u * per * 2, v * per * 2, per * 2, s + 1) * .3f
           + vnoise(u * per * 4, v * per * 4, per * 4, s + 2) * .2f;
}

static uint32_t rgbf(float r, float g, float b)
{
    int R = (int) r, G = (int) g, B = (int) b;
    R = R < 0 ? 0 : R > 255 ? 255 : R;
    G = G < 0 ? 0 : G > 255 ? 255 : G;
    B = B < 0 ? 0 : B > 255 ? 255 : B;
    if (R == 255 && G == 0 && B == 255)
        G = 1; /* magenta is the tiles' see-through */
    return (uint32_t) R << 16 | (uint32_t) G << 8 | (uint32_t) B;
}

/* dressed stone: a height for each point; blocks w x h, each row shifted */
static float blocks(int x, int y, int w, int h, int gap, int s, float *tone)
{
    int row = y / h, xx = (x + (row & 1 ? w / 2 : 0)) % R3_TS, col = xx / w, fx = xx % w, fy = y % h;
    int d = fx < w - 1 - fx ? fx : w - 1 - fx, e = fy < h - 1 - fy ? fy : h - 1 - fy;
    float wob = (fbm(x, y, 8, s) - .5f) * 2.5f, m = (d < e ? d : e) + wob;
    *tone = hash2(col, row, s + 9);
    return m < gap ? 0 : m < gap + 3 ? (m - gap) / 3 : 1;
}

void r3_textures(void)
{
    static const float wall[5][3] = {
        {142, 130, 114}, {128, 104, 78}, {124, 62, 50}, {150, 146, 132}, {112, 124, 146}};
    int x, y, k;

    for (y = 0; y < R3_TS; y++)
        for (x = 0; x < R3_TS; x++) {
            int i = y * R3_TS + x;
            float n = fbm(x, y, 4, 3), g = fbm(x, y, 16, 7), t, hh, l, a, b;

            /* flagstones: two by two, worn, with the seams on the square's edge */
            hh = blocks(x, y, 32, 32, 1, 21, &t);
            l = (.62f + .22f * n + .16f * g + (t - .5f) * .16f) * (hh < .01f ? .45f : .85f + .15f * hh);
            r3_tex[R3T_FLOOR][i] = rgbf(128 * l, 118 * l, 104 * l);
            /* a trodden earth tunnel */
            l = .5f + .35f * n + .3f * g + (g > .62f ? .12f : 0);
            r3_tex[R3T_CORR][i] = rgbf(104 * l, 84 * l, 62 * l);
            /* water, lava and ice: crossing ripples; crust and cracks */
            a = fbm(x, y, 4, 31);
            b = fbm(y, x, 5, 37);
            t = 1 - fabsf(a - b) * 9;
            t = t < 0 ? 0 : t;
            r3_tex[R3T_WATER][i] = rgbf(20 + 50 * t * t + 20 * n, 58 + 74 * t * t + 30 * n, 112 + 90 * t * t + 30 * n);
            r3_tex[R3T_LAVA][i] = rgbf(120 + 175 * t, 26 + 160 * t * t, 10 + 60 * t * t * t);
            r3_tex[R3T_ICE][i] = rgbf(148 + 50 * n + 50 * t * t, 178 + 40 * n + 40 * t * t, 204 + 30 * n + 20 * t);
            r3_tex[R3T_CLOUD][i] = rgbf(110 + 110 * n, 114 + 110 * n, 124 + 110 * n);
            r3_tex[R3T_AIR][i] = rgbf(50 + 40 * n, 76 + 50 * n, 112 + 60 * n);
            for (k = 0; k < 5; k++) {
                float c[3], cap;
                if (k == 1) { /* the Mines: rough rock */
                    float e = fbm(x, y, 6, 51), e2 = fbm(x, (y + 2) % R3_TS, 6, 51);
                    l = .7f + .35f * e + (e - e2) * 5 + .2f * g;
                } else {
                    int bw = k == 3 ? 32 : 32, bh = k == 3 ? 21 : k == 4 ? 32 : 16;
                    hh = blocks(x, y < bh * (R3_TS / bh) ? y : R3_TS - 1 - y, bw, bh, 1, 61 + k, &t);
                    l = (.6f + .2f * n + .2f * g + (t - .5f) * .26f) * (hh < .01f ? .4f : .82f + .18f * hh);
                }
                c[0] = wall[k][0] * l, c[1] = wall[k][1] * l, c[2] = wall[k][2] * l;
                if (k == 2 && hh < .01f) /* Gehennom's joints glow */
                    c[0] = 150 + 90 * n, c[1] = 40 + 50 * n, c[2] = 16;
                r3_tex[R3T_WALL + k][i] = rgbf(c[0], c[1], c[2]);
                cap = .5f + .22f * n + .18f * g;
                r3_tex[R3T_CAP + k][i] = rgbf(wall[k][0] * cap, wall[k][1] * cap, wall[k][2] * cap);
            }
        }
    for (k = 0; k < R3T_COUNT; k++) {
        halve(r3_tex[k], R3_TS, tex2[k]);
        halve(tex2[k], R3_TS / 2, tex4[k]);
    }
}

int r3_load_paint(const char *path)
{
    FILE *f = fopen(path, "rb");
    unsigned char b[R3_TS * R3_TS * 3];
    int k, i;
    if (!f)
        return 0;
    for (k = 0; k < R3T_COUNT * R3_VARS && fread(b, sizeof b, 1, f) == 1; k++) {
        for (i = 0; i < R3_TS * R3_TS; i++)
            r3_paint[k][i] = rgbf(b[i * 3], b[i * 3 + 1], b[i * 3 + 2]);
        halve(r3_paint[k], R3_TS, paint2[k]);
        halve(paint2[k], R3_TS / 2, paint4[k]);
    }
    fclose(f);
    return k == R3T_COUNT * R3_VARS;
}

/* ------------------------------------------------------------------ camera */
void r3_camera(R3View *v, float tx, float ty, float tz, float dist, float turn, float tilt, float foc)
{
    float s = sinf(tilt), c = cosf(tilt), fx = sinf(turn), fz = -cosf(turn);
    v->oblique = 0;
    v->eye[0] = tx - fx * dist * c, v->eye[1] = ty + dist * s, v->eye[2] = tz - fz * dist * c;
    v->rt[0] = -fz, v->rt[1] = 0, v->rt[2] = fx;
    v->up[0] = fx * s, v->up[1] = c, v->up[2] = fz * s;
    v->fw[0] = fx * c, v->fw[1] = -s, v->fw[2] = fz * c;
    v->foc = foc;
    v->cx = v->w * .5f;
    v->cy = v->h * .5f;
}

void r3_clear(R3View *v)
{
    memset(v->px, 0, sizeof *v->px * v->w * v->h);
}

#define NEAR_ .2f
int r3_project(const R3View *v, const float p[3], float *sx, float *sy, float *iz)
{
    float d[3], z;
    if (v->oblique) { /* the square's middle at ox, oy; os pixels a square; height leans up the picture by ok */
        *sx = v->ox + p[0] * v->os;
        *sy = v->oy + (p[2] - v->ok * p[1]) * v->os;
        *iz = 1.f / (20.f - (p[1] + v->ok * p[2]));
        return 1;
    }
    d[0] = p[0] - v->eye[0], d[1] = p[1] - v->eye[1], d[2] = p[2] - v->eye[2];
    z = d[0] * v->fw[0] + d[1] * v->fw[1] + d[2] * v->fw[2];
    if (z < NEAR_)
        return 0;
    *iz = 1.f / z;
    *sx = v->cx + (d[0] * v->rt[0] + d[2] * v->rt[2]) * v->foc * *iz;
    *sy = v->cy - (d[0] * v->up[0] + d[1] * v->up[1] + d[2] * v->up[2]) * v->foc * *iz;
    return 1;
}

/* ------------------------------------------------------------------ triangles */
typedef struct {
    float x, y, iz, u, v;
} SV;

/* the rows and, for each, the columns a triangle covers (pixel centres) */
#define TRI_SETUP(A, B, C)                                                                                  \
    float area = (B->x - A->x) * (C->y - A->y) - (B->y - A->y) * (C->x - A->x), inv;                        \
    float minx = fminf(A->x, fminf(B->x, C->x)), maxx = fmaxf(A->x, fmaxf(B->x, C->x));                     \
    float miny = fminf(A->y, fminf(B->y, C->y)), maxy = fmaxf(A->y, fmaxf(B->y, C->y));                     \
    int x0, x1, y0, y1, x, y;                                                                               \
    if (!(area > 1e-9f || area < -1e-9f) || maxx < 0 || maxy < 0 || minx > v->w || miny > v->h)             \
        return;                                                                                             \
    x0 = minx < .5f ? 0 : (int) ceilf(minx - .5f), x1 = maxx > v->w ? v->w - 1 : (int) floorf(maxx - .5f);  \
    y0 = miny < .5f ? 0 : (int) ceilf(miny - .5f), y1 = maxy > v->h ? v->h - 1 : (int) floorf(maxy - .5f);  \
    if (x0 > x1 || y0 > y1)                                                                                 \
        return;                                                                                             \
    inv = 1.f / area

/* the span of row y inside all three edges */
static int span(const SV *a, const SV *b, const SV *c, float area, float py, int x0, int x1, int *l, int *r)
{
    const SV *e[4] = {a, b, c, a};
    float lo = (float) x0, hi = (float) x1;
    int i;
    for (i = 0; i < 3; i++) {
        /* side >= 0 is inside: k*px + m, in pixel centres */
        float dx = e[i + 1]->x - e[i]->x, dy = e[i + 1]->y - e[i]->y, k = -dy, m = dx * (py - e[i]->y) + dy * e[i]->x;
        if (area < 0)
            k = -k, m = -m;
        m += k * .5f;
        if (k > 1e-9f) {
            float t = -m / k;
            if (t > lo)
                lo = t;
        } else if (k < -1e-9f) {
            float t = -m / k;
            if (t < hi)
                hi = t;
        } else if (m < 0)
            return 0;
    }
    if (lo > hi)
        return 0;
    *l = (int) ceilf(lo);
    *r = (int) floorf(hi);
    return *l <= *r;
}

static void tri_flat(R3View *v, const SV *a, const SV *b, const SV *c, uint32_t col, const int8_t n[3], int seen, int thin)
{
    float dzx, dzy;
    TRI_SETUP(a, b, c);
    dzx = ((b->iz - a->iz) * (c->y - a->y) - (c->iz - a->iz) * (b->y - a->y)) * inv;
    dzy = ((c->iz - a->iz) * (b->x - a->x) - (b->iz - a->iz) * (c->x - a->x)) * inv;
    for (y = y0; y <= y1; y++) {
        int l, r;
        float z;
        R3Pix *p;
        if (!span(a, b, c, area, y + .5f, x0, x1, &l, &r))
            continue;
        z = a->iz + (l + .5f - a->x) * dzx + (y + .5f - a->y) * dzy;
        p = v->px + y * v->w + l;
        for (x = l; x <= r; x++, p++, z += dzx)
            if (z > p->iz && !(thin && ((x ^ y) & 1))) {
                p->iz = z;
                p->c = col;
                p->n[0] = n[0], p->n[1] = n[1], p->n[2] = n[2];
                p->seen = (uint8_t) seen;
            }
    }
}

static void tri_tex(R3View *v, const SV *a, const SV *b, const SV *c, const R3Surf *s, const int8_t n[3])
{
    float dzx, dzy, dux, duy, dvx, dvy, au = a->u * a->iz, av = a->v * a->iz, bu = b->u * b->iz, bv = b->v * b->iz,
          cu = c->u * c->iz, cv = c->v * c->iz;
    TRI_SETUP(a, b, c);
#define GX(q0, q1, q2) (((q1 - q0) * (c->y - a->y) - (q2 - q0) * (b->y - a->y)) * inv)
#define GY(q0, q1, q2) (((q2 - q0) * (b->x - a->x) - (q1 - q0) * (c->x - a->x)) * inv)
    dzx = GX(a->iz, b->iz, c->iz), dzy = GY(a->iz, b->iz, c->iz);
    dux = GX(au, bu, cu), duy = GY(au, bu, cu);
    dvx = GX(av, bv, cv), dvy = GY(av, bv, cv);
    for (y = y0; y <= y1; y++) {
        int l, r;
        float z, uu, vv, ox, oy;
        R3Pix *p;
        if (!span(a, b, c, area, y + .5f, x0, x1, &l, &r))
            continue;
        ox = l + .5f - a->x, oy = y + .5f - a->y;
        z = a->iz + ox * dzx + oy * dzy;
        uu = au + ox * dux + oy * duy;
        vv = av + ox * dvx + oy * dvy;
        p = v->px + y * v->w + l;
        for (x = l; x <= r; x++, p++, z += dzx, uu += dux, vv += dvx) {
            float w, fu, fv;
            int tx, ty, R, G, B;
            uint32_t t;
            if (z <= p->iz)
                continue;
            w = 1.f / z;
            fu = uu * w, fv = vv * w;
            if (s->cut) {
                float du = fu - floorf(fu) - .5f, dv = fv - floorf(fv) - .5f;
                if (s->cut == 3 || (s->cut == 1 ? du * du + dv * dv < .158f : fabsf(du) < .33f && fabsf(dv) < .33f))
                    continue;
            }
            tx = (int) floorf(fu * s->tw) & (s->tw - 1);
            ty = (int) floorf(fv * s->tw) & (s->tw - 1);
            t = s->tex[ty * s->stride + tx];
            if (s->key && (t & 0xFFFFFF) == 0xFF00FF)
                continue;
            R = (int) ((t >> 16 & 255) * s->mul >> 8), G = (int) ((t >> 8 & 255) * s->mul >> 8), B = (int) ((t & 255) * s->mul >> 8);
            R = R > 255 ? 255 : R, G = G > 255 ? 255 : G, B = B > 255 ? 255 : B;
            p->iz = z;
            p->c = s->flags << 24 | (uint32_t) R << 16 | (uint32_t) G << 8 | (uint32_t) B;
            p->n[0] = n[0], p->n[1] = n[1], p->n[2] = n[2];
            p->seen = (uint8_t) s->seen;
        }
    }
}

static int face_normal(const float a[3], const float b[3], const float c[3], float n[3])
{
    float e[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, f[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, l;
    n[0] = e[1] * f[2] - e[2] * f[1], n[1] = e[2] * f[0] - e[0] * f[2], n[2] = e[0] * f[1] - e[1] * f[0];
    l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-12f)
        return 0;
    n[0] /= l, n[1] /= l, n[2] /= l;
    return 1;
}

static void pack_normal(const float n[3], int8_t o[3])
{
    o[0] = (int8_t) (n[0] * 127), o[1] = (int8_t) (n[1] * 127), o[2] = (int8_t) (n[2] * 127);
}

void r3_quad(R3View *v, const R3Surf *s, const float p[4][3], const float uv[4][2])
{
    SV q[4];
    R3Surf ms;
    float n[3];
    int8_t pn[3];
    int i;
    for (i = 0; i < 4; i++) {
        if (!r3_project(v, p[i], &q[i].x, &q[i].y, &q[i].iz))
            return;
        q[i].u = uv[i][0], q[i].v = uv[i][1];
    }
    if (!face_normal(p[0], p[1], p[2], n))
        return;
    pack_normal(n, pn);
    {
        int own = s->tex >= r3_tex[0] && s->tex < r3_tex[0] + R3T_COUNT * R3_TS * R3_TS;
        int paint = s->tex >= r3_paint[0] && s->tex < r3_paint[0] + R3T_COUNT * R3_VARS * R3_TS * R3_TS;
        float a = hypotf(q[1].x - q[0].x, q[1].y - q[0].y) / (fabsf(q[1].v - q[0].v) + .001f);
        float b = hypotf(q[2].x - q[1].x, q[2].y - q[1].y) / (fabsf(q[2].u - q[1].u) + .001f);
        float px = fminf(a, b);
        if ((own || paint) && px < R3_TS * .8f) {
            int k = (int) ((s->tex - (own ? r3_tex[0] : r3_paint[0])) / (R3_TS * R3_TS)), far = px < R3_TS * .36f;
            ms = *s;
            ms.tex = own ? far ? tex4[k] : tex2[k] : far ? paint4[k] : paint2[k];
            ms.tw = ms.stride = px < R3_TS * .36f ? R3_TS / 4 : R3_TS / 2;
            s = &ms;
        }
    }
    tri_tex(v, &q[0], &q[1], &q[2], s, pn);
    tri_tex(v, &q[0], &q[2], &q[3], s, pn);
}

/* ------------------------------------------------------------------ models */
#define MAXV 65536
static float tv[MAXV][3];
static SV ts[MAXV];
static unsigned char tok[MAXV];

static void place(const R3Model *m, const R3Inst *in)
{
    float s = sinf(in->yaw), c = cosf(in->yaw), sp = sinf(in->pitch), cp = cosf(in->pitch), k = in->scale / 2048.f;
    int i;
    for (i = 0; i < m->nv; i++) {
        float x = m->v[i * 3] * k, y = m->v[i * 3 + 1] * k, z = m->v[i * 3 + 2] * k;
        if (in->pitch != 0) { /* on its back: head away */
            float yy = y * cp + z * sp;
            z = z * cp - y * sp;
            y = yy;
        }
        tv[i][0] = in->x + x * c + z * s;
        tv[i][1] = in->y + y;
        tv[i][2] = in->z + z * c - x * s;
    }
}

void r3_model(R3View *v, const R3Model *m, const R3Inst *in)
{
    int i;
    place(m, in);
    for (i = 0; i < m->nv; i++)
        tok[i] = (unsigned char) r3_project(v, tv[i], &ts[i].x, &ts[i].y, &ts[i].iz);
    for (i = 0; i < m->nf; i++) {
        const unsigned char *f = m->f + i * 10;
        const uint16_t *ix = (const uint16_t *) f;
        const SV *a = &ts[ix[0]], *b = &ts[ix[1]], *c = &ts[ix[2]];
        float n[3], R, G, B;
        int8_t pn[3];
        int back;
        if (!tok[ix[0]] || !tok[ix[1]] || !tok[ix[2]])
            continue;
        /* seen from its front, a face turns anticlockwise: with y down the screen, its area is negative */
        back = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x) > 0;
        if (back && !(f[9] & R3F_TWOSIDED))
            continue;
        if (!face_normal(tv[ix[0]], tv[ix[1]], tv[ix[2]], n))
            continue;
        if (back)
            n[0] = -n[0], n[1] = -n[1], n[2] = -n[2];
        pack_normal(n, pn);
        R = f[6], G = f[7], B = f[8];
        if (in->stone) {
            float l = 70 + (R * .3f + G * .59f + B * .11f) * .55f;
            R = l, G = l * .97f, B = l * .92f;
        } else if (in->tint >= 0 && !(f[9] & R3F_GLOW)) {
            float l = (R * .3f + G * .59f + B * .11f) / 128.f + .12f, k = in->tintk;
            R += ((in->tint >> 16 & 255) * l - R) * k;
            G += ((in->tint >> 8 & 255) * l - G) * k;
            B += ((in->tint & 255) * l - B) * k;
        }
        R *= in->bright / 256.f, G *= in->bright / 256.f, B *= in->bright / 256.f;
        tri_flat(v, a, b, c, rgbf(R, G, B) | (uint32_t) (R3P_THING | (f[9] & R3F_THIN ? R3P_THIN : 0) | ((f[9] & R3F_GLOW) && !in->stone ? R3P_GLOW : 0)) << 24, pn,
                 in->seen, f[9] & R3F_THIN);
    }
}

/* marks the floor's pixels under it; the floor must be drawn first */
void r3_shadow(R3View *v, const R3Model *m, const R3Inst *in, const float light[3])
{
    int i;
    place(m, in);
    for (i = 0; i < m->nv; i++) {
        float *p = tv[i], h = p[1] < 0 ? 0 : p[1], k, dx, dz, d;
        if (h > light[1] * .72f)
            h = light[1] * .72f;
        k = h / (light[1] - h);
        dx = (p[0] - light[0]) * k, dz = (p[2] - light[2]) * k;
        d = sqrtf(dx * dx + dz * dz);
        if (d > 1.6f)
            dx *= 1.6f / d, dz *= 1.6f / d;
        p[0] += dx, p[1] = .004f, p[2] += dz;
        tok[i] = (unsigned char) r3_project(v, p, &ts[i].x, &ts[i].y, &ts[i].iz);
    }
    for (i = 0; i < m->nf; i++) {
        const uint16_t *ix = (const uint16_t *) (m->f + i * 10);
        const SV *a = &ts[ix[0]], *b = &ts[ix[1]], *c = &ts[ix[2]];
        int x0, x1, y0, y1, y;
        float area;
        if (!tok[ix[0]] || !tok[ix[1]] || !tok[ix[2]])
            continue;
        area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
        if (fabsf(area) < 1e-6f)
            continue;
        x0 = (int) fmaxf(0, fminf(a->x, fminf(b->x, c->x)) - 1), x1 = (int) fminf(v->w - 1, fmaxf(a->x, fmaxf(b->x, c->x)) + 1);
        y0 = (int) fmaxf(0, fminf(a->y, fminf(b->y, c->y)) - 1), y1 = (int) fminf(v->h - 1, fmaxf(a->y, fmaxf(b->y, c->y)) + 1);
        for (y = y0; y <= y1; y++) {
            int l, r;
            if (x0 > x1 || !span(a, b, c, area, y + .5f, x0, x1, &l, &r))
                continue;
            for (; l <= r; l++)
                if (v->px[y * v->w + l].c >> 24 & R3P_FLOOR)
                    v->px[y * v->w + l].c |= (uint32_t) R3P_SHADOW << 24;
        }
    }
}

/* ------------------------------------------------------------------ light */
static unsigned char gam[1025]; /* linear light 0..2 -> how much of the colour to show */

/* is this point just outside something nearer? The line is drawn there, not on the
 * thing itself, so that a tail or a sword keeps its whole width */
static int outside(const R3Pix *p, const R3Pix *q)
{
    if (q->c >> 24 & R3P_THIN)
        return 0;
    if (q->c >> 24 & R3P_THING)
        return q->iz > p->iz * (p->c >> 24 & R3P_THING ? 1.012f : 1.0005f);
    return q->n[1] > 100 && q->iz > p->iz * 1.02f; /* the edge of a wall's top; its side seen aslant would all be dark */
}

void r3_shade(const R3View *v, const R3Light *l, uint32_t *out)
{
    int x, y, i;
    float reach2 = l->reach * l->reach;

    if (!gam[1024])
        for (i = 0; i <= 1024; i++) {
            float t = i / 512.f;
            t = 255.f * (1.f - expf(-1.9f * t)); /* bright light rolls off */
            gam[i] = (unsigned char) t;
        }
    for (y = 0; y < v->h; y++) {
        const R3Pix *p = v->px + y * v->w;
        uint32_t *o = out + y * v->w;
        for (x = 0; x < v->w; x++, p++) {
            uint32_t c = 0xFF000000u;
            if (p->iz > 0 && !(v->outline && ((x && outside(p, p - 1)) || (x < v->w - 1 && outside(p, p + 1))
                                              || (y && outside(p, p - v->w)) || (y < v->h - 1 && outside(p, p + v->w))))) {
                float d = 1.f / p->iz, a = (x + .5f - v->cx) * d / v->foc, b = (v->cy - y - .5f) * d / v->foc;
                float wx = v->eye[0] + a * v->rt[0] + b * v->up[0] + d * v->fw[0], wy = v->eye[1] + b * v->up[1] + d * v->fw[1],
                      wz = v->eye[2] + a * v->rt[2] + b * v->up[2] + d * v->fw[2];
                float nx = p->n[0] / 127.f, ny = p->n[1] / 127.f, nz = p->n[2] / 127.f;
                float seen = p->seen / 255.f, L[3], sky = .62f + .3f * ny + .16f * nz - .1f * nx;
                uint32_t fl = p->c >> 24;
                /* remembered: a dim, cool, even light */
                L[0] = .21f * sky, L[1] = .24f * sky, L[2] = .30f * sky;
                if (seen > 0) {
                    float lx = l->lamp[0] - wx, ly = l->lamp[1] - wy, lz = l->lamp[2] - wz, q = lx * lx + ly * ly + lz * lz;
                    if (q < reach2) {
                        float r = sqrtf(q), f = 1 - r / l->reach, k = (nx * lx + ny * ly + nz * lz) / (r + .001f);
                        k = k < 0 ? .12f : .12f + .88f * k;
                        k *= f * f * seen;
                        if (fl & R3P_SHADOW)
                            k *= .3f;
                        L[0] += l->lampc[0] * k, L[1] += l->lampc[1] * k, L[2] += l->lampc[2] * k;
                    }
                }
                if (l->glow) { /* four squares' light, blended */
                    float gx = wx - .5f, gz = wz - .5f;
                    int xi = (int) floorf(gx), zi = (int) floorf(gz);
                    if (xi >= 0 && zi >= 0 && xi < l->gw - 1 && zi < l->gh - 1) {
                        const float *g = l->glow + (zi * l->gw + xi) * 3;
                        float fx = gx - xi, fz = gz - zi, s = sky * (fl & R3P_SHADOW ? .72f : 1);
                        for (i = 0; i < 3; i++)
                            L[i] += s * ((g[i] * (1 - fx) + g[i + 3] * fx) * (1 - fz)
                                         + (g[l->gw * 3 + i] * (1 - fx) + g[l->gw * 3 + i + 3] * fx) * fz);
                    }
                }
                if (fl & R3P_GLOW)
                    for (i = 0; i < 3; i++)
                        L[i] = .35f + 1.1f * seen + L[i] * .2f;
                for (i = 0; i < 3; i++) {
                    int t = (int) (L[i] * 512);
                    int ch = (int) (p->c >> (16 - i * 8) & 255);
                    /* a light over 1 also lifts the colour a little, as eyes see it */
                    ch = ch * gam[t > 1024 ? 1024 : t < 0 ? 0 : t] / 190;
                    c |= (uint32_t) (ch > 255 ? 255 : ch) << (16 - i * 8);
                }
            }
            o[x] = c;
        }
    }
}

void r3_glow(const R3View *v, uint32_t *pic, const float p[3], float radius, const float rgb[3])
{
    float sx, sy, iz, r, near_iz;
    int x, y, x0, x1, y0, y1, i;

    if (!r3_project(v, p, &sx, &sy, &iz))
        return;
    r = radius * v->foc * iz;
    if (r < .7f)
        r = .7f;
    near_iz = 1.f / (1.f / iz - radius * .5f); /* it has some depth: light spills over what it touches */
    x0 = (int) fmaxf(0, sx - r), x1 = (int) fminf(v->w - 1, sx + r);
    y0 = (int) fmaxf(0, sy - r), y1 = (int) fminf(v->h - 1, sy + r);
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (x + .5f - sx) / r, dy = (y + .5f - sy) / r, k = 1 - (dx * dx + dy * dy);
            uint32_t c;
            if (k <= 0 || v->px[y * v->w + x].iz > near_iz)
                continue;
            k *= k * 255.f;
            c = pic[y * v->w + x];
            for (i = 0; i < 3; i++) {
                int s = 16 - i * 8, t = (int) (c >> s & 255) + (int) (rgb[i] * k);
                c = (c & ~(255u << s)) | (uint32_t) (t > 255 ? 255 : t) << s;
            }
            pic[y * v->w + x] = c;
        }
}
