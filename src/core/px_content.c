/*
 * px_content.c — preenchimento e escala sensíveis ao conteúdo (especificacao/24).
 *
 * Preenchimento: pirâmide da imagem e do buraco; no nível mais grosso o buraco
 * começa com a média dos vizinhos conhecidos (de fora para dentro); em cada nível,
 * alternam-se a busca do vizinho mais parecido de cada retalho que toca o buraco
 * (PatchMatch: propagação e busca aleatória em raio decrescente) e o voto, em que
 * cada pixel do buraco vira a média ponderada dos retalhos que o cobrem. O campo
 * de correspondências sobe para o nível seguinte multiplicado por dois.
 *
 * Escala: energia = gradiente da luma (ponderada pelo alfa) e do alfa; costura =
 * caminho de oito vizinhos de menor energia acumulada (programação dinâmica).
 * Diminuir tira costuras uma a uma; aumentar acha as k costuras que seriam
 * tiradas e duplica cada uma (média com o vizinho da direita).
 */
#include "px_content.h"

#include <float.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Preenchimento
 * ------------------------------------------------------------------------- */

#define PR (PX_INPAINT_PATCH / 2)
#define MIN_COARSE (2 * PX_INPAINT_PATCH) /* o buraco no nível mais grosso cabe em ~2 retalhos */

typedef struct Level {
    int w, h;
    float *px;      /* 4·w·h: RGB × alfa e alfa, 0..255 */
    uint8_t *hole;  /* 1 = a preencher */
    uint8_t *allow; /* 1 = pixel conhecido que pode ser origem */
    uint8_t *src;   /* 1 = centro de retalho de origem válido */
    int *targets, target_count;
    int *sources, source_count;
    int *nnf; /* por pixel: centro de origem escolhido (−1 se não é alvo) */
    float *cost;
    float *confidence; /* 1 fora do buraco; 1,3^−d dentro (d = distância até a borda) */
} Level;

static uint32_t next_random(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *state = x ? x : 0x9E3779B9u;
}

static void level_free(Level *l) {
    free(l->px);
    free(l->hole);
    free(l->allow);
    free(l->src);
    free(l->targets);
    free(l->sources);
    free(l->nnf);
    free(l->cost);
    free(l->confidence);
    memset(l, 0, sizeof *l);
}

static void level_confidence(Level *l);

/* Centros de origem (retalho inteiro dentro e conhecido) e alvos (retalho que toca o buraco). */
static void level_index(Level *l) {
    const int w = l->w, h = l->h;
    const size_t n = (size_t)w * (size_t)h;
    l->src = px_calloc(n, 1);
    l->nnf = px_malloc(n * sizeof(int));
    l->cost = px_malloc(n * sizeof(float));
    l->targets = px_malloc(n * sizeof(int));
    l->sources = px_malloc(n * sizeof(int));
    l->target_count = l->source_count = 0;
    /* buraco dilatado por PR (Chebyshev) = alvos; buraco somado na janela = origem inválida */
    int *row_hole = px_malloc(n * sizeof(int)); /* soma horizontal do buraco na janela */
    for (int y = 0; y < h; ++y) {
        int run = 0;
        for (int x = -PR; x < w + PR; ++x) {
            int in = x + PR, out = x - PR - 1;
            if (in < w) run += l->hole[(size_t)y * w + in];
            if (out >= 0) run -= l->hole[(size_t)y * w + out];
            if (x >= 0 && x < w) row_hole[(size_t)y * w + x] = run;
        }
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int dy = -PR; dy <= PR; ++dy) {
                int yy = y + dy;
                if (yy >= 0 && yy < h) sum += row_hole[(size_t)yy * w + x];
            }
            const size_t i = (size_t)y * w + x;
            l->nnf[i] = -1;
            if (sum > 0) l->targets[l->target_count++] = (int)i;
            else if (x >= PR && y >= PR && x < w - PR && y < h - PR && l->allow[i]) {
                l->src[i] = 1;
                l->sources[l->source_count++] = (int)i;
            }
        }
    free(row_hole);
    level_confidence(l);
}

/* Confiança de cada pixel: cai 1,3× por pixel de distância (xadrez) da borda do buraco para dentro. */
static void level_confidence(Level *l) {
    const int w = l->w, h = l->h;
    const size_t n = (size_t)w * (size_t)h;
    int *dist = px_malloc(n * sizeof(int));
    for (size_t i = 0; i < n; ++i) dist[i] = l->hole[i] ? INT32_MAX / 2 : 0;
    for (int pass = 0; pass < 2; ++pass) /* duas varreduras (ida e volta) dão a distância xadrez */
        for (int k = 0; k < (int)n; ++k) {
            const int i = pass ? (int)n - 1 - k : k, x = i % w, y = i / w, step = pass ? 1 : -1;
            if (!l->hole[i]) continue;
            int best = dist[i];
            const int ny = y + step;
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = x + dx;
                if (nx >= 0 && nx < w && ny >= 0 && ny < h) best = px_mini(best, dist[ny * w + nx] + 1);
            }
            const int nx = x + step;
            if (nx >= 0 && nx < w) best = px_mini(best, dist[y * w + nx] + 1);
            dist[i] = best;
        }
    l->confidence = px_malloc(n * sizeof(float));
    for (size_t i = 0; i < n; ++i) l->confidence[i] = l->hole[i] ? powf(1.3f, -(float)px_mini(dist[i], 60)) : 1.0f;
    free(dist);
}

/* Soma dos quadrados das diferenças entre os retalhos em p (alvo, recortado pela imagem) e q (origem). */
static float patch_distance(const Level *l, int p, int q, float limit) {
    const int w = l->w, px = p % w, py = p / w, qx = q % w, qy = q / w;
    float d = 0.0f;
    for (int dy = -PR; dy <= PR; ++dy) {
        const int ty = py + dy;
        if (ty < 0 || ty >= l->h) continue;
        const float *a = l->px + (size_t)ty * w * 4, *b = l->px + (size_t)(qy + dy) * w * 4;
        for (int dx = -PR; dx <= PR; ++dx) {
            const int tx = px + dx;
            if (tx < 0 || tx >= w) continue;
            const float *u = a + (size_t)tx * 4, *v = b + (size_t)(qx + dx) * 4;
            const float e0 = u[0] - v[0], e1 = u[1] - v[1], e2 = u[2] - v[2], e3 = u[3] - v[3];
            d += e0 * e0 + e1 * e1 + e2 * e2 + e3 * e3;
        }
        if (d >= limit) return d;
    }
    return d;
}

static void try_candidate(Level *l, int p, int qx, int qy) {
    if (qx < 0 || qy < 0 || qx >= l->w || qy >= l->h) return;
    const int q = qy * l->w + qx;
    if (!l->src[q] || q == l->nnf[p]) return;
    const float d = patch_distance(l, p, q, l->cost[p]);
    if (d < l->cost[p]) {
        l->cost[p] = d;
        l->nnf[p] = q;
    }
}

static void refresh_costs(Level *l) {
    for (int t = 0; t < l->target_count; ++t) {
        const int p = l->targets[t];
        l->cost[p] = patch_distance(l, p, l->nnf[p], FLT_MAX);
    }
}

/* Propagação (dos vizinhos já visitados) e busca aleatória em raio que cai pela metade. */
static void patchmatch(Level *l, int iterations, uint32_t *rng) {
    const int w = l->w;
    for (int it = 0; it < iterations; ++it) {
        const bool forward = (it & 1) == 0;
        const int step = forward ? 1 : -1;
        for (int k = 0; k < l->target_count; ++k) {
            const int p = l->targets[forward ? k : l->target_count - 1 - k];
            const int px = p % w, py = p / w;
            /* vizinho da esquerda (ou direita) e de cima (ou baixo): a correspondência dele, deslocada */
            const int nx = px - step, ny = py - step;
            if (nx >= 0 && nx < w && l->nnf[py * w + nx] >= 0) {
                const int q = l->nnf[py * w + nx];
                try_candidate(l, p, q % w + step, q / w);
            }
            if (ny >= 0 && ny < l->h && l->nnf[ny * w + px] >= 0) {
                const int q = l->nnf[ny * w + px];
                try_candidate(l, p, q % w, q / w + step);
            }
            const int bx = l->nnf[p] % w, by = l->nnf[p] / w;
            for (int radius = px_maxi(w, l->h); radius >= 1; radius /= 2) {
                const int rx = (int)(next_random(rng) % (uint32_t)(2 * radius + 1)) - radius;
                const int ry = (int)(next_random(rng) % (uint32_t)(2 * radius + 1)) - radius;
                try_candidate(l, p, bx + rx, by + ry);
            }
        }
    }
}

/* Cada pixel do buraco = média dos retalhos que o cobrem, com peso maior para os mais parecidos. */
static void vote(Level *l) {
    const int w = l->w, h = l->h;
    const size_t n = (size_t)w * (size_t)h;
    double mean = 0.0;
    for (int t = 0; t < l->target_count; ++t) mean += l->cost[l->targets[t]];
    mean = l->target_count ? mean / l->target_count : 0.0;
    const float scale = mean > 1e-6 ? (float)(1.0 / (2.0 * mean)) : 0.0f;
    float *acc = px_calloc(n * 4u, sizeof(float));
    float *weight = px_calloc(n, sizeof(float));
    for (int t = 0; t < l->target_count; ++t) {
        const int p = l->targets[t], q = l->nnf[p];
        const int px = p % w, py = p / w, qx = q % w, qy = q / w;
        float trust = 0.0f; /* retalhos perto da borda conhecida pesam mais */
        int cells = 0;
        for (int dy = -PR; dy <= PR; ++dy)
            for (int dx = -PR; dx <= PR; ++dx) {
                const int tx = px + dx, ty = py + dy;
                if (tx < 0 || ty < 0 || tx >= w || ty >= h) continue;
                trust += l->confidence[(size_t)ty * w + tx];
                ++cells;
            }
        const float k = (expf(-l->cost[p] * scale) + 1e-6f) * (cells ? trust / (float)cells : 1.0f);
        for (int dy = -PR; dy <= PR; ++dy) {
            const int ty = py + dy;
            if (ty < 0 || ty >= h) continue;
            for (int dx = -PR; dx <= PR; ++dx) {
                const int tx = px + dx;
                if (tx < 0 || tx >= w) continue;
                const size_t i = (size_t)ty * w + tx;
                if (!l->hole[i]) continue;
                const float *v = l->px + ((size_t)(qy + dy) * w + (size_t)(qx + dx)) * 4;
                for (int c = 0; c < 4; ++c) acc[i * 4 + c] += k * v[c];
                weight[i] += k;
            }
        }
    }
    for (size_t i = 0; i < n; ++i)
        if (l->hole[i] && weight[i] > 0.0f)
            for (int c = 0; c < 4; ++c) l->px[i * 4 + c] = acc[i * 4 + c] / weight[i];
    free(acc);
    free(weight);
}

/* Nível mais grosso: o buraco se fecha de fora para dentro com a média dos vizinhos já conhecidos. */
static void onion_fill(Level *l) {
    const int w = l->w, h = l->h;
    const size_t n = (size_t)w * (size_t)h;
    uint8_t *known = px_malloc(n);
    for (size_t i = 0; i < n; ++i) known[i] = !l->hole[i];
    uint8_t *next = px_malloc(n);
    for (bool pending = true; pending;) {
        pending = false;
        bool progress = false;
        memcpy(next, known, n);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                if (known[i]) continue;
                float sum[4] = {0, 0, 0, 0};
                int count = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h || !known[(size_t)yy * w + xx]) continue;
                        const float *v = l->px + ((size_t)yy * w + xx) * 4;
                        for (int c = 0; c < 4; ++c) sum[c] += v[c];
                        ++count;
                    }
                if (!count) {
                    pending = true;
                    continue;
                }
                for (int c = 0; c < 4; ++c) l->px[i * 4 + c] = sum[c] / (float)count;
                next[i] = 1;
                progress = true;
            }
        memcpy(known, next, n);
        if (!progress) break; /* buraco sem nenhuma borda conhecida: fica como está */
    }
    free(known);
    free(next);
}

/* Metade do tamanho: média dos filhos conhecidos; buraco se algum filho é buraco. */
static void downsample(const Level *f, Level *c) {
    c->w = (f->w + 1) / 2;
    c->h = (f->h + 1) / 2;
    const size_t n = (size_t)c->w * (size_t)c->h;
    c->px = px_calloc(n * 4u, sizeof(float));
    c->hole = px_calloc(n, 1);
    c->allow = px_calloc(n, 1);
    for (int y = 0; y < c->h; ++y)
        for (int x = 0; x < c->w; ++x) {
            const size_t i = (size_t)y * c->w + x;
            float sum[4] = {0, 0, 0, 0};
            int known = 0, children = 0, allowed = 0;
            bool hole = false;
            for (int dy = 0; dy < 2; ++dy)
                for (int dx = 0; dx < 2; ++dx) {
                    const int fx = 2 * x + dx, fy = 2 * y + dy;
                    if (fx >= f->w || fy >= f->h) continue;
                    const size_t j = (size_t)fy * f->w + fx;
                    ++children;
                    if (f->hole[j]) {
                        hole = true;
                        continue;
                    }
                    allowed += f->allow[j];
                    for (int k = 0; k < 4; ++k) sum[k] += f->px[j * 4 + k];
                    ++known;
                }
            c->hole[i] = hole;
            c->allow[i] = !hole && allowed == children;
            if (known)
                for (int k = 0; k < 4; ++k) c->px[i * 4 + k] = sum[k] / (float)known;
        }
}

static void random_init(Level *l, uint32_t *rng) {
    for (int t = 0; t < l->target_count; ++t)
        l->nnf[l->targets[t]] = l->sources[next_random(rng) % (uint32_t)l->source_count];
}

/* Correspondências do nível grosso, dobradas; onde não servem, sorteio. */
static void upsample_nnf(const Level *c, Level *f, uint32_t *rng) {
    for (int t = 0; t < f->target_count; ++t) {
        const int p = f->targets[t], x = p % f->w, y = p / f->w;
        const int cx = px_mini(x / 2, c->w - 1), cy = px_mini(y / 2, c->h - 1);
        const int cq = c->nnf[cy * c->w + cx];
        int q = -1;
        if (cq >= 0) {
            const int qx = 2 * (cq % c->w) + (x - 2 * cx), qy = 2 * (cq / c->w) + (y - 2 * cy);
            if (qx >= 0 && qy >= 0 && qx < f->w && qy < f->h && f->src[qy * f->w + qx]) q = qy * f->w + qx;
        }
        f->nnf[p] = q >= 0 ? q : f->sources[next_random(rng) % (uint32_t)f->source_count];
    }
}

bool px_inpaint(PxRaster *img, const uint8_t *hole, const uint8_t *source, uint32_t seed) {
    if (!img || !hole || img->width < PX_INPAINT_PATCH || img->height < PX_INPAINT_PATCH) return false;
    enum { MAX_LEVELS = 16 };
    Level levels[MAX_LEVELS];
    memset(levels, 0, sizeof levels);
    Level *l0 = &levels[0];
    l0->w = img->width;
    l0->h = img->height;
    const size_t n = (size_t)l0->w * (size_t)l0->h;
    l0->px = px_malloc(n * 4u * sizeof(float));
    l0->hole = px_malloc(n);
    l0->allow = px_malloc(n);
    int x0 = l0->w, y0 = l0->h, x1 = -1, y1 = -1;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t *p = img->data + i * 4u;
        const float a = p[3] / 255.0f;
        l0->px[i * 4 + 0] = p[0] * a;
        l0->px[i * 4 + 1] = p[1] * a;
        l0->px[i * 4 + 2] = p[2] * a;
        l0->px[i * 4 + 3] = p[3];
        l0->hole[i] = hole[i] != 0;
        l0->allow[i] = !l0->hole[i] && (!source || source[i]);
        if (l0->hole[i]) {
            const int x = (int)(i % (size_t)l0->w), y = (int)(i / (size_t)l0->w);
            x0 = px_mini(x0, x), x1 = px_maxi(x1, x), y0 = px_mini(y0, y), y1 = px_maxi(y1, y);
        }
    }
    level_index(l0);
    bool ok = x1 >= 0 && l0->source_count > 0;
    int count = 1;
    /* pirâmide até o buraco caber em ~2 retalhos, sem perder retalhos de origem */
    int span = px_maxi(x1 - x0 + 1, y1 - y0 + 1);
    while (ok && count < MAX_LEVELS && span > MIN_COARSE) {
        Level *f = &levels[count - 1], *c = &levels[count];
        if ((f->w + 1) / 2 < 3 * PX_INPAINT_PATCH || (f->h + 1) / 2 < 3 * PX_INPAINT_PATCH) break;
        downsample(f, c);
        level_index(c);
        if (c->source_count == 0) {
            level_free(c);
            break;
        }
        span = (span + 1) / 2;
        ++count;
    }
    if (ok) {
        uint32_t rng = seed * 2654435761u + 0x6D2B79F5u;
        for (int k = count - 1; k >= 0; --k) {
            Level *l = &levels[k];
            if (k == count - 1) {
                onion_fill(l);
                random_init(l, &rng);
            } else {
                const Level *c = &levels[k + 1];
                for (int y = 0; y < l->h; ++y) /* começo: o resultado grosso, ampliado */
                    for (int x = 0; x < l->w; ++x) {
                        const size_t i = (size_t)y * l->w + x;
                        if (!l->hole[i]) continue;
                        const float *v = c->px + ((size_t)px_mini(y / 2, c->h - 1) * c->w + px_mini(x / 2, c->w - 1)) * 4;
                        memcpy(l->px + i * 4, v, 4 * sizeof(float));
                    }
                upsample_nnf(c, l, &rng);
            }
            refresh_costs(l);
            const int rounds = k == count - 1 ? 10 : k == 0 ? 3 : 5;
            for (int r = 0; r < rounds; ++r) {
                patchmatch(l, k == count - 1 ? 4 : 3, &rng);
                vote(l);
                refresh_costs(l);
            }
        }
        for (size_t i = 0; i < n; ++i) {
            if (!l0->hole[i]) continue;
            uint8_t *p = img->data + i * 4u;
            const float *v = l0->px + i * 4;
            const float a = px_clampf(v[3], 0.0f, 255.0f);
            p[3] = (uint8_t)lrintf(a);
            for (int c = 0; c < 3; ++c) p[c] = a > 0.5f ? (uint8_t)lrintf(px_clampf(v[c] * 255.0f / a, 0.0f, 255.0f)) : 0;
        }
    }
    for (int k = 0; k < MAX_LEVELS; ++k) level_free(&levels[k]);
    return ok;
}

/* ---------------------------------------------------------------------------
 * Escala
 * ------------------------------------------------------------------------- */

typedef struct Carve {
    int stride, w, h;  /* stride = largura original; w = largura atual */
    uint32_t *px;      /* RGBA empacotado */
    float *bias;       /* proteção, já como energia extra */
    int *origin;       /* coluna original de cada pixel (para aumentar) */
} Carve;

static float luma_at(const Carve *c, int x, int y) {
    const uint8_t *p = (const uint8_t *)&c->px[(size_t)y * c->stride + px_clampi(x, 0, c->w - 1)];
    return (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) * (p[3] / 255.0f) + 0.5f * p[3];
}

/* Costura vertical de menor energia (uma coluna por linha) em `seam`. */
static void find_seam(const Carve *c, float *energy, int *from, int *seam) {
    const int w = c->w, h = c->h, s = c->stride;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int yu = y > 0 ? y - 1 : y, yd = y < h - 1 ? y + 1 : y;
            const float gx = luma_at(c, x + 1, y) - luma_at(c, x - 1, y);
            const float gy = luma_at(c, x, yd) - luma_at(c, x, yu);
            energy[(size_t)y * s + x] = fabsf(gx) + fabsf(gy) + c->bias[(size_t)y * s + x];
        }
    for (int y = 1; y < h; ++y) {
        const float *up = energy + (size_t)(y - 1) * s;
        float *row = energy + (size_t)y * s;
        int *back = from + (size_t)y * s;
        for (int x = 0; x < w; ++x) {
            int best = x;
            if (x > 0 && up[x - 1] < up[best]) best = x - 1;
            if (x < w - 1 && up[x + 1] < up[best]) best = x + 1;
            row[x] += up[best];
            back[x] = best;
        }
    }
    const float *last = energy + (size_t)(h - 1) * s;
    int x = 0;
    for (int i = 1; i < w; ++i)
        if (last[i] < last[x]) x = i;
    for (int y = h - 1; y >= 0; --y) {
        seam[y] = x;
        if (y > 0) x = from[(size_t)y * s + x];
    }
}

static void remove_seam(Carve *c, const int *seam) {
    for (int y = 0; y < c->h; ++y) {
        const size_t row = (size_t)y * c->stride;
        const int x = seam[y], tail = c->w - x - 1;
        memmove(c->px + row + x, c->px + row + x + 1, (size_t)tail * sizeof(uint32_t));
        memmove(c->bias + row + x, c->bias + row + x + 1, (size_t)tail * sizeof(float));
        memmove(c->origin + row + x, c->origin + row + x + 1, (size_t)tail * sizeof(int));
    }
    --c->w;
}

static uint32_t average(uint32_t a, uint32_t b) {
    const uint8_t *p = (const uint8_t *)&a, *q = (const uint8_t *)&b;
    uint32_t out;
    uint8_t *o = (uint8_t *)&out;
    const float pa = p[3], qa = q[3], alpha = (pa + qa) * 0.5f;
    for (int k = 0; k < 3; ++k) /* média com alfa não premultiplicado: pondera a cor pelo alfa */
        o[k] = alpha > 0.0f ? (uint8_t)lrintf((p[k] * pa + q[k] * qa) / (pa + qa)) : 0;
    o[3] = (uint8_t)lrintf(alpha);
    return out;
}

static int compare_int(const void *a, const void *b) { return (*(const int *)a > *(const int *)b) - (*(const int *)a < *(const int *)b); }

/*
 * Muda só a largura; `bias` (largura × altura) já em energia. Em *bias_out, a
 * proteção que acompanhou os pixels (largura nova × altura), para a outra passada.
 */
static PxRaster *carve_width(const PxRaster *src, int width, const float *bias, float **bias_out) {
    const int w = src->width, h = src->height;
    if (width == w) {
        *bias_out = px_malloc((size_t)w * h * sizeof(float));
        memcpy(*bias_out, bias, (size_t)w * h * sizeof(float));
        return px_raster_clone(src);
    }
    Carve c = {w, w, h, px_malloc((size_t)w * h * sizeof(uint32_t)), px_malloc((size_t)w * h * sizeof(float)),
               px_malloc((size_t)w * h * sizeof(int))};
    memcpy(c.px, src->data, (size_t)w * h * 4u);
    memcpy(c.bias, bias, (size_t)w * h * sizeof(float));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) c.origin[(size_t)y * w + x] = x;
    float *energy = px_malloc((size_t)w * h * sizeof(float));
    int *from = px_malloc((size_t)w * h * sizeof(int));
    int *seam = px_malloc((size_t)h * sizeof(int));
    const bool grow = width > w;
    const int k = grow ? width - w : w - width;
    int *removed = grow ? px_malloc((size_t)k * h * sizeof(int)) : NULL; /* por linha: colunas originais */
    for (int i = 0; i < k && c.w > 0; ++i) {
        if (c.w == 1) {
            for (int y = 0; y < h; ++y) seam[y] = 0;
        } else {
            find_seam(&c, energy, from, seam);
        }
        if (grow)
            for (int y = 0; y < h; ++y) removed[(size_t)y * k + i] = c.origin[(size_t)y * w + seam[y]];
        remove_seam(&c, seam);
    }
    PxRaster *out = px_raster_new(width, h);
    float *kept = px_malloc((size_t)width * h * sizeof(float));
    if (!grow) {
        for (int y = 0; y < h; ++y) {
            memcpy(px_raster_at(out, 0, y), c.px + (size_t)y * w, (size_t)width * 4u);
            memcpy(kept + (size_t)y * width, c.bias + (size_t)y * w, (size_t)width * sizeof(float));
        }
    } else {
        const uint32_t *original = (const uint32_t *)src->data;
        for (int y = 0; y < h; ++y) {
            int *list = removed + (size_t)y * k;
            qsort(list, (size_t)k, sizeof(int), compare_int);
            uint32_t *dst = (uint32_t *)px_raster_at(out, 0, y);
            const uint32_t *row = original + (size_t)y * w;
            const float *protect = bias + (size_t)y * w;
            float *kept_row = kept + (size_t)y * width;
            int next = 0, o = 0;
            for (int x = 0; x < w; ++x) {
                kept_row[o] = protect[x];
                dst[o++] = row[x];
                if (next < k && list[next] == x) { /* costura escolhida: entra um pixel a mais ao lado */
                    kept_row[o] = protect[x];
                    dst[o++] = average(row[x], row[x + 1 < w ? x + 1 : x]);
                    ++next;
                }
            }
        }
    }
    free(removed);
    free(seam);
    free(from);
    free(energy);
    free(c.px);
    free(c.bias);
    free(c.origin);
    *bias_out = kept;
    return out;
}

static PxRaster *transposed(const PxRaster *src) {
    PxRaster *out = px_raster_new(src->height, src->width);
    for (int y = 0; y < src->height; ++y)
        for (int x = 0; x < src->width; ++x) memcpy(px_raster_at(out, y, x), px_raster_at(src, x, y), 4);
    return out;
}

static float *transposed_plane(const float *src, int w, int h) {
    float *out = px_malloc((size_t)w * h * sizeof(float));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) out[(size_t)x * h + y] = src[(size_t)y * w + x];
    return out;
}

PxRaster *px_seam_carve(const PxRaster *src, int width, int height, const uint8_t *protect) {
    if (!src || width < 1 || height < 1 || (float)width > PX_SEAM_MAX_FACTOR * (float)src->width ||
        (float)height > PX_SEAM_MAX_FACTOR * (float)src->height)
        return NULL;
    const int w = src->width, h = src->height;
    /* um pixel protegido custa mais que uma costura inteira de gradiente máximo
     * (~ 2·(255 + 128) por pixel, até ~13 000 linhas) */
    float *bias = px_malloc((size_t)w * h * sizeof(float));
    for (size_t i = 0; i < (size_t)w * h; ++i) bias[i] = protect ? protect[i] * (1e7f / 255.0f) : 0.0f;
    float *bias2 = NULL;
    PxRaster *wide = carve_width(src, width, bias, &bias2);
    free(bias);
    if (height == h) {
        free(bias2);
        return wide;
    }
    PxRaster *t = transposed(wide);
    px_raster_release(wide);
    float *tb = transposed_plane(bias2, width, h);
    free(bias2);
    float *unused = NULL;
    PxRaster *tall = carve_width(t, height, tb, &unused);
    free(tb);
    free(unused);
    px_raster_release(t);
    PxRaster *out = transposed(tall);
    px_raster_release(tall);
    return out;
}
