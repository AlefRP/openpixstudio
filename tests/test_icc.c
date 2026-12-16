/*
 * test_icc.c — perfis ICC embutidos (especificacao/30): leitura de perfis de matriz e curvas
 * (curv com gama e tabela, para 0..4, desc e mluc), cinza com conexão XYZ e Lab, sRGB
 * reconhecido sem conversão, conversão comparada com valores do LittleCMS 2, perfis sem
 * suporte e danificados, extração de PNG/JPEG/TIFF/PSD e as cores de preenchimento.
 *
 * `ctest -R openpixstudio_icc_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_fill.h"
#include "core/px_icc.h"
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

/* ---- montagem de perfis ---- */

typedef struct Buf {
    uint8_t data[1 << 16];
    size_t size;
} Buf;

static void put(Buf *b, const void *p, size_t n) {
    memcpy(b->data + b->size, p, n);
    b->size += n;
}
static void put32(Buf *b, uint32_t v) {
    const uint8_t p[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    put(b, p, 4);
}
static void put16(Buf *b, uint16_t v) {
    const uint8_t p[2] = {(uint8_t)(v >> 8), (uint8_t)v};
    put(b, p, 2);
}
static void s15(Buf *b, double v) { put32(b, (uint32_t)(int32_t)lround(v * 65536.0)); }
static void pad4(Buf *b) {
    while (b->size % 4) b->data[b->size++] = 0;
}

static Buf tag_xyz(double x, double y, double z) {
    Buf b = {.size = 0};
    put(&b, "XYZ \0\0\0\0", 8);
    s15(&b, x), s15(&b, y), s15(&b, z);
    return b;
}
static Buf tag_gamma(double g) {
    Buf b = {.size = 0};
    put(&b, "curv\0\0\0\0", 8);
    put32(&b, 1);
    put16(&b, (uint16_t)lround(g * 256.0));
    pad4(&b);
    return b;
}
static Buf tag_table_gamma(int n, double g) {
    Buf b = {.size = 0};
    put(&b, "curv\0\0\0\0", 8);
    put32(&b, (uint32_t)n);
    for (int i = 0; i < n; ++i) put16(&b, (uint16_t)lround(65535.0 * pow((double)i / (n - 1), g)));
    pad4(&b);
    return b;
}
static Buf tag_para(int function, const double *params, int count) {
    Buf b = {.size = 0};
    put(&b, "para\0\0\0\0", 8);
    put16(&b, (uint16_t)function);
    put16(&b, 0);
    for (int i = 0; i < count; ++i) s15(&b, params[i]);
    return b;
}
static Buf tag_desc(const char *text) {
    Buf b = {.size = 0};
    put(&b, "desc\0\0\0\0", 8);
    put32(&b, (uint32_t)strlen(text) + 1);
    put(&b, text, strlen(text) + 1);
    pad4(&b);
    return b;
}
static Buf tag_mluc(const char *ascii) {
    Buf b = {.size = 0};
    put(&b, "mluc\0\0\0\0", 8);
    put32(&b, 2), put32(&b, 12);
    put(&b, "ptBR", 4), put32(&b, 4), put32(&b, 40); /* registro em outra língua: "XX" */
    put(&b, "enUS", 4), put32(&b, (uint32_t)strlen(ascii) * 2), put32(&b, 44);
    put16(&b, 'X'), put16(&b, 'X');
    for (const char *c = ascii; *c; ++c) put16(&b, (uint16_t)(unsigned char)*c);
    pad4(&b);
    return b;
}

typedef struct Tag {
    const char *sig;
    Buf body;
} Tag;

static Buf profile(const char *space, const char *pcs, const Tag *tags, int count) {
    Buf b = {.size = 0};
    const size_t table = 128 + 4 + 12 * (size_t)count;
    size_t offset = table;
    put32(&b, 0); /* tamanho, no fim */
    put(&b, "none", 4);
    put32(&b, 0x02100000);
    put(&b, "mntr", 4);
    put(&b, space, 4);
    put(&b, pcs, 4);
    for (int i = 0; i < 12; ++i) b.data[b.size++] = 0;
    put(&b, "acsp", 4);
    while (b.size < 128) b.data[b.size++] = 0;
    put32(&b, (uint32_t)count);
    for (int i = 0; i < count; ++i) {
        put(&b, tags[i].sig, 4);
        put32(&b, (uint32_t)offset);
        put32(&b, (uint32_t)tags[i].body.size);
        offset += (tags[i].body.size + 3) & ~(size_t)3;
    }
    for (int i = 0; i < count; ++i) {
        put(&b, tags[i].body.data, tags[i].body.size);
        pad4(&b);
    }
    const uint32_t size = (uint32_t)b.size;
    b.data[0] = (uint8_t)(size >> 24), b.data[1] = (uint8_t)(size >> 16), b.data[2] = (uint8_t)(size >> 8),
    b.data[3] = (uint8_t)size;
    return b;
}

static const double SRGB_PARA[5] = {2.4, 1 / 1.055, 0.055 / 1.055, 1 / 12.92, 0.04045};

static Buf rgb_profile(const char *name, const double r[3], const double g[3], const double b[3], Buf trc, bool v4) {
    Tag tags[] = {{"desc", v4 ? tag_mluc(name) : tag_desc(name)},
                  {"rXYZ", tag_xyz(r[0], r[1], r[2])},
                  {"gXYZ", tag_xyz(g[0], g[1], g[2])},
                  {"bXYZ", tag_xyz(b[0], b[1], b[2])},
                  {"rTRC", trc},
                  {"gTRC", trc},
                  {"bTRC", trc}};
    return profile("RGB ", "XYZ ", tags, 7);
}

static const double ADOBE[3][3] = {{0.60974, 0.31111, 0.01947}, {0.20528, 0.62567, 0.06087}, {0.14919, 0.06322, 0.74457}};
static const double P3[3][3] = {{0.515102, 0.241182, -0.001050}, {0.291965, 0.692236, 0.041882}, {0.157153, 0.066582, 0.784378}};
static const double SRGB[3][3] = {{0.4360747, 0.2225045, 0.0139322}, {0.3850649, 0.7168786, 0.0971045}, {0.1430804, 0.0606169, 0.7141733}};

static Buf adobe_profile(void) { return rgb_profile("Adobe RGB (1998) teste", ADOBE[0], ADOBE[1], ADOBE[2], tag_gamma(563.0 / 256.0), false); }

/* ---- testes ---- */

static void test_curves(void) {
    PxIccCurve c = {1, 0, {2.0f}, 0, NULL};
    CHECK_NEAR(px_icc_curve_eval(&c, 0.5f), 0.25, 1e-6);
    CHECK_NEAR(px_icc_curve_eval(&c, -1.0f), 0.0, 1e-6);
    CHECK_NEAR(px_icc_curve_eval(&c, 2.0f), 1.0, 1e-6);
    /* tipo 3 com os números do sRGB: a curva sRGB exata */
    c.function = 3;
    for (int i = 0; i < 5; ++i) c.params[i] = (float)SRGB_PARA[i];
    for (int i = 0; i <= 10; ++i) {
        const double x = i / 10.0;
        const double expected = x <= 0.04045 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4);
        CHECK_NEAR(px_icc_curve_eval(&c, (float)x), expected, 1e-5);
    }
    /* tipo 1 abaixo de −b/a vale 0; tipo 2 soma c; tipo 4 soma e e f */
    PxIccCurve t1 = {1, 1, {1.0f, 2.0f, -0.5f}, 0, NULL};
    CHECK_NEAR(px_icc_curve_eval(&t1, 0.2f), 0.0, 1e-6);
    CHECK_NEAR(px_icc_curve_eval(&t1, 0.5f), 0.5, 1e-6);
    PxIccCurve t2 = {1, 2, {1.0f, 1.0f, 0.0f, 0.25f}, 0, NULL};
    CHECK_NEAR(px_icc_curve_eval(&t2, 0.5f), 0.75, 1e-6);
    PxIccCurve t4 = {1, 4, {1.0f, 0.5f, 0.0f, 2.0f, 0.5f, 0.25f, 0.125f}, 0, NULL};
    CHECK_NEAR(px_icc_curve_eval(&t4, 0.25f), 0.625, 1e-6); /* abaixo de d: c·x + f */
    CHECK_NEAR(px_icc_curve_eval(&t4, 0.5f), 0.5, 1e-6);    /* acima: a·x + b + e */
    /* tabela: interpolação linear entre entradas */
    float table[3] = {0.0f, 0.2f, 1.0f};
    PxIccCurve t = {0, 0, {0}, 3, table};
    CHECK_NEAR(px_icc_curve_eval(&t, 0.25f), 0.1, 1e-6);
    CHECK_NEAR(px_icc_curve_eval(&t, 0.75f), 0.6, 1e-6);
}

static void test_parse_and_srgb(void) {
    char name[PX_ICC_NAME_MAX], err[160];
    bool unsupported = true;
    Buf adobe = adobe_profile();
    PxIcc *icc = px_icc_parse(adobe.data, adobe.size, &unsupported, name, sizeof name, err, sizeof err);
    CHECK(icc != NULL && !unsupported);
    CHECK(strcmp(name, "Adobe RGB (1998) teste") == 0);
    if (icc) {
        CHECK(!icc->gray && icc->curve[0].kind == 1 && fabs(icc->curve[0].params[0] - 2.19921875) < 1e-6);
        CHECK_NEAR(icc->matrix[0], 0.60974, 1e-4); /* X do vermelho */
        CHECK_NEAR(icc->matrix[4], 0.62567, 1e-4); /* Y do verde */
        CHECK(!px_icc_is_srgb(icc));
        px_icc_free(icc);
    }
    /* sRGB descrito com a curva paramétrica e com tabela de 1024 entradas: reconhecido */
    Buf srgb = rgb_profile("sRGB teste", SRGB[0], SRGB[1], SRGB[2], tag_para(3, SRGB_PARA, 5), true);
    icc = px_icc_parse(srgb.data, srgb.size, NULL, name, sizeof name, err, sizeof err);
    CHECK(icc && px_icc_is_srgb(icc) && strcmp(name, "sRGB teste") == 0); /* mluc: o registro "en" */
    px_icc_free(icc);
    Buf table = {.size = 0};
    put(&table, "curv\0\0\0\0", 8);
    put32(&table, 1024);
    for (int i = 0; i < 1024; ++i) {
        const double x = i / 1023.0;
        put16(&table, (uint16_t)lround(65535.0 * (x <= 0.04045 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4))));
    }
    srgb = rgb_profile("sRGB tabela", SRGB[0], SRGB[1], SRGB[2], table, false);
    icc = px_icc_parse(srgb.data, srgb.size, NULL, NULL, 0, err, sizeof err);
    CHECK(icc && px_icc_is_srgb(icc));
    px_icc_free(icc);
    /* curva em tabela de 1024 entradas ≈ a mesma gama paramétrica */
    Buf tabled = rgb_profile("t", ADOBE[0], ADOBE[1], ADOBE[2], tag_table_gamma(1024, 2.6), false);
    const double g26[1] = {2.6};
    Buf para0 = rgb_profile("p", ADOBE[0], ADOBE[1], ADOBE[2], tag_para(0, g26, 1), false);
    PxIcc *a = px_icc_parse(tabled.data, tabled.size, NULL, NULL, 0, err, sizeof err);
    PxIcc *b = px_icc_parse(para0.data, para0.size, NULL, NULL, 0, err, sizeof err);
    CHECK(a && b && a->curve[0].kind == 0 && a->curve[0].count == 1024 && b->curve[0].function == 0);
    if (a && b) {
        int worst = 0;
        for (int v = 0; v < 256; v += 5) {
            const PxColor8 ca = px_icc_convert_color(a, (PxColor8){(uint8_t)v, (uint8_t)(255 - v), (uint8_t)(v / 2), 255});
            const PxColor8 cb = px_icc_convert_color(b, (PxColor8){(uint8_t)v, (uint8_t)(255 - v), (uint8_t)(v / 2), 255});
            worst = abs(ca.r - cb.r) > worst ? abs(ca.r - cb.r) : worst;
            worst = abs(ca.g - cb.g) > worst ? abs(ca.g - cb.g) : worst;
            worst = abs(ca.b - cb.b) > worst ? abs(ca.b - cb.b) : worst;
        }
        CHECK(worst <= 1);
    }
    px_icc_free(a);
    px_icc_free(b);
    /* matriz do sRGB com gama 2.2 simples: não é sRGB */
    srgb = rgb_profile("gama 2.2", SRGB[0], SRGB[1], SRGB[2], tag_gamma(2.2), false);
    icc = px_icc_parse(srgb.data, srgb.size, NULL, NULL, 0, err, sizeof err);
    CHECK(icc && !px_icc_is_srgb(icc));
    px_icc_free(icc);
}

/* Valores de referência: LittleCMS 2 (Pillow ImageCms), intenção colorimétrica relativa,
 * do mesmo perfil para o sRGB embutido. */
static void test_convert_matches_reference(void) {
    static const PxColor8 IN[6] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}, {85, 170, 51, 255}, {128, 128, 128, 255}, {10, 20, 30, 77}};
    static const uint8_t ADOBE_OUT[6][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {0, 172, 30}, {129, 129, 129}, {0, 12, 24}};
    static const uint8_t P3_OUT[6][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {40, 172, 10}, {128, 128, 128}, {7, 20, 31}};
    Buf profiles[2] = {adobe_profile(), rgb_profile("P3", P3[0], P3[1], P3[2], tag_para(3, SRGB_PARA, 5), true)};
    const uint8_t(*expected[2])[3] = {ADOBE_OUT, P3_OUT};
    for (int p = 0; p < 2; ++p) {
        char err[160];
        PxIcc *icc = px_icc_parse(profiles[p].data, profiles[p].size, NULL, NULL, 0, err, sizeof err);
        CHECK(icc != NULL);
        if (!icc) continue;
        PxRaster *r = px_raster_new(6, 1);
        for (int i = 0; i < 6; ++i) memcpy(r->data + i * 4, &IN[i], 4);
        px_icc_convert_raster(icc, r);
        for (int i = 0; i < 6; ++i) {
            const PxColor8 one = px_icc_convert_color(icc, IN[i]);
            const uint8_t *o = r->data + i * 4;
            for (int c = 0; c < 3; ++c) {
                CHECK(abs((int)o[c] - (int)expected[p][i][c]) <= 1);
                const uint8_t got[3] = {one.r, one.g, one.b};
                CHECK(abs((int)got[c] - (int)expected[p][i][c]) <= 1);
            }
            CHECK(o[3] == IN[i].a && one.a == IN[i].a); /* alfa intacto */
        }
        px_raster_release(r);
        px_icc_free(icc);
    }
}

static void test_gray(void) {
    char err[160], name[PX_ICC_NAME_MAX];
    Tag tags[] = {{"desc", tag_desc("Cinza gama 2.2")}, {"kTRC", tag_gamma(2.2)}};
    Buf gray = profile("GRAY", "XYZ ", tags, 2);
    PxIcc *icc = px_icc_parse(gray.data, gray.size, NULL, name, sizeof name, err, sizeof err);
    CHECK(icc && icc->gray && !px_icc_is_srgb(icc));
    if (icc) { /* LittleCMS: 0, 64, 128, 255 → 0, 62, 129, 255 */
        static const uint8_t in[4] = {0, 64, 128, 255}, out[4] = {0, 62, 129, 255};
        for (int i = 0; i < 4; ++i) {
            const PxColor8 c = px_icc_convert_color(icc, (PxColor8){in[i], in[i], in[i], 255});
            CHECK(abs(c.r - out[i]) <= 1 && c.r == c.g && c.g == c.b);
        }
        px_icc_free(icc);
    }
    /* conexão Lab: a curva dá L*; L* = 100·x (linear em L*) leva o cinza 50 % a L* 50 → Y 0,184 */
    Tag lab_tags[] = {{"kTRC", tag_gamma(1.0)}};
    gray = profile("GRAY", "Lab ", lab_tags, 1);
    icc = px_icc_parse(gray.data, gray.size, NULL, NULL, 0, err, sizeof err);
    CHECK(icc && icc->gray);
    if (icc) {
        const double y = pow((50.0 + 16.0) / 116.0, 3.0);
        const double srgb = y <= 0.0031308 ? 12.92 * y : 1.055 * pow(y, 1 / 2.4) - 0.055;
        const PxColor8 c = px_icc_convert_color(icc, (PxColor8){128, 128, 128, 255});
        CHECK(abs(c.r - (int)lround(srgb * 255.0)) <= 1);
        px_icc_free(icc);
    }
}

static void test_refusals(void) {
    char err[160] = "", name[PX_ICC_NAME_MAX];
    bool unsupported = false;
    /* CMYK com nome: sem suporte, com o nome para o relatório */
    Tag cmyk_tags[] = {{"desc", tag_desc("Revestido FOGRA teste")}, {"A2B0", tag_desc("x")}};
    Buf cmyk = profile("CMYK", "Lab ", cmyk_tags, 2);
    CHECK(px_icc_parse(cmyk.data, cmyk.size, &unsupported, name, sizeof name, err, sizeof err) == NULL);
    CHECK(unsupported && strcmp(name, "Revestido FOGRA teste") == 0 && err[0]);
    /* RGB só com tabelas (sem rXYZ): sem suporte */
    Tag lut_tags[] = {{"desc", tag_desc("Tabelas")}, {"A2B0", tag_desc("x")}};
    Buf lut = profile("RGB ", "Lab ", lut_tags, 2);
    CHECK(px_icc_parse(lut.data, lut.size, &unsupported, NULL, 0, err, sizeof err) == NULL && unsupported);
    /* danificados */
    Buf adobe = adobe_profile();
    CHECK(px_icc_parse(adobe.data, 100, &unsupported, NULL, 0, err, sizeof err) == NULL && !unsupported);
    CHECK(px_icc_parse(adobe.data, adobe.size - 4, &unsupported, NULL, 0, err, sizeof err) == NULL); /* tamanho declarado maior */
    Buf bad = adobe;
    memcpy(bad.data + 36, "xxxx", 4);
    CHECK(px_icc_parse(bad.data, bad.size, NULL, NULL, 0, err, sizeof err) == NULL);
    bad = adobe;
    bad.data[132 + 12 + 4] = 0x7f; /* deslocamento de etiqueta fora */
    CHECK(px_icc_parse(bad.data, bad.size, NULL, NULL, 0, err, sizeof err) == NULL);
    bad = adobe;
    bad.data[131] = 200; /* contagem de etiquetas impossível */
    CHECK(px_icc_parse(bad.data, bad.size, NULL, NULL, 0, err, sizeof err) == NULL);
    /* matriz degenerada (verde = vermelho) */
    Buf degenerate = rgb_profile("x", ADOBE[0], ADOBE[0], ADOBE[2], tag_gamma(2.2), false);
    CHECK(px_icc_parse(degenerate.data, degenerate.size, NULL, NULL, 0, err, sizeof err) == NULL);
    CHECK(px_icc_parse(NULL, 0, NULL, NULL, 0, err, sizeof err) == NULL);

    /* bytes trocados ao acaso: recusa ou perfil utilizável, nunca queda */
    unsigned seed = 12345u;
    PxRaster *r = px_raster_new(4, 4);
    int parsed = 0;
    for (int round = 0; round < 3000; ++round) {
        Buf m = adobe;
        for (int k = 0; k < 4; ++k) {
            seed = seed * 1103515245u + 12345u;
            m.data[(seed >> 8) % m.size] = (uint8_t)(seed >> 20);
        }
        PxIcc *icc = px_icc_parse(m.data, m.size, NULL, name, sizeof name, err, sizeof err);
        if (icc) {
            parsed++;
            px_icc_convert_raster(icc, r);
            (void)px_icc_is_srgb(icc);
            px_icc_free(icc);
        }
    }
    CHECK(parsed > 0);
    px_raster_release(r);
}

/* ---- arquivos ---- */

static uint32_t crc32_png(const uint8_t *p, size_t n) {
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
    }
    return c ^ 0xffffffffu;
}

/* zlib com um bloco "stored" (sem compressão). */
static size_t zlib_store(const uint8_t *in, size_t n, uint8_t *out) {
    size_t o = 0;
    out[o++] = 0x78, out[o++] = 0x01;
    out[o++] = 1; /* último bloco, sem compressão */
    out[o++] = (uint8_t)n, out[o++] = (uint8_t)(n >> 8), out[o++] = (uint8_t)~n, out[o++] = (uint8_t)(~n >> 8);
    memcpy(out + o, in, n);
    o += n;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; ++i) a = (a + in[i]) % 65521u, b = (b + a) % 65521u;
    const uint32_t adler = b << 16 | a;
    out[o++] = (uint8_t)(adler >> 24), out[o++] = (uint8_t)(adler >> 16), out[o++] = (uint8_t)(adler >> 8), out[o++] = (uint8_t)adler;
    return o;
}

static PxDocument *pattern_doc(void) {
    PxDocument *d = px_doc_new(4, 2, px_rgba(0, 0, 0, 255));
    uint8_t *p = d->layers[0].pixels->data;
    static const uint8_t colors[8][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {85, 170, 51}, {128, 128, 128}, {10, 20, 30}, {255, 255, 255}, {0, 0, 0}};
    for (int i = 0; i < 8; ++i) memcpy(p + i * 4, colors[i], 3);
    return d;
}

static void check_adobe_pixels(const PxDocument *d, const char *what) {
    /* ADOBE_OUT da referência, nos 6 primeiros pixels; branco e preto ficam */
    static const uint8_t out[8][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {0, 172, 30}, {129, 129, 129}, {0, 12, 24}, {255, 255, 255}, {0, 0, 0}};
    CHECK(d != NULL);
    if (!d) return;
    const uint8_t *p = d->layers[0].pixels->data;
    int bad = 0;
    for (int i = 0; i < 8; ++i)
        for (int c = 0; c < 3; ++c) bad += abs((int)p[i * 4 + c] - (int)out[i][c]) > 1;
    CHECK(bad == 0);
    if (bad) fprintf(stderr, "  %s: %d valores fora\n", what, bad);
}

static uint8_t *read_all(const char *path, size_t *size) { return px_read_file(path, size); }

static void test_png_and_jpeg(void) {
    char err[256] = "", note[256] = "";
    Buf icc = adobe_profile();
    PxDocument *d = pattern_doc();

    /* PNG: iCCP logo depois do IHDR */
    CHECK(px_image_export(d, "icc_teste.png", 90, err, sizeof err));
    size_t size = 0;
    uint8_t *png = read_all("icc_teste.png", &size);
    static uint8_t chunk[70000];
    size_t c = 8;
    memcpy(chunk + c, "iCCP", 4);
    memcpy(chunk + c + 4, "Adobe\0\0", 7);
    const size_t body = 7 + zlib_store(icc.data, icc.size, chunk + c + 11);
    chunk[0] = (uint8_t)(body >> 24), chunk[1] = (uint8_t)(body >> 16), chunk[2] = (uint8_t)(body >> 8), chunk[3] = (uint8_t)body;
    memmove(chunk + 4, chunk + 8, body + 4);
    const uint32_t crc = crc32_png(chunk + 4, body + 4);
    size_t chunk_size = 8 + body;
    chunk[chunk_size++] = (uint8_t)(crc >> 24), chunk[chunk_size++] = (uint8_t)(crc >> 16), chunk[chunk_size++] = (uint8_t)(crc >> 8), chunk[chunk_size++] = (uint8_t)crc;
    const size_t ihdr_end = 8 + 25;
    uint8_t *tagged = malloc(size + chunk_size);
    memcpy(tagged, png, ihdr_end);
    memcpy(tagged + ihdr_end, chunk, chunk_size);
    memcpy(tagged + ihdr_end + chunk_size, png + ihdr_end, size - ihdr_end);
    size_t icc_size = 0;
    uint8_t *found = px_image_embedded_icc(tagged, size + chunk_size, &icc_size);
    CHECK(found && icc_size == icc.size && memcmp(found, icc.data, icc.size) == 0);
    free(found);
    CHECK(px_write_file("icc_teste.png", tagged, size + chunk_size));
    PxDocument *back = px_io_open_noted("icc_teste.png", err, sizeof err, note, sizeof note);
    check_adobe_pixels(back, "PNG");
    CHECK(strstr(note, "Adobe RGB (1998) teste") && strstr(note, "convertido para sRGB"));
    px_doc_free(back);
    /* iCCP depois do IDAT não conta (a especificação exige antes) */
    memcpy(tagged, png, size - 12);
    memcpy(tagged + size - 12, chunk, chunk_size);
    memcpy(tagged + size - 12 + chunk_size, png + size - 12, 12);
    CHECK(px_image_embedded_icc(tagged, size + chunk_size, &icc_size) == NULL);
    CHECK(px_image_embedded_icc(png, size, &icc_size) == NULL);
    free(tagged);
    free(png);

    /* JPEG: dois segmentos APP2 fora de ordem (2 antes de 1) */
    CHECK(px_image_export(d, "icc_teste.jpg", 100, err, sizeof err));
    PxDocument *raw = px_io_open("icc_teste.jpg", err, sizeof err); /* a mesma decodificação, sem perfil */
    uint8_t *jpg = read_all("icc_teste.jpg", &size);
    const size_t half = icc.size / 2;
    uint8_t *with = malloc(size + icc.size + 64);
    size_t o = 0;
    memcpy(with, jpg, 2), o = 2;
    for (int part = 2; part >= 1; --part) {
        const size_t n = part == 1 ? half : icc.size - half;
        const size_t length = 2 + 14 + n;
        with[o++] = 0xFF, with[o++] = 0xE2, with[o++] = (uint8_t)(length >> 8), with[o++] = (uint8_t)length;
        memcpy(with + o, "ICC_PROFILE\0", 12), o += 12;
        with[o++] = (uint8_t)part, with[o++] = 2;
        memcpy(with + o, icc.data + (part == 1 ? 0 : half), n), o += n;
    }
    memcpy(with + o, jpg + 2, size - 2), o += size - 2;
    found = px_image_embedded_icc(with, o, &icc_size);
    CHECK(found && icc_size == icc.size && memcmp(found, icc.data, icc.size) == 0);
    free(found);
    /* faltando a parte 1: ignorado */
    CHECK(px_image_embedded_icc(with, 4 + 14 + (icc.size - half) + 2, &icc_size) == NULL);
    CHECK(px_write_file("icc_teste.jpg", with, o));
    back = px_io_open_noted("icc_teste.jpg", err, sizeof err, note, sizeof note);
    CHECK(back && strstr(note, "convertido para sRGB"));
    PxIcc *parsed = px_icc_parse(icc.data, icc.size, NULL, NULL, 0, err, sizeof err);
    if (back && raw && parsed) { /* igual a converter os pixels decodificados sem perfil */
        px_icc_convert_raster(parsed, raw->layers[0].pixels);
        CHECK(memcmp(back->layers[0].pixels->data, raw->layers[0].pixels->data, 4u * 4u * 2u) == 0);
    }
    px_icc_free(parsed);
    px_doc_free(raw);
    px_doc_free(back);
    free(with);
    free(jpg);
    px_doc_free(d);
    px_remove_file("icc_teste.png");
    px_remove_file("icc_teste.jpg");
}

/* TIFF mínimo montado à mão: 4 × 2 RGB 8 bits, sem compressão, com a etiqueta 34675. */
static void test_tiff(void) {
    Buf icc = adobe_profile();
    PxDocument *d = pattern_doc();
    static uint8_t t[80000];
    size_t o = 0;
    memcpy(t, "II*\0", 4);
    const int entries = 10;
    const uint32_t ifd = 8, after = ifd + 2 + (uint32_t)entries * 12 + 4;
    const uint32_t bits_at = after, pixels_at = bits_at + 8, icc_at = pixels_at + 24;
    t[4] = (uint8_t)ifd;
    o = ifd;
    t[o++] = (uint8_t)entries, t[o++] = 0;
#define ENTRY(tag, type, count, value)                                                                                \
    do {                                                                                                              \
        t[o++] = (uint8_t)(tag), t[o++] = (uint8_t)((tag) >> 8), t[o++] = (uint8_t)(type), t[o++] = 0;                \
        const uint32_t _c = (count), _v = (value);                                                                    \
        for (int _k = 0; _k < 4; ++_k) t[o++] = (uint8_t)(_c >> (8 * _k));                                            \
        for (int _k = 0; _k < 4; ++_k) t[o++] = (uint8_t)(_v >> (8 * _k));                                            \
    } while (0)
    ENTRY(256, 3, 1, 4);
    ENTRY(257, 3, 1, 2);
    ENTRY(258, 3, 3, bits_at);
    ENTRY(259, 3, 1, 1);
    ENTRY(262, 3, 1, 2);
    ENTRY(273, 4, 1, pixels_at);
    ENTRY(277, 3, 1, 3);
    ENTRY(278, 3, 1, 2);
    ENTRY(279, 4, 1, 24);
    ENTRY(34675, 7, (uint32_t)icc.size, icc_at);
#undef ENTRY
    memset(t + o, 0, 4);
    o = bits_at;
    for (int i = 0; i < 3; ++i) t[o++] = 8, t[o++] = 0;
    o = pixels_at;
    for (int i = 0; i < 8; ++i) memcpy(t + o + (size_t)i * 3, d->layers[0].pixels->data + i * 4, 3);
    memcpy(t + icc_at, icc.data, icc.size);
    CHECK(px_write_file("icc_teste.tif", t, icc_at + icc.size));
    char err[256] = "", note[256] = "";
    PxDocument *back = px_io_open_noted("icc_teste.tif", err, sizeof err, note, sizeof note);
    if (!back) fprintf(stderr, "  TIFF: %s\n", err);
    check_adobe_pixels(back, "TIFF");
    CHECK(strstr(note, "convertido para sRGB") != NULL);
    px_doc_free(back);
    /* etiqueta apontando para fora do arquivo: o TIFF abre sem conversão */
    t[ifd + 2 + 9 * 12 + 8] = 0xff, t[ifd + 2 + 9 * 12 + 9] = 0xff;
    CHECK(px_write_file("icc_teste.tif", t, icc_at + icc.size));
    back = px_io_open_noted("icc_teste.tif", err, sizeof err, note, sizeof note);
    CHECK(back && note[0] == '\0' && back->layers[0].pixels->data[3 * 4 + 0] == 85);
    px_doc_free(back);
    px_doc_free(d);
    px_remove_file("icc_teste.tif");
}

/* PSD do próprio gravador com o recurso 1039 inserido (camadas de pixels). */
static void test_psd(void) {
    Buf icc = adobe_profile();
    PxDocument *d = pattern_doc();
    px_doc_add_layer(d, "Vazia");
    uint8_t *psd = NULL;
    size_t size = 0;
    char err[256] = "", note[512] = "";
    CHECK(px_psd_encode(d, &psd, &size, NULL, err, sizeof err));
    /* cabeçalho 26 + modo de cor (4 + n) + recursos (4 + n) */
    const size_t mode_len = (size_t)psd[26] << 24 | (size_t)psd[27] << 16 | (size_t)psd[28] << 8 | psd[29];
    const size_t res_at = 30 + mode_len;
    const size_t res_len = (size_t)psd[res_at] << 24 | (size_t)psd[res_at + 1] << 16 | (size_t)psd[res_at + 2] << 8 | psd[res_at + 3];
    const size_t block = 4 + 2 + 2 + 4 + ((icc.size + 1) & ~(size_t)1);
    uint8_t *out = malloc(size + block);
    memcpy(out, psd, res_at + 4 + res_len);
    size_t o = res_at + 4 + res_len;
    memcpy(out + o, "8BIM", 4), o += 4;
    out[o++] = 1039 >> 8, out[o++] = 1039 & 255, out[o++] = 0, out[o++] = 0;
    out[o++] = (uint8_t)(icc.size >> 24), out[o++] = (uint8_t)(icc.size >> 16), out[o++] = (uint8_t)(icc.size >> 8), out[o++] = (uint8_t)icc.size;
    memcpy(out + o, icc.data, icc.size), o += icc.size;
    if (icc.size % 2) out[o++] = 0;
    memcpy(out + o, psd + res_at + 4 + res_len, size - res_at - 4 - res_len);
    o += size - res_at - 4 - res_len;
    const size_t new_len = res_len + block;
    out[res_at] = (uint8_t)(new_len >> 24), out[res_at + 1] = (uint8_t)(new_len >> 16), out[res_at + 2] = (uint8_t)(new_len >> 8), out[res_at + 3] = (uint8_t)new_len;
    PxPsdReport report;
    PxDocument *back = px_psd_decode(out, o, &report, err, sizeof err);
    if (!back) fprintf(stderr, "  PSD: %s\n", err);
    check_adobe_pixels(back, "PSD");
    CHECK(back && back->layer_count == 2);
    CHECK(report.color.status == PX_COLOR_CONVERTED && strcmp(report.color.name, "Adobe RGB (1998) teste") == 0);
    px_psd_report_text(&report, false, note, sizeof note);
    CHECK(strstr(note, "convertido para sRGB") != NULL);
    px_psd_report_text(&report, true, note, sizeof note); /* na gravação o perfil não aparece */
    CHECK(strstr(note, "Perfil") == NULL);
    px_doc_free(back);
    free(out);
    free(psd);
    px_doc_free(d);
}

/* Camadas de preenchimento: a cor da especificação é convertida e os pixels, gerados de novo;
 * a máscara da camada fica como estava. */
static void test_fill_layers(void) {
    Buf icc = adobe_profile();
    PxDocument *d = pattern_doc();
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_SOLID, px_rgba(85, 170, 51, 255), px_rgba(0, 0, 0, 255));
    const int fill = px_doc_add_fill_layer(d, &spec, "Cor");
    CHECK(fill == 1);
    PxColorReport report;
    px_icc_apply_embedded(d, icc.data, icc.size, &report);
    CHECK(report.status == PX_COLOR_CONVERTED);
    check_adobe_pixels(d, "documento");
    if (fill == 1 && d->layers[1].fill) {
        const float *c = d->layers[1].fill->color; /* (85,170,51) Adobe → (0,172,30) sRGB */
        CHECK(fabs(c[0] * 255 - 0) <= 1.0 && fabs(c[1] * 255 - 172) <= 1.0 && fabs(c[2] * 255 - 30) <= 1.0);
        const uint8_t *p = d->layers[1].pixels->data;
        CHECK(abs(p[0] - 0) <= 1 && abs(p[1] - 172) <= 1 && abs(p[2] - 30) <= 1 && p[3] == 255);
    }
    px_doc_free(d);
}

static void test_report_text(void) {
    char out[256];
    PxColorReport r = {PX_COLOR_NONE, "", false};
    px_color_report_text(&r, out, sizeof out);
    CHECK(out[0] == '\0');
    r.status = PX_COLOR_SRGB;
    px_color_report_text(&r, out, sizeof out);
    CHECK(out[0] == '\0');
    r.status = PX_COLOR_CONVERTED;
    px_color_report_text(&r, out, sizeof out);
    CHECK(strcmp(out, "Perfil de cor embutido convertido para sRGB.") == 0);
    r.status = PX_COLOR_UNSUPPORTED;
    strcpy(r.name, "FOGRA39");
    px_color_report_text(&r, out, sizeof out);
    CHECK(strstr(out, "\xe2\x80\x9c" "FOGRA39\xe2\x80\x9d") && strstr(out, "como estão"));
    r.status = PX_COLOR_INVALID;
    px_color_report_text(&r, out, sizeof out);
    CHECK(strstr(out, "danificado") != NULL);
    /* 16 bits reduzidos: a frase vem sozinha ou depois da do perfil */
    r.depth_reduced = true;
    px_color_report_text(&r, out, sizeof out);
    CHECK(strstr(out, "danificado") && strstr(out, ". 16 bits por canal convertidos para 8."));
    r.status = PX_COLOR_SRGB;
    px_color_report_text(&r, out, sizeof out);
    CHECK(strcmp(out, "16 bits por canal convertidos para 8.") == 0);
    r.depth_reduced = false;
    /* nenhum perfil: o documento não muda */
    PxDocument *d = pattern_doc();
    const uint64_t before = px_doc_fingerprint(d);
    px_icc_apply_embedded(d, NULL, 0, &r);
    CHECK(r.status == PX_COLOR_NONE && px_doc_fingerprint(d) == before);
    Buf srgb = rgb_profile("sRGB", SRGB[0], SRGB[1], SRGB[2], tag_para(3, SRGB_PARA, 5), false);
    px_icc_apply_embedded(d, srgb.data, srgb.size, &r);
    CHECK(r.status == PX_COLOR_SRGB && px_doc_fingerprint(d) == before);
    px_doc_free(d);
}

int main(void) {
    run_test("icc: curvas curv e para", test_curves);
    run_test("icc: leitura, nome e sRGB reconhecido", test_parse_and_srgb);
    run_test("icc: conversão igual à referência (LittleCMS)", test_convert_matches_reference);
    run_test("icc: cinza com conexão XYZ e Lab", test_gray);
    run_test("icc: perfis sem suporte e danificados", test_refusals);
    run_test("icc: PNG (iCCP) e JPEG (APP2 em partes)", test_png_and_jpeg);
    run_test("icc: TIFF (etiqueta 34675)", test_tiff);
    run_test("icc: PSD (recurso 1039)", test_psd);
    run_test("icc: cores das camadas de preenchimento", test_fill_layers);
    run_test("icc: relatório e documento sem mudança", test_report_text);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
