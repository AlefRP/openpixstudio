#include "px_mask.h"
#include "px_raster.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static PxMask *mask_alloc(int width, int height, uint8_t fill) {
    PxMask *m = px_malloc(sizeof *m);
    m->width = width > 0 ? width : 1;
    m->height = height > 0 ? height : 1;
    m->refcount = 1;
    /* Conservador: só os construtores que sabem o conteúdo (new_full) e o clone
     * marcam o cache como válido; escritas diretas em data ficam cobertas. */
    m->bounds_x = m->bounds_y = m->bounds_w = m->bounds_h = 0;
    m->bounds_valid = false;
    size_t n = (size_t)m->width * (size_t)m->height;
    m->data = px_malloc(n);
    memset(m->data, fill, n);
    return m;
}

PxMask *px_mask_new(int width, int height) { return mask_alloc(width, height, 0); }
PxMask *px_mask_new_full(int width, int height) {
    PxMask *m = mask_alloc(width, height, 255);
    m->bounds_w = m->width;
    m->bounds_h = m->height;
    m->bounds_valid = true;
    return m;
}
PxMask *px_mask_new_filled(int width, int height, uint8_t value) { return mask_alloc(width, height, value); }

PxMask *px_mask_clone(const PxMask *src) {
    PxMask *m = mask_alloc(src->width, src->height, 0);
    memcpy(m->data, src->data, (size_t)src->width * (size_t)src->height);
    m->bounds_x = src->bounds_x;
    m->bounds_y = src->bounds_y;
    m->bounds_w = src->bounds_w;
    m->bounds_h = src->bounds_h;
    m->bounds_valid = src->bounds_valid;
    return m;
}

PxMask *px_mask_retain(PxMask *m) {
    if (m) m->refcount++;
    return m;
}

void px_mask_release(PxMask *m) {
    if (!m) return;
    if (--m->refcount == 0) {
        free(m->data);
        free(m);
    }
}

void px_mask_make_unique(PxMask **m) {
    if ((*m)->refcount > 1) {
        PxMask *copy = px_mask_clone(*m);
        px_mask_release(*m);
        *m = copy;
    }
}

void px_mask_invalidate(PxMask *m) {
    if (m) m->bounds_valid = false;
}

void px_mask_set_bounds(PxMask *m, PxRect bounds) {
    if (!m) return;
    bounds = px_rect_intersect(bounds, px_rect(0, 0, m->width, m->height));
    if (px_rect_is_empty(bounds)) {
        m->bounds_x = m->bounds_y = m->bounds_w = m->bounds_h = 0;
    } else {
        m->bounds_x = bounds.x;
        m->bounds_y = bounds.y;
        m->bounds_w = bounds.w;
        m->bounds_h = bounds.h;
    }
    m->bounds_valid = true;
}

void px_mask_fill_rect(PxMask *m, PxRect r) {
    r = px_rect_intersect(r, px_rect(0, 0, m->width, m->height));
    for (int y = r.y; y < r.y + r.h; ++y)
        memset(m->data + (size_t)y * m->width + r.x, 255, (size_t)r.w);
    /* Só acrescenta 255: a caixa nova é a união da anterior com o retângulo. */
    if (!px_rect_is_empty(r) && m->bounds_valid) {
        PxRect old = px_rect(m->bounds_x, m->bounds_y, m->bounds_w, m->bounds_h);
        PxRect merged = px_rect_union(old, r);
        m->bounds_x = merged.x;
        m->bounds_y = merged.y;
        m->bounds_w = merged.w;
        m->bounds_h = merged.h;
    }
}

void px_mask_fill_ellipse(PxMask *m, PxRect b) {
    if (px_rect_is_empty(b)) return;
    px_mask_invalidate(m);
    const int SS = 4; /* 4 x 4 subamostras por pixel */
    float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
    float rx = b.w * 0.5f, ry = b.h * 0.5f;
    PxRect area = px_rect_intersect(b, px_rect(0, 0, m->width, m->height));
#pragma omp parallel for schedule(static)
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            int inside = 0;
            for (int sy = 0; sy < SS; ++sy) {
                float py = ((float)y + ((float)sy + 0.5f) / SS - cy) / ry;
                for (int sx = 0; sx < SS; ++sx) {
                    float px = ((float)x + ((float)sx + 0.5f) / SS - cx) / rx;
                    if (px * px + py * py <= 1.0f) inside++;
                }
            }
            if (inside) {
                uint8_t v = (uint8_t)((inside * 255 + SS * SS / 2) / (SS * SS));
                uint8_t *d = m->data + (size_t)y * m->width + x;
                if (v > *d) *d = v;
            }
        }
    }
}

static int cmp_float(const void *a, const void *b) {
    float fa = *(const float *)a, fb = *(const float *)b;
    return (fa > fb) - (fa < fb);
}

void px_mask_fill_polygon(PxMask *m, const float *xy, int n) {
    if (n < 3) return;
    px_mask_invalidate(m);
    const int SUB = 4; /* subamostras verticais por linha */
    float min_y = xy[1], max_y = xy[1];
    for (int i = 1; i < n; ++i) {
        min_y = px_minf(min_y, xy[i * 2 + 1]);
        max_y = px_maxf(max_y, xy[i * 2 + 1]);
    }
    int y0 = px_maxi(0, (int)floorf(min_y));
    int y1 = px_mini(m->height - 1, (int)ceilf(max_y));

#pragma omp parallel
    {
        float *xs = px_malloc((size_t)n * sizeof(float));
        float *acc = px_malloc((size_t)m->width * sizeof(float));
#pragma omp for schedule(dynamic, 8)
        for (int y = y0; y <= y1; ++y) {
            memset(acc, 0, (size_t)m->width * sizeof(float));
            bool touched = false;
            for (int s = 0; s < SUB; ++s) {
                float sy = (float)y + ((float)s + 0.5f) / SUB;
                int count = 0;
                /* interseções da linha horizontal sy com as arestas */
                for (int i = 0; i < n; ++i) {
                    float ax = xy[i * 2], ay = xy[i * 2 + 1];
                    int j = (i + 1) % n;
                    float bx = xy[j * 2], by = xy[j * 2 + 1];
                    if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) {
                        xs[count++] = ax + (sy - ay) / (by - ay) * (bx - ax);
                    }
                }
                qsort(xs, (size_t)count, sizeof(float), cmp_float);
                /* preenche entre pares de interseções, com cobertura horizontal exata */
                for (int k = 0; k + 1 < count; k += 2) {
                    float xa = px_maxf(xs[k], 0.0f), xb = px_minf(xs[k + 1], (float)m->width);
                    if (xb <= xa) continue;
                    touched = true;
                    int ia = (int)floorf(xa), ib = px_mini((int)ceilf(xb), m->width);
                    for (int x = ia; x < ib; ++x) {
                        float cov = px_minf((float)x + 1.0f, xb) - px_maxf((float)x, xa);
                        if (cov > 0.0f) acc[x] += cov / SUB;
                    }
                }
            }
            if (!touched) continue;
            uint8_t *row = m->data + (size_t)y * m->width;
            for (int x = 0; x < m->width; ++x) {
                if (acc[x] <= 0.0f) continue;
                uint8_t v = px_byte(acc[x]);
                if (v > row[x]) row[x] = v;
            }
        }
        free(xs);
        free(acc);
    }
}

void px_mask_combine(PxMask *dst, const PxMask *src, PxSelOp op) {
    px_mask_invalidate(dst);
    size_t n = (size_t)dst->width * (size_t)dst->height;
    uint8_t *d = dst->data;
    const uint8_t *s = src->data;
    switch (op) {
    case PX_SEL_REPLACE:
        memcpy(d, s, n);
        break;
    case PX_SEL_ADD:
        for (size_t i = 0; i < n; ++i) d[i] = d[i] > s[i] ? d[i] : s[i];
        break;
    case PX_SEL_SUBTRACT:
        for (size_t i = 0; i < n; ++i) {
            uint8_t keep = (uint8_t)(255 - s[i]);
            d[i] = d[i] < keep ? d[i] : keep;
        }
        break;
    case PX_SEL_INTERSECT:
        for (size_t i = 0; i < n; ++i) d[i] = d[i] < s[i] ? d[i] : s[i];
        break;
    }
}

void px_mask_invert(PxMask *m) {
    px_mask_invalidate(m);
    size_t n = (size_t)m->width * (size_t)m->height;
    for (size_t i = 0; i < n; ++i) m->data[i] = (uint8_t)(255 - m->data[i]);
}

/* Primeiro byte não nulo em [from, to) ou -1; lê de 8 em 8 bytes onde dá. */
static ptrdiff_t first_set(const uint8_t *p, size_t from, size_t to) {
    size_t i = from;
    while (i < to && (i & 7u)) {
        if (p[i]) return (ptrdiff_t)i;
        ++i;
    }
    for (; i + 8 <= to; i += 8) {
        uint64_t word;
        memcpy(&word, p + i, sizeof word);
        if (word) break;
    }
    for (; i < to; ++i)
        if (p[i]) return (ptrdiff_t)i;
    return -1;
}

/* Último byte não nulo em [from, to) ou -1. */
static ptrdiff_t last_set(const uint8_t *p, size_t from, size_t to) {
    size_t i = to;
    while (i > from && (i & 7u)) {
        if (p[i - 1]) return (ptrdiff_t)(i - 1);
        --i;
    }
    for (; i >= from + 8; i -= 8) {
        uint64_t word;
        memcpy(&word, p + i - 8, sizeof word);
        if (word) break;
    }
    for (; i > from; --i)
        if (p[i - 1]) return (ptrdiff_t)(i - 1);
    return -1;
}

bool px_mask_is_empty(const PxMask *m) {
    if (m->bounds_valid) return m->bounds_w == 0;
    PxRect box;
    return !px_mask_bounds(m, &box);
}

/*
 * Limites exatos sem ler a máscara inteira: o primeiro e o último byte não nulo dão
 * as linhas de cima e de baixo; nas linhas entre elas só se lê o trecho que ainda
 * pode alargar a caixa (antes da esquerda já achada e depois da direita).
 */
static bool mask_bounds_scan(const PxMask *m, PxRect *out) {
    const size_t w = (size_t)m->width, n = w * (size_t)m->height;
    ptrdiff_t first = first_set(m->data, 0, n);
    if (first < 0) return false;
    ptrdiff_t last = last_set(m->data, (size_t)first, n);
    int y0 = (int)((size_t)first / w), y1 = (int)((size_t)last / w);
    int x0 = (int)((size_t)first % w), x1 = (int)((size_t)last % w);
    if (y0 == y1) {
        *out = px_rect(x0, y0, x1 - x0 + 1, 1);
        return true;
    }
    /* a primeira linha também pode ir mais à direita; a última, mais à esquerda */
    x1 = px_maxi(x1, (int)(last_set(m->data, (size_t)y0 * w, (size_t)y0 * w + w) - (ptrdiff_t)((size_t)y0 * w)));
    x0 = px_mini(x0, (int)(first_set(m->data, (size_t)y1 * w, (size_t)y1 * w + w) - (ptrdiff_t)((size_t)y1 * w)));
    for (int y = y0 + 1; y < y1; ++y) {
        const size_t row = (size_t)y * w;
        if (x0 > 0) {
            ptrdiff_t left = first_set(m->data, row, row + (size_t)x0);
            if (left >= 0) x0 = (int)(left - (ptrdiff_t)row);
        }
        if (x1 < m->width - 1) {
            ptrdiff_t right = last_set(m->data, row + (size_t)x1 + 1, row + w);
            if (right >= 0) x1 = (int)(right - (ptrdiff_t)row);
        }
    }
    *out = px_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    return true;
}

bool px_mask_bounds(const PxMask *m, PxRect *out) {
    if (m->bounds_valid) {
        if (out) *out = px_rect(m->bounds_x, m->bounds_y, m->bounds_w, m->bounds_h);
        return m->bounds_w > 0;
    }
    PxRect box;
    const bool any = mask_bounds_scan(m, &box);
    /* A máscara é sempre mutável na prática (o ponteiro const é só de leitura). */
    PxMask *mut = (PxMask *)m;
    if (any) {
        mut->bounds_x = box.x;
        mut->bounds_y = box.y;
        mut->bounds_w = box.w;
        mut->bounds_h = box.h;
    } else {
        mut->bounds_x = mut->bounds_y = mut->bounds_w = mut->bounds_h = 0;
        box = px_rect(0, 0, 0, 0);
    }
    mut->bounds_valid = true;
    if (out) *out = box;
    return any;
}

typedef struct SegmentList {
    float *xy;
    int count, cap;
} SegmentList;

static void push_segment(SegmentList *l, int x0, int y0, int x1, int y1) {
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 1024;
        l->xy = px_realloc(l->xy, (size_t)l->cap * 4u * sizeof(float));
    }
    float *s = l->xy + (size_t)l->count * 4u;
    s[0] = (float)x0;
    s[1] = (float)y0;
    s[2] = (float)x1;
    s[3] = (float)y1;
    l->count++;
}

/*
 * Fora dos limites dos bytes não nulos não há pixel ">= 128", logo nenhuma borda: as
 * duas varreduras se limitam à caixa com uma linha e uma coluna de folga, na mesma
 * ordem de antes (os segmentos saem idênticos aos da varredura da máscara inteira).
 */
int px_mask_outline(const PxMask *m, float **segments) {
    const int W = m->width, H = m->height;
    SegmentList l = {0};
    PxRect box;
    *segments = NULL;
    if (!px_mask_bounds(m, &box)) return 0;
    const int left = box.x, right = box.x + box.w, top = box.y, bottom = box.y + box.h;
#define INSIDE(x, y) ((x) >= 0 && (y) >= 0 && (x) < W && (y) < H && m->data[(size_t)(y) * W + (x)] >= 128)
    /* bordas horizontais: entre a linha y-1 e a linha y, juntando trechos contíguos */
    for (int y = top; y <= bottom; ++y) {
        int run = -1;
        for (int x = left; x <= right; ++x) {
            bool edge = x < right && INSIDE(x, y - 1) != INSIDE(x, y);
            if (edge && run < 0) run = x;
            if (!edge && run >= 0) {
                push_segment(&l, run, y, x, y);
                run = -1;
            }
        }
    }
    /* bordas verticais: varre linha a linha (amigável ao cache), lembrando onde cada trecho começou */
    int *start = px_malloc((size_t)(box.w + 1) * sizeof(int));
    for (int x = 0; x <= box.w; ++x) start[x] = -1;
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            bool edge = y < bottom && INSIDE(x - 1, y) != INSIDE(x, y);
            int *begin = &start[x - left];
            if (edge && *begin < 0) *begin = y;
            if (!edge && *begin >= 0) {
                push_segment(&l, x, *begin, x, y);
                *begin = -1;
            }
        }
    }
    free(start);
#undef INSIDE
    *segments = l.xy;
    return l.count;
}

PxMask *px_mask_crop(const PxMask *m, PxRect area) {
    PxMask *r = mask_alloc(area.w, area.h, 0);
    px_pixels_crop(m->data, m->width, m->height, 1, area, r->data);
    return r;
}

PxMask *px_mask_crop_fill(const PxMask *m, PxRect area, uint8_t outside) {
    PxMask *r = mask_alloc(area.w, area.h, outside);
    PxRect inside = px_rect_intersect(area, px_rect(0, 0, m->width, m->height));
    for (int y = inside.y; y < inside.y + inside.h; ++y) {
        const uint8_t *s = m->data + (size_t)y * m->width + inside.x;
        uint8_t *d = r->data + (size_t)(y - area.y) * r->width + (inside.x - area.x);
        memcpy(d, s, (size_t)inside.w);
    }
    return r;
}

PxMask *px_mask_resampled(const PxMask *m, int width, int height) {
    PxMask *r = mask_alloc(width, height, 0);
    const float sx = (float)m->width / (float)r->width, sy = (float)m->height / (float)r->height;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < r->height; ++y) {
        float fy = px_clampf(((float)y + 0.5f) * sy - 0.5f, 0.0f, (float)(m->height - 1));
        int y0 = (int)fy, y1 = px_mini(y0 + 1, m->height - 1);
        float ty = fy - (float)y0;
        for (int x = 0; x < r->width; ++x) {
            float fx = px_clampf(((float)x + 0.5f) * sx - 0.5f, 0.0f, (float)(m->width - 1));
            int x0 = (int)fx, x1 = px_mini(x0 + 1, m->width - 1);
            float tx = fx - (float)x0;
            float top = (float)m->data[(size_t)y0 * m->width + x0] * (1.0f - tx) +
                        (float)m->data[(size_t)y0 * m->width + x1] * tx;
            float bottom = (float)m->data[(size_t)y1 * m->width + x0] * (1.0f - tx) +
                           (float)m->data[(size_t)y1 * m->width + x1] * tx;
            r->data[(size_t)y * r->width + x] = (uint8_t)(top * (1.0f - ty) + bottom * ty + 0.5f);
        }
    }
    return r;
}

PxMask *px_mask_flipped(const PxMask *m, bool horizontal) {
    PxMask *r = mask_alloc(m->width, m->height, 0);
    px_pixels_flip(m->data, m->width, m->height, 1, horizontal, r->data);
    return r;
}

PxMask *px_mask_rotated(const PxMask *m, int quarter_turns_cw) {
    bool swap = (((quarter_turns_cw % 4) + 4) % 4) % 2 == 1;
    PxMask *r = mask_alloc(swap ? m->height : m->width, swap ? m->width : m->height, 0);
    px_pixels_rotate(m->data, m->width, m->height, 1, quarter_turns_cw, r->data);
    return r;
}
