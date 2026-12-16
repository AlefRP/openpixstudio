/*
 * px_path.c — caminhos de Bézier cúbicas (especificacao/26).
 *
 * Preenchimento: cada trecho vira segmentos retos (o número de divisões cresce com o
 * comprimento do polígono de controle), todo subcaminho fecha, e cada linha de pixels
 * é amostrada 4 vezes na vertical; em cada amostra os cruzamentos com as arestas,
 * ordenados, dão os vãos de dentro pela regra não-zero (soma das direções ≠ 0) ou
 * par-ímpar. A cobertura horizontal de cada vão é exata **[P]** (varredura clássica
 * de polígonos com antisserrilhado por área).
 */
#include "px_path.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define KAPPA 0.5522847498f /* alça do quarto de círculo por Bézier cúbica [P] */
#define SUB 4               /* subamostras verticais por linha */

/* ---------------------------------------------------------------------------
 * Construção e posse
 * ------------------------------------------------------------------------- */

static PxPath *alloc_path(int count, int sub_count, PxPathRule rule) {
    PxPath *p = px_calloc(1, sizeof *p);
    p->refs = 1;
    p->rule = rule;
    p->count = count;
    p->sub_count = sub_count;
    p->points = px_malloc((size_t)(count > 0 ? count : 1) * sizeof *p->points);
    p->subs = px_malloc((size_t)(sub_count > 0 ? sub_count : 1) * sizeof *p->subs);
    return p;
}

PxPath *px_path_retain(PxPath *p) {
    if (p) p->refs++;
    return p;
}

void px_path_release(PxPath *p) {
    if (!p || --p->refs > 0) return;
    free(p->points);
    free(p->subs);
    free(p);
}

static bool coordinate_ok(double v) { return isfinite(v) && fabs(v) <= (double)PX_LAYER_OFFSET_LIMIT; }

static bool point_ok(const PxPathPoint *q) {
    return coordinate_ok(q->x) && coordinate_ok(q->y) && coordinate_ok(q->in_x) && coordinate_ok(q->in_y) &&
           coordinate_ok(q->out_x) && coordinate_ok(q->out_y);
}

static PxPathPoint corner(float x, float y) { return (PxPathPoint){x, y, x, y, x, y}; }

/* Um subcaminho fechado com os pontos dados (copiados). */
static PxPath *closed_path(const PxPathPoint *pts, int n) {
    PxPath *p = alloc_path(n, 1, PX_PATH_NONZERO);
    memcpy(p->points, pts, (size_t)n * sizeof *pts);
    p->subs[0] = (PxSubpath){0, n, true};
    for (int i = 0; i < n; ++i)
        if (!point_ok(&p->points[i])) {
            px_path_release(p);
            return NULL;
        }
    return p;
}

/* ---------------------------------------------------------------------------
 * Forma serializada
 * ------------------------------------------------------------------------- */

PxPath *px_path_decode(const float *v, size_t n) {
    if (!v || n < 2 || n > PX_PATH_MAX_VALUES) return NULL;
    if (v[0] != 0.0f && v[0] != 1.0f) return NULL;
    if (!(v[1] >= 1.0f && v[1] <= (float)PX_PATH_MAX_SUBPATHS) || v[1] != floorf(v[1])) return NULL;
    const int sub_count = (int)v[1];
    /* primeira passada: confere a estrutura e conta os pontos */
    size_t at = 2;
    long total = 0;
    for (int s = 0; s < sub_count; ++s) {
        if (at + 2 > n) return NULL;
        const float closed = v[at], count = v[at + 1];
        if ((closed != 0.0f && closed != 1.0f) || !(count >= 1.0f && count <= (float)PX_PATH_MAX_POINTS) ||
            count != floorf(count))
            return NULL;
        total += (long)count;
        if (total > PX_PATH_MAX_POINTS) return NULL;
        at += 2 + (size_t)count * PX_PATH_POINT_VALUES;
        if (at > n) return NULL;
    }
    if (at != n) return NULL; /* sobra no fim */
    PxPath *p = alloc_path((int)total, sub_count, v[0] == 1.0f ? PX_PATH_EVENODD : PX_PATH_NONZERO);
    at = 2;
    int k = 0;
    for (int s = 0; s < sub_count; ++s) {
        const int count = (int)v[at + 1];
        p->subs[s] = (PxSubpath){k, count, v[at] == 1.0f};
        at += 2;
        for (int i = 0; i < count; ++i, ++k, at += PX_PATH_POINT_VALUES) {
            p->points[k] = (PxPathPoint){v[at], v[at + 1], v[at + 2], v[at + 3], v[at + 4], v[at + 5]};
            if (!point_ok(&p->points[k])) {
                px_path_release(p);
                return NULL;
            }
        }
    }
    return p;
}

size_t px_path_encoded_size(const PxPath *p) {
    return p ? 2u + 2u * (size_t)p->sub_count + (size_t)PX_PATH_POINT_VALUES * (size_t)p->count : 0u;
}

void px_path_encode(const PxPath *p, float *out) {
    if (!p || !out) return;
    size_t at = 0;
    out[at++] = p->rule == PX_PATH_EVENODD ? 1.0f : 0.0f;
    out[at++] = (float)p->sub_count;
    for (int s = 0; s < p->sub_count; ++s) {
        const PxSubpath *sub = &p->subs[s];
        out[at++] = sub->closed ? 1.0f : 0.0f;
        out[at++] = (float)sub->count;
        for (int i = 0; i < sub->count; ++i) {
            const PxPathPoint *q = &p->points[sub->start + i];
            const float values[PX_PATH_POINT_VALUES] = {q->x, q->y, q->in_x, q->in_y, q->out_x, q->out_y};
            memcpy(out + at, values, sizeof values);
            at += PX_PATH_POINT_VALUES;
        }
    }
}

bool px_path_equal(const PxPath *a, const PxPath *b) {
    if (a == b) return true;
    if (!a || !b || a->rule != b->rule || a->count != b->count || a->sub_count != b->sub_count) return false;
    for (int s = 0; s < a->sub_count; ++s)
        if (a->subs[s].start != b->subs[s].start || a->subs[s].count != b->subs[s].count ||
            a->subs[s].closed != b->subs[s].closed)
            return false;
    return memcmp(a->points, b->points, (size_t)a->count * sizeof *a->points) == 0;
}

/* ---------------------------------------------------------------------------
 * Formas prontas
 * ------------------------------------------------------------------------- */

static bool size_ok(float v) { return isfinite(v) && v > 0.0f && v <= (float)PX_LAYER_OFFSET_LIMIT; }

PxPath *px_path_rect(float x, float y, float w, float h, float radius) {
    if (!size_ok(w) || !size_ok(h) || !isfinite(radius) || radius < 0.0f || radius > PX_PATH_RECT_RADIUS_MAX)
        return NULL;
    const float r = px_minf(radius, px_minf(w, h) * 0.5f);
    if (r <= 0.0f) {
        const PxPathPoint pts[4] = {corner(x, y), corner(x + w, y), corner(x + w, y + h), corner(x, y + h)};
        return closed_path(pts, 4);
    }
    const float k = KAPPA * r, R = x + w, B = y + h;
    const PxPathPoint pts[8] = {
        {x + r, y, x + r - k, y, x + r, y},         /* topo, depois do canto superior esquerdo */
        {R - r, y, R - r, y, R - r + k, y},         /* topo, antes do canto superior direito */
        {R, y + r, R, y + r - k, R, y + r},         /* direita */
        {R, B - r, R, B - r, R, B - r + k},
        {R - r, B, R - r + k, B, R - r, B},         /* base */
        {x + r, B, x + r, B, x + r - k, B},
        {x, B - r, x, B - r + k, x, B - r},         /* esquerda */
        {x, y + r, x, y + r, x, y + r - k},
    };
    return closed_path(pts, 8);
}

PxPath *px_path_ellipse(float x, float y, float w, float h) {
    if (!size_ok(w) || !size_ok(h)) return NULL;
    const float rx = w * 0.5f, ry = h * 0.5f, cx = x + rx, cy = y + ry, kx = KAPPA * rx, ky = KAPPA * ry;
    const PxPathPoint pts[4] = {
        {cx, cy - ry, cx - kx, cy - ry, cx + kx, cy - ry}, /* topo */
        {cx + rx, cy, cx + rx, cy - ky, cx + rx, cy + ky}, /* direita */
        {cx, cy + ry, cx + kx, cy + ry, cx - kx, cy + ry}, /* base */
        {cx - rx, cy, cx - rx, cy + ky, cx - rx, cy - ky}, /* esquerda */
    };
    return closed_path(pts, 4);
}

PxPath *px_path_polygon(float cx, float cy, float radius, int sides, float star, float angle) {
    if (sides < 3 || sides > 100 || !size_ok(radius) || !isfinite(star) || star < 0.0f || star > 0.99f ||
        !isfinite(angle) || !isfinite(cx) || !isfinite(cy))
        return NULL;
    const int n = star > 0.0f ? sides * 2 : sides;
    PxPathPoint pts[200];
    const double start = ((double)angle - 90.0) * 3.14159265358979323846 / 180.0;
    for (int i = 0; i < n; ++i) {
        const double a = start + 2.0 * 3.14159265358979323846 * i / n;
        const double r = (star > 0.0f && (i & 1)) ? radius * (1.0 - star) : radius;
        pts[i] = corner((float)(cx + r * cos(a)), (float)(cy + r * sin(a)));
    }
    return closed_path(pts, n);
}

PxPath *px_path_line(float x0, float y0, float x1, float y1, float width) {
    const float dx = x1 - x0, dy = y1 - y0, length = hypotf(dx, dy);
    if (!size_ok(width) || !(length > 0.0f) || !isfinite(length)) return NULL;
    const float nx = -dy / length * width * 0.5f, ny = dx / length * width * 0.5f;
    const PxPathPoint pts[4] = {corner(x0 + nx, y0 + ny), corner(x1 + nx, y1 + ny), corner(x1 - nx, y1 - ny),
                                corner(x0 - nx, y0 - ny)};
    return closed_path(pts, 4);
}

/* ---------------------------------------------------------------------------
 * Transformação e medidas
 * ------------------------------------------------------------------------- */

static bool map(const double m[6], float x, float y, float *ox, float *oy) {
    const double tx = m[0] * x + m[2] * y + m[4], ty = m[1] * x + m[3] * y + m[5];
    if (!coordinate_ok(tx) || !coordinate_ok(ty)) return false;
    *ox = (float)tx;
    *oy = (float)ty;
    return true;
}

PxPath *px_path_transformed(const PxPath *p, const double m[6]) {
    if (!p || !m) return NULL;
    for (int i = 0; i < 6; ++i)
        if (!isfinite(m[i])) return NULL;
    PxPath *out = alloc_path(p->count, p->sub_count, p->rule);
    memcpy(out->subs, p->subs, (size_t)p->sub_count * sizeof *p->subs);
    for (int i = 0; i < p->count; ++i) {
        const PxPathPoint *q = &p->points[i];
        PxPathPoint *t = &out->points[i];
        if (!map(m, q->x, q->y, &t->x, &t->y) || !map(m, q->in_x, q->in_y, &t->in_x, &t->in_y) ||
            !map(m, q->out_x, q->out_y, &t->out_x, &t->out_y)) {
            px_path_release(out);
            return NULL;
        }
    }
    return out;
}

/* Projetiva: (X, Y) = (m0 x + m1 y + m2, m3 x + m4 y + m5) / (m6 x + m7 y + m8). */
static bool project(const double m[9], float x, float y, float *ox, float *oy) {
    const double w = m[6] * x + m[7] * y + m[8];
    if (!(w > 1e-9)) return false; /* o ponto passou para trás do horizonte */
    const double tx = (m[0] * x + m[1] * y + m[2]) / w, ty = (m[3] * x + m[4] * y + m[5]) / w;
    if (!coordinate_ok(tx) || !coordinate_ok(ty)) return false;
    *ox = (float)tx;
    *oy = (float)ty;
    return true;
}

PxPath *px_path_projected(const PxPath *p, const double m[9]) {
    if (!p || !m) return NULL;
    for (int i = 0; i < 9; ++i)
        if (!isfinite(m[i])) return NULL;
    PxPath *out = alloc_path(p->count, p->sub_count, p->rule);
    memcpy(out->subs, p->subs, (size_t)p->sub_count * sizeof *p->subs);
    for (int i = 0; i < p->count; ++i) {
        const PxPathPoint *q = &p->points[i];
        PxPathPoint *t = &out->points[i];
        if (!project(m, q->x, q->y, &t->x, &t->y) || !project(m, q->in_x, q->in_y, &t->in_x, &t->in_y) ||
            !project(m, q->out_x, q->out_y, &t->out_x, &t->out_y)) {
            px_path_release(out);
            return NULL;
        }
    }
    return out;
}

PxPath *px_path_translated(const PxPath *p, double dx, double dy) {
    const double m[6] = {1, 0, 0, 1, dx, dy};
    return px_path_transformed(p, m);
}

bool px_path_bounds(const PxPath *p, float out[4]) {
    if (!p || p->count == 0) return false;
    float x0 = p->points[0].x, y0 = p->points[0].y, x1 = x0, y1 = y0;
    for (int i = 0; i < p->count; ++i) {
        const PxPathPoint *q = &p->points[i];
        const float xs[3] = {q->x, q->in_x, q->out_x}, ys[3] = {q->y, q->in_y, q->out_y};
        for (int k = 0; k < 3; ++k) {
            x0 = px_minf(x0, xs[k]);
            x1 = px_maxf(x1, xs[k]);
            y0 = px_minf(y0, ys[k]);
            y1 = px_maxf(y1, ys[k]);
        }
    }
    out[0] = x0, out[1] = y0, out[2] = x1, out[3] = y1;
    return true;
}

/* ---------------------------------------------------------------------------
 * Contorno para desenho
 * ------------------------------------------------------------------------- */

static void push_xy(float **buf, int *cap, int *n, float x, float y) {
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 256;
        *buf = px_realloc(*buf, (size_t)*cap * 2u * sizeof(float));
    }
    (*buf)[*n * 2] = x;
    (*buf)[*n * 2 + 1] = y;
    ++*n;
}

static void outline_segment(float **buf, int *cap, int *n, const PxPathPoint *a, const PxPathPoint *b) {
    const bool straight = a->out_x == a->x && a->out_y == a->y && b->in_x == b->x && b->in_y == b->y;
    const float length = hypotf(a->out_x - a->x, a->out_y - a->y) + hypotf(b->in_x - a->out_x, b->in_y - a->out_y) +
                         hypotf(b->x - b->in_x, b->y - b->in_y);
    const int steps = straight ? 1 : px_clampi((int)ceilf(length / 4.0f), 4, 256);
    float px = a->x, py = a->y;
    for (int k = 1; k <= steps; ++k) {
        const float t = (float)k / (float)steps, u = 1.0f - t;
        const float w0 = u * u * u, w1 = 3.0f * u * u * t, w2 = 3.0f * u * t * t, w3 = t * t * t;
        const float x = w0 * a->x + w1 * a->out_x + w2 * b->in_x + w3 * b->x;
        const float y = w0 * a->y + w1 * a->out_y + w2 * b->in_y + w3 * b->y;
        push_xy(buf, cap, n, px, py);
        push_xy(buf, cap, n, x, y);
        px = x, py = y;
    }
}

int px_path_outline(const PxPath *p, float **buf, int *cap) {
    int n = 0;
    if (!p || !buf || !cap) return 0;
    for (int s = 0; s < p->sub_count; ++s) {
        const PxSubpath *sub = &p->subs[s];
        const PxPathPoint *pts = p->points + sub->start;
        for (int i = 0; i + 1 < sub->count; ++i) outline_segment(buf, cap, &n, &pts[i], &pts[i + 1]);
        if (sub->closed && sub->count > 1) outline_segment(buf, cap, &n, &pts[sub->count - 1], &pts[0]);
    }
    return n;
}

/* ---------------------------------------------------------------------------
 * Preenchimento
 * ------------------------------------------------------------------------- */

typedef struct Edge {
    float ya, yb; /* ya < yb */
    float xa, slope;
    int dir; /* +1 descendo, −1 subindo */
} Edge;

typedef struct EdgeList {
    Edge *items;
    int count, cap;
    float ox, oy;
    float px, py; /* último ponto */
} EdgeList;

static void add_edge(EdgeList *e, float x0, float y0, float x1, float y1) {
    if (y0 == y1) return;
    if (e->count == e->cap) {
        e->cap = e->cap ? e->cap * 2 : 64;
        e->items = px_realloc(e->items, (size_t)e->cap * sizeof *e->items);
    }
    const int dir = y1 > y0 ? 1 : -1;
    if (dir < 0) {
        float t = x0;
        x0 = x1, x1 = t;
        t = y0, y0 = y1, y1 = t;
    }
    e->items[e->count++] = (Edge){y0, y1, x0, (x1 - x0) / (y1 - y0), dir};
}

static void line_to(EdgeList *e, float x, float y) {
    add_edge(e, e->px, e->py, x, y);
    e->px = x;
    e->py = y;
}

/* Trecho a→b do subcaminho, já deslocado. */
static void segment(EdgeList *e, const PxPathPoint *a, const PxPathPoint *b) {
    const float x0 = a->x + e->ox, y0 = a->y + e->oy, x3 = b->x + e->ox, y3 = b->y + e->oy;
    const float x1 = a->out_x + e->ox, y1 = a->out_y + e->oy, x2 = b->in_x + e->ox, y2 = b->in_y + e->oy;
    if (x1 == x0 && y1 == y0 && x2 == x3 && y2 == y3) {
        line_to(e, x3, y3);
        return;
    }
    const float length = hypotf(x1 - x0, y1 - y0) + hypotf(x2 - x1, y2 - y1) + hypotf(x3 - x2, y3 - y2);
    const int steps = px_clampi((int)ceilf(length / 4.0f), 4, 256);
    for (int k = 1; k <= steps; ++k) {
        const float t = (float)k / (float)steps, u = 1.0f - t;
        const float w0 = u * u * u, w1 = 3.0f * u * u * t, w2 = 3.0f * u * t * t, w3 = t * t * t;
        line_to(e, w0 * x0 + w1 * x1 + w2 * x2 + w3 * x3, w0 * y0 + w1 * y1 + w2 * y2 + w3 * y3);
    }
}

static void build_edges(const PxPath *p, EdgeList *e) {
    for (int s = 0; s < p->sub_count; ++s) {
        const PxSubpath *sub = &p->subs[s];
        const PxPathPoint *pts = p->points + sub->start;
        e->px = pts[0].x + e->ox;
        e->py = pts[0].y + e->oy;
        for (int i = 0; i + 1 < sub->count; ++i) segment(e, &pts[i], &pts[i + 1]);
        if (sub->count > 1) segment(e, &pts[sub->count - 1], &pts[0]); /* no preenchimento todo subcaminho fecha */
    }
}

typedef struct Crossing {
    float x;
    int dir;
} Crossing;

static int cmp_crossing(const void *a, const void *b) {
    const float x = ((const Crossing *)a)->x, y = ((const Crossing *)b)->x;
    return (x > y) - (x < y);
}

void px_path_fill_mask(const PxPath *p, PxMask *m, float ox, float oy) {
    if (!m) return;
    memset(m->data, 0, (size_t)m->width * (size_t)m->height);
    px_mask_invalidate(m); /* zera e escreve direto em data; todos os retornos abaixo o deixam assim */
    if (!p || p->count == 0 || !isfinite(ox) || !isfinite(oy)) return;
    EdgeList e = {NULL, 0, 0, ox, oy, 0, 0};
    build_edges(p, &e);
    if (e.count == 0) {
        free(e.items);
        return;
    }
    float min_y = e.items[0].ya, max_y = e.items[0].yb;
    for (int i = 1; i < e.count; ++i) {
        min_y = px_minf(min_y, e.items[i].ya);
        max_y = px_maxf(max_y, e.items[i].yb);
    }
    const int y0 = (int)px_maxf(0.0f, floorf(min_y)), y1 = (int)px_minf((float)m->height - 1.0f, ceilf(max_y));
    const bool evenodd = p->rule == PX_PATH_EVENODD;
    const Edge *edges = e.items;
    const int edge_count = e.count;
#pragma omp parallel
    {
        Crossing *xs = px_malloc((size_t)edge_count * sizeof *xs);
        float *acc = px_malloc((size_t)m->width * sizeof(float));
#pragma omp for schedule(dynamic, 8)
        for (int y = y0; y <= y1; ++y) {
            memset(acc, 0, (size_t)m->width * sizeof(float));
            bool touched = false;
            for (int s = 0; s < SUB; ++s) {
                const float sy = (float)y + ((float)s + 0.5f) / SUB;
                int count = 0;
                for (int i = 0; i < edge_count; ++i) {
                    const Edge *g = &edges[i];
                    if (sy < g->ya || sy >= g->yb) continue;
                    xs[count++] = (Crossing){g->xa + (sy - g->ya) * g->slope, g->dir};
                }
                if (count < 2) continue;
                qsort(xs, (size_t)count, sizeof *xs, cmp_crossing);
                int winding = 0;
                for (int k = 0; k + 1 < count; ++k) {
                    winding += xs[k].dir;
                    const bool inside = evenodd ? (winding & 1) != 0 : winding != 0;
                    if (!inside) continue;
                    const float xa = px_maxf(xs[k].x, 0.0f), xb = px_minf(xs[k + 1].x, (float)m->width);
                    if (xb <= xa) continue;
                    touched = true;
                    const int ia = (int)floorf(xa), ib = px_mini((int)ceilf(xb), m->width);
                    for (int x = ia; x < ib; ++x) {
                        const float cov = px_minf((float)x + 1.0f, xb) - px_maxf((float)x, xa);
                        if (cov > 0.0f) acc[x] += cov / SUB;
                    }
                }
            }
            if (!touched) continue;
            uint8_t *row = m->data + (size_t)y * (size_t)m->width;
            for (int x = 0; x < m->width; ++x) row[x] = (uint8_t)(px_minf(acc[x], 1.0f) * 255.0f + 0.5f);
        }
        free(xs);
        free(acc);
    }
    free(e.items);
}

double px_path_area_in(const PxPath *p, int width, int height) {
    if (!p || width <= 0 || height <= 0) return 0.0;
    PxMask *m = px_mask_new(width, height);
    px_path_fill_mask(p, m, 0.0f, 0.0f);
    double sum = 0.0;
    for (size_t i = 0; i < (size_t)width * (size_t)height; ++i) sum += m->data[i];
    px_mask_release(m);
    return sum / 255.0;
}

bool px_path_contains(const PxPath *p, float x, float y) {
    if (!p || !isfinite(x) || !isfinite(y)) return false;
    PxMask *m = px_mask_new(1, 1);
    px_path_fill_mask(p, m, -floorf(x), -floorf(y));
    const bool inside = m->data[0] > 0;
    px_mask_release(m);
    return inside;
}
