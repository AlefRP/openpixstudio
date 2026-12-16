/*
 * test_psd.c — Photoshop com camadas (especificacao/28): ida e volta de camadas,
 * grupos, máscaras e propriedades; imagem composta; arquivos montados à mão
 * (16 bits, Lr16, ZIP com predição, cor sólida com máscara vetorial, canais alfa);
 * arquivos truncados ou alterados nunca derrubam a leitura.
 *
 * `ctest -R alphapix_psd_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "core/px_effect.h"
#include "core/px_fill.h"
#include "core/px_path.h"
#include "core/px_style.h"
#include "io/px_file.h"
#include "io/px_image.h"
#include "io/px_io.h"
#include "io/px_psd.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

/* ---- montagem de documentos ---- */

static PxRaster *pattern_raster(int w, int h, uint8_t alpha_base, uint32_t seed) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = r->data + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            p[0] = (uint8_t)(x * 7 + seed);
            p[1] = (uint8_t)(y * 11 + seed * 3);
            p[2] = (uint8_t)((x ^ y) * 5);
            p[3] = alpha_base == 255 ? 255 : (uint8_t)(alpha_base + (x + y) % 3 * 20);
        }
    return r;
}

static int push(PxDocument *d, PxRaster *r, int x, int y, const char *name, uint32_t parent) {
    int i = px_doc_push_layer(d, r, x, y, name);
    d->layers[i].parent_id = parent;
    return i;
}

static int push_group(PxDocument *d, const char *name, uint32_t id, uint32_t parent) {
    int i = px_doc_push_layer(d, px_raster_new(1, 1), 0, 0, name);
    d->layers[i].kind = PX_LAYER_GROUP;
    d->layers[i].id = id;
    d->layers[i].parent_id = parent;
    if (id >= d->next_id) d->next_id = id + 1;
    return i;
}

/* Profundidade gravada pelos testes de ida e volta (test_sixteen_bit_export repete-os em 16). */
static int g_depth = 8;

static PxDocument *round_trip(const PxDocument *d, PxPsdReport *save_report, PxPsdReport *load_report) {
    uint8_t *data = NULL;
    size_t size = 0;
    char err[256] = "";
    if (!px_psd_encode_depth(d, g_depth, &data, &size, save_report, err, sizeof err)) {
        fprintf(stderr, "  encode: %s\n", err);
        return NULL;
    }
    PxDocument *back = px_psd_decode(data, size, load_report, err, sizeof err);
    if (!back) fprintf(stderr, "  decode: %s\n", err);
    free(data);
    return back;
}

static bool same_pixels(const PxRaster *a, const PxRaster *b) {
    return a->width == b->width && a->height == b->height &&
           memcmp(a->data, b->data, (size_t)a->width * (size_t)a->height * 4u) == 0;
}

static int max_difference(const PxRaster *a, const PxRaster *b) {
    if (a->width != b->width || a->height != b->height) return 999;
    int worst = 0;
    for (size_t i = 0; i < (size_t)a->width * (size_t)a->height * 4u; ++i) {
        int diff = abs((int)a->data[i] - (int)b->data[i]);
        if (diff > worst) worst = diff;
    }
    return worst;
}

/* ---- ida e volta ---- */

static void test_layers_round_trip(void) {
    PxDocument *d = px_doc_new_empty(40, 30);
    d->ppi = 300.0f;
    push(d, pattern_raster(40, 30, 255, 1), 0, 0, "Fundo", 0);
    int top = push(d, pattern_raster(20, 10, 90, 7), -5, 3, "Céu ☀ e 𝄞", 0);
    PxLayer *l = &d->layers[top];
    l->opacity = 0.5f;
    l->visible = false;
    l->blend = PX_BLEND_MULTIPLY;
    l->clipped = true;
    l->locked = true;
    l->mask = px_mask_new_filled(20, 10, 0);
    for (int x = 0; x < 20; ++x) l->mask->data[(size_t)4 * 20 + (size_t)x] = (uint8_t)(x * 12);
    l->mask_default = 0;
    l->mask_enabled = false;
    int last = push(d, pattern_raster(8, 8, 255, 3), 30, 25, NULL, 0);
    d->layers[last].blend = PX_BLEND_LUMINOSITY;

    PxPsdReport saved, loaded;
    PxDocument *b = round_trip(d, &saved, &loaded);
    CHECK(b != NULL);
    if (!b) {
        px_doc_free(d);
        return;
    }
    CHECK(saved.skipped == 0 && saved.rasterized == 0 && saved.styles_baked == 0);
    CHECK(!loaded.merged_only && loaded.depth_reduced == (g_depth == 16) && loaded.skipped == 0);
    CHECK(b->width == 40 && b->height == 30);
    CHECK_NEAR(b->ppi, 300.0, 0.01);
    CHECK(b->layer_count == 3);
    CHECK(strcmp(b->layers[0].name, "Fundo") == 0);
    CHECK(same_pixels(b->layers[0].pixels, d->layers[0].pixels));
    const PxLayer *t = &b->layers[1];
    CHECK(strcmp(t->name, "Céu ☀ e 𝄞") == 0);
    CHECK(t->x == -5 && t->y == 3);
    CHECK(same_pixels(t->pixels, l->pixels));
    CHECK_NEAR(t->opacity, 0.5, 1.0 / 255.0);
    CHECK(!t->visible && t->clipped && t->locked);
    CHECK(t->blend == PX_BLEND_MULTIPLY);
    CHECK(t->mask && t->mask->width == 20 && t->mask->height == 10);
    if (t->mask) CHECK(memcmp(t->mask->data, l->mask->data, 200) == 0);
    CHECK(!t->mask_enabled && t->mask_default == 0);
    CHECK(b->layers[2].blend == PX_BLEND_LUMINOSITY && b->layers[2].x == 30 && b->layers[2].y == 25);
    CHECK(strcmp(b->layers[2].name, d->layers[2].name) == 0);
    CHECK(b->active == 2);
    CHECK(px_doc_validate_structure(b));
    px_doc_free(b);
    px_doc_free(d);
}

static void test_groups_round_trip(void) {
    /* de baixo para cima: A, B, C, H(C), G(B, H), D */
    PxDocument *d = px_doc_new_empty(24, 24);
    push(d, pattern_raster(24, 24, 255, 2), 0, 0, "A", 0);
    push(d, pattern_raster(10, 10, 200, 5), 2, 2, "B", 100);
    push(d, pattern_raster(6, 6, 255, 9), 12, 12, "C", 101);
    int h = push_group(d, "H", 101, 100);
    d->layers[h].blend = PX_BLEND_SCREEN;
    int g = push_group(d, "G", 100, 0);
    d->layers[g].opacity = 0.6f;
    d->layers[g].blend = PX_BLEND_OVERLAY;
    push(d, pattern_raster(4, 4, 255, 4), 18, 1, "D", 0);
    CHECK(px_doc_validate_structure(d));

    PxDocument *b = round_trip(d, NULL, NULL);
    CHECK(b != NULL);
    if (!b) {
        px_doc_free(d);
        return;
    }
    CHECK(b->layer_count == 6);
    const char *names[6] = {"A", "B", "C", "H", "G", "D"};
    for (int i = 0; i < 6 && i < b->layer_count; ++i) CHECK(strcmp(b->layers[i].name, names[i]) == 0);
    if (b->layer_count == 6) {
        const PxLayer *bg = &b->layers[4], *bh = &b->layers[3];
        CHECK(bg->kind == PX_LAYER_GROUP && bh->kind == PX_LAYER_GROUP);
        CHECK(bg->parent_id == 0 && bh->parent_id == bg->id);
        CHECK(b->layers[1].parent_id == bg->id && b->layers[2].parent_id == bh->id);
        CHECK(b->layers[0].parent_id == 0 && b->layers[5].parent_id == 0);
        CHECK(bh->blend == PX_BLEND_SCREEN && bg->blend == PX_BLEND_OVERLAY);
        CHECK_NEAR(bg->opacity, 0.6, 1.0 / 255.0);
    }
    CHECK(px_doc_validate_structure(b));
    PxRaster *ca = px_composite(d), *cb = px_composite(b);
    CHECK(max_difference(ca, cb) <= 1);
    px_raster_release(ca);
    px_raster_release(cb);
    px_doc_free(b);
    px_doc_free(d);
}

static void test_save_report(void) {
    PxDocument *d = px_doc_new_empty(16, 16);
    push(d, pattern_raster(16, 16, 255, 1), 0, 0, "Fundo", 0);
    PxEffect fx;
    px_effect_init(&fx, PX_FX_INVERT);
    d->active = 0;
    CHECK(px_doc_add_adjustment(d, &fx) >= 0);
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_SOLID, px_rgba(10, 200, 30, 255), px_rgba(0, 0, 0, 255));
    d->active = d->layer_count - 1;
    int fill = px_doc_add_fill_layer(d, &spec, "Cor");
    CHECK(fill >= 0);
    int styled = push(d, pattern_raster(8, 8, 255, 3), 4, 4, "Com estilo", 0);
    PxLayerStyle st;
    px_style_init(&st);
    st.fill_opacity = 0.5f;
    CHECK(px_doc_set_style(d, styled, &st));
    const uint64_t before = px_doc_fingerprint(d);

    PxPsdReport saved;
    PxDocument *b = round_trip(d, &saved, NULL);
    CHECK(b != NULL);
    CHECK(px_doc_fingerprint(d) == before); /* gravar não mexe no documento */
    CHECK(saved.skipped == 1);
    CHECK(saved.rasterized == 1);
    CHECK(saved.styles_baked == 1);
    char text[512];
    px_psd_report_text(&saved, true, text, sizeof text);
    CHECK(strstr(text, "1 camada de ajuste ficou de fora") != NULL);
    CHECK(strstr(text, "1 estilo de camada incorporado") != NULL);
    if (b) {
        CHECK(b->layer_count == 3); /* o ajuste não vai como camada */
        const PxLayer *s = &b->layers[2];
        CHECK(s->style == NULL && s->pixels->data[3] < 200); /* preenchimento a 50 % nos pixels */
        px_doc_free(b);
    }
    px_doc_free(d);
}

/* A composta gravada: sem a seção de camadas, o leitor abre só ela. */
static void test_merged_image(void) {
    PxDocument *d = px_doc_new_empty(13, 9);
    push(d, pattern_raster(13, 9, 255, 6), 0, 0, "Fundo", 0);
    int top = push(d, pattern_raster(5, 5, 255, 8), 4, 2, "Topo", 0);
    d->layers[top].blend = PX_BLEND_DIFFERENCE;
    uint8_t *data = NULL;
    size_t size = 0;
    CHECK(px_psd_encode_depth(d, g_depth, &data, &size, NULL, NULL, 0));
    if (!data) {
        px_doc_free(d);
        return;
    }
    /* pula cabeçalho, modo de cor, recursos e camadas (em 16 bits, com o bloco Lr16) */
    size_t at = 26;
    at += 4 + (size_t)(data[at] << 24 | data[at + 1] << 16 | data[at + 2] << 8 | data[at + 3]);
    at += 4 + (size_t)(data[at] << 24 | data[at + 1] << 16 | data[at + 2] << 8 | data[at + 3]);
    const size_t layers_at = at;
    at += 4 + (size_t)(data[at] << 24 | data[at + 1] << 16 | data[at + 2] << 8 | data[at + 3]);
    const size_t flat_size = layers_at + 4 + (size - at);
    uint8_t *flat = malloc(flat_size);
    memcpy(flat, data, layers_at);
    memset(flat + layers_at, 0, 4);
    memcpy(flat + layers_at + 4, data + at, size - at);
    PxPsdReport report;
    char err[256] = "";
    PxDocument *b = px_psd_decode(flat, flat_size, &report, err, sizeof err);
    CHECK(b != NULL);
    if (b) {
        CHECK(report.merged_only);
        CHECK(b->layer_count == 1);
        /* sem camadas, o 4º canal é um canal alfa guardado, não transparência */
        CHECK(b->channel_count == 1 && strcmp(b->channels[0].name, "Alfa 1") == 0);
        PxRaster *expected = px_composite(d);
        CHECK(same_pixels(b->layers[0].pixels, expected));
        px_raster_release(expected);
        px_doc_free(b);
    }
    free(flat);
    free(data);
    px_doc_free(d);
}

/* ---- arquivos montados à mão ---- */

typedef struct Bytes {
    uint8_t *data;
    size_t size, cap;
} Bytes;

static void b_raw(Bytes *b, const void *p, size_t n) {
    if (b->size + n > b->cap) {
        b->cap = (b->size + n) * 2 + 64;
        b->data = realloc(b->data, b->cap);
    }
    memcpy(b->data + b->size, p, n);
    b->size += n;
}
static void b_u8(Bytes *b, unsigned v) {
    uint8_t x = (uint8_t)v;
    b_raw(b, &x, 1);
}
static void b_u16(Bytes *b, unsigned v) {
    b_u8(b, v >> 8);
    b_u8(b, v);
}
static void b_u32(Bytes *b, uint32_t v) {
    b_u16(b, v >> 16);
    b_u16(b, v & 0xFFFF);
}
static void b_str(Bytes *b, const char *s) { b_raw(b, s, strlen(s)); }
static void b_set_u32(Bytes *b, size_t at, uint32_t v) {
    b->data[at] = (uint8_t)(v >> 24);
    b->data[at + 1] = (uint8_t)(v >> 16);
    b->data[at + 2] = (uint8_t)(v >> 8);
    b->data[at + 3] = (uint8_t)v;
}
static size_t b_mark(Bytes *b) {
    size_t at = b->size;
    b_u32(b, 0);
    return at;
}
static void b_close(Bytes *b, size_t at) { b_set_u32(b, at, (uint32_t)(b->size - at - 4)); }
static void b_double(Bytes *b, double v) {
    uint64_t bits;
    memcpy(&bits, &v, 8);
    for (int i = 7; i >= 0; --i) b_u8(b, (unsigned)(bits >> (i * 8)));
}

static void header(Bytes *b, int channels, int w, int h, int depth, int mode) {
    b_str(b, "8BPS");
    b_u16(b, 1);
    for (int i = 0; i < 6; ++i) b_u8(b, 0);
    b_u16(b, (unsigned)channels);
    b_u32(b, (uint32_t)h);
    b_u32(b, (uint32_t)w);
    b_u16(b, (unsigned)depth);
    b_u16(b, (unsigned)mode);
    b_u32(b, 0); /* modo de cor */
}

/* zlib com um bloco "stored" (sem compressão) e Adler-32. */
static void zlib_stored(Bytes *b, const uint8_t *p, size_t n) {
    b_u8(b, 0x78);
    b_u8(b, 0x01);
    b_u8(b, 0x01);
    b_u8(b, (unsigned)(n & 0xFF));
    b_u8(b, (unsigned)(n >> 8));
    b_u8(b, (unsigned)(~n & 0xFF));
    b_u8(b, (unsigned)((~n >> 8) & 0xFF));
    b_raw(b, p, n);
    uint32_t a = 1, s = 0;
    for (size_t i = 0; i < n; ++i) {
        a = (a + p[i]) % 65521u;
        s = (s + a) % 65521u;
    }
    b_u32(b, s << 16 | a);
}

/*
 * Uma camada 2 × 2 em 16 bits: R sem compressão, G em ZIP com predição, B em ZIP,
 * alfa em RLE. Em `lr16`, as camadas vão no bloco Lr16 (como o Photoshop grava).
 */
static Bytes sixteen_bit_file(bool lr16) {
    Bytes b = {0};
    header(&b, 3, 2, 2, 16, 3);
    b_u32(&b, 0); /* recursos */
    size_t lm = b_mark(&b);
    Bytes li = {0};
    b_u16(&li, 1);
    b_u32(&li, 0); /* top */
    b_u32(&li, 0);
    b_u32(&li, 2);
    b_u32(&li, 2);
    b_u16(&li, 4);
    const int16_t ids[4] = {0, 1, 2, -1};
    size_t len_at[4];
    for (int c = 0; c < 4; ++c) {
        b_u16(&li, (uint16_t)ids[c]);
        len_at[c] = b_mark(&li);
    }
    b_str(&li, "8BIMnorm");
    b_u8(&li, 255);
    b_u8(&li, 0);
    b_u8(&li, 0);
    b_u8(&li, 0);
    size_t extra = b_mark(&li);
    b_u32(&li, 0);
    b_u32(&li, 0);
    b_u8(&li, 3);
    b_str(&li, "Dez");
    b_close(&li, extra);
    /* R: 0x0000 0xFFFF / 0x8080 0x1234 sem compressão */
    size_t from = li.size;
    b_u16(&li, 0);
    const unsigned red[4] = {0x0000, 0xFFFF, 0x8080, 0x1234};
    for (int i = 0; i < 4; ++i) b_u16(&li, red[i]);
    b_set_u32(&li, len_at[0], (uint32_t)(li.size - from));
    /* G: ZIP com predição; linhas (100, 300) e (65535, 0): diferenças 100, 200 / 65535, 1 */
    from = li.size;
    b_u16(&li, 3);
    const uint8_t green[8] = {0x00, 100, 0x00, 200, 0xFF, 0xFF, 0x00, 0x01};
    zlib_stored(&li, green, 8);
    b_set_u32(&li, len_at[1], (uint32_t)(li.size - from));
    /* B: ZIP sem predição, tudo 0x4000 */
    from = li.size;
    b_u16(&li, 2);
    const uint8_t blue[8] = {0x40, 0, 0x40, 0, 0x40, 0, 0x40, 0};
    zlib_stored(&li, blue, 8);
    b_set_u32(&li, len_at[2], (uint32_t)(li.size - from));
    /* alfa: RLE, cada linha "repetir 0xFF 4 vezes" */
    from = li.size;
    b_u16(&li, 1);
    b_u16(&li, 2);
    b_u16(&li, 2);
    b_u8(&li, (unsigned)(257 - 4));
    b_u8(&li, 0xFF);
    b_u8(&li, (unsigned)(257 - 4));
    b_u8(&li, 0xFF);
    b_set_u32(&li, len_at[3], (uint32_t)(li.size - from));
    if (lr16) {
        b_u32(&b, 0); /* seção de camadas principal vazia */
        b_u32(&b, 0); /* máscara global */
        b_str(&b, "8BIMLr16");
        b_u32(&b, (uint32_t)li.size);
        b_raw(&b, li.data, li.size);
    } else {
        b_u32(&b, (uint32_t)li.size);
        b_raw(&b, li.data, li.size);
        b_u32(&b, 0);
    }
    free(li.data);
    b_close(&b, lm);
    /* composta: RAW, 3 canais 2 × 2 em 16 bits */
    b_u16(&b, 0);
    for (int i = 0; i < 12; ++i) b_u16(&b, 0x8000);
    return b;
}

static void test_sixteen_bit(void) {
    for (int variant = 0; variant < 2; ++variant) {
        Bytes f = sixteen_bit_file(variant == 1);
        PxPsdReport report;
        char err[256] = "";
        PxDocument *d = px_psd_decode(f.data, f.size, &report, err, sizeof err);
        CHECK(d != NULL);
        if (d) {
            CHECK(report.depth_reduced && !report.merged_only);
            CHECK(d->layer_count == 1 && strcmp(d->layers[0].name, "Dez") == 0);
            const uint8_t *p = d->layers[0].pixels->data;
            CHECK(p[0] == 0 && p[4] == 255 && p[8] == 128 && p[12] == 18);   /* R */
            CHECK(p[1] == 0 && p[5] == 1 && p[9] == 255 && p[13] == 0);      /* G: 100, 300, 65535, 0 */
            CHECK(p[2] == 64 && p[6] == 64 && p[10] == 64 && p[14] == 64);   /* B */
            CHECK(p[3] == 255 && p[7] == 255 && p[11] == 255 && p[15] == 255);
            px_doc_free(d);
        } else {
            fprintf(stderr, "  16 bits (%d): %s\n", variant, err);
        }
        free(f.data);
    }
}

/* Camada de cor sólida com máscara vetorial (retângulo de 25 % a 75 %) e canal alfa nomeado. */
static Bytes shape_file(void) {
    Bytes b = {0};
    header(&b, 4, 40, 20, 8, 3);
    size_t res = b_mark(&b);
    b_str(&b, "8BIM");
    b_u16(&b, 1045);
    b_u16(&b, 0);
    size_t body = b_mark(&b);
    b_u32(&b, 4);
    b_u16(&b, 'R');
    b_u16(&b, 0xE9); /* é */
    b_u16(&b, 'g');
    b_u16(&b, 0);
    b_close(&b, body);
    b_close(&b, res);
    size_t lm = b_mark(&b);
    size_t li_at = b_mark(&b);
    b_u16(&b, 1);
    for (int i = 0; i < 4; ++i) b_u32(&b, 0);
    b_u16(&b, 0); /* sem canais: a forma vem da descrição */
    b_str(&b, "8BIMnorm");
    b_u8(&b, 255);
    b_u8(&b, 0);
    b_u8(&b, 0);
    b_u8(&b, 0);
    size_t extra = b_mark(&b);
    b_u32(&b, 0);
    b_u32(&b, 0);
    b_u8(&b, 5);
    b_str(&b, "Forma");
    b_u16(&b, 0);
    /* SoCo: descritor com Clr  → RGBC (Rd, Grn, Bl) */
    b_str(&b, "8BIMSoCo");
    size_t soco = b_mark(&b);
    b_u32(&b, 16);
    b_u32(&b, 1);
    b_u16(&b, 0);
    b_u32(&b, 0);
    b_str(&b, "null");
    b_u32(&b, 1);
    b_u32(&b, 0);
    b_str(&b, "Clr Objc");
    b_u32(&b, 1);
    b_u16(&b, 0);
    b_u32(&b, 0);
    b_str(&b, "RGBC");
    b_u32(&b, 3);
    b_u32(&b, 0);
    b_str(&b, "Rd  doub");
    b_double(&b, 255.0);
    b_u32(&b, 0);
    b_str(&b, "Grn doub");
    b_double(&b, 51.0);
    b_u32(&b, 0);
    b_str(&b, "Bl  doub");
    b_double(&b, 0.0);
    b_close(&b, soco);
    /* vmsk: versão 3, opções 0, regra, comprimento do subcaminho e 4 nós */
    b_str(&b, "8BIMvmsk");
    size_t vm = b_mark(&b);
    b_u32(&b, 3);
    b_u32(&b, 0);
    b_u16(&b, 6);
    for (int i = 0; i < 24; ++i) b_u8(&b, 0);
    b_u16(&b, 0);
    b_u16(&b, 4);
    for (int i = 0; i < 22; ++i) b_u8(&b, 0);
    const double corners[4][2] = {{0.25, 0.25}, {0.75, 0.25}, {0.75, 0.75}, {0.25, 0.75}}; /* (x, y) */
    for (int k = 0; k < 4; ++k) {
        b_u16(&b, 2);
        for (int j = 0; j < 3; ++j) {
            b_u32(&b, (uint32_t)(int32_t)lround(corners[k][1] * 16777216.0));
            b_u32(&b, (uint32_t)(int32_t)lround(corners[k][0] * 16777216.0));
        }
    }
    b_close(&b, vm);
    b_close(&b, extra);
    b_close(&b, li_at);
    b_u32(&b, 0);
    b_close(&b, lm);
    /* composta RLE: 4 canais × 20 linhas, cada linha "repetir v 40 vezes" */
    b_u16(&b, 1);
    for (int i = 0; i < 4 * 20; ++i) b_u16(&b, 2);
    const uint8_t values[4] = {200, 100, 50, 77};
    for (int c = 0; c < 4; ++c)
        for (int y = 0; y < 20; ++y) {
            b_u8(&b, (unsigned)(257 - 40));
            b_u8(&b, values[c]);
        }
    return b;
}

static void test_solid_shape_and_alpha_channel(void) {
    Bytes f = shape_file();
    char err[256] = "";
    PxDocument *d = px_psd_decode(f.data, f.size, NULL, err, sizeof err);
    CHECK(d != NULL);
    if (d) {
        CHECK(d->layer_count == 1);
        const PxLayer *l = &d->layers[0];
        CHECK(l->kind == PX_LAYER_FILL && l->fill && l->path);
        if (l->fill) {
            CHECK_NEAR(l->fill->color[0], 1.0, 1e-6);
            CHECK_NEAR(l->fill->color[1], 0.2, 1e-6);
            CHECK_NEAR(l->fill->color[2], 0.0, 1e-6);
        }
        PxRaster *c = px_composite(d);
        const uint8_t *inside = c->data + ((size_t)10 * 40 + 20) * 4, *outside = c->data + ((size_t)2 * 40 + 2) * 4;
        CHECK(inside[0] == 255 && inside[1] == 51 && inside[2] == 0 && inside[3] == 255);
        CHECK(outside[3] == 0);
        px_raster_release(c);
        /* o canal alfa extra (4º, com contagem de camadas positiva) vira canal do documento */
        CHECK(d->channel_count == 1);
        if (d->channel_count == 1) {
            CHECK(strcmp(d->channels[0].name, "Rég") == 0);
            CHECK(d->channels[0].mask->data[0] == 77);
        }
        px_doc_free(d);
    } else {
        fprintf(stderr, "  forma: %s\n", err);
    }
    free(f.data);
}

static void test_refusals(void) {
    char err[256] = "";
    const uint8_t junk[8] = "8BPSxxx";
    CHECK(px_psd_decode(junk, sizeof junk, NULL, err, sizeof err) == NULL && err[0]);
    Bytes cmyk = {0};
    header(&cmyk, 4, 4, 4, 8, 4);
    b_u32(&cmyk, 0);
    b_u32(&cmyk, 0);
    err[0] = '\0';
    CHECK(px_psd_decode(cmyk.data, cmyk.size, NULL, err, sizeof err) == NULL);
    CHECK(strstr(err, "Modo de cor") != NULL);
    free(cmyk.data);
    Bytes huge = {0};
    header(&huge, 3, PX_MAX_DIM + 1, 4, 8, 3);
    err[0] = '\0';
    CHECK(px_psd_decode(huge.data, huge.size, NULL, err, sizeof err) == NULL && strstr(err, "grande demais"));
    free(huge.data);
    Bytes deep = {0};
    header(&deep, 3, 4, 4, 32, 3);
    err[0] = '\0';
    CHECK(px_psd_decode(deep.data, deep.size, NULL, err, sizeof err) == NULL && strstr(err, "32 bits"));
    free(deep.data);
}

/* Toda versão truncada ou com bytes trocados é recusada ou gera um documento válido. */
static void test_damaged_files(void) {
    PxDocument *d = px_doc_new_empty(12, 10);
    push(d, pattern_raster(12, 10, 255, 1), 0, 0, "Fundo", 0);
    push(d, pattern_raster(5, 4, 120, 2), 3, 3, "B", 50);
    push_group(d, "G", 50, 0);
    d->layers[1].mask = px_mask_new_filled(5, 4, 128);
    uint8_t *data = NULL;
    size_t size = 0;
    CHECK(px_psd_encode(d, &data, &size, NULL, NULL, 0));
    int survived = 0, refused = 0;
    for (size_t n = 0; n < size; ++n) {
        PxDocument *t = px_psd_decode(data, n, NULL, NULL, 0);
        if (t) {
            survived += px_doc_validate_structure(t) ? 1 : 0;
            CHECK(px_doc_validate_structure(t));
            px_doc_free(t);
        } else {
            refused++;
        }
    }
    CHECK(refused > 0);
    uint32_t seed = 12345;
    uint8_t *copy = malloc(size);
    for (int round = 0; round < 3000; ++round) {
        memcpy(copy, data, size);
        for (int k = 0; k < 3; ++k) {
            seed = seed * 1664525u + 1013904223u;
            copy[(seed >> 8) % size] = (uint8_t)(seed >> 24);
        }
        PxDocument *t = px_psd_decode(copy, size, NULL, NULL, 0);
        if (t) {
            CHECK(px_doc_validate_structure(t));
            px_doc_free(t);
        }
    }
    free(copy);
    free(data);
    px_doc_free(d);
    (void)survived;
}

static uint32_t be32_at(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/*
 * Gravação em 16 bits por canal: as mesmas idas e voltas (camadas, máscara, grupos,
 * composta) dão os mesmos pixels de 8 bits; o arquivo declara 16 bits, deixa a seção
 * principal de camadas vazia e guarda as camadas no bloco Lr16, como o Photoshop.
 */
static void test_sixteen_bit_export(void) {
    g_depth = 16;
    test_layers_round_trip();
    test_groups_round_trip();
    test_merged_image();
    g_depth = 8;

    PxDocument *d = px_doc_new_empty(12, 8);
    push(d, pattern_raster(12, 8, 255, 2), 0, 0, "Fundo", 0);
    int top = push(d, pattern_raster(6, 4, 100, 5), 3, 2, "Topo", 0);
    d->layers[top].mask = px_mask_new_filled(6, 4, 200);
    uint8_t *data8 = NULL, *data16 = NULL;
    size_t size8 = 0, size16 = 0;
    char err[256] = "";
    CHECK(px_psd_encode_depth(d, 8, &data8, &size8, NULL, err, sizeof err));
    CHECK(px_psd_encode_depth(d, 16, &data16, &size16, NULL, err, sizeof err));
    uint8_t *refused = NULL;
    size_t refused_size = 0;
    CHECK(!px_psd_encode_depth(d, 12, &refused, &refused_size, NULL, err, sizeof err) && err[0] && !refused);
    if (data16 && size16 > 64) {
        CHECK(data16[22] == 0 && data16[23] == 16); /* profundidade no cabeçalho */
        size_t at = 26;
        at += 4 + be32_at(data16 + at); /* modo de cor */
        at += 4 + be32_at(data16 + at); /* recursos */
        const uint32_t section = be32_at(data16 + at);
        CHECK(be32_at(data16 + at + 4) == 0);      /* seção principal de camadas vazia */
        CHECK(be32_at(data16 + at + 8) == 0);      /* máscara global */
        CHECK(memcmp(data16 + at + 12, "8BIMLr16", 8) == 0);
        CHECK(4 + 4 + 8 + 4 + be32_at(data16 + at + 20) <= 4 + (size_t)section);
        CHECK(size16 > size8);
    }
    free(data8);
    free(data16);

    /* do disco, pelo caminho da exportação: o aviso de redução aparece ao abrir */
    const char *path = "psd_test_16_bits.psd";
    PxExportOptions o = px_export_defaults(PX_FORMAT_PSD);
    o.depth = 16;
    char note[512] = "";
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    PxDocument *b = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    CHECK(b && b->layer_count == 2 && strstr(note, "16 bits por canal convertidos para 8."));
    if (b && b->layer_count == 2) {
        CHECK(same_pixels(b->layers[1].pixels, d->layers[1].pixels));
        CHECK(b->layers[1].mask && b->layers[1].mask->data[0] == 200);
    }
    px_doc_free(b);
    double estimate8 = 0.0, estimate16 = 0.0;
    CHECK(px_image_estimate(d, &o, &estimate16));
    o.depth = 8;
    CHECK(px_image_estimate(d, &o, &estimate8) && estimate16 > estimate8);
    px_remove_file(path);
    px_doc_free(d);
}

/* Arquivo de verdade: exportar .psd com redimensionamento e abrir pelo px_io_open_noted. */
static void test_files_on_disk(void) {
    PxDocument *d = px_doc_new_empty(20, 10);
    push(d, pattern_raster(20, 10, 255, 1), 0, 0, "Fundo", 0);
    PxEffect fx;
    px_effect_init(&fx, PX_FX_INVERT);
    d->active = 0;
    px_doc_add_adjustment(d, &fx);
    const char *path = "psd_test_ida_e_volta.psd";
    CHECK(px_image_format_for_path(path) == PX_FORMAT_PSD);
    PxExportOptions o = px_export_defaults(PX_FORMAT_PSD);
    o.width = 40;
    o.height = 20;
    char note[512] = "", err[256] = "";
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "ajuste") != NULL);
    double estimate = 0.0;
    CHECK(px_image_estimate(d, &o, &estimate) && estimate > 100.0);
    PxDocument *b = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    CHECK(b != NULL);
    if (b) {
        CHECK(b->width == 40 && b->height == 20 && b->layer_count == 1);
        CHECK(note[0] == '\0');
        px_doc_free(b);
    }
    px_remove_file(path);
    px_doc_free(d);
}

int main(void) {
    run_test("psd: camadas, propriedades e máscara de ida e volta", test_layers_round_trip);
    run_test("psd: grupos aninhados e composição igual", test_groups_round_trip);
    run_test("psd: relatório da gravação (ajuste, preenchimento, estilo)", test_save_report);
    run_test("psd: imagem composta sem camadas", test_merged_image);
    run_test("psd: 16 bits, Lr16, ZIP e RLE", test_sixteen_bit);
    run_test("psd: gravar 16 bits (Lr16) e reabrir igual", test_sixteen_bit_export);
    run_test("psd: cor sólida com máscara vetorial e canal alfa", test_solid_shape_and_alpha_channel);
    run_test("psd: recusas com mensagem", test_refusals);
    run_test("psd: arquivos truncados e alterados", test_damaged_files);
    run_test("psd: exportar e abrir do disco", test_files_on_disk);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
