#include "px_document.h"
#include "px_composite.h"
#include "px_effect.h"
#include "px_fill.h"
#include "px_smart.h"
#include "px_style.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Criação, cópia e destruição
 * ------------------------------------------------------------------------- */

PxDocument *px_doc_new_empty(int width, int height) {
    PxDocument *d = px_calloc(1, sizeof *d);
    d->width = px_clampi(width, 1, PX_MAX_DIM);
    d->height = px_clampi(height, 1, PX_MAX_DIM);
    d->ppi = 72.0f;
    d->next_id = 1;
    return d;
}

PxDocument *px_doc_new(int width, int height, PxColor8 background) {
    PxDocument *d = px_doc_new_empty(width, height);
    if (background.a == 0) {
        px_doc_push_layer(d, px_raster_new(d->width, d->height), 0, 0, NULL);
    } else {
        px_doc_push_layer(d, px_raster_new_filled(d->width, d->height, background), 0, 0, "Fundo");
    }
    d->active = 0;
    return d;
}

PxDocument *px_doc_from_raster(PxRaster *pixels, const char *layer_name) {
    PxDocument *d = px_doc_new_empty(pixels->width, pixels->height);
    px_doc_push_layer(d, pixels, 0, 0, layer_name ? layer_name : "Fundo");
    return d;
}

/* Tudo o que uma camada referencia: pixels, máscara e dados de origem. */
static void retain_layer(PxLayer *l) {
    px_raster_retain(l->pixels);
    px_mask_retain(l->mask);
    px_blob_retain(l->source);
    px_path_retain(l->path);
    px_smart_retain(l->smart);
    if (l->adjustment) {
        PxEffect *copy = px_malloc(sizeof *copy);
        *copy = *l->adjustment;
        l->adjustment = copy;
    }
    if (l->fill) {
        PxFillSpec *copy = px_malloc(sizeof *copy);
        px_fill_spec_copy(copy, l->fill); /* retém o padrão */
        l->fill = copy;
    }
    if (l->style) {
        PxLayerStyle *copy = px_malloc(sizeof *copy);
        *copy = *l->style;
        l->style = copy;
    }
}

/* A especificação e o caminho de forma saem juntos: o caminho só vale num preenchimento. */
static void free_fill(PxLayer *l) {
    if (l->fill) px_fill_spec_clear(l->fill);
    free(l->fill);
    l->fill = NULL;
    px_path_release(l->path);
    l->path = NULL;
}

static void release_layer(PxLayer *l) {
    px_raster_release(l->pixels);
    px_mask_release(l->mask);
    px_blob_release(l->source);
    px_smart_release(l->smart);
    free(l->adjustment);
    free_fill(l);
    free(l->style);
}

PxDocument *px_doc_snapshot(const PxDocument *src) {
    PxDocument *d = px_malloc(sizeof *d);
    *d = *src;
    d->layer_cap = src->layer_count > 0 ? src->layer_count : 1;
    d->layers = px_malloc((size_t)d->layer_cap * sizeof(PxLayer));
    memcpy(d->layers, src->layers, (size_t)src->layer_count * sizeof(PxLayer));
    for (int i = 0; i < d->layer_count; ++i) retain_layer(&d->layers[i]);
    px_mask_retain(d->selection);
    for (int i = 0; i < d->channel_count; ++i) px_mask_retain(d->channels[i].mask);
    return d;
}

void px_doc_free(PxDocument *d) {
    if (!d) return;
    for (int i = 0; i < d->layer_count; ++i) release_layer(&d->layers[i]);
    px_mask_release(d->selection);
    for (int i = 0; i < d->channel_count; ++i) px_mask_release(d->channels[i].mask);
    free(d->layers);
    free(d);
}

#define FNV_OFFSET 14695981039346656037ull
#define FNV_PRIME 1099511628211ull

static uint64_t fnv(uint64_t hash, const void *bytes, size_t size) {
    const uint8_t *p = bytes;
    for (size_t i = 0; i < size; ++i) hash = (hash ^ p[i]) * FNV_PRIME;
    return hash;
}

static uint64_t fnv_int(uint64_t hash, int64_t value) { return fnv(hash, &value, sizeof value); }

static uint64_t fnv_float(uint64_t hash, float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return fnv_int(hash, bits);
}

/* Máscara ausente e máscara vazia de 0 × 0 se distinguem pelo marcador. */
static uint64_t fnv_mask(uint64_t hash, const PxMask *m) {
    if (!m) return fnv_int(hash, -1);
    hash = fnv_int(fnv_int(hash, m->width), m->height);
    return fnv(hash, m->data, (size_t)m->width * (size_t)m->height);
}

uint64_t px_doc_fingerprint(const PxDocument *d) {
    uint64_t h = FNV_OFFSET;
    h = fnv_int(fnv_int(fnv_int(h, d->width), d->height), d->layer_count);
    h = fnv_int(fnv_float(h, d->ppi), d->active);
    for (int i = 0; i < d->layer_count; ++i) {
        const PxLayer *l = &d->layers[i];
        h = fnv_int(fnv_int(fnv_int(h, l->id), l->parent_id), l->kind);
        h = fnv_int(fnv_int(fnv_int(h, l->clipped), l->link), l->visible);
        h = fnv_int(fnv_int(fnv_float(h, l->opacity), l->locked), l->blend);
        h = fnv_int(fnv_int(fnv_int(h, l->x), l->y), l->mask_enabled);
        h = fnv(fnv_int(h, l->mask_default), l->name, strlen(l->name));
        h = fnv_int(fnv_int(h, l->pixels->width), l->pixels->height);
        h = fnv(h, l->pixels->data, px_raster_bytes(l->pixels));
        h = fnv_mask(h, l->mask);
        h = l->source ? fnv(h, l->source->text, l->source->size) : fnv_int(h, -1);
        if (l->style) {
            float values[PX_STYLE_VALUES];
            px_style_to_values(l->style, values);
            h = fnv(h, values, sizeof values);
        } else {
            h = fnv_int(h, -2);
        }
        if (l->path) {
            const size_t n = px_path_encoded_size(l->path);
            float *values = px_malloc(n * sizeof(float));
            px_path_encode(l->path, values);
            h = fnv(h, values, n * sizeof(float));
            free(values);
        } else {
            h = fnv_int(h, -3);
        }
        if (l->smart) {
            const PxRaster *o = l->smart->original;
            h = fnv(fnv_int(fnv_int(h, o->width), o->height), o->data, px_raster_bytes(o));
            h = fnv(h, l->smart->quad, sizeof l->smart->quad);
        } else {
            h = fnv_int(h, -4);
        }
    }
    h = fnv_mask(h, d->selection);
    h = fnv_int(h, d->guide_count);
    for (int i = 0; i < d->guide_count; ++i) h = fnv_float(fnv_int(h, d->guides[i].vertical), d->guides[i].position);
    h = fnv_int(h, d->channel_count);
    for (int i = 0; i < d->channel_count; ++i) {
        const PxChannel *c = &d->channels[i];
        h = fnv_mask(fnv(h, c->name, strlen(c->name)), c->mask);
    }
    return h;
}

/* ---------------------------------------------------------------------------
 * Camadas
 * ------------------------------------------------------------------------- */

static void reserve_layers(PxDocument *d, int count) {
    if (count <= d->layer_cap) return;
    int cap = d->layer_cap ? d->layer_cap * 2 : 4;
    while (cap < count) cap *= 2;
    d->layers = px_realloc(d->layers, (size_t)cap * sizeof(PxLayer));
    d->layer_cap = cap;
}

static PxLayer make_layer(PxDocument *d, PxRaster *pixels, int x, int y, const char *name) {
    PxLayer l;
    memset(&l, 0, sizeof l);
    l.id = d->next_id++;
    if (name) {
        px_strlcpy(l.name, name, sizeof l.name);
    } else {
        snprintf(l.name, sizeof l.name, "Camada %u", (unsigned)l.id);
    }
    l.visible = true;
    l.opacity = 1.0f;
    l.blend = PX_BLEND_NORMAL;
    l.x = x;
    l.y = y;
    l.pixels = pixels;
    l.mask_enabled = true;
    l.mask_default = 255;
    return l;
}

static int insert_layer(PxDocument *d, int index, PxLayer layer) {
    reserve_layers(d, d->layer_count + 1);
    index = px_clampi(index, 0, d->layer_count);
    memmove(&d->layers[index + 1], &d->layers[index], (size_t)(d->layer_count - index) * sizeof(PxLayer));
    d->layers[index] = layer;
    d->layer_count++;
    return index;
}

int px_doc_push_layer(PxDocument *d, PxRaster *pixels, int x, int y, const char *name) {
    return insert_layer(d, d->layer_count, make_layer(d, pixels, x, y, name));
}

int px_doc_add_layer_with_pixels(PxDocument *d, PxRaster *pixels, int x, int y, const char *name) {
    int index = d->layer_count ? d->active + 1 : 0;
    uint32_t parent = d->layer_count ? (d->layers[d->active].kind == PX_LAYER_GROUP ?
        d->layers[d->active].id : d->layers[d->active].parent_id) : 0;
    d->active = insert_layer(d, index, make_layer(d, pixels, x, y, name));
    d->layers[d->active].parent_id = parent;
    return d->active;
}

int px_doc_add_layer(PxDocument *d, const char *name) {
    return px_doc_add_layer_with_pixels(d, px_raster_new(d->width, d->height), 0, 0, name);
}

int px_doc_duplicate_layer(PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count || px_doc_layer_locked(d, index)) return -1;
    if (d->layers[index].kind == PX_LAYER_GROUP) {
        int count = d->layer_count;
        uint32_t *old_ids = px_calloc((size_t)count, sizeof *old_ids);
        uint32_t *new_ids = px_calloc((size_t)count, sizeof *new_ids);
        uint32_t root = d->layers[index].id;
        int root_copy = -1;
        for (int i = 0; i < count; ++i) {
            if (i != index && !px_doc_is_descendant(d, i, root)) continue;
            PxLayer copy = d->layers[i];
            old_ids[i] = copy.id; new_ids[i] = d->next_id++;
            copy.id = new_ids[i]; retain_layer(&copy);
            int added = insert_layer(d, d->layer_count, copy);
            if (i == index) root_copy = added;
        }
        for (int i = count; i < d->layer_count; ++i)
            for (int j = 0; j < count; ++j)
                if (old_ids[j] && d->layers[i].parent_id == old_ids[j]) {
                    d->layers[i].parent_id = new_ids[j]; break;
                }
        free(old_ids); free(new_ids); d->active = root_copy; return root_copy;
    }
    PxLayer copy = d->layers[index];
    copy.id = d->next_id++;
    char name[PX_LAYER_NAME_MAX + 8];
    snprintf(name, sizeof name, "%s cópia", d->layers[index].name);
    px_strlcpy(copy.name, name, sizeof copy.name);
    retain_layer(&copy); /* compartilha até alguém editar */
    copy.locked = false;
    d->active = insert_layer(d, index + 1, copy);
    return d->active;
}

/* Tira a camada da lista sem liberar o que ela referencia. */
static void remove_slot(PxDocument *d, int index) {
    memmove(&d->layers[index], &d->layers[index + 1], (size_t)(d->layer_count - index - 1) * sizeof(PxLayer));
    d->layer_count--;
}

bool px_doc_delete_layer(PxDocument *d, int index) {
    if (d->layer_count <= 1 || index < 0 || index >= d->layer_count) return false;
    if (px_doc_layer_locked(d, index)) return false;
    uint32_t id = d->layers[index].id;
    int count = 0;
    for (int i = 0; i < d->layer_count; ++i)
        if (i == index || px_doc_is_descendant(d, i, id)) {
            if (px_doc_layer_locked(d, i)) return false;
            count++;
        }
    if (count == d->layer_count) return false;
    /* Mark before deleting: descendant tests need the complete ancestor graph. */
    bool *remove = px_calloc((size_t)d->layer_count, sizeof *remove);
    for (int i = 0; i < d->layer_count; ++i)
        remove[i] = i == index || px_doc_is_descendant(d, i, id);
    for (int i = d->layer_count - 1; i >= 0; --i) if (remove[i]) {
        release_layer(&d->layers[i]); remove_slot(d, i);
    }
    free(remove);
    d->active = px_clampi(index - 1, 0, d->layer_count - 1);
    return true;
}

bool px_doc_move_layer(PxDocument *d, int from, int to) {
    if (from < 0 || from >= d->layer_count || to < 0 || to >= d->layer_count || from == to) return false;
    if (px_doc_layer_locked(d, from) || d->layers[from].parent_id != d->layers[to].parent_id) return false;
    PxLayer moving = d->layers[from];
    if (from < to)
        memmove(&d->layers[from], &d->layers[from + 1], (size_t)(to - from) * sizeof(PxLayer));
    else
        memmove(&d->layers[to + 1], &d->layers[to], (size_t)(from - to) * sizeof(PxLayer));
    d->layers[to] = moving;
    if (d->active == from) d->active = to;
    else if (from < d->active && to >= d->active) d->active--;
    else if (from > d->active && to <= d->active) d->active++;
    return true;
}

void px_layer_set_content(PxLayer *l, PxRaster *pixels, PxMask *mask, int x, int y) {
    px_raster_release(l->pixels);
    px_mask_release(l->mask);
    l->pixels = pixels;
    l->mask = mask;
    l->x = x;
    l->y = y;
}

void px_layer_set_source(PxLayer *l, const char *json) {
    px_blob_release(l->source);
    l->source = px_blob_new(json);
}

void px_layer_set_smart(PxLayer *l, PxSmart *smart) {
    px_smart_release(l->smart);
    l->smart = smart;
}

/* A camada vira uma camada comum de pixels: sem máscara e sem dados de origem. */
static void make_plain(PxLayer *l, PxRaster *pixels, int x, int y) {
    px_layer_set_content(l, pixels, NULL, x, y);
    px_layer_set_source(l, NULL);
    px_layer_set_smart(l, NULL);
    l->mask_enabled = true;
    l->mask_default = 255;
    l->kind = PX_LAYER_RASTER;
    free(l->adjustment); l->adjustment = NULL;
    free_fill(l);
    free(l->style); l->style = NULL;
}

bool px_doc_merge_down(PxDocument *d, int index) {
    if (index <= 0 || index >= d->layer_count) return false;
    PxLayer *top = &d->layers[index];
    PxLayer *bottom = &d->layers[index - 1];
    if (top->kind != PX_LAYER_RASTER || bottom->kind != PX_LAYER_RASTER ||
        top->parent_id != bottom->parent_id || px_doc_layer_locked(d, index) || px_doc_layer_locked(d, index - 1)) return false;
    /* recortada sobre a própria base: o resultado é a base com o recorte aplicado */
    const bool atop = top->clipped && px_doc_clip_base(d, index) == index - 1;
    if (bottom->clipped && !top->clipped) return false; /* o resultado ficaria recortado e mudaria a imagem */
    /* estilos entram já desenhados (especificacao/23) */
    if (px_style_active(bottom->style)) px_doc_bake_style(d, index - 1);
    if (px_style_active(top->style)) px_doc_bake_style(d, index);
    top = &d->layers[index];
    bottom = &d->layers[index - 1];
    PxRect area = px_layer_rect(bottom);
    if (top->visible) area = px_rect_union(area, px_layer_rect(top));

    /* A de baixo entra como está na tela (com a máscara dela já aplicada), mas sem
     * opacidade nem modo: esses continuam sendo propriedades da camada resultante. */
    PxRaster *merged = px_raster_new(area.w, area.h);
    for (int y = 0; y < bottom->pixels->height; ++y) {
        for (int x = 0; x < bottom->pixels->width; ++x) {
            uint8_t *o = px_raster_at(merged, x + bottom->x - area.x, y + bottom->y - area.y);
            memcpy(o, px_raster_at(bottom->pixels, x, y), 4);
            o[3] = px_byte(px_unit(o[3]) * px_layer_mask_weight(bottom, x, y));
        }
    }
    if (top->visible) {
        if (atop) px_composite_layer_atop(merged, area.x, area.y, top);
        else px_composite_layer_onto(merged, area.x, area.y, top);
    }
    make_plain(bottom, merged, area.x, area.y);

    d->active = index; /* delete_layer recua a ativa para a de baixo */
    px_doc_delete_layer(d, index);
    d->active = index - 1;
    return true;
}

static bool structure_besides_styles(const PxDocument *d);

bool px_doc_merge_visible(PxDocument *d) {
    if (structure_besides_styles(d)) return false;
    for (int i = 0; i < d->layer_count; ++i) /* estilos entram já desenhados */
        if (d->layers[i].visible && px_style_active(d->layers[i].style)) px_doc_bake_style(d, i);
    int visible = 0, lowest = -1;
    for (int i = 0; i < d->layer_count; ++i) {
        if (!d->layers[i].visible) continue;
        if (lowest < 0) lowest = i;
        visible++;
    }
    if (visible < 2) return false;

    PxRaster *merged = px_raster_new(d->width, d->height);
    for (int i = 0; i < d->layer_count; ++i)
        if (d->layers[i].visible) px_composite_layer_onto(merged, 0, 0, &d->layers[i]);

    /* A mais baixa das visíveis recebe o resultado; as outras visíveis saem. */
    PxLayer *target = &d->layers[lowest];
    make_plain(target, merged, 0, 0);
    target->opacity = 1.0f;
    target->blend = PX_BLEND_NORMAL;
    for (int i = d->layer_count - 1; i > lowest; --i) {
        if (!d->layers[i].visible) continue;
        release_layer(&d->layers[i]);
        remove_slot(d, i);
    }
    d->active = lowest;
    return true;
}

void px_doc_flatten(PxDocument *d) {
    PxRaster *flat = px_raster_new_filled(d->width, d->height, px_rgba(255, 255, 255, 255));
    PxRaster *composite = px_composite(d);
    PxLayer rendered = {0}; rendered.pixels = composite; rendered.opacity = 1.0f;
    px_composite_layer_onto(flat, 0, 0, &rendered);
    px_raster_release(composite);
    for (int i = 0; i < d->layer_count; ++i) release_layer(&d->layers[i]);
    d->layer_count = 0;
    px_doc_push_layer(d, flat, 0, 0, "Fundo");
    d->active = 0;
}

/* ---------------------------------------------------------------------------
 * Operações de imagem
 *
 * Regra: sempre que o raster de uma camada muda de tamanho, a máscara dela
 * muda junto e da mesma forma.
 * ------------------------------------------------------------------------- */

static void adjust_extras_after_geometry(PxDocument *d);

/* Troca a máscara do canal i por outra (assume a referência). */
static void replace_channel(PxDocument *d, int i, PxMask *mask) {
    px_mask_release(d->channels[i].mask);
    d->channels[i].mask = mask;
}

static void shift_guides(PxDocument *d, float dx, float dy) {
    const float limit = (float)PX_LAYER_OFFSET_LIMIT;
    for (int i = 0; i < d->guide_count; ++i) {
        PxGuide *g = &d->guides[i];
        g->position = px_clampf(g->position + (g->vertical ? dx : dy), -limit, limit);
    }
}

/* Leva o caminho da forma junto com o raster (coordenadas do raster antes → depois).
 * Fora da faixa de coordenadas a forma vira preenchimento comum, sem recorte. */
static void shape_path_apply(PxLayer *l, const double m[6]) {
    PxPath *moved = px_path_transformed(l->path, m);
    px_path_release(l->path);
    l->path = moved;
}

/* O mesmo para os cantos do objeto inteligente. Fora da faixa ele vira camada comum. */
static void smart_apply(PxLayer *l, const double m[6]) {
    px_layer_set_smart(l, px_smart_transformed(l->smart, m));
}

/*
 * Objeto inteligente na imagem reamostrada: em vez de reamostrar os pixels, gera de novo
 * do original com os cantos escalados (sem perda acumulada). A camada inteira fica, mesmo
 * fora da tela. false se não couber (ela segue o caminho comum e vira pixels).
 */
static bool resize_smart(PxLayer *l, double sx, double sy) {
    const double m[6] = {sx, 0, 0, sy, sx * l->x, sy * l->y}; /* raster → documento novo */
    PxSmart *placed = px_smart_transformed(l->smart, m);
    PxRaster *pixels = NULL;
    PxRect r;
    if (!placed || px_smart_render(placed, PX_TRANSFORM_SMOOTH, &pixels, &r) != PX_TRANSFORM_OK) {
        px_smart_release(placed);
        return false;
    }
    PxMask *mask = NULL;
    if (l->mask) {
        const double w = l->mask->width, h = l->mask->height;
        PxQuad q = {{m[4], m[0] * w + m[4], m[0] * w + m[4], m[4]}, {m[5], m[5], m[3] * h + m[5], m[3] * h + m[5]}};
        PxMask *warped = NULL;
        PxRect mb;
        if (px_mask_warp(l->mask, &q, l->mask_default, &warped, &mb) != PX_TRANSFORM_OK) {
            px_raster_release(pixels);
            px_smart_release(placed);
            return false;
        }
        mask = px_mask_crop_fill(warped, px_rect(r.x - mb.x, r.y - mb.y, r.w, r.h), l->mask_default);
        px_mask_release(warped);
    }
    /* cantos relativos aos pixels gerados; a posição só é trazida para a faixa permitida */
    PxSmart *local = px_smart_transformed(placed, (const double[6]){1, 0, 0, 1, -r.x, -r.y});
    const int x = px_layer_offset_clamp(r.x, r.w), y = px_layer_offset_clamp(r.y, r.h);
    px_smart_release(placed);
    px_layer_set_content(l, pixels, mask, x, y);
    px_layer_set_smart(l, local);
    return true;
}

static void set_selection(PxDocument *d, PxMask *m) {
    px_mask_release(d->selection);
    if (m && px_mask_is_empty(m)) {
        px_mask_release(m);
        m = NULL;
    }
    d->selection = m;
}

/* Recorta raster e máscara para `local` (coordenadas do raster) e posiciona em (x, y). */
static void crop_layer(PxLayer *l, PxRect local, int x, int y) {
    if (l->path) shape_path_apply(l, (const double[6]){1, 0, 0, 1, -local.x, -local.y});
    if (l->smart) smart_apply(l, (const double[6]){1, 0, 0, 1, -local.x, -local.y});
    PxRaster *pixels = px_raster_crop(l->pixels, local);
    PxMask *mask = l->mask ? px_mask_crop_fill(l->mask, local, l->mask_default) : NULL;
    px_layer_set_content(l, pixels, mask, x, y);
}

void px_doc_crop(PxDocument *d, PxRect area) {
    area.w = px_clampi(area.w, 1, PX_MAX_DIM);
    area.h = px_clampi(area.h, 1, PX_MAX_DIM);
    for (int i = 0; i < d->layer_count; ++i) {
        PxLayer *l = &d->layers[i];
        if (l->smart) { /* o objeto inteligente guarda o que sai da tela: só anda */
            l->x = px_layer_offset_clamp((int64_t)l->x - area.x, l->pixels->width);
            l->y = px_layer_offset_clamp((int64_t)l->y - area.y, l->pixels->height);
            continue;
        }
        crop_layer(l, px_rect(area.x - l->x, area.y - l->y, area.w, area.h), 0, 0);
    }
    if (d->selection) set_selection(d, px_mask_crop(d->selection, area));
    for (int i = 0; i < d->channel_count; ++i) replace_channel(d, i, px_mask_crop(d->channels[i].mask, area));
    shift_guides(d, (float)-area.x, (float)-area.y);
    d->width = area.w;
    d->height = area.h;
    adjust_extras_after_geometry(d);
}

void px_doc_resize_image(PxDocument *d, int width, int height, PxResample filter) {
    width = px_clampi(width, 1, PX_MAX_DIM);
    height = px_clampi(height, 1, PX_MAX_DIM);
    for (int i = 0; i < d->layer_count; ++i) {
        PxLayer *l = &d->layers[i];
        if (l->smart && resize_smart(l, (double)width / d->width, (double)height / d->height)) continue;
        px_layer_set_smart(l, NULL);
        crop_layer(l, px_rect(-l->x, -l->y, d->width, d->height), 0, 0); /* só a parte dentro do documento */
        if (l->path)
            shape_path_apply(l, (const double[6]){(double)width / d->width, 0, 0, (double)height / d->height, 0, 0});
        PxRaster *pixels = px_raster_resampled(l->pixels, width, height, filter);
        PxMask *mask = l->mask ? px_mask_resampled(l->mask, width, height) : NULL;
        px_layer_set_content(l, pixels, mask, 0, 0);
        px_layer_set_source(l, NULL); /* os pixels gerados foram reamostrados: vira camada comum */
    }
    set_selection(d, NULL); /* a seleção não é reamostrada (ficha 02) */
    for (int i = 0; i < d->channel_count; ++i) /* canais guardados são: perder um canal seria perder trabalho */
        replace_channel(d, i, px_mask_resampled(d->channels[i].mask, width, height));
    for (int i = 0; i < d->guide_count; ++i) {
        PxGuide *g = &d->guides[i];
        g->position *= g->vertical ? (float)width / (float)d->width : (float)height / (float)d->height;
    }
    d->width = width;
    d->height = height;
    adjust_extras_after_geometry(d);
}

void px_doc_resize_canvas(PxDocument *d, int width, int height, int anchor_x, int anchor_y) {
    width = px_clampi(width, 1, PX_MAX_DIM);
    height = px_clampi(height, 1, PX_MAX_DIM);
    int dx = (width - d->width) * px_clampi(anchor_x, 0, 2) / 2;
    int dy = (height - d->height) * px_clampi(anchor_y, 0, 2) / 2;
    for (int i = 0; i < d->layer_count; ++i) {
        PxLayer *l = &d->layers[i];
        l->x = px_layer_offset_clamp((int64_t)l->x + dx, l->pixels->width);
        l->y = px_layer_offset_clamp((int64_t)l->y + dy, l->pixels->height);
    }
    if (d->selection) set_selection(d, px_mask_crop(d->selection, px_rect(-dx, -dy, width, height)));
    for (int i = 0; i < d->channel_count; ++i)
        replace_channel(d, i, px_mask_crop(d->channels[i].mask, px_rect(-dx, -dy, width, height)));
    shift_guides(d, (float)dx, (float)dy);
    d->width = width;
    d->height = height;
    adjust_extras_after_geometry(d);
}

void px_doc_rotate(PxDocument *d, int quarter_turns_cw) {
    int q = ((quarter_turns_cw % 4) + 4) % 4;
    if (q == 0) return;
    int W = d->width, H = d->height;
    for (int i = 0; i < d->layer_count; ++i) {
        PxLayer *l = &d->layers[i];
        int lw = l->pixels->width, lh = l->pixels->height, nx, ny;
        switch (q) {
        case 1: nx = H - (l->y + lh); ny = l->x; break;
        case 2: nx = W - (l->x + lw); ny = H - (l->y + lh); break;
        default: nx = l->y; ny = W - (l->x + lw); break;
        }
        if (l->path) { /* (x, y) no raster lw × lh vai para (lh − y, x), (lw − x, lh − y) ou (y, lw − x) */
            const double turns[3][6] = {{0, 1, -1, 0, lh, 0}, {-1, 0, 0, -1, lw, lh}, {0, -1, 1, 0, 0, lw}};
            shape_path_apply(l, turns[q - 1]);
        }
        if (l->smart) {
            const double turns[3][6] = {{0, 1, -1, 0, lh, 0}, {-1, 0, 0, -1, lw, lh}, {0, -1, 1, 0, 0, lw}};
            smart_apply(l, turns[q - 1]);
        }
        PxRaster *pixels = px_raster_rotated(l->pixels, q);
        PxMask *mask = l->mask ? px_mask_rotated(l->mask, q) : NULL;
        nx = px_layer_offset_clamp(nx, pixels->width); /* o espelho de uma posição no limite pode passar dele */
        ny = px_layer_offset_clamp(ny, pixels->height);
        px_layer_set_content(l, pixels, mask, nx, ny);
        px_layer_set_source(l, NULL);
    }
    if (d->selection) set_selection(d, px_mask_rotated(d->selection, q));
    for (int i = 0; i < d->channel_count; ++i) replace_channel(d, i, px_mask_rotated(d->channels[i].mask, q));
    for (int i = 0; i < d->guide_count; ++i) { /* (x, y) vai para (H - y, x), (W - x, H - y) ou (y, W - x) */
        PxGuide *g = &d->guides[i];
        float p = g->position;
        if (q == 2) g->position = (g->vertical ? (float)W : (float)H) - p;
        else if (q == 1) g->position = g->vertical ? p : (float)H - p;
        else g->position = g->vertical ? (float)W - p : p;
        if (q != 2) g->vertical = !g->vertical;
    }
    if (q % 2) {
        d->width = H;
        d->height = W;
    }
    adjust_extras_after_geometry(d);
}

bool px_doc_trim_rect(const PxDocument *d, PxTrimBasis basis, PxRect *out) {
    PxRaster *flat = px_composite(d);
    const int w = flat->width, h = flat->height;
    uint8_t reference[4] = {0, 0, 0, 0};
    if (basis == PX_TRIM_TOP_LEFT) memcpy(reference, px_raster_at(flat, 0, 0), 4);
    else if (basis == PX_TRIM_BOTTOM_RIGHT) memcpy(reference, px_raster_at(flat, w - 1, h - 1), 4);
    const bool by_color = basis != PX_TRIM_TRANSPARENT && reference[3] != 0; /* canto transparente: vale o alfa */
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; ++y) {
        const uint8_t *p = px_raster_at(flat, 0, y);
        for (int x = 0; x < w; ++x, p += 4) {
            bool keep = by_color ? memcmp(p, reference, 4) != 0 : p[3] != 0;
            if (!keep) continue;
            x0 = px_mini(x0, x);
            x1 = px_maxi(x1, x);
            y0 = px_mini(y0, y);
            y1 = y;
        }
    }
    px_raster_release(flat);
    if (x1 < 0) return false;
    *out = px_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    return true;
}

PxRect px_doc_layers_bounds(const PxDocument *d) {
    PxRect all = px_doc_rect(d);
    for (int i = 0; i < d->layer_count; ++i) {
        const PxLayer *l = &d->layers[i];
        PxRect content;
        if (l->kind != PX_LAYER_RASTER || !px_raster_content_bounds(l->pixels, &content)) continue;
        content.x += l->x;
        content.y += l->y;
        all = px_rect_union(all, content);
    }
    return all;
}

static void flip_layer(PxDocument *d, PxLayer *l, bool horizontal) {
    int nx = l->x, ny = l->y;
    if (horizontal) nx = d->width - (l->x + l->pixels->width);
    else ny = d->height - (l->y + l->pixels->height);
    const double mirror[2][6] = {{1, 0, 0, -1, 0, l->pixels->height}, {-1, 0, 0, 1, l->pixels->width, 0}};
    if (l->path) shape_path_apply(l, mirror[horizontal]);
    if (l->smart) smart_apply(l, mirror[horizontal]);
    PxRaster *pixels = px_raster_flipped(l->pixels, horizontal);
    PxMask *mask = l->mask ? px_mask_flipped(l->mask, horizontal) : NULL;
    nx = px_layer_offset_clamp(nx, pixels->width);
    ny = px_layer_offset_clamp(ny, pixels->height);
    px_layer_set_content(l, pixels, mask, nx, ny);
    px_layer_set_source(l, NULL);
}

void px_doc_flip(PxDocument *d, bool horizontal) {
    for (int i = 0; i < d->layer_count; ++i)
        if (d->layers[i].kind != PX_LAYER_GROUP) flip_layer(d, &d->layers[i], horizontal);
    if (d->selection) set_selection(d, px_mask_flipped(d->selection, horizontal));
    for (int i = 0; i < d->channel_count; ++i) replace_channel(d, i, px_mask_flipped(d->channels[i].mask, horizontal));
    for (int i = 0; i < d->guide_count; ++i) {
        PxGuide *g = &d->guides[i];
        if (g->vertical == horizontal) g->position = (horizontal ? (float)d->width : (float)d->height) - g->position;
    }
    adjust_extras_after_geometry(d);
}

bool px_doc_flip_layer(PxDocument *d, int index, bool horizontal) {
    if (index < 0 || index >= d->layer_count || px_doc_layer_locked(d, index) || d->layers[index].kind != PX_LAYER_RASTER) return false;
    flip_layer(d, &d->layers[index], horizontal);
    return true;
}

/* ---------------------------------------------------------------------------
 * Edição e seleção
 * ------------------------------------------------------------------------- */

void px_doc_grow_layer_to_canvas(PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count) return;
    PxLayer *l = &d->layers[index];
    PxRect lr = px_layer_rect(l);
    PxRect u = px_rect_union(lr, px_doc_rect(d));
    if (u.x == lr.x && u.y == lr.y && u.w == lr.w && u.h == lr.h) return;
    crop_layer(l, px_rect(u.x - l->x, u.y - l->y, u.w, u.h), u.x, u.y);
}

bool px_doc_prepare_layer_edit(PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count) return false;
    PxLayer *l = &d->layers[index];
    if (!px_layer_accepts_pixels(l) || px_doc_layer_locked(d, index)) return false;
    px_doc_grow_layer_to_canvas(d, index);
    px_raster_make_unique(&l->pixels);
    return true;
}

void px_doc_apply_selection(PxDocument *d, PxMask *mask, PxSelOp op) {
    if (mask && px_mask_is_empty(mask)) {
        px_mask_release(mask);
        mask = NULL;
    }
    switch (op) {
    case PX_SEL_REPLACE:
        set_selection(d, mask);
        return;
    case PX_SEL_ADD:
        if (!mask) return;
        if (!d->selection) {
            set_selection(d, mask);
            return;
        }
        break;
    case PX_SEL_SUBTRACT:
    case PX_SEL_INTERSECT:
        if (!d->selection) {
            px_mask_release(mask);
            return;
        }
        if (!mask) {
            if (op == PX_SEL_INTERSECT) set_selection(d, NULL);
            return;
        }
        break;
    }
    px_mask_make_unique(&d->selection);
    px_mask_combine(d->selection, mask, op);
    px_mask_release(mask);
    if (px_mask_is_empty(d->selection)) set_selection(d, NULL);
}

void px_doc_select_all(PxDocument *d) { set_selection(d, px_mask_new_full(d->width, d->height)); }

void px_doc_deselect(PxDocument *d) { set_selection(d, NULL); }

void px_doc_invert_selection(PxDocument *d) {
    if (!d->selection) {
        px_doc_select_all(d);
        return;
    }
    px_mask_make_unique(&d->selection);
    px_mask_invert(d->selection);
    if (px_mask_is_empty(d->selection)) set_selection(d, NULL);
}

bool px_doc_selection_bounds(const PxDocument *d, PxRect *out) {
    if (!d->selection) return false;
    return px_mask_bounds(d->selection, out);
}

bool px_doc_feather_selection(PxDocument *d, float radius) {
    if (!d->selection) return false;
    px_mask_make_unique(&d->selection);
    px_mask_feather(d->selection, radius);
    if (px_mask_is_empty(d->selection)) set_selection(d, NULL);
    return true;
}

bool px_doc_grow_selection(PxDocument *d, float pixels) {
    if (!d->selection) return false;
    px_mask_make_unique(&d->selection);
    px_mask_grow(d->selection, pixels);
    if (px_mask_is_empty(d->selection)) set_selection(d, NULL);
    return true;
}

bool px_doc_border_selection(PxDocument *d, float width) {
    if (!d->selection) return false;
    set_selection(d, px_mask_border(d->selection, width));
    return true;
}

/* Hierarquia por IDs estaveis; a ordem dos irmaos acompanha a lista. */
int px_doc_find_layer(const PxDocument *d, uint32_t id) {
    if (!id) return -1;
    for (int i = 0; i < d->layer_count; i++)
        if (d->layers[i].id == id) return i;
    return -1;
}

bool px_doc_is_descendant(const PxDocument *d, int index, uint32_t ancestor) {
    for (int depth = 0; index >= 0 && depth <= PX_GROUP_MAX_DEPTH; depth++) {
        uint32_t parent = d->layers[index].parent_id;
        if (!parent) return false;
        if (parent == ancestor) return true;
        index = px_doc_find_layer(d, parent);
    }
    return false;
}

int px_doc_layer_depth(const PxDocument *d, int index) {
    int depth = 0;
    while (index >= 0 && d->layers[index].parent_id && depth <= PX_GROUP_MAX_DEPTH) {
        index = px_doc_find_layer(d, d->layers[index].parent_id);
        depth++;
    }
    return depth;
}

bool px_doc_layer_locked(const PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count) return true;
    for (int depth = 0; index >= 0 && depth <= PX_GROUP_MAX_DEPTH; depth++) {
        if (d->layers[index].locked) return true;
        index = px_doc_find_layer(d, d->layers[index].parent_id);
    }
    return index >= 0;
}

static bool structure_besides_styles(const PxDocument *d) {
    for (int i = 0; i < d->layer_count; i++) {
        const PxLayer *l = &d->layers[i];
        /* camadas de preenchimento compõem como pixels; recorte e hierarquia, não */
        if ((l->kind != PX_LAYER_RASTER && l->kind != PX_LAYER_FILL) || l->parent_id || l->clipped) return true;
    }
    return false;
}

bool px_doc_has_structure(const PxDocument *d) {
    if (structure_besides_styles(d)) return true;
    for (int i = 0; i < d->layer_count; i++)
        if (px_style_active(d->layers[i].style)) return true; /* efeitos saem da camada: composição completa */
    return false;
}

bool px_doc_validate_structure(const PxDocument *d) {
    for (int i = 0; i < d->layer_count; i++) {
        const PxLayer *l = &d->layers[i];
        if (!l->id || l->id == UINT32_MAX || (unsigned)l->kind > PX_LAYER_KIND_LAST) return false;
        for (int j = 0; j < i; j++)
            if (d->layers[j].id == l->id) return false;
        if ((l->kind == PX_LAYER_ADJUSTMENT) != (l->adjustment != NULL)) return false;
        if ((l->kind == PX_LAYER_FILL) != (l->fill != NULL)) return false;
        if (l->fill && !px_fill_spec_valid(l->fill)) return false;
        if (l->path && (l->kind != PX_LAYER_FILL || l->path->count < 1)) return false;
        if (l->style && l->kind == PX_LAYER_ADJUSTMENT) return false;
        if (l->kind != PX_LAYER_RASTER && l->source) return false;
        if (l->smart && (l->kind != PX_LAYER_RASTER || l->source)) return false;
        if (l->kind == PX_LAYER_GROUP && l->mask) return false;
        int node = i, depth = 0;
        while (d->layers[node].parent_id) {
            node = px_doc_find_layer(d, d->layers[node].parent_id);
            if (node < 0 || node == i || d->layers[node].kind != PX_LAYER_GROUP || ++depth > PX_GROUP_MAX_DEPTH) return false;
        }
    }
    return true;
}

int px_doc_group_layer(PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count || px_doc_layer_locked(d, index)) return -1;
    for (int i = 0; i < d->layer_count; i++)
        if ((i == index || px_doc_is_descendant(d, i, d->layers[index].id)) && px_doc_layer_depth(d, i) >= PX_GROUP_MAX_DEPTH) return -1;
    PxLayer group = make_layer(d, px_raster_new(1, 1), 0, 0, "Grupo");
    group.kind = PX_LAYER_GROUP;
    group.parent_id = d->layers[index].parent_id;
    d->layers[index].parent_id = group.id;
    d->active = insert_layer(d, index + 1, group);
    return d->active;
}

bool px_doc_ungroup(PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count || d->layers[index].kind != PX_LAYER_GROUP || px_doc_layer_locked(d, index)) return false;
    PxLayer *g = &d->layers[index];
    if (!g->visible || g->opacity != 1.0f || g->blend != PX_BLEND_NORMAL || g->mask || d->layer_count <= 1) return false;
    uint32_t id = g->id, parent = g->parent_id;
    for (int i = 0; i < d->layer_count; i++)
        if (d->layers[i].parent_id == id) d->layers[i].parent_id = parent;
    release_layer(g);
    remove_slot(d, index);
    d->active = px_clampi(index - 1, 0, d->layer_count - 1);
    return true;
}

bool px_doc_reparent(PxDocument *d, int index, uint32_t parent_id) {
    if (index < 0 || index >= d->layer_count || px_doc_layer_locked(d, index)) return false;
    PxLayer *l = &d->layers[index];
    if (l->parent_id == parent_id || l->id == parent_id) return false;
    int parent = px_doc_find_layer(d, parent_id);
    if (parent_id && (parent < 0 || d->layers[parent].kind != PX_LAYER_GROUP || px_doc_layer_locked(d, parent) || px_doc_is_descendant(d, parent, l->id))) return false;
    uint32_t old = l->parent_id;
    l->parent_id = parent_id;
    if (!px_doc_validate_structure(d)) {
        l->parent_id = old;
        return false;
    }
    return true;
}

int px_doc_add_adjustment(PxDocument *d, const PxEffect *fx) {
    if (!fx || fx->kind < 0 || fx->kind >= PX_FX_FIRST_FILTER) return -1;
    int i = px_doc_add_layer(d, px_effect_name(fx->kind));
    PxLayer *l = &d->layers[i];
    l->kind = PX_LAYER_ADJUSTMENT;
    l->adjustment = px_malloc(sizeof *l->adjustment);
    *l->adjustment = *fx;
    if (d->selection) l->mask = px_mask_retain(d->selection);
    return i;
}

/* ---------------------------------------------------------------------------
 * Máscara de recorte e camadas de preenchimento (especificacao/17)
 * ------------------------------------------------------------------------- */

int px_doc_clip_base(const PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count || !d->layers[index].clipped) return -1;
    uint32_t parent = d->layers[index].parent_id;
    for (int i = index - 1; i >= 0; --i) {
        const PxLayer *l = &d->layers[i];
        if (l->parent_id != parent) continue; /* filhos de outros grupos ficam intercalados */
        if (l->clipped) continue;
        return l->kind == PX_LAYER_ADJUSTMENT ? -1 : i;
    }
    return -1;
}

bool px_doc_is_clip_base(const PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count || d->layers[index].clipped ||
        d->layers[index].kind == PX_LAYER_ADJUSTMENT)
        return false;
    uint32_t parent = d->layers[index].parent_id;
    for (int i = index + 1; i < d->layer_count; ++i)
        if (d->layers[i].parent_id == parent) return d->layers[i].clipped;
    return false;
}

/* Pixels da camada de preenchimento `index` gerados de novo, cobrindo a tela (a máscara acompanha). */
static void render_fill(PxDocument *d, int index) {
    PxLayer *l = &d->layers[index];
    px_doc_grow_layer_to_canvas(d, index);
    px_raster_make_unique(&l->pixels);
    px_fill_spec_render(l->fill, l->pixels, l->x, l->y, d->width, d->height);
    if (!l->path) return;
    PxMask *cover = px_mask_new(l->pixels->width, l->pixels->height);
    px_path_fill_mask(l->path, cover, 0.0f, 0.0f);
    const size_t n = (size_t)cover->width * (size_t)cover->height;
    uint8_t *p = l->pixels->data;
    for (size_t i = 0; i < n; ++i) p[i * 4 + 3] = (uint8_t)((p[i * 4 + 3] * cover->data[i] + 127) / 255);
    px_mask_release(cover);
}

int px_doc_add_fill_layer(PxDocument *d, const PxFillSpec *spec, const char *name) {
    if (!spec || !px_fill_spec_valid(spec)) return -1;
    int i = px_doc_add_layer(d, name                           ? name
                                : spec->kind == PX_FILL_SOLID    ? "Cor sólida"
                                : spec->kind == PX_FILL_PATTERN  ? "Preenchimento de padrão"
                                                                 : "Preenchimento de degradê");
    PxLayer *l = &d->layers[i];
    l->kind = PX_LAYER_FILL;
    l->fill = px_malloc(sizeof *l->fill);
    px_fill_spec_copy(l->fill, spec);
    if (d->selection) l->mask = px_mask_retain(d->selection); /* camada e seleção têm o tamanho da tela */
    render_fill(d, i);
    return i;
}

bool px_doc_set_fill(PxDocument *d, int index, const PxFillSpec *spec) {
    if (index < 0 || index >= d->layer_count || !spec || !px_fill_spec_valid(spec)) return false;
    PxLayer *l = &d->layers[index];
    if (l->kind != PX_LAYER_FILL) return false;
    PxFillSpec copy;
    px_fill_spec_copy(&copy, spec); /* antes de soltar o antigo: spec pode ser a própria especificação */
    px_fill_spec_clear(l->fill);
    *l->fill = copy;
    render_fill(d, index);
    return true;
}

void px_doc_refresh_fills(PxDocument *d) {
    for (int i = 0; i < d->layer_count; ++i)
        if (d->layers[i].kind == PX_LAYER_FILL) render_fill(d, i);
}

int px_doc_add_shape_layer(PxDocument *d, const PxFillSpec *spec, const PxPath *path, const char *name) {
    if (!spec || !px_fill_spec_valid(spec) || !path || path->count < 1) return -1;
    int i = px_doc_add_layer(d, name ? name : "Forma");
    PxLayer *l = &d->layers[i];
    PxPath *local = px_path_translated(path, -l->x, -l->y);
    if (!local) {
        px_doc_delete_layer(d, i);
        return -1;
    }
    l->kind = PX_LAYER_FILL;
    l->fill = px_malloc(sizeof *l->fill);
    px_fill_spec_copy(l->fill, spec);
    l->path = local;
    render_fill(d, i);
    return i;
}

bool px_doc_set_shape_path(PxDocument *d, int index, const PxPath *path) {
    if (index < 0 || index >= d->layer_count || !path || path->count < 1) return false;
    PxLayer *l = &d->layers[index];
    if (l->kind != PX_LAYER_FILL) return false;
    PxPath *local = px_path_translated(path, -l->x, -l->y);
    if (!local) return false;
    px_path_release(l->path);
    l->path = local;
    render_fill(d, index);
    return true;
}

PxPath *px_doc_shape_path(const PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count || !d->layers[index].path) return NULL;
    const PxLayer *l = &d->layers[index];
    return px_path_translated(l->path, l->x, l->y);
}

/* Depois de cortar, girar, espelhar ou mudar o tamanho: preenchimentos cobrem a tela nova. */
static void adjust_extras_after_geometry(PxDocument *d) { px_doc_refresh_fills(d); }

/* ---------------------------------------------------------------------------
 * Guias e canais alfa
 * ------------------------------------------------------------------------- */

static bool guide_position_ok(float position) {
    return isfinite(position) && position >= -(float)PX_LAYER_OFFSET_LIMIT && position <= (float)PX_LAYER_OFFSET_LIMIT;
}

int px_doc_add_guide(PxDocument *d, bool vertical, float position) {
    if (d->guide_count >= PX_GUIDES_MAX || !guide_position_ok(position)) return -1;
    d->guides[d->guide_count] = (PxGuide){vertical, position};
    return d->guide_count++;
}

bool px_doc_move_guide(PxDocument *d, int index, float position) {
    if (index < 0 || index >= d->guide_count || !guide_position_ok(position)) return false;
    d->guides[index].position = position;
    return true;
}

bool px_doc_remove_guide(PxDocument *d, int index) {
    if (index < 0 || index >= d->guide_count) return false;
    memmove(&d->guides[index], &d->guides[index + 1], (size_t)(d->guide_count - index - 1) * sizeof(PxGuide));
    d->guide_count--;
    return true;
}

int px_doc_add_channel(PxDocument *d, const char *name, PxMask *mask) {
    if (!mask || d->channel_count >= PX_CHANNELS_MAX || mask->width != d->width || mask->height != d->height) {
        px_mask_release(mask);
        return -1;
    }
    PxChannel *c = &d->channels[d->channel_count];
    if (name && name[0]) px_strlcpy(c->name, name, sizeof c->name);
    else snprintf(c->name, sizeof c->name, "Alfa %d", d->channel_count + 1);
    c->mask = mask;
    return d->channel_count++;
}

bool px_doc_remove_channel(PxDocument *d, int index) {
    if (index < 0 || index >= d->channel_count) return false;
    px_mask_release(d->channels[index].mask);
    memmove(&d->channels[index], &d->channels[index + 1],
            (size_t)(d->channel_count - index - 1) * sizeof(PxChannel));
    d->channel_count--;
    return true;
}

/* ---------------------------------------------------------------------------
 * Estilos de camada (especificacao/23)
 * ------------------------------------------------------------------------- */

bool px_doc_set_style(PxDocument *d, int index, const PxLayerStyle *style) {
    if (index < 0 || index >= d->layer_count) return false;
    PxLayer *l = &d->layers[index];
    if (l->kind == PX_LAYER_ADJUSTMENT) return false;
    if (!style || !px_style_active(style)) {
        free(l->style);
        l->style = NULL;
        return true;
    }
    if (!l->style) l->style = px_malloc(sizeof *l->style);
    *l->style = *style;
    return true;
}

bool px_doc_bake_style(PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count) return false;
    PxLayer *l = &d->layers[index];
    if (!px_style_active(l->style) || (l->kind != PX_LAYER_RASTER && l->kind != PX_LAYER_FILL)) return false;
    const int reach = px_style_reach(l->style);
    const PxRect lr = px_layer_rect(l);
    PxRect out = px_rect(lr.x - reach, lr.y - reach, lr.w + 2 * reach, lr.h + 2 * reach);
    if (out.w > PX_MAX_DIM || out.h > PX_MAX_DIM) /* camada enorme: o que passa muito da tela não aparece */
        out = px_rect_intersect(out, px_rect(-reach, -reach, d->width + 2 * reach, d->height + 2 * reach));
    if (px_rect_is_empty(out) || out.w > PX_MAX_DIM || out.h > PX_MAX_DIM) return false;
    PxRaster *baked = px_raster_new(out.w, out.h);
    PxLayer plain = *l;
    plain.opacity = 1.0f;
    plain.blend = PX_BLEND_NORMAL;
    px_style_composite(&plain, px_style_bounds(l), baked, out, false);
    make_plain(l, baked, px_layer_offset_clamp(out.x, out.w), px_layer_offset_clamp(out.y, out.h));
    return true;
}
