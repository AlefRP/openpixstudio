#include "io/px_opx.h"
#include "io/px_file.h"
#include "io/px_image.h"
#include "core/px_effect.h"
#include "core/px_fill.h"
#include "core/px_smart.h"
#include "core/px_style.h"
#include <math.h>

#include <stdlib.h>
#include <string.h>

#define OPX_MAGIC "OPX1"
/* Assinaturas gravadas antes das mudanças de nome (PhotoX → Alpha Pix → OpenPix
 * Studio); só leitura: um projeto antigo abre e é gravado de volta como .opx. */
static const char *const OPX_LEGACY_MAGIC[] = {"APX1", "PHX1"};
/*
 * Versões do formato (especificacao/09 e 15):
 *   1 — camadas de pixels e seleção;
 *   2 — acrescenta, por camada, a máscara e os dados de origem (camada de texto);
 *   3 — grupos e camadas de ajuste;
 *   4 — máscara de recorte, camadas de preenchimento, guias e canais alfa (especificacao/17);
 *   5 — degradê com várias paradas e preenchimento de padrão nas camadas de preenchimento (especificacao/19);
 *   6 — camada de ajuste com mais de 8 parâmetros: u32 com a quantidade e os valores (especificacao/22);
 *   7 — estilo de camada: u8 (tem estilo) e, se tiver, u32 com a quantidade e os valores (especificacao/23);
 *   8 — caminho das camadas de forma (especificacao/26);
 *   9 — objeto inteligente: u8 por camada e, se tiver, os 8 cantos em f64, largura, altura e
 *       o original em PNG (especificacao/32).
 * A gravação usa a versão mais antiga capaz de representar o documento, para
 * que projetos simples continuem abrindo em versões anteriores do programa.
 */
#define OPX_VERSION_BASE 1u
#define OPX_VERSION_LAYER_EXTRAS 2u
#define OPX_VERSION_STRUCTURE 3u
#define OPX_VERSION_COMPOSITION 4u
#define OPX_VERSION_FILL_EXTRAS 5u
#define OPX_VERSION_WIDE_PARAMS 6u
#define OPX_VERSION_STYLES 7u
#define OPX_VERSION_SHAPES 8u /* caminho das camadas de forma (especificacao/26) */
#define OPX_VERSION_SMART 9u  /* objeto inteligente (especificacao/32) */
#define OPX_VERSION_LATEST OPX_VERSION_SMART
#define OPX_MAX_STYLE_VALUES 4096u /* versões futuras podem acrescentar valores; estes leem os conhecidos */
#define OPX_LEGACY_PARAMS 8 /* versões 3–5: sempre 8 valores por ajuste */
#define OPX_FLAG_SELECTION 1u
#define OPX_LAYER_CLIPPED 1u /* byte de opções de camada da versão 4 */
#define OPX_LAYER_LINKED 2u  /* versão 5: segue o número do vínculo (u32, especificacao/21) */
#define OPX_MAX_LAYERS 10000u
#define OPX_MAX_NAME 1024u
#define OPX_MAX_SOURCE (4u * 1024u * 1024u)

/* Bits do byte de extras de cada camada (versão 2). */
#define OPX_LAYER_HAS_MASK 1u
#define OPX_LAYER_MASK_ENABLED 2u
#define OPX_LAYER_HAS_SOURCE 4u

/* ---------------------------------------------------------------------------
 * Escrita: buffer que cresce, inteiros em little-endian
 * ------------------------------------------------------------------------- */

typedef struct Writer {
    uint8_t *data;
    size_t size, cap;
} Writer;

static void put(Writer *w, const void *p, size_t n) {
    if (w->size + n > w->cap) {
        size_t cap = w->cap ? w->cap * 2 : 65536;
        while (cap < w->size + n) cap *= 2;
        w->data = px_realloc(w->data, cap);
        w->cap = cap;
    }
    memcpy(w->data + w->size, p, n);
    w->size += n;
}

static void put_u8(Writer *w, uint8_t v) { put(w, &v, 1); }

static void put_u32(Writer *w, uint32_t v) {
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    put(w, b, 4);
}

static void put_f32(Writer *w, float v) {
    uint32_t u;
    memcpy(&u, &v, 4);
    put_u32(w, u);
}

static void put_f64(Writer *w, double v) {
    uint64_t u;
    memcpy(&u, &v, 8);
    put_u32(w, (uint32_t)u);
    put_u32(w, (uint32_t)(u >> 32));
}

static void put_blob(Writer *w, const void *p, size_t n) {
    put_u32(w, (uint32_t)n);
    put(w, p, n);
}

static void put_str(Writer *w, const char *s) { put_blob(w, s, strlen(s)); }

static bool put_png(Writer *w, const uint8_t *pixels, int width, int height, int comp) {
    uint8_t *png;
    size_t len;
    if (!px_png_encode(pixels, width, height, comp, &png, &len)) return false;
    put_blob(w, png, len);
    free(png);
    return true;
}

/* Especificação de preenchimento da versão 4; cores e medidas em float, prontas para 16 bits.
 * Na versão 5 seguem as paradas do degradê (0 = só as duas cores) e o padrão em PNG. */
static bool put_fill(Writer *w, const PxFillSpec *f, uint32_t version) {
    put_u8(w, (uint8_t)f->kind);
    put_u8(w, (uint8_t)f->gradient);
    put_u8(w, f->reverse ? 1 : 0);
    for (int i = 0; i < 4; ++i) put_f32(w, f->color[i]);
    for (int i = 0; i < 4; ++i) put_f32(w, f->color2[i]);
    put_f32(w, f->angle);
    put_f32(w, f->scale);
    if (version < OPX_VERSION_FILL_EXTRAS) return true;
    put_u8(w, (uint8_t)f->stops.count);
    for (int i = 0; i < f->stops.count; ++i) {
        put_f32(w, f->stops.stops[i].position);
        for (int c = 0; c < 4; ++c) put_f32(w, f->stops.stops[i].color[c]);
    }
    put_u8(w, f->pattern ? 1 : 0);
    return !f->pattern || put_png(w, f->pattern->data, f->pattern->width, f->pattern->height, 4);
}

/* A versão 4 só guarda o degradê de duas cores e não tem padrão. */
static bool needs_fill_extras(const PxLayer *l) {
    return l->kind == PX_LAYER_FILL && l->fill && (l->fill->stops.count || l->fill->kind == PX_FILL_PATTERN);
}

bool px_opx_encode(const PxDocument *d, uint8_t **data, size_t *size) {
    if (!data || !size) return false;
    *data = NULL;
    *size = 0;
    if (!d || !px_doc_validate_structure(d)) return false;
    uint32_t version = OPX_VERSION_BASE;
    for (int i = 0; i < d->layer_count; ++i) {
        const PxLayer *l = &d->layers[i];
        uint32_t needed = OPX_VERSION_BASE;
        if (l->mask || l->source) needed = OPX_VERSION_LAYER_EXTRAS;
        if (l->kind != PX_LAYER_RASTER || l->parent_id) needed = OPX_VERSION_STRUCTURE;
        if (l->kind == PX_LAYER_FILL || l->clipped) needed = OPX_VERSION_COMPOSITION;
        if (needs_fill_extras(l) || l->link) needed = OPX_VERSION_FILL_EXTRAS;
        if (l->adjustment && px_effect_info(l->adjustment->kind)->param_count > OPX_LEGACY_PARAMS)
            needed = OPX_VERSION_WIDE_PARAMS;
        if (px_style_active(l->style)) needed = OPX_VERSION_STYLES;
        if (l->path) needed = OPX_VERSION_SHAPES;
        if (l->smart) needed = OPX_VERSION_SMART;
        if (needed > version) version = needed;
        if (l->source && l->source->size > OPX_MAX_SOURCE) return false;
    }
    if ((d->guide_count || d->channel_count) && version < OPX_VERSION_COMPOSITION) version = OPX_VERSION_COMPOSITION;
    Writer w = {0};
    bool ok = true;
    put(&w, OPX_MAGIC, 4);
    put_u32(&w, version);
    put_u32(&w, (uint32_t)d->width);
    put_u32(&w, (uint32_t)d->height);
    put_f32(&w, d->ppi);
    put_u32(&w, (uint32_t)d->layer_count);
    put_u32(&w, (uint32_t)d->active);
    put_u32(&w, d->selection ? OPX_FLAG_SELECTION : 0u);
    for (int i = 0; i < d->layer_count && ok; ++i) {
        const PxLayer *l = &d->layers[i];
        put_str(&w, l->name);
        put_u8(&w, l->visible ? 1 : 0);
        put_u8(&w, l->locked ? 1 : 0);
        put_str(&w, px_blend_id(l->blend));
        put_f32(&w, l->opacity);
        put_u32(&w, (uint32_t)l->x);
        put_u32(&w, (uint32_t)l->y);
        put_u32(&w, (uint32_t)l->pixels->width);
        put_u32(&w, (uint32_t)l->pixels->height);
        ok = put_png(&w, l->pixels->data, l->pixels->width, l->pixels->height, 4);
        if (!ok || version < OPX_VERSION_LAYER_EXTRAS) continue;
        uint8_t extras = 0;
        if (l->mask) extras |= OPX_LAYER_HAS_MASK;
        if (l->mask_enabled) extras |= OPX_LAYER_MASK_ENABLED;
        if (l->source) extras |= OPX_LAYER_HAS_SOURCE;
        put_u8(&w, extras);
        if (l->mask) { /* a máscara tem sempre o tamanho do raster da camada */
            put_u8(&w, l->mask_default);
            ok = put_png(&w, l->mask->data, l->mask->width, l->mask->height, 1);
        }
        if (l->source) put_blob(&w, l->source->text, l->source->size);
        if (version >= OPX_VERSION_STRUCTURE) {
            put_u32(&w, l->id);
            put_u32(&w, l->parent_id);
            put_u8(&w, (uint8_t)l->kind);
            if (l->adjustment) {
                const PxEffect *fx = l->adjustment;
                const PxEffectInfo *info = px_effect_info(fx->kind);
                put_str(&w, info->id);
                int values = OPX_LEGACY_PARAMS;
                if (version >= OPX_VERSION_WIDE_PARAMS) {
                    values = info->param_count;
                    put_u32(&w, (uint32_t)values);
                }
                for (int j = 0; j < values; j++) put_f32(&w, fx->v[j]);
                for (int c = 0; c < PX_CURVE_CHANNELS; c++) {
                    put_u32(&w, (uint32_t)fx->curve[c].count);
                    for (int j = 0; j < fx->curve[c].count; j++) {
                        put_f32(&w, fx->curve[c].x[j]);
                        put_f32(&w, fx->curve[c].y[j]);
                    }
                }
                put_u32(&w, fx->seed);
                put(&w, &fx->fg, 4);
                put(&w, &fx->bg, 4);
            }
        }
        if (version >= OPX_VERSION_COMPOSITION) {
            bool linked = l->link && version >= OPX_VERSION_FILL_EXTRAS;
            put_u8(&w, (uint8_t)((l->clipped ? OPX_LAYER_CLIPPED : 0u) | (linked ? OPX_LAYER_LINKED : 0u)));
            if (linked) put_u32(&w, l->link);
            if (l->kind == PX_LAYER_FILL && ok) ok = put_fill(&w, l->fill, version);
        }
        if (version >= OPX_VERSION_STYLES) {
            const bool styled = px_style_active(l->style);
            put_u8(&w, styled ? 1 : 0);
            if (styled) {
                float values[PX_STYLE_VALUES];
                px_style_to_values(l->style, values);
                put_u32(&w, PX_STYLE_VALUES);
                for (int j = 0; j < PX_STYLE_VALUES; ++j) put_f32(&w, values[j]);
            }
        }
        if (version >= OPX_VERSION_SHAPES && l->kind == PX_LAYER_FILL) {
            put_u8(&w, l->path ? 1 : 0);
            if (l->path) {
                const size_t n = px_path_encoded_size(l->path);
                float *values = px_malloc(n * sizeof(float));
                px_path_encode(l->path, values);
                put_u32(&w, (uint32_t)n);
                for (size_t j = 0; j < n; ++j) put_f32(&w, values[j]);
                free(values);
            }
        }
        if (version >= OPX_VERSION_SMART && ok) {
            put_u8(&w, l->smart ? 1 : 0);
            if (l->smart) {
                const PxRaster *o = l->smart->original;
                for (int j = 0; j < 8; ++j) put_f64(&w, l->smart->quad[j]);
                put_u32(&w, (uint32_t)o->width);
                put_u32(&w, (uint32_t)o->height);
                ok = put_png(&w, o->data, o->width, o->height, 4);
            }
        }
    }
    if (ok && d->selection) ok = put_png(&w, d->selection->data, d->selection->width, d->selection->height, 1);
    if (ok && version >= OPX_VERSION_COMPOSITION) {
        put_u32(&w, (uint32_t)d->guide_count);
        for (int i = 0; i < d->guide_count; ++i) {
            put_u8(&w, d->guides[i].vertical ? 1 : 0);
            put_f32(&w, d->guides[i].position);
        }
        put_u32(&w, (uint32_t)d->channel_count);
        for (int i = 0; i < d->channel_count && ok; ++i) {
            const PxChannel *c = &d->channels[i];
            put_str(&w, c->name);
            ok = put_png(&w, c->mask->data, c->mask->width, c->mask->height, 1);
        }
    }
    if (!ok) {
        free(w.data);
        return false;
    }
    *data = w.data;
    *size = w.size;
    return true;
}

/* ---------------------------------------------------------------------------
 * Leitura: cada acesso confere se ainda há bytes; ao primeiro erro, ok = false
 * ------------------------------------------------------------------------- */

typedef struct Reader {
    const uint8_t *p;
    size_t size, pos;
    bool ok;
} Reader;

static const uint8_t *take(Reader *r, size_t n) {
    if (!r->ok || n > r->size - r->pos) {
        r->ok = false;
        return NULL;
    }
    const uint8_t *p = r->p + r->pos;
    r->pos += n;
    return p;
}

static uint8_t get_u8(Reader *r) {
    const uint8_t *p = take(r, 1);
    return p ? p[0] : 0;
}

static uint32_t get_u32(Reader *r) {
    const uint8_t *p = take(r, 4);
    return p ? (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24 : 0;
}

static float get_f32(Reader *r) {
    uint32_t u = get_u32(r);
    float v;
    memcpy(&v, &u, 4);
    return v;
}

static double get_f64(Reader *r) {
    const uint64_t low = get_u32(r), high = get_u32(r);
    const uint64_t u = low | high << 32;
    double v;
    memcpy(&v, &u, 8);
    return v;
}

static const uint8_t *get_blob(Reader *r, size_t *len, size_t max_len) {
    uint32_t n = get_u32(r);
    if (n > max_len) r->ok = false;
    *len = n;
    return take(r, n);
}

static void get_str(Reader *r, char *out, size_t out_size) {
    size_t n = 0;
    const uint8_t *p = get_blob(r, &n, OPX_MAX_NAME);
    out[0] = '\0';
    if (!p) return;
    char tmp[OPX_MAX_NAME + 1];
    memcpy(tmp, p, n);
    tmp[n] = '\0';
    px_strlcpy(out, tmp, out_size);
}

/* Máscara e dados de origem de uma camada (versão 2). `total` acumula os bytes de
 * rasters e máscaras já alocados; o orçamento é conferido antes de cada alocação. */
static bool read_layer_extras(Reader *r, PxLayer *l, size_t *total) {
    uint8_t extras = get_u8(r);
    if (!r->ok) return false;
    l->mask_enabled = (extras & OPX_LAYER_MASK_ENABLED) != 0;
    if (extras & OPX_LAYER_HAS_MASK) {
        uint8_t mask_default = get_u8(r);
        size_t png_len = 0;
        const uint8_t *png = get_blob(r, &png_len, r->size);
        if (!png) return false;
        size_t bytes = (size_t)l->pixels->width * (size_t)l->pixels->height; /* a máscara tem sempre o tamanho do raster da camada */
        if (!px_budget_allows(*total + bytes)) return false; /* não cabe no orçamento: falha como arquivo inválido */
        int w = 0, h = 0;
        uint8_t *gray = px_png_decode(png, png_len, 1, &w, &h);
        if (!gray || w != l->pixels->width || h != l->pixels->height) {
            free(gray);
            return false;
        }
        *total += bytes;
        l->mask = px_mask_new(w, h);
        memcpy(l->mask->data, gray, (size_t)w * (size_t)h);
        free(gray);
        l->mask_default = mask_default ? 255 : 0;
    }
    if (extras & OPX_LAYER_HAS_SOURCE) {
        size_t n = 0;
        const uint8_t *text = get_blob(r, &n, OPX_MAX_SOURCE);
        if (!text || memchr(text, '\0', n) != NULL) return false; /* texto não tem byte zero no meio */
        char *copy = px_malloc(n + 1);
        memcpy(copy, text, n);
        copy[n] = '\0';
        px_layer_set_source(l, copy);
        free(copy);
    }
    if (!l->mask) { /* sem máscara, os campos dela ficam nos valores de uma camada nova */
        l->mask_enabled = true;
        l->mask_default = 255;
    }
    return true;
}

static bool read_fill(Reader *r, PxLayer *l, uint32_t version) {
    PxFillSpec f;
    memset(&f, 0, sizeof f);
    f.kind = (PxFillKind)get_u8(r);
    f.gradient = (PxGradientKind)get_u8(r);
    uint8_t reverse = get_u8(r);
    for (int i = 0; i < 4; ++i) f.color[i] = get_f32(r);
    for (int i = 0; i < 4; ++i) f.color2[i] = get_f32(r);
    f.angle = get_f32(r);
    f.scale = get_f32(r);
    f.reverse = reverse != 0;
    if (!r->ok || reverse > 1) return false;
    if (version >= OPX_VERSION_FILL_EXTRAS) {
        uint8_t count = get_u8(r);
        if (!r->ok || count == 1 || count > PX_GRADIENT_MAX_STOPS) return false;
        f.stops.count = count;
        for (int i = 0; i < count; ++i) {
            f.stops.stops[i].position = get_f32(r);
            for (int c = 0; c < 4; ++c) f.stops.stops[i].color[c] = get_f32(r);
        }
        uint8_t has_pattern = get_u8(r);
        if (!r->ok || has_pattern > 1) return false;
        if (has_pattern) {
            size_t png_len = 0;
            const uint8_t *png = get_blob(r, &png_len, r->size);
            int w = 0, h = 0;
            uint8_t *pixels = r->ok ? px_png_decode(png, png_len, 4, &w, &h) : NULL;
            if (!pixels) return false;
            f.pattern = px_raster_from_rgba(w, h, pixels);
            free(pixels);
        }
    }
    if (!px_fill_spec_valid(&f)) {
        px_fill_spec_clear(&f);
        return false;
    }
    l->fill = px_malloc(sizeof *l->fill);
    *l->fill = f; /* assume o padrão lido */
    return true;
}

/* Byte de opções e, nas camadas de preenchimento, a especificação (versão 4). */
static bool read_composition(Reader *r, PxLayer *l, uint32_t version) {
    uint8_t options = get_u8(r);
    unsigned known = OPX_LAYER_CLIPPED | (version >= OPX_VERSION_FILL_EXTRAS ? OPX_LAYER_LINKED : 0u);
    if (!r->ok || (options & ~known)) return false;
    l->clipped = (options & OPX_LAYER_CLIPPED) != 0;
    if (options & OPX_LAYER_LINKED) {
        l->link = get_u32(r);
        if (!r->ok || !l->link) return false;
    }
    return l->kind != PX_LAYER_FILL || read_fill(r, l, version);
}

static bool read_structure(Reader *r, PxLayer *l, uint32_t version) {
    l->id = get_u32(r);
    l->parent_id = get_u32(r);
    l->kind = (PxLayerKind)get_u8(r);
    unsigned last_kind = version >= OPX_VERSION_COMPOSITION ? PX_LAYER_KIND_LAST : PX_LAYER_ADJUSTMENT;
    if (!r->ok || (unsigned)l->kind > last_kind) return false;
    if (l->kind != PX_LAYER_ADJUSTMENT) return version < OPX_VERSION_COMPOSITION || read_composition(r, l, version);
    char id[64];
    get_str(r, id, sizeof id);
    PxEffectKind kind = px_effect_from_id(id);
    if (kind < 0 || kind >= PX_FX_FIRST_FILTER) return false;
    l->adjustment = px_malloc(sizeof *l->adjustment);
    PxEffect *fx = l->adjustment;
    px_effect_init(fx, kind);
    const PxEffectInfo *info = px_effect_info(kind);
    uint32_t values = OPX_LEGACY_PARAMS;
    if (version >= OPX_VERSION_WIDE_PARAMS) values = get_u32(r);
    if (!r->ok || values > PX_FX_MAX_PARAMS) return false;
    for (int i = 0; i < (int)values; i++) {
        float value = get_f32(r);
        if (!isfinite(value)) return false;
        if (i < info->param_count && (value < info->params[i].min || value > info->params[i].max)) return false;
        fx->v[i] = value;
    }
    for (int c = 0; c < PX_CURVE_CHANNELS; c++) {
        uint32_t count = get_u32(r);
        if (count < 2 || count > PX_CURVE_MAX_POINTS) return false;
        fx->curve[c].count = (int)count;
        for (uint32_t i = 0; i < count; i++) {
            float x = get_f32(r), y = get_f32(r);
            if (!isfinite(x) || !isfinite(y) || x < 0 || x > 1 || y < 0 || y > 1 || (i && x <= fx->curve[c].x[i - 1])) return false;
            fx->curve[c].x[i] = x;
            fx->curve[c].y[i] = y;
        }
    }
    fx->seed = get_u32(r);
    const uint8_t *colors = take(r, 8);
    if (!colors) return false;
    memcpy(&fx->fg, colors, 4);
    memcpy(&fx->bg, colors + 4, 4);
    return r->ok && (version < OPX_VERSION_COMPOSITION || read_composition(r, l, version));
}

/* Versão 7: estilo de camada; os números passam pela mesma validação da ABI. */
static bool read_style(Reader *r, PxLayer *l) {
    uint8_t styled = get_u8(r);
    if (!r->ok || styled > 1) return false;
    if (!styled) return true;
    uint32_t count = get_u32(r);
    if (!r->ok || count < PX_STYLE_VALUES || count > OPX_MAX_STYLE_VALUES) return false;
    float *values = px_malloc((size_t)count * sizeof(float));
    for (uint32_t i = 0; i < count; ++i) values[i] = get_f32(r);
    PxLayerStyle style;
    bool ok = r->ok && px_style_from_values(&style, values, (int)count) && l->kind != PX_LAYER_ADJUSTMENT;
    free(values);
    if (ok && px_style_active(&style)) {
        l->style = px_malloc(sizeof *l->style);
        *l->style = style;
    }
    return ok;
}

/* Caminho da camada de forma (versão 8), em coordenadas do raster. */
static bool read_shape(Reader *r, PxLayer *l) {
    const uint8_t has_path = get_u8(r);
    if (!r->ok || has_path > 1) return false;
    if (!has_path) return true;
    const uint32_t n = get_u32(r);
    if (!r->ok || n < 2 || n > PX_PATH_MAX_VALUES || (size_t)n * 4u > r->size - r->pos) return false;
    float *values = px_malloc((size_t)n * sizeof(float));
    for (uint32_t i = 0; i < n; ++i) values[i] = get_f32(r);
    l->path = r->ok ? px_path_decode(values, n) : NULL;
    free(values);
    return l->path != NULL;
}

/* Objeto inteligente (versão 9): cantos e original; só em camada de pixels sem texto. */
static bool read_smart(Reader *r, PxLayer *l, size_t *total) {
    const uint8_t has_smart = get_u8(r);
    if (!r->ok || has_smart > 1) return false;
    if (!has_smart) return true;
    if (l->kind != PX_LAYER_RASTER || l->source) return false;
    double quad[8];
    for (int i = 0; i < 8; ++i) quad[i] = get_f64(r);
    const uint32_t rw = get_u32(r), rh = get_u32(r);
    size_t png_len = 0;
    const uint8_t *png = get_blob(r, &png_len, r->size);
    if (!r->ok || rw < 1 || rh < 1 || rw > PX_MAX_DIM || rh > PX_MAX_DIM) return false;
    const size_t bytes = (size_t)rw * (size_t)rh * 4u;
    if (!px_budget_allows(*total + bytes)) return false;
    int w = 0, h = 0;
    uint8_t *pixels = px_png_decode(png, png_len, 4, &w, &h);
    if (!pixels || (uint32_t)w != rw || (uint32_t)h != rh) {
        free(pixels);
        return false;
    }
    *total += bytes;
    PxRaster *original = px_raster_from_rgba(w, h, pixels);
    free(pixels);
    l->smart = px_smart_new(original, quad); /* confere os cantos (finitos, dentro da faixa) */
    px_raster_release(original);
    return l->smart != NULL;
}

static bool read_layer(Reader *r, PxDocument *d, uint32_t version, size_t *total) {
    char name[PX_LAYER_NAME_MAX], blend[64];
    get_str(r, name, sizeof name);
    bool visible = get_u8(r) != 0;
    bool locked = get_u8(r) != 0;
    get_str(r, blend, sizeof blend);
    float opacity = get_f32(r);
    int32_t x = (int32_t)get_u32(r), y = (int32_t)get_u32(r);
    uint32_t rw = get_u32(r), rh = get_u32(r);
    size_t png_len = 0;
    const uint8_t *png = get_blob(r, &png_len, r->size);
    if (!r->ok) return false;
    /* dimensões declaradas no arquivo: fora do limite a decodificação falharia do
     * mesmo jeito; com elas em ordem, o orçamento é conferido antes de alocar */
    if (rw > PX_MAX_DIM || rh > PX_MAX_DIM) return false;
    size_t bytes = (size_t)rw * (size_t)rh * 4u;
    if (!px_budget_allows(*total + bytes)) return false; /* não cabe no orçamento: falha como arquivo inválido */
    int w = 0, h = 0;
    uint8_t *pixels = px_png_decode(png, png_len, 4, &w, &h);
    if (!pixels || (uint32_t)w != rw || (uint32_t)h != rh) {
        free(pixels);
        return false;
    }
    *total += bytes;
    /* posição trazida para a faixa do editor: um valor absurdo no arquivo não chega à aritmética de retângulos */
    int idx = px_doc_push_layer(d, px_raster_from_rgba(w, h, pixels), px_layer_offset_clamp(x, w),
                                px_layer_offset_clamp(y, h), name);
    free(pixels);
    PxLayer *l = &d->layers[idx];
    l->visible = visible;
    l->locked = locked;
    l->blend = px_blend_from_id(blend);
    if (!isfinite(opacity)) return false;
    l->opacity = px_clamp01(opacity);
    if (version >= OPX_VERSION_LAYER_EXTRAS && !read_layer_extras(r, l, total)) return false;
    if (version >= OPX_VERSION_STRUCTURE && !read_structure(r, l, version)) return false;
    if (version >= OPX_VERSION_STYLES && !read_style(r, l)) return false;
    if (version >= OPX_VERSION_SHAPES && l->kind == PX_LAYER_FILL && !read_shape(r, l)) return false;
    return version < OPX_VERSION_SMART || read_smart(r, l, total);
}

static bool read_selection(Reader *r, PxDocument *d, size_t *total) {
    size_t png_len = 0;
    const uint8_t *png = get_blob(r, &png_len, r->size);
    if (!png) return false;
    size_t bytes = (size_t)d->width * (size_t)d->height; /* a seleção tem sempre o tamanho do documento */
    if (!px_budget_allows(*total + bytes)) return false; /* não cabe no orçamento: falha como arquivo inválido */
    int w = 0, h = 0;
    uint8_t *gray = px_png_decode(png, png_len, 1, &w, &h);
    if (!gray || w != d->width || h != d->height) {
        free(gray);
        return false;
    }
    *total += bytes;
    PxMask *m = px_mask_new(w, h);
    memcpy(m->data, gray, (size_t)w * (size_t)h);
    free(gray);
    px_doc_apply_selection(d, m, PX_SEL_REPLACE);
    return true;
}

static bool read_guides_and_channels(Reader *r, PxDocument *d, size_t *total) {
    uint32_t guides = get_u32(r);
    if (!r->ok || guides > PX_GUIDES_MAX) return false;
    for (uint32_t i = 0; i < guides; ++i) {
        uint8_t vertical = get_u8(r);
        float position = get_f32(r);
        if (!r->ok || vertical > 1 || px_doc_add_guide(d, vertical != 0, position) < 0) return false;
    }
    uint32_t channels = get_u32(r);
    if (!r->ok || channels > PX_CHANNELS_MAX) return false;
    for (uint32_t i = 0; i < channels; ++i) {
        char name[PX_CHANNEL_NAME_MAX];
        get_str(r, name, sizeof name);
        size_t png_len = 0;
        const uint8_t *png = get_blob(r, &png_len, r->size);
        if (!png) return false;
        size_t bytes = (size_t)d->width * (size_t)d->height; /* o canal tem sempre o tamanho do documento */
        if (!px_budget_allows(*total + bytes)) return false; /* não cabe no orçamento: falha como arquivo inválido */
        int w = 0, h = 0;
        uint8_t *gray = px_png_decode(png, png_len, 1, &w, &h);
        if (!gray || w != d->width || h != d->height) {
            free(gray);
            return false;
        }
        *total += bytes;
        PxMask *m = px_mask_new(w, h);
        memcpy(m->data, gray, (size_t)w * (size_t)h);
        free(gray);
        if (px_doc_add_channel(d, name, m) < 0) return false;
    }
    return true;
}

PxDocument *px_opx_decode(const uint8_t *data, size_t size, char *err, size_t err_size) {
    Reader r = {data, size, 0, true};
    size_t total = 0; /* bytes de rasters e máscaras já alocados na leitura */
    const uint8_t *magic = take(&r, 4);
    bool known = magic && memcmp(magic, OPX_MAGIC, 4) == 0;
    for (size_t i = 0; magic && !known && i < sizeof OPX_LEGACY_MAGIC / sizeof *OPX_LEGACY_MAGIC; ++i) {
        known = memcmp(magic, OPX_LEGACY_MAGIC[i], 4) == 0;
    }
    if (!known) {
        px_set_error(err, err_size, "O arquivo não é um projeto " PX_APP_NAME " compatível.");
        return NULL;
    }
    uint32_t version = get_u32(&r);
    if (!r.ok || version < OPX_VERSION_BASE || version > OPX_VERSION_LATEST) {
        px_set_error(err, err_size, "Este projeto foi gravado por uma versão mais nova do " PX_APP_NAME ".");
        return NULL;
    }
    uint32_t w = get_u32(&r), h = get_u32(&r);
    float ppi = get_f32(&r);
    uint32_t count = get_u32(&r), active = get_u32(&r), flags = get_u32(&r);
    if (!r.ok || w < 1 || h < 1 || w > PX_MAX_DIM || h > PX_MAX_DIM || count < 1 || count > OPX_MAX_LAYERS) {
        px_set_error(err, err_size, "Cabeçalho do projeto inválido.");
        return NULL;
    }
    PxDocument *d = px_doc_new_empty((int)w, (int)h);
    d->ppi = isfinite(ppi) && ppi > 0.0f ? ppi : 72.0f;
    bool ok = true;
    for (uint32_t i = 0; i < count && ok; ++i) ok = read_layer(&r, d, version, &total);
    if (ok) ok = px_doc_validate_structure(d);
    if (ok && (flags & OPX_FLAG_SELECTION)) ok = read_selection(&r, d, &total);
    if (ok && version >= OPX_VERSION_COMPOSITION) ok = read_guides_and_channels(&r, d, &total);
    if (ok) px_doc_refresh_fills(d); /* os pixels de preenchimento vêm da especificação, não do PNG */
    if (!ok) {
        px_doc_free(d);
        px_set_error(err, err_size, "Projeto corrompido ou incompleto.");
        return NULL;
    }
    for (int i = 0; i < d->layer_count; i++)
        if (d->layers[i].id >= d->next_id) d->next_id = d->layers[i].id + 1;
    d->active = active < count ? (int)active : (int)count - 1;
    return d;
}

PxDocument *px_opx_load(const char *path, char *err, size_t err_size) {
    size_t size = 0;
    uint8_t *data = px_read_file(path, &size);
    if (!data) {
        px_set_error(err, err_size, "Não foi possível ler o arquivo.");
        return NULL;
    }
    PxDocument *d = px_opx_decode(data, size, err, err_size);
    free(data);
    return d;
}

bool px_opx_save(const PxDocument *d, const char *path, char *err, size_t err_size) {
    uint8_t *data;
    size_t size;
    if (!px_opx_encode(d, &data, &size)) {
        px_set_error(err, err_size, "Falha ao codificar o projeto.");
        return false;
    }
    bool ok = px_write_file_atomic(path, data, size); /* falha no meio não destrói o projeto anterior */
    free(data);
    if (!ok) px_set_error(err, err_size, "Não foi possível gravar o arquivo (sem permissão ou disco cheio?).");
    return ok;
}
