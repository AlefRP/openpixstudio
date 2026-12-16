/*
 * px_mask_ops.c — operações sobre a forma de uma máscara: linha grossa, difusão,
 * expandir/contrair e borda (especificacao/04-selecao.md).
 */
#include "px_blur.h"
#include "px_mask.h"

#include <math.h>
#include <stdlib.h>

void px_mask_fill_line(PxMask *m, float x0, float y0, float x1, float y1, float width) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-4f || width <= 0.0f) return;
    /* vetor perpendicular à linha, com metade da largura */
    float nx = -dy / len * width * 0.5f, ny = dx / len * width * 0.5f;
    float quad[8] = {x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny};
    px_mask_fill_polygon(m, quad, 4);
}

void px_mask_feather(PxMask *m, float radius) {
    if (!isfinite(radius) || radius < 0.1f) return;
    px_mask_invalidate(m);
    size_t n = (size_t)m->width * (size_t)m->height;
    float *buf = px_malloc(n * sizeof(float));
    for (size_t i = 0; i < n; ++i) buf[i] = (float)m->data[i];
    px_blur_gaussian(buf, m->width, m->height, 1, radius);
    for (size_t i = 0; i < n; ++i) m->data[i] = (uint8_t)(px_clampf(buf[i], 0.0f, 255.0f) + 0.5f);
    free(buf);
}

/* ---------------------------------------------------------------------------
 * Transformada de distância euclidiana (Felzenszwalb e Huttenlocher, 2012).
 *
 * Para cada pixel, a distância ao pixel "marcado" mais próximo. O truque é que
 * o problema 2D se separa: resolve-se uma dimensão por coluna e depois por
 * linha, e cada passada 1D é o cálculo do contorno inferior de parábolas —
 * tudo em tempo linear, sem depender do tamanho da distância.
 * ------------------------------------------------------------------------- */

#define DIST_FAR 1.0e20f

/*
 * Ponto em que a parábola com vértice em q cruza a parábola com vértice em p.
 * Em double: q² passa de 2²⁴ em imagens grandes e um float já não guardaria o
 * valor exato, deslocando o cruzamento em alguns pixels.
 */
static inline double crossing(const float *f, int q, int p) {
    double fq = (double)f[q] + (double)q * (double)q;
    double fp = (double)f[p] + (double)p * (double)p;
    return (fq - fp) / (2.0 * (double)(q - p));
}

/*
 * d[q] = menor valor de (q - p)² + f[p] entre todos os p.
 * vertex[] guarda as parábolas que formam o contorno inferior e bound[] onde
 * cada uma começa a valer. bound[0] é "menos infinito": como os cruzamentos
 * ficam sempre acima de -DIST_FAR / 2, a primeira parábola nunca é removida.
 */
static void distance_1d(const float *f, int n, float *d, int *vertex, double *bound) {
    int k = 0;
    vertex[0] = 0;
    bound[0] = -(double)DIST_FAR;
    bound[1] = (double)DIST_FAR;
    for (int q = 1; q < n; ++q) {
        double s = crossing(f, q, vertex[k]);
        while (s <= bound[k]) { /* a parábola de q encobre a última: descarta-a */
            --k;
            s = crossing(f, q, vertex[k]);
        }
        ++k;
        vertex[k] = q;
        bound[k] = s;
        bound[k + 1] = (double)DIST_FAR;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (bound[k + 1] < (double)q) ++k;
        int p = vertex[k];
        d[q] = (float)(q - p) * (float)(q - p) + f[p];
    }
}

/* Quadrado da distância de cada pixel ao pixel "dentro" (ou "fora") mais próximo. */
static float *distance_squared(const PxMask *m, bool to_inside) {
    const int w = m->width, h = m->height;
    float *grid = px_malloc((size_t)w * (size_t)h * sizeof(float));
#pragma omp parallel
    {
        int longest = px_maxi(w, h);
        float *f = px_malloc((size_t)longest * sizeof(float));
        float *d = px_malloc((size_t)longest * sizeof(float));
        int *vertex = px_malloc((size_t)longest * sizeof(int));
        double *bound = px_malloc((size_t)(longest + 1) * sizeof(double));
#pragma omp for schedule(static)
        for (int x = 0; x < w; ++x) { /* colunas */
            for (int y = 0; y < h; ++y) {
                bool inside = m->data[(size_t)y * w + x] >= 128;
                f[y] = inside == to_inside ? 0.0f : DIST_FAR;
            }
            distance_1d(f, h, d, vertex, bound);
            for (int y = 0; y < h; ++y) grid[(size_t)y * w + x] = d[y];
        }
#pragma omp for schedule(static)
        for (int y = 0; y < h; ++y) { /* linhas */
            float *row = grid + (size_t)y * w;
            distance_1d(row, w, d, vertex, bound);
            for (int x = 0; x < w; ++x) row[x] = d[x];
        }
        free(f);
        free(d);
        free(vertex);
        free(bound);
    }
    return grid;
}

void px_mask_grow(PxMask *m, float pixels) {
    if (!isfinite(pixels) || fabsf(pixels) < 0.01f) return;
    px_mask_invalidate(m);
    const float r = fabsf(pixels);
    const bool expand = pixels > 0.0f;
    float *dist2 = distance_squared(m, expand);
    size_t n = (size_t)m->width * (size_t)m->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        float d = sqrtf(dist2[i]); /* distância entre centros de pixels */
        if (expand) {
            /* a borda fica a meio pixel do último pixel de dentro */
            m->data[i] = px_byte(r - d + 1.0f);
        } else {
            m->data[i] = m->data[i] >= 128 ? px_byte(d - r) : 0;
        }
    }
    free(dist2);
}

PxMask *px_mask_border(const PxMask *m, float width) {
    float half = px_maxf(width, 1.0f) * 0.5f;
    PxMask *outer = px_mask_clone(m);
    PxMask *inner = px_mask_clone(m);
    px_mask_grow(outer, half);
    px_mask_grow(inner, -half);
    size_t n = (size_t)m->width * (size_t)m->height;
    for (size_t i = 0; i < n; ++i) {
        uint8_t keep = (uint8_t)(255 - inner->data[i]);
        outer->data[i] = outer->data[i] < keep ? outer->data[i] : keep;
    }
    px_mask_invalidate(outer); /* escreveu direto em data depois do grow */
    px_mask_release(inner);
    return outer;
}

void px_mask_smooth(PxMask *m, float radius) {
    if (!isfinite(radius) || radius < 0.5f) return;
    px_mask_invalidate(m);
    const int r = px_maxi(1, (int)lroundf(radius));
    size_t n = (size_t)m->width * (size_t)m->height;
    float *buf = px_malloc(n * sizeof(float));
    for (size_t i = 0; i < n; ++i) buf[i] = m->data[i] >= 128 ? 1.0f : 0.0f;
    px_blur_box(buf, m->width, m->height, 1, r);
    /* A média cruza 0,5 onde a maioria muda. O ganho devolve a transição de um
     * pixel que uma aresta reta tinha antes da média. */
    const float gain = (float)(2 * r + 1);
    for (size_t i = 0; i < n; ++i) m->data[i] = px_byte((buf[i] - 0.5f) * gain + 0.5f);
    free(buf);
}

/* Cópia com uma moldura de um pixel "fora" em volta: a distância passa a enxergar a borda do documento. */
static PxMask *padded_copy(const PxMask *m) {
    PxMask *p = px_mask_new(m->width + 2, m->height + 2);
    for (int y = 0; y < m->height; ++y) {
        const uint8_t *src = m->data + (size_t)y * (size_t)m->width;
        uint8_t *dst = p->data + (size_t)(y + 1) * (size_t)p->width + 1u;
        for (int x = 0; x < m->width; ++x) dst[x] = src[x];
    }
    return p;
}

PxMask *px_mask_stroke(const PxMask *m, float width, PxStrokePosition position) {
    width = px_maxf(isfinite(width) ? width : 1.0f, 1.0f);
    const int w = m->width, h = m->height;
    PxMask *out = px_mask_new(w, h);
    if (position == PX_STROKE_OUTSIDE) { /* o que a expansão acrescenta */
        PxMask *grown = px_mask_clone(m);
        px_mask_grow(grown, width);
        size_t n = (size_t)w * (size_t)h;
        for (size_t i = 0; i < n; ++i) out->data[i] = (uint8_t)px_mini(grown->data[i], 255 - m->data[i]);
        px_mask_release(grown);
        return out;
    }
    /* Por dentro e centrado dependem da contração, que precisa da moldura. */
    PxMask *padded = padded_copy(m);
    PxMask *band;
    if (position == PX_STROKE_CENTER) {
        band = px_mask_border(padded, width);
    } else { /* o que a contração tira */
        band = px_mask_clone(padded);
        px_mask_grow(band, -width);
        size_t n = (size_t)band->width * (size_t)band->height;
        for (size_t i = 0; i < n; ++i) band->data[i] = (uint8_t)px_mini(padded->data[i], 255 - band->data[i]);
    }
    for (int y = 0; y < h; ++y) {
        const uint8_t *src = band->data + (size_t)(y + 1) * (size_t)band->width + 1u;
        uint8_t *dst = out->data + (size_t)y * (size_t)w;
        for (int x = 0; x < w; ++x) dst[x] = src[x];
    }
    px_mask_release(band);
    px_mask_release(padded);
    return out;
}
