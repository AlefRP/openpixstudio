#include "px_livewire.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Lado máximo da área de busca: o laço põe âncoras antes de chegar a isto. */
#define LIVEWIRE_MAX_SIDE 1024
/* Custo de um passo num pixel sem borda e o mínimo, numa borda forte. */
#define COST_FLAT 1.0f
#define COST_EDGE 0.04f

static float luma_at(const PxRaster *src, int x, int y) {
    x = px_clampi(x, 0, src->width - 1);
    y = px_clampi(y, 0, src->height - 1);
    const uint8_t *p = px_raster_at(src, x, y);
    return (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) * px_unit(p[3]);
}

/* Magnitude do gradiente de Sobel sobre a luma. */
static float sobel(const PxRaster *src, int x, int y) {
    float gx = (luma_at(src, x + 1, y - 1) + 2.0f * luma_at(src, x + 1, y) + luma_at(src, x + 1, y + 1)) -
               (luma_at(src, x - 1, y - 1) + 2.0f * luma_at(src, x - 1, y) + luma_at(src, x - 1, y + 1));
    float gy = (luma_at(src, x - 1, y + 1) + 2.0f * luma_at(src, x, y + 1) + luma_at(src, x + 1, y + 1)) -
               (luma_at(src, x - 1, y - 1) + 2.0f * luma_at(src, x, y - 1) + luma_at(src, x + 1, y - 1));
    return sqrtf(gx * gx + gy * gy);
}

bool px_livewire_init(PxLiveWire *w, const PxRaster *src) {
    memset(w, 0, sizeof *w);
    if (!src || src->width < 1 || src->height < 1) return false;
    w->width = src->width;
    w->height = src->height;
    w->edge = px_malloc((size_t)w->width * (size_t)w->height);
    /* duas passadas: a primeira acha a borda mais forte, a segunda grava em 8 bits */
    float strongest = 0.0f;
#pragma omp parallel for schedule(static) reduction(max : strongest)
    for (int y = 0; y < w->height; ++y)
        for (int x = 0; x < w->width; ++x) strongest = px_maxf(strongest, sobel(src, x, y));
    const float scale = strongest > 0.0f ? 255.0f / strongest : 0.0f;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < w->height; ++y)
        for (int x = 0; x < w->width; ++x)
            w->edge[(size_t)y * (size_t)w->width + (size_t)x] = (uint8_t)px_clampi((int)lroundf(sobel(src, x, y) * scale), 0, 255);
    return true;
}

static float edge_at(const PxLiveWire *w, int x, int y) {
    return (float)w->edge[(size_t)y * (size_t)w->width + (size_t)x] * (1.0f / 255.0f);
}

void px_livewire_free(PxLiveWire *w) {
    free(w->edge);
    memset(w, 0, sizeof *w);
}

void px_livewire_snap(const PxLiveWire *w, float x, float y, int radius, float contrast, int *out_x, int *out_y) {
    int cx = px_clampi((int)floorf(isfinite(x) ? x : 0.0f), 0, w->width - 1);
    int cy = px_clampi((int)floorf(isfinite(y) ? y : 0.0f), 0, w->height - 1);
    *out_x = cx;
    *out_y = cy;
    if (!w->edge) return;
    radius = px_clampi(radius, 0, 256);
    float best = px_clamp01(contrast);
    float best_dist = INFINITY;
    for (int j = -radius; j <= radius; ++j) {
        for (int i = -radius; i <= radius; ++i) {
            int px = cx + i, py = cy + j;
            if (px < 0 || py < 0 || px >= w->width || py >= w->height || i * i + j * j > radius * radius) continue;
            float e = edge_at(w, px, py);
            float dist = (float)(i * i + j * j);
            /* a borda mais forte; empate, a mais perto do ponteiro */
            if (e > best || (e == best && e > contrast && dist < best_dist)) {
                best = e;
                best_dist = dist;
                *out_x = px;
                *out_y = py;
            }
        }
    }
}

/* Fila de prioridade (heap binário) de índices na área de busca. */
typedef struct Heap {
    int *items;
    int count, cap;
} Heap;

static void heap_push(Heap *h, const float *dist, int item) {
    if (h->count == h->cap) {
        h->cap *= 2;
        h->items = px_realloc(h->items, (size_t)h->cap * sizeof(int));
    }
    int i = h->count++;
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (dist[h->items[parent]] <= dist[item]) break;
        h->items[i] = h->items[parent];
        i = parent;
    }
    h->items[i] = item;
}

static int heap_pop(Heap *h, const float *dist) {
    int top = h->items[0], last = h->items[--h->count], i = 0;
    for (;;) {
        int child = 2 * i + 1;
        if (child >= h->count) break;
        if (child + 1 < h->count && dist[h->items[child + 1]] < dist[h->items[child]]) ++child;
        if (dist[last] <= dist[h->items[child]]) break;
        h->items[i] = h->items[child];
        i = child;
    }
    if (h->count) h->items[i] = last;
    return top;
}

int px_livewire_path(const PxLiveWire *w, int x0, int y0, int x1, int y1, int margin, float contrast,
                     float **points) {
    *points = NULL;
    if (!w->edge) return 0;
    x0 = px_clampi(x0, 0, w->width - 1), y0 = px_clampi(y0, 0, w->height - 1);
    x1 = px_clampi(x1, 0, w->width - 1), y1 = px_clampi(y1, 0, w->height - 1);
    margin = px_clampi(margin, 1, 256);
    PxRect area = px_rect(px_mini(x0, x1) - margin, px_mini(y0, y1) - margin, abs(x1 - x0) + 2 * margin + 1,
                          abs(y1 - y0) + 2 * margin + 1);
    area = px_rect_intersect(area, px_rect(0, 0, w->width, w->height));
    if (area.w > LIVEWIRE_MAX_SIDE || area.h > LIVEWIRE_MAX_SIDE) return 0;
    contrast = px_clamp01(isfinite(contrast) ? contrast : 0.1f);

    const size_t n = (size_t)area.w * (size_t)area.h;
    float *dist = px_malloc(n * sizeof(float));
    int *from = px_malloc(n * sizeof(int));
    uint8_t *done = px_calloc(n, 1);
    Heap heap = {px_malloc(n * sizeof(int)), 0, (int)n};
    for (size_t i = 0; i < n; ++i) dist[i] = INFINITY, from[i] = -1;
    const int start = (y0 - area.y) * area.w + (x0 - area.x), goal = (y1 - area.y) * area.w + (x1 - area.x);
    dist[start] = 0.0f;
    heap_push(&heap, dist, start);
    static const int dx[8] = {1, -1, 0, 0, 1, 1, -1, -1}, dy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (heap.count) {
        int i = heap_pop(&heap, dist);
        if (done[i]) continue;
        done[i] = 1;
        if (i == goal) break;
        int x = i % area.w, y = i / area.w;
        for (int k = 0; k < 8; ++k) {
            int nx = x + dx[k], ny = y + dy[k];
            if (nx < 0 || ny < 0 || nx >= area.w || ny >= area.h) continue;
            int j = ny * area.w + nx;
            if (done[j]) continue;
            float e = edge_at(w, nx + area.x, ny + area.y);
            float cost = e >= contrast ? COST_FLAT - (COST_FLAT - COST_EDGE) * e : COST_FLAT;
            float next = dist[i] + cost * (k < 4 ? 1.0f : 1.41421356f);
            if (next < dist[j]) {
                dist[j] = next;
                from[j] = i;
                heap_push(&heap, dist, j);
            }
        }
    }
    int count = 0;
    if (done[goal]) {
        for (int i = goal; i >= 0; i = from[i]) ++count;
        float *out = px_malloc((size_t)count * 2 * sizeof(float));
        int k = count;
        for (int i = goal; i >= 0; i = from[i]) {
            --k;
            out[k * 2] = (float)(i % area.w + area.x) + 0.5f;
            out[k * 2 + 1] = (float)(i / area.w + area.y) + 0.5f;
        }
        *points = out;
    }
    free(dist);
    free(from);
    free(done);
    free(heap.items);
    return count;
}
