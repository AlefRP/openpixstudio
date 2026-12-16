#include "px_composite.h"
#include "px_effect.h"
#include "px_gpu.h"
#include "px_style.h"

#include <stdlib.h>
#include <string.h>

/* Semente fixa do modo Dissolver: o padrão não muda entre um quadro e outro. */
#define DISSOLVE_SEED 0x5eedu
/* Lado do bloco da composição com estrutura (grupos, ajustes, estilos): limita a
 * memória temporária sem mudar o resultado, graças ao halo de px_composite_halo. */
#define COMPOSITE_TILE 512

/*
 * Lê o pixel (lx, ly) da camada e devolve o "src" pronto para px_blend_over.
 * (x, y) é o mesmo ponto em coordenadas do documento (o Dissolver depende dele).
 */
static inline bool layer_source(const PxLayer *l, int lx, int ly, int x, int y, float src[4], PxBlendMode *mode) {
    const uint8_t *p = px_raster_at(l->pixels, lx, ly);
    if (p[3] == 0) return false;
    src[0] = px_unit(p[0]);
    src[1] = px_unit(p[1]);
    src[2] = px_unit(p[2]);
    src[3] = px_unit(p[3]) * l->opacity * px_layer_mask_weight(l, lx, ly);
    *mode = l->blend;
    if (*mode == PX_BLEND_DISSOLVE) {
        src[3] = px_noise01(x, y, DISSOLVE_SEED) < src[3] ? 1.0f : 0.0f;
        *mode = PX_BLEND_NORMAL;
    }
    return src[3] > 0.0f;
}

static PxRaster *composite_children(const PxDocument *d, uint32_t parent, int depth, PxRect area);

/* Ajuste aplicado sobre `target` (o que já foi composto abaixo dele); o alfa não muda. */
static void apply_adjustment(const PxDocument *d, const PxLayer *l, PxRaster *target, PxRect area) {
    PxRaster *effect = px_raster_new(area.w, area.h);
    px_effect_run(l->adjustment, target, effect);
#pragma omp parallel for schedule(static)
    for (int row = 0; row < area.h; ++row)
        for (int col = 0; col < area.w; ++col) {
            int x = area.x + col, y = area.y + row;
            float weight = l->opacity;
            if (l->mask && l->mask_enabled) weight *= px_unit(px_mask_get(l->mask, x - l->x, y - l->y));
            uint8_t *a = px_raster_at(target, col, row);
            const uint8_t *b = px_raster_at(effect, col, row);
            float original[3] = {px_unit(a[0]), px_unit(a[1]), px_unit(a[2])};
            float adjusted[3] = {px_unit(b[0]), px_unit(b[1]), px_unit(b[2])}, blended[3];
            px_blend_rgb(l->blend, original, adjusted, blended);
            for (int c = 0; c < 3; c++) a[c] = px_byte(original[c] + (blended[c] - original[c]) * weight);
        }
    px_raster_release(effect);
}

/* Um grupo composto à parte vira uma camada de pixels do tamanho da tela, com o modo e a opacidade do grupo. */
static PxLayer flattened_group(const PxLayer *group, PxRaster *pixels, PxRect area) {
    PxLayer flattened = *group;
    flattened.pixels = pixels;
    flattened.x = area.x;
    flattened.y = area.y;
    flattened.kind = PX_LAYER_RASTER;
    flattened.mask = NULL;
    return flattened;
}

/* Uma camada sobre acc: grupo isolado, ajuste sobre o que está abaixo ou pixels comuns. */
static void render_layer(const PxDocument *d, const PxLayer *l, int depth, PxRaster *acc, PxRect area, bool atop) {
    if (l->kind == PX_LAYER_GROUP) {
        PxRaster *child = composite_children(d, l->id, depth + 1, area);
        PxLayer flattened = flattened_group(l, child, area);
        if (px_style_active(l->style)) px_style_composite(&flattened, px_doc_rect(d), acc, area, atop);
        else if (atop) px_composite_layer_atop(acc, area.x, area.y, &flattened);
        else px_composite_layer_onto(acc, area.x, area.y, &flattened);
        px_raster_release(child);
    } else if (l->kind == PX_LAYER_ADJUSTMENT) {
        if (l->adjustment) apply_adjustment(d, l, acc, area);
    } else if (px_style_active(l->style)) {
        px_style_composite(l, px_style_bounds(l), acc, area, atop);
    } else if (atop) {
        px_composite_layer_atop(acc, area.x, area.y, l);
    } else {
        px_composite_layer_onto(acc, area.x, area.y, l);
    }
}

/*
 * Grupo de recorte: a base é composta à parte (opacidade 1, modo Normal), as
 * recortadas entram "por cima" dela e o resultado vai para acc com a opacidade e o
 * modo da base: as recortadas herdam os dois dela. Base oculta
 * esconde o grupo inteiro.
 */
static void render_clip_group(const PxDocument *d, int base, int depth, PxRaster *acc, PxRect area) {
    const PxLayer *b = &d->layers[base];
    if (!b->visible || b->opacity <= 0.0f) return;
    PxRaster *group;
    if (b->kind == PX_LAYER_GROUP) {
        group = composite_children(d, b->id, depth + 1, area);
        if (px_style_active(b->style)) { /* efeitos de fora em acc; as recortadas entram sobre o corpo */
            PxLayer flat = flattened_group(b, group, area);
            PxRaster *body = px_style_split(&flat, px_doc_rect(d), acc, area);
            px_raster_release(group);
            group = body;
        }
    } else if (px_style_active(b->style)) {
        group = px_style_split(b, px_style_bounds(b), acc, area);
    } else {
        group = px_raster_new(area.w, area.h);
        PxLayer plain = *b;
        plain.opacity = 1.0f;
        plain.blend = PX_BLEND_NORMAL;
        px_composite_layer_onto(group, area.x, area.y, &plain);
    }
    for (int i = base + 1; i < d->layer_count; ++i) {
        const PxLayer *c = &d->layers[i];
        if (c->parent_id != b->parent_id) continue;
        if (!c->clipped) break;
        if (c->visible && c->opacity > 0.0f) render_layer(d, c, depth, group, area, true);
    }
    PxLayer result = flattened_group(b, group, area);
    result.style = NULL; /* o estilo da base já entrou */
    px_composite_layer_onto(acc, area.x, area.y, &result);
    px_raster_release(group);
}

/* Isolated groups; adjustments preserve alpha and never replace source pixels. */
static PxRaster *composite_children(const PxDocument *d, uint32_t parent, int depth, PxRect area) {
    PxRaster *acc = px_raster_new(area.w, area.h);
    if (depth > PX_GROUP_MAX_DEPTH) return acc;
    for (int i = 0; i < d->layer_count; i++) {
        const PxLayer *l = &d->layers[i];
        if (l->parent_id != parent) continue;
        if (l->clipped && px_doc_clip_base(d, i) >= 0) continue; /* entra junto com a base */
        if (px_doc_is_clip_base(d, i)) {
            render_clip_group(d, i, depth, acc, area);
            continue;
        }
        if (l->visible && l->opacity > 0.0f) render_layer(d, l, depth, acc, area, false);
    }
    return acc;
}

/*
 * Halo da composição por região: soma dos alcances espaciais dos ajustes e dos
 * estilos de camada do documento, ou -1 se algum for não local (equalização, vinheta, deslocamentos):
 * nesse caso só compor o documento inteiro preserva a semântica. Halo superestimado
 * apenas custa um pouco mais; a soma é limitada por PX_MAX_DIM, ponto em que a
 * área expandida já cobre o documento — sempre correto.
 */
int px_composite_halo(const PxDocument *d) {
    int halo = 0;
    for (int i = 0; i < d->layer_count; ++i) {
        const PxLayer *l = &d->layers[i];
        if (px_style_active(l->style)) { /* efeitos saem da forma até o alcance do estilo */
            halo += px_style_reach(l->style);
            if (halo > PX_MAX_DIM) halo = PX_MAX_DIM;
        }
        if (l->kind != PX_LAYER_ADJUSTMENT || !l->adjustment) continue;
        int reach = px_effect_reach(l->adjustment);
        if (reach < 0) return -1;
        halo += reach;
        if (halo > PX_MAX_DIM) halo = PX_MAX_DIM;
    }
    return halo;
}

void px_composite_region(const PxDocument *d, PxRect region, uint8_t *out, size_t out_stride) {
    region = px_rect_intersect(region, px_doc_rect(d));
    if (px_rect_is_empty(region)) return;
    if(px_doc_has_structure(d)) {
        /* região + halo: os ajustes espaciais precisam do entorno para que o
         * núcleo da região seja idêntico ao recorte da composição completa.
         * Com halo local, compõe em blocos de COMPOSITE_TILE para limitar a
         * memória temporária; sem halo (ajuste não local), o documento inteiro. */
        int halo = px_composite_halo(d);
        if (halo < 0) {
            PxRect area = px_doc_rect(d);
            PxRaster *composed = composite_children(d, 0, 0, area);
            for (int row = 0; row < region.h; ++row)
                memcpy(out + (size_t)row * out_stride,
                       px_raster_at(composed, region.x - area.x, region.y - area.y + row),
                       (size_t)region.w * 4u);
            px_raster_release(composed);
            return;
        }
        for (int ty = region.y; ty < region.y + region.h; ty += COMPOSITE_TILE) {
            int th = px_mini(COMPOSITE_TILE, region.y + region.h - ty);
            for (int tx = region.x; tx < region.x + region.w; tx += COMPOSITE_TILE) {
                int tw = px_mini(COMPOSITE_TILE, region.x + region.w - tx);
                PxRect tile = px_rect(tx, ty, tw, th);
                PxRect area = px_rect_intersect(
                    px_rect(tile.x - halo, tile.y - halo, tile.w + 2 * halo, tile.h + 2 * halo),
                    px_doc_rect(d));
                PxRaster *composed = composite_children(d, 0, 0, area);
                for (int row = 0; row < tile.h; ++row)
                    memcpy(out + (size_t)(tile.y - region.y + row) * out_stride +
                               (size_t)(tile.x - region.x) * 4u,
                           px_raster_at(composed, tile.x - area.x, tile.y - area.y + row),
                           (size_t)tile.w * 4u);
                px_raster_release(composed);
            }
        }
        return;
    }
    if (px_gpu_try_composite(d, region, out, out_stride)) return;

#pragma omp parallel
    {
        /* acumulador de uma linha, RGBA float, um por thread */
        float *acc = px_malloc((size_t)region.w * 4u * sizeof(float));
#pragma omp for schedule(dynamic, 8)
        for (int row = 0; row < region.h; ++row) {
            int y = region.y + row;
            memset(acc, 0, (size_t)region.w * 4u * sizeof(float));
            for (int li = 0; li < d->layer_count; ++li) {
                const PxLayer *l = &d->layers[li];
                if (!l->visible || l->opacity <= 0.0f) continue;
                int ly = y - l->y;
                if (ly < 0 || ly >= l->pixels->height) continue;
                int x0 = px_maxi(region.x, l->x);
                int x1 = px_mini(region.x + region.w, l->x + l->pixels->width);
                for (int x = x0; x < x1; ++x) {
                    float src[4];
                    PxBlendMode mode;
                    if (!layer_source(l, x - l->x, ly, x, y, src, &mode)) continue;
                    px_blend_over(mode, &acc[(size_t)(x - region.x) * 4u], src);
                }
            }
            uint8_t *o = out + (size_t)row * out_stride;
            for (int i = 0; i < region.w * 4; ++i) o[i] = px_byte(acc[i]);
        }
        free(acc);
    }
}

PxRaster *px_composite(const PxDocument *d) {
    PxRaster *r = px_raster_new(d->width, d->height);
    px_composite_region(d, px_doc_rect(d), r->data, (size_t)d->width * 4u);
    return r;
}

void px_composite_layer_onto(PxRaster *dst, int dst_x, int dst_y, const PxLayer *layer) {
    PxRect area = px_rect_intersect(px_layer_rect(layer), px_rect(dst_x, dst_y, dst->width, dst->height));
    if (px_rect_is_empty(area)) return;
#pragma omp parallel for schedule(dynamic, 8)
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            float src[4];
            PxBlendMode mode;
            if (!layer_source(layer, x - layer->x, y - layer->y, x, y, src, &mode)) continue;
            uint8_t *p = px_raster_at(dst, x - dst_x, y - dst_y);
            float acc[4] = {px_unit(p[0]), px_unit(p[1]), px_unit(p[2]), px_unit(p[3])};
            px_blend_over(mode, acc, src);
            for (int c = 0; c < 4; ++c) p[c] = px_byte(acc[c]);
        }
    }
}

void px_composite_layer_atop(PxRaster *dst, int dst_x, int dst_y, const PxLayer *layer) {
    PxRect area = px_rect_intersect(px_layer_rect(layer), px_rect(dst_x, dst_y, dst->width, dst->height));
    if (px_rect_is_empty(area)) return;
#pragma omp parallel for schedule(dynamic, 8)
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            uint8_t *p = px_raster_at(dst, x - dst_x, y - dst_y);
            if (p[3] == 0) continue;
            float src[4];
            PxBlendMode mode;
            if (!layer_source(layer, x - layer->x, y - layer->y, x, y, src, &mode)) continue;
            const float ab = px_unit(p[3]);
            const float base[3] = {px_unit(p[0]), px_unit(p[1]), px_unit(p[2])};
            float mixed[3];
            px_blend_rgb(mode, base, src, mixed);
            for (int c = 0; c < 3; ++c) {
                /* W3C: sobre fundo parcialmente transparente, a cor da fonte entra na proporção (1 - αb) */
                float result = (1.0f - ab) * src[c] + ab * mixed[c];
                p[c] = px_byte(base[c] + (result - base[c]) * src[3]);
            }
        }
    }
}

PxRaster *px_layer_to_canvas(const PxDocument *d, int index) {
    const PxLayer *l = &d->layers[index];
    return px_raster_crop(l->pixels, px_rect(-l->x, -l->y, d->width, d->height));
}

PxColor8 px_doc_sample(const PxDocument *d, int x, int y, bool all_layers) {
    PxColor8 c = {0, 0, 0, 0};
    if (x < 0 || y < 0 || x >= d->width || y >= d->height) return c;
    if (all_layers) {
        uint8_t px[4];
        px_composite_region(d, px_rect(x, y, 1, 1), px, 4);
        return px_rgba(px[0], px[1], px[2], px[3]);
    }
    const PxLayer *l = &d->layers[d->active];
    int lx = x - l->x, ly = y - l->y;
    if (lx < 0 || ly < 0 || lx >= l->pixels->width || ly >= l->pixels->height) return c;
    const uint8_t *p = px_raster_at(l->pixels, lx, ly);
    return px_rgba(p[0], p[1], p[2], p[3]);
}
