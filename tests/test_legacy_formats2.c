/*
 * test_legacy_formats2.c — segunda leva da ficha 05: Radiance HDR (RGBE/XYZE,
 * RLE novo e antigo), Pixar (.pxr, 8/16 bits, tiles, RLE) e Cineon/DPX
 * (.cin/.dpx, 10/16 bits, big/little-endian, orientação). Fixtures montadas à
 * mão no próprio teste (sem amostras externas), ida e volta pelo disco e
 * recusas de arquivos truncados ou malformados.
 *
 * `ctest -R openpixstudio_legacy_formats2_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "io/px_cineon.h"
#include "io/px_file.h"
#include "io/px_hdr.h"
#include "io/px_image.h"
#include "io/px_io.h"
#include "io/px_pxr.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

/* Arquivos de teste ficam na pasta atual (a de build, pelo CTest) ou em OPENPIXSTUDIO_TEST_DIR. */
static void temp_path(char *out, size_t size, const char *name) {
    const char *dir = getenv("OPENPIXSTUDIO_TEST_DIR");
    snprintf(out, size, "%s/%s", dir ? dir : ".", name);
}

static void wr16le(uint8_t *p, unsigned v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void wr16be(uint8_t *p, unsigned v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void wr32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void wr32be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint16_t rd16be(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t rd32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void put16(uint8_t *p, unsigned v, bool big) {
    if (big) wr16be(p, v);
    else wr16le(p, v);
}

static void put32(uint8_t *p, uint32_t v, bool big) {
    if (big) wr32be(p, v);
    else wr32le(p, v);
}

static void put_file(const char *name, const uint8_t *data, size_t size, char *path, size_t path_size) {
    temp_path(path, path_size, name);
    CHECK(px_write_file(path, data, size));
}

static PxDocument *open_bytes(const char *name, const uint8_t *data, size_t size, char *err, size_t err_size,
                              char *path, size_t path_size) {
    put_file(name, data, size, path, path_size);
    return px_io_open(path, err, err_size);
}

static void expect_pixel(const PxDocument *d, int x, int y, unsigned r, unsigned g, unsigned b, unsigned a) {
    CHECK(d != NULL);
    if (!d) return;
    const PxColor8 c = px_doc_sample(d, x, y, false);
    if (c.r != r || c.g != g || c.b != b || c.a != a) {
        fprintf(stderr, "    pixel (%d,%d) = (%u,%u,%u,%u), esperado (%u,%u,%u,%u)\n", x, y, c.r, c.g, c.b, c.a, r,
                g, b, a);
    }
    CHECK(c.r == r && c.g == g && c.b == b && c.a == a);
}

/* Compara com tolerância (HDR/RGBE tem 8 bits de mantissa e pode variar 1 ou 2 níveis). */
static void expect_pixel_near(const PxDocument *d, int x, int y, unsigned r, unsigned g, unsigned b, unsigned tol) {
    CHECK(d != NULL);
    if (!d) return;
    const PxColor8 c = px_doc_sample(d, x, y, false);
    const int dr = (int)c.r - (int)r, dg = (int)c.g - (int)g, db = (int)c.b - (int)b;
    if (abs(dr) > (int)tol || abs(dg) > (int)tol || abs(db) > (int)tol || c.a != 255u) {
        fprintf(stderr, "    pixel (%d,%d) = (%u,%u,%u,%u), esperado ~(%u,%u,%u)\n", x, y, c.r, c.g, c.b, c.a, r, g,
                b);
    }
    CHECK(abs(dr) <= (int)tol && abs(dg) <= (int)tol && abs(db) <= (int)tol && c.a == 255u);
}

static void expect_fail(const char *label, const char *name, const uint8_t *data, size_t size, const char *needle) {
    char err[256] = "", path[512];
    put_file(name, data, size, path, sizeof path);
    PxDocument *d = px_io_open(path, err, sizeof err);
    if (d || err[0] == '\0' || (needle && !strstr(err, needle))) {
        fprintf(stderr, "    %s: esperava recusa com \"%s\"; veio %s / \"%s\"\n", label, needle ? needle : "",
                d ? "documento" : "NULL", err);
    }
    CHECK(d == NULL && err[0] != '\0' && (!needle || strstr(err, needle)));
    px_doc_free(d);
    CHECK(px_remove_file(path));
}

/* ---- padrão de imagem para as idas e voltas ---- */

static PxColor8 pattern_color(int x, int y, int w) {
    switch ((y * w + x) % 8) {
    case 0: return px_rgba(0, 0, 0, 255);
    case 1: return px_rgba(255, 255, 255, 255);
    case 2: return px_rgba(255, 0, 0, 255);
    case 3: return px_rgba(0, 255, 0, 255);
    case 4: return px_rgba(0, 0, 255, 255);
    case 5: return px_rgba(10, 20, 30, 255);
    case 6: return px_rgba(128, 128, 128, 255);
    default: return px_rgba((uint8_t)(x * 37), (uint8_t)(y * 53), (uint8_t)((x + y) * 29), 255);
    }
}

/* Documento do padrão; (0, 0) é vermelho com alfa 0 (compõe sobre branco). */
static PxDocument *pattern_document(int w, int h) {
    PxDocument *d = px_doc_new(w, h, px_rgba(0, 0, 0, 0));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            PxColor8 c = pattern_color(x, y, w);
            if (x == 0 && y == 0) c = px_rgba(255, 0, 0, 0);
            uint8_t *p = px_raster_at(d->layers[0].pixels, x, y);
            p[0] = c.r;
            p[1] = c.g;
            p[2] = c.b;
            p[3] = c.a;
        }
    return d;
}

/* RGB esperado depois de compor sobre branco (como as exportações sem alfa). */
static void expected_rgb(int x, int y, int w, uint8_t rgb[3]) {
    if (x == 0 && y == 0) {
        rgb[0] = rgb[1] = rgb[2] = 255;
        return;
    }
    const PxColor8 c = pattern_color(x, y, w);
    rgb[0] = c.r;
    rgb[1] = c.g;
    rgb[2] = c.b;
}

/* ======================================================================
 * Radiance HDR
 * ====================================================================== */

/* (m + 0,5) · 2^(E − 136), limitado a 0..1 e arredondado: mesma regra da ficha [E]/[A]. */
static void hdr_expect_rgbe(const uint8_t rgbe[4], uint8_t rgb[3]) {
    if (rgbe[3] == 0) {
        rgb[0] = rgb[1] = rgb[2] = 0;
        return;
    }
    const double f = ldexp(1.0, (int)rgbe[3] - 136);
    for (int c = 0; c < 3; ++c) {
        double v = ((double)rgbe[c] + 0.5) * f;
        if (v > 1.0) v = 1.0;
        if (v < 0.0) v = 0.0;
        rgb[c] = (uint8_t)(v * 255.0 + 0.5);
    }
}

/* XYZE → RGB linear sRGB (D65), como documentado [A]. */
static void hdr_expect_xyze(const uint8_t rgbe[4], uint8_t rgb[3]) {
    if (rgbe[3] == 0) {
        rgb[0] = rgb[1] = rgb[2] = 0;
        return;
    }
    const double f = ldexp(1.0, (int)rgbe[3] - 136);
    const double x = ((double)rgbe[0] + 0.5) * f;
    const double y = ((double)rgbe[1] + 0.5) * f;
    const double z = ((double)rgbe[2] + 0.5) * f;
    const double v[3] = {3.2404542 * x - 1.5371385 * y - 0.4985314 * z,
                         -0.9692660 * x + 1.8760108 * y + 0.0415560 * z,
                         0.0556434 * x - 0.2040259 * y + 1.0572252 * z};
    for (int c = 0; c < 3; ++c) {
        double t = v[c];
        if (t > 1.0) t = 1.0;
        if (t < 0.0) t = 0.0;
        rgb[c] = (uint8_t)(t * 255.0 + 0.5);
    }
}

/* Início do arquivo: mágica, comentário, FORMAT= e linha de resolução. */
static size_t hdr_begin(uint8_t *file, const char *magic, const char *format, const char *resolution) {
    const int n = snprintf((char *)file, 1024, "%s\n# teste HDR\nEXPOSURE=1.0\nFORMAT=%s\n\n%s\n", magic, format,
                           resolution);
    return (size_t)n;
}

static size_t hdr_put_literals(uint8_t *out, size_t at, const uint8_t *vals, int n) {
    while (n > 0) {
        const int chunk = n > 128 ? 128 : n;
        out[at++] = (uint8_t)chunk;
        memcpy(out + at, vals, (size_t)chunk);
        at += (size_t)chunk;
        vals += chunk;
        n -= chunk;
    }
    return at;
}

/* Uma varredura RLE novo (largura 8..32767): 2,2, contagem, 4 componentes em literais. */
static size_t hdr_put_rle_literal(uint8_t *out, size_t at, const uint8_t pixels[][4], int width) {
    out[at++] = 2;
    out[at++] = 2;
    out[at++] = (uint8_t)(width >> 8);
    out[at++] = (uint8_t)(width & 0xFF);
    for (int c = 0; c < 4; ++c) {
        uint8_t vals[256];
        for (int x = 0; x < width; ++x) vals[x] = pixels[x][c];
        at = hdr_put_literals(out, at, vals, width);
    }
    return at;
}

static void test_hdr_read(void) {
    uint8_t file[4096], rgb[3];
    char err[256] = "", path[512];
    size_t at, size;

    /* 1) RLE novo (10 x 2, -Y 2 +X 10): linha 0 só com repetições; linha 1 mista. */
    {
        uint8_t row0[10][4], row1[10][4];
        for (int x = 0; x < 10; ++x) memcpy(row0[x], (uint8_t[]){128, 128, 128, 129}, 4);
        const uint8_t base[4] = {128, 64, 32, 129};
        memcpy(row1[0], (uint8_t[]){128, 128, 128, 129}, 4);
        memcpy(row1[1], base, 4);
        memcpy(row1[2], (uint8_t[]){0, 0, 0, 0}, 4);
        memcpy(row1[3], (uint8_t[]){64, 64, 64, 128}, 4);
        for (int x = 4; x < 8; ++x) memcpy(row1[x], (uint8_t[]){10, 20, 30, 129}, 4);
        for (int x = 8; x < 10; ++x) memcpy(row1[x], (uint8_t[]){0, 0, 0, 0}, 4);
        at = hdr_begin(file, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 2 +X 10");
        /* linha 0: cada componente é uma repetição de 10 */
        file[at++] = 2;
        file[at++] = 2;
        file[at++] = 0;
        file[at++] = 10;
        for (int c = 0; c < 4; ++c) {
            file[at++] = (uint8_t)(128 + 10);
            file[at++] = row0[0][c];
        }
        /* linha 1: cada componente = 4 literais, repetição de 4 e 2 literais */
        file[at++] = 2;
        file[at++] = 2;
        file[at++] = 0;
        file[at++] = 10;
        for (int c = 0; c < 4; ++c) {
            file[at++] = 4;
            for (int x = 0; x < 4; ++x) file[at++] = row1[x][c];
            file[at++] = 128 + 4;
            file[at++] = row1[4][c];
            file[at++] = 2;
            file[at++] = row1[8][c];
            file[at++] = row1[9][c];
        }
        size = at;
        PxDocument *d = open_bytes("hdr_rle_novo.hdr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 10 && d->height == 2);
        if (d) {
            for (int x = 0; x < 10; ++x) {
                hdr_expect_rgbe((const uint8_t *)"\x80\x80\x80\x81", rgb);
                expect_pixel(d, x, 0, rgb[0], rgb[1], rgb[2], 255);
            }
            for (int x = 0; x < 10; ++x) {
                hdr_expect_rgbe(row1[x], rgb);
                expect_pixel(d, x, 1, rgb[0], rgb[1], rgb[2], 255);
            }
            /* valores fixos conferidos à mão: (128,64,32,129) → (255,128,65) */
            expect_pixel(d, 1, 1, 255, 128, 65, 255);
            expect_pixel(d, 2, 1, 0, 0, 0, 255);
            expect_pixel(d, 3, 1, 64, 64, 64, 255);
            expect_pixel(d, 4, 1, 21, 41, 61, 255);
            expect_pixel(d, 7, 1, 21, 41, 61, 255);
            expect_pixel(d, 8, 1, 0, 0, 0, 255);
            expect_pixel(d, 0, 1, 255, 255, 255, 255);
            expect_pixel(d, 1, 1, 255, 128, 65, 255);
            expect_pixel(d, 4, 1, 21, 41, 61, 255);
            expect_pixel(d, 9, 1, 0, 0, 0, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 2) Literais em blocos de 128 num RLE novo de largura 130. */
    {
        enum { W = 130 };
        uint8_t pixels[W][4];
        for (int x = 0; x < W; ++x) {
            pixels[x][0] = (uint8_t)(x * 2);
            pixels[x][1] = (uint8_t)(x * 3);
            pixels[x][2] = (uint8_t)(x * 4);
            pixels[x][3] = 129;
        }
        at = hdr_begin(file, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 130");
        at = hdr_put_rle_literal(file, at, pixels, W);
        PxDocument *d = open_bytes("hdr_rle_longo.hdr", file, at, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == W && d->height == 1);
        if (d) {
            for (int x = 0; x < W; x += 17) {
                hdr_expect_rgbe(pixels[x], rgb);
                expect_pixel(d, x, 0, rgb[0], rgb[1], rgb[2], 255);
            }
            hdr_expect_rgbe(pixels[129], rgb);
            expect_pixel(d, 129, 0, rgb[0], rgb[1], rgb[2], 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 3) Dados crus (largura < 8). */
    {
        at = hdr_begin(file, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 3");
        memcpy(file + at, (uint8_t[]){128, 128, 128, 129, 128, 64, 32, 129, 0, 0, 0, 0}, 12);
        at += 12;
        PxDocument *d = open_bytes("hdr_cru.hdr", file, at, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 3 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 255, 255, 255, 255);
            expect_pixel(d, 1, 0, 255, 128, 65, 255);
            expect_pixel(d, 2, 0, 0, 0, 0, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 4) RLE antigo: (1,1,1,n) repete o pixel anterior; o marcador ocupa uma das repetições. */
    {
        at = hdr_begin(file, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 5");
        memcpy(file + at, (uint8_t[]){128, 128, 128, 129}, 4);
        at += 4;
        memcpy(file + at, (uint8_t[]){1, 1, 1, 2}, 4); /* posições 1 e 2 */
        at += 4;
        memcpy(file + at, (uint8_t[]){0, 0, 0, 0}, 4); /* posição 3 */
        at += 4;
        memcpy(file + at, (uint8_t[]){1, 1, 1, 1}, 4); /* posição 4 */
        at += 4;
        PxDocument *d = open_bytes("hdr_rle_antigo.hdr", file, at, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 5 && d->height == 1);
        if (d) {
            for (int x = 0; x < 3; ++x) expect_pixel(d, x, 0, 255, 255, 255, 255);
            for (int x = 3; x < 5; ++x) expect_pixel(d, x, 0, 0, 0, 0, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 5) RLE antigo encadeado: marcador com n=1 (1 pixel) e outro marcador com n<<8=256. */
    {
        at = hdr_begin(file, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 300");
        memcpy(file + at, (uint8_t[]){128, 128, 128, 129}, 4);
        at += 4;
        memcpy(file + at, (uint8_t[]){1, 1, 1, 1}, 4);
        at += 4;
        memcpy(file + at, (uint8_t[]){1, 1, 1, 1}, 4);
        at += 4;
        for (int x = 0; x < 42; ++x) {
            memcpy(file + at, (uint8_t[]){0, 0, 0, 0}, 4);
            at += 4;
        }
        PxDocument *d = open_bytes("hdr_rle_encadeado.hdr", file, at, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 300 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 255, 255, 255, 255);
            expect_pixel(d, 1, 0, 255, 255, 255, 255);
            expect_pixel(d, 2, 0, 255, 255, 255, 255);
            expect_pixel(d, 257, 0, 255, 255, 255, 255);
            expect_pixel(d, 258, 0, 0, 0, 0, 255);
            expect_pixel(d, 299, 0, 0, 0, 0, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 6) Orientação: sinais e ordem dos eixos na linha de resolução. */
    {
        const uint8_t pix[6][4] = {{128, 128, 128, 129}, {64, 64, 64, 129}, {64, 64, 64, 128},
                                   {32, 32, 32, 129},    {10, 20, 30, 129},   {0, 0, 0, 0}};
        uint8_t exp[6][3];
        for (int i = 0; i < 6; ++i) hdr_expect_rgbe(pix[i], exp[i]);
        static const struct {
            const char *res;
            int pos[6][2]; /* posição esperada de cada pixel do arquivo */
        } cases[] = {
            {"-Y 2 +X 3", {{0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {2, 1}}},
            {"+Y 2 +X 3", {{0, 1}, {1, 1}, {2, 1}, {0, 0}, {1, 0}, {2, 0}}},
            {"-Y 2 -X 3", {{2, 0}, {1, 0}, {0, 0}, {2, 1}, {1, 1}, {0, 1}}},
            {"+X 3 -Y 2", {{0, 0}, {0, 1}, {1, 0}, {1, 1}, {2, 0}, {2, 1}}},
            {"-X 3 +Y 2", {{2, 1}, {2, 0}, {1, 1}, {1, 0}, {0, 1}, {0, 0}}},
        };
        for (size_t k = 0; k < PX_ARRAY_LEN(cases); ++k) {
            at = hdr_begin(file, "#?RADIANCE", "32-bit_rle_rgbe", cases[k].res);
            memcpy(file + at, pix, sizeof pix);
            at += sizeof pix;
            PxDocument *d = open_bytes("hdr_orientacao.hdr", file, at, err, sizeof err, path, sizeof path);
            CHECK(d && d->width == 3 && d->height == 2);
            if (d) {
                for (int i = 0; i < 6; ++i) {
                    const int x = cases[k].pos[i][0], y = cases[k].pos[i][1];
                    expect_pixel(d, x, y, exp[i][0], exp[i][1], exp[i][2], 255);
                }
            }
            px_doc_free(d);
            CHECK(px_remove_file(path));
        }
    }

    /* 7) XYZE: matriz XYZ→RGB linear sRGB; pigmento vermelho e branco. */
    {
        at = hdr_begin(file, "#?RADIANCE", "32-bit_rle_xyze", "-Y 1 +X 2");
        /* p0 ≈ XYZ de (1, 0, 0) em RGB linear; p1 = XYZ (128,128,128,129) */
        const uint8_t raw[8] = {105, 54, 4, 128, 128, 128, 128, 129};
        memcpy(file + at, raw, sizeof raw);
        at += sizeof raw;
        PxDocument *d = open_bytes("hdr_xyze.hdr", file, at, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            uint8_t e[3];
            hdr_expect_xyze(raw, e);
            expect_pixel(d, 0, 0, e[0], e[1], e[2], 255);
            hdr_expect_xyze(raw + 4, e);
            expect_pixel(d, 1, 0, e[0], e[1], e[2], 255);
            expect_pixel(d, 0, 0, 255, 0, 0, 255);
            expect_pixel(d, 1, 0, 255, 243, 233, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 8) Mágica antiga #?RGBE aceita [A]. */
    {
        at = hdr_begin(file, "#?RGBE", "32-bit_rle_rgbe", "-Y 1 +X 1");
        memcpy(file + at, (uint8_t[]){128, 128, 128, 129}, 4);
        at += 4;
        PxDocument *d = open_bytes("hdr_rgbe.hdr", file, at, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 1 && d->height == 1);
        if (d) expect_pixel(d, 0, 0, 255, 255, 255, 255);
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }
}

static void test_hdr_rejects(void) {
    uint8_t file[2048] = {0};
    const char *bad;

    expect_fail("hdr vazio", "hdr_vazio.hdr", file, 0, "truncado");
    bad = "#?PIC\n\n-Y 1 +X 1\n";
    expect_fail("hdr mágica", "hdr_magica.hdr", (const uint8_t *)bad, strlen(bad), "mágica");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n-Y 1 +X 1\n";
    expect_fail("hdr sem linha vazia", "hdr_sem_vazia.hdr", (const uint8_t *)bad, strlen(bad), "linha vazia");
    bad = "#?RADIANCE\n# sem formato\n\n-Y 1 +X 1\n";
    expect_fail("hdr sem format", "hdr_sem_format.hdr", (const uint8_t *)bad, strlen(bad), "FORMAT");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgb\n\n-Y 1 +X 1\n";
    expect_fail("hdr formato", "hdr_formato.hdr", (const uint8_t *)bad, strlen(bad), "Formato HDR");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 0 +X 1\n";
    expect_fail("hdr largura zero", "hdr_zero.hdr", (const uint8_t *)bad, strlen(bad), "resolução");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 20001 +X 1\n";
    expect_fail("hdr grande", "hdr_grande.hdr", (const uint8_t *)bad, strlen(bad), "grande demais");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X\n";
    expect_fail("hdr resolução curta", "hdr_res_curta.hdr", (const uint8_t *)bad, strlen(bad), "resolução");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +Y 2\n";
    expect_fail("hdr eixos iguais", "hdr_res_eixos.hdr", (const uint8_t *)bad, strlen(bad), "resolução");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\nY 2 +X 2\n";
    expect_fail("hdr sem sinal", "hdr_res_sinal.hdr", (const uint8_t *)bad, strlen(bad), "resolução");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 3 extra\n";
    expect_fail("hdr resolução sobra", "hdr_res_sobra.hdr", (const uint8_t *)bad, strlen(bad), "resolução");
    bad = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n";
    expect_fail("hdr sem dados", "hdr_sem_dados.hdr", (const uint8_t *)bad, strlen(bad), "truncado");

    /* RLE novo: contagem diferente da largura, contador zero, repetição e literais além da linha. */
    uint8_t buf[1024];
    size_t at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 10");
    memcpy(buf + at, (uint8_t[]){2, 2, 0, 9}, 4);
    expect_fail("hdr rle contagem", "hdr_rle_conta.hdr", buf, at + 4, "contagem");
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 10");
    memcpy(buf + at, (uint8_t[]){2, 2, 0, 10, 0}, 5);
    expect_fail("hdr rle zero", "hdr_rle_zero.hdr", buf, at + 5, "contador zero");
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 10");
    memcpy(buf + at, (uint8_t[]){2, 2, 0, 10, 128 + 11, 0}, 6);
    expect_fail("hdr rle repetição longa", "hdr_rle_longa.hdr", buf, at + 6, "repetição");
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 10");
    memcpy(buf + at, (uint8_t[]){2, 2, 0, 10, 11}, 5);
    expect_fail("hdr rle literais longos", "hdr_rle_lit.hdr", buf, at + 5, "literais");
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 10");
    memcpy(buf + at, (uint8_t[]){2, 2, 0, 10, 10, 1, 2, 3}, 8);
    expect_fail("hdr rle truncado", "hdr_rle_trunc.hdr", buf, at + 8, "RLE");
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 10");
    memcpy(buf + at, (uint8_t[]){2, 2}, 2);
    expect_fail("hdr rle cabeçalho curto", "hdr_rle_curto.hdr", buf, at + 2, "truncado");

    /* RLE antigo: marcador sem pixel anterior, repetição zero e maior que a linha. */
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 4");
    memcpy(buf + at, (uint8_t[]){1, 1, 1, 2}, 4);
    expect_fail("hdr antigo sem anterior", "hdr_antigo_ini.hdr", buf, at + 4, "sem pixel anterior");
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 4");
    memcpy(buf + at, (uint8_t[]){128, 128, 128, 129}, 4);
    memcpy(buf + at + 4, (uint8_t[]){1, 1, 1, 0}, 4);
    expect_fail("hdr antigo repetição zero", "hdr_antigo_zero.hdr", buf, at + 8, "repetição inválida");
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 4");
    memcpy(buf + at, (uint8_t[]){128, 128, 128, 129}, 4);
    memcpy(buf + at + 4, (uint8_t[]){1, 1, 1, 5}, 4);
    expect_fail("hdr antigo repetição longa", "hdr_antigo_longa.hdr", buf, at + 8, "repetição inválida");
    at = hdr_begin(buf, "#?RADIANCE", "32-bit_rle_rgbe", "-Y 1 +X 4");
    memcpy(buf + at, (uint8_t[]){128, 128, 128, 129}, 4);
    expect_fail("hdr antigo truncado", "hdr_antigo_trunc.hdr", buf, at + 4, "truncado");
}

static void test_hdr_export(void) {
    const int w = 13, h = 7;
    PxDocument *d = pattern_document(w, h);
    char path[512], err[256] = "", note[256] = "";
    temp_path(path, sizeof path, "legacy2_exporta.hdr");
    PxExportOptions o = px_export_defaults(PX_FORMAT_HDR);
    CHECK(px_image_format_for_path(path) == PX_FORMAT_HDR);
    CHECK(px_image_format_for_path("a.pic") == PX_FORMAT_HDR);
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "transparência") != NULL && strstr(note, "RGBE") != NULL);

    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    CHECK(file && size > 40);
    if (file) {
        const char *head = "#?RADIANCE\n# OpenPix Studio\nFORMAT=32-bit_rle_rgbe\n\n";
        CHECK(size > strlen(head) && memcmp(file, head, strlen(head)) == 0);
        const char res[] = "-Y 7 +X 13\n";
        const size_t res_at = strlen(head);
        CHECK(size > res_at + strlen(res) + 4 && memcmp(file + res_at, res, strlen(res)) == 0);
        if (size > res_at + strlen(res) + 4) {
            const uint8_t *rle = file + res_at + strlen(res);
            CHECK(rle[0] == 2 && rle[1] == 2 && rle[2] == 0 && rle[3] == 13);
        }
    }
    free(file);

    PxDocument *back = px_io_open(path, err, sizeof err);
    CHECK(back && back->width == w && back->height == h);
    if (back) {
        int worst = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint8_t rgb[3];
                expected_rgb(x, y, w, rgb);
                const PxColor8 c = px_doc_sample(back, x, y, false);
                const int dr = abs((int)c.r - (int)rgb[0]), dg = abs((int)c.g - (int)rgb[1]),
                          db = abs((int)c.b - (int)rgb[2]);
                if (dr > worst) worst = dr;
                if (dg > worst) worst = dg;
                if (db > worst) worst = db;
                expect_pixel_near(back, x, y, rgb[0], rgb[1], rgb[2], 2);
            }
        CHECK(worst <= 2);
        fprintf(stderr, "    HDR: maior diferença na ida e volta = %d\n", worst);
    }
    px_doc_free(back);
    CHECK(px_remove_file(path));

    /* Largura < 8: dados crus, sem cabeçalho RLE. */
    PxDocument *small = pattern_document(5, 3);
    temp_path(path, sizeof path, "legacy2_exporta.pic");
    note[0] = '\0';
    CHECK(px_image_export_noted(small, path, &o, note, sizeof note, err, sizeof err));
    file = px_read_file(path, &size);
    CHECK(file != NULL);
    if (file) {
        const char head[] = "#?RADIANCE\n# OpenPix Studio\nFORMAT=32-bit_rle_rgbe\n\n-Y 3 +X 5\n";
        CHECK(size == sizeof head - 1 + 5u * 3u * 4u && memcmp(file, head, sizeof head - 1) == 0);
    }
    free(file);
    back = px_io_open(path, err, sizeof err);
    CHECK(back && back->width == 5 && back->height == 3);
    if (back) {
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 5; ++x) {
                uint8_t rgb[3];
                expected_rgb(x, y, 5, rgb);
                expect_pixel_near(back, x, y, rgb[0], rgb[1], rgb[2], 2);
            }
    }
    px_doc_free(back);
    CHECK(px_remove_file(path));

    /* Sem transparência: a nota informa a faixa linear/RGBE, sem falar em alfa. */
    PxDocument *solid = px_doc_new(2, 1, px_rgba(10, 20, 30, 255));
    temp_path(path, sizeof path, "legacy2_exporta_sem_alfa.hdr");
    note[0] = '\0';
    CHECK(px_image_export_noted(solid, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "RGBE") != NULL && strstr(note, "transparência") == NULL);
    CHECK(px_remove_file(path));
    px_doc_free(solid);

    /* Gradiente 0..255: RGBE tem 8 bits de mantissa e pode variar 1 ou 2 níveis. */
    {
        PxDocument *grad = px_doc_new(256, 1, px_rgba(0, 0, 0, 255));
        for (int x = 0; x < 256; ++x) {
            uint8_t *p = px_raster_at(grad->layers[0].pixels, x, 0);
            p[0] = p[1] = p[2] = (uint8_t)x;
            p[3] = 255;
        }
        temp_path(path, sizeof path, "legacy2_exporta_grad.hdr");
        PxExportOptions og = px_export_defaults(PX_FORMAT_HDR);
        note[0] = '\0';
        CHECK(px_image_export_noted(grad, path, &og, note, sizeof note, err, sizeof err));
        PxDocument *gback = px_io_open(path, err, sizeof err);
        CHECK(gback && gback->width == 256 && gback->height == 1);
        int worst = 0;
        if (gback) {
            for (int x = 0; x < 256; ++x) {
                const PxColor8 c = px_doc_sample(gback, x, 0, false);
                const int d0 = abs((int)c.r - x), d1 = abs((int)c.g - x), d2 = abs((int)c.b - x);
                if (d0 > worst) worst = d0;
                if (d1 > worst) worst = d1;
                if (d2 > worst) worst = d2;
            }
        }
        fprintf(stderr, "    HDR: maior diferença no gradiente 0..255 = %d\n", worst);
        CHECK(worst <= 2);
        px_doc_free(gback);
        CHECK(px_remove_file(path));
        px_doc_free(grad);
    }

    /* Canais pequenos em pixel muito claro: a mantissa comum pode variar até 2 níveis. */
    {
        const uint8_t cols[6][3] = {{1, 0, 255}, {253, 255, 255}, {255, 1, 1}, {0, 0, 1}, {1, 1, 1}, {255, 255, 255}};
        PxDocument *mix = px_doc_new(6, 1, px_rgba(0, 0, 0, 255));
        for (int x = 0; x < 6; ++x) {
            uint8_t *p = px_raster_at(mix->layers[0].pixels, x, 0);
            memcpy(p, cols[x], 3);
            p[3] = 255;
        }
        temp_path(path, sizeof path, "legacy2_exporta_mix.hdr");
        PxExportOptions om = px_export_defaults(PX_FORMAT_HDR);
        CHECK(px_image_export_options(mix, path, &om, err, sizeof err));
        PxDocument *mback = px_io_open(path, err, sizeof err);
        CHECK(mback && mback->width == 6 && mback->height == 1);
        if (mback)
            for (int x = 0; x < 6; ++x) expect_pixel_near(mback, x, 0, cols[x][0], cols[x][1], cols[x][2], 2);
        px_doc_free(mback);
        CHECK(px_remove_file(path));
        px_doc_free(mix);
    }

    double estimate = 0;
    CHECK(px_image_estimate(d, &o, &estimate) && estimate > 0);
    o.depth = 16;
    CHECK(!px_export_options_valid(&o));
    /* Extensão que não corresponde ao formato escolhido. */
    PxExportOptions oh = px_export_defaults(PX_FORMAT_HDR);
    temp_path(path, sizeof path, "legacy2_exporta_erro.png");
    err[0] = '\0';
    CHECK(!px_image_export_options(d, path, &oh, err, sizeof err));
    CHECK(strstr(err, "não corresponde") != NULL);
    px_doc_free(d);
}

/* ======================================================================
 * Pixar (PXR)
 * ====================================================================== */

static const uint8_t PXR_MAGIC_LE[4] = {0x80, 0xE8, 0x00, 0x00};

enum { PXR_OFF_H = 416, PXR_OFF_W = 418, PXR_OFF_TH = 420, PXR_OFF_TW = 422, PXR_OFF_MASK = 424,
       PXR_OFF_MODE = 426, PXR_OFF_BLOCK = 428, PXR_TABLE_AT = 0x200, PXR_DATA_AT = 0x400 };

static void pxr_put_header(uint8_t *file, const uint8_t magic[4], unsigned version, unsigned w, unsigned h,
                           unsigned tw, unsigned th, unsigned mask, unsigned mode, unsigned block) {
    memset(file, 0, PXR_DATA_AT); /* cabeçalho + tabela de tiles */
    memcpy(file, magic, 4);
    wr16le(file + 4, version);
    memcpy(file + 6, "teste", 5);
    wr16le(file + PXR_OFF_H, h);
    wr16le(file + PXR_OFF_W, w);
    wr16le(file + PXR_OFF_TH, th);
    wr16le(file + PXR_OFF_TW, tw);
    wr16le(file + PXR_OFF_MASK, mask);
    wr16le(file + PXR_OFF_MODE, mode);
    wr16le(file + PXR_OFF_BLOCK, block);
    wr16le(file + 430, 1);
}

/* Arquivo de um tile despejado em 0x400; devolve o tamanho total. */
static size_t pxr_single_file(uint8_t *file, const uint8_t magic[4], unsigned version, unsigned w, unsigned h,
                              unsigned mask, unsigned mode, const uint8_t *data, size_t data_len) {
    pxr_put_header(file, magic, version, w, h, w, h, mask, mode, 0x400);
    wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
    wr32le(file + PXR_TABLE_AT + 4, (uint32_t)data_len);
    memcpy(file + PXR_DATA_AT, data, data_len);
    return PXR_DATA_AT + data_len;
}

static void test_pxr_read(void) {
    uint8_t file[4096], data[2048];
    char err[256] = "", path[512], note[256] = "";
    size_t size;

    /* 1) 8 bits RGB despejado (máscara 14, modo 2, versão 1). */
    {
        const uint8_t px[3 * 2 * 3] = {10, 20, 30, 40, 50, 60, 70, 80, 90,
                                       1,  2,  3,  4,  5,  6,  250, 251, 252};
        size = pxr_single_file(file, PXR_MAGIC_LE, 1, 3, 2, 14, 2, px, sizeof px);
        PxDocument *d = open_bytes("pxr_rgb.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 3 && d->height == 2 && d->layer_count == 1);
        if (d) {
            expect_pixel(d, 0, 0, 10, 20, 30, 255);
            expect_pixel(d, 1, 0, 40, 50, 60, 255);
            expect_pixel(d, 2, 0, 70, 80, 90, 255);
            expect_pixel(d, 0, 1, 1, 2, 3, 255);
            expect_pixel(d, 1, 1, 4, 5, 6, 255);
            expect_pixel(d, 2, 1, 250, 251, 252, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 2) 8 bits RGBA despejado: alfa preservado. */
    {
        const uint8_t px[2 * 1 * 4] = {10, 20, 30, 40, 50, 60, 70, 80};
        size = pxr_single_file(file, PXR_MAGIC_LE, 1, 2, 1, 15, 2, px, sizeof px);
        PxDocument *d = open_bytes("pxr_rgba.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 10, 20, 30, 40);
            expect_pixel(d, 1, 0, 50, 60, 70, 80);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 3) Só R (máscara 8): cinza; só A (máscara 1): preto com alfa. */
    {
        const uint8_t px[2] = {77, 200};
        size = pxr_single_file(file, PXR_MAGIC_LE, 1, 2, 1, 8, 2, px, sizeof px);
        PxDocument *d = open_bytes("pxr_cinza.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 77, 77, 77, 255);
            expect_pixel(d, 1, 0, 200, 200, 200, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));

        const uint8_t pa[2] = {0, 255};
        size = pxr_single_file(file, PXR_MAGIC_LE, 1, 2, 1, 1, 2, pa, sizeof pa);
        d = open_bytes("pxr_alfa.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 0, 0, 0, 0);
            expect_pixel(d, 1, 0, 0, 0, 0, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 4) 16 bits despejado: little-endian, deslocamento de 3 e saturação; avisa a redução. */
    {
        const uint16_t s[4][3] = {{0x0000, 0x0400, 0x0800},
                                  {0x07FF, 0x0010, 0xFFFF},
                                  {0x0001, 0x0008, 0x0020},
                                  {0x03FF, 0x0401, 0x0808}};
        size_t at = 0;
        for (int i = 0; i < 4; ++i)
            for (int c = 0; c < 3; ++c) {
                wr16le(data + at, s[i][c]);
                at += 2;
            }
        size = pxr_single_file(file, PXR_MAGIC_LE, 1, 2, 2, 14, 3, data, at);
        put_file("pxr_16bits.pxr", file, size, path, sizeof path);
        note[0] = '\0';
        PxDocument *d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
        CHECK(d && d->width == 2 && d->height == 2);
        if (d) {
            expect_pixel(d, 0, 0, 0, 128, 255, 255);
            expect_pixel(d, 1, 0, 255, 2, 255, 255);
            expect_pixel(d, 0, 1, 0, 1, 4, 255);
            expect_pixel(d, 1, 1, 127, 128, 255, 255);
        }
        CHECK(strstr(note, "16 bits por canal convertidos para 8.") != NULL);
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 5) 8 bits codificado (RLE por pacotes): opcodes 1 (literal), 2 (repetição),
     *    3 (alfa fixo + literais de cor) e 4 (alfa fixo + repetições de cor). */
    {
        size_t at = 0;
        /* op 1: 2 pixels completos */
        wr16le(data + at, (1u << 12) | (2u - 1u));
        at += 2;
        memcpy(data + at, (uint8_t[]){10, 20, 30, 40, 50, 60, 70, 80}, 8);
        at += 8;
        /* op 2: 2 repetições: 2×P2 e 1×P3 */
        wr16le(data + at, (2u << 12) | (2u - 1u));
        at += 2;
        data[at++] = 1; /* comprimento 2 */
        memcpy(data + at, (uint8_t[]){11, 22, 33, 44}, 4);
        at += 4;
        data[at++] = 0; /* comprimento 1 */
        memcpy(data + at, (uint8_t[]){55, 66, 77, 88}, 4);
        at += 4;
        /* op 3: alfa 128 + 3 pixels de cor */
        wr16le(data + at, (3u << 12) | (3u - 1u));
        at += 2;
        data[at++] = 128;
        memcpy(data + at, (uint8_t[]){10, 20, 30, 40, 50, 60, 70, 80, 90}, 9);
        at += 9;
        /* op 4: alfa 64 + 2 repetições de cor: 2×(1,2,3) e 1×(4,5,6) */
        wr16le(data + at, (4u << 12) | (2u - 1u));
        at += 2;
        data[at++] = 64;
        data[at++] = 1;
        memcpy(data + at, (uint8_t[]){1, 2, 3}, 3);
        at += 3;
        data[at++] = 0;
        memcpy(data + at, (uint8_t[]){4, 5, 6}, 3);
        at += 3;
        /* op 1: 1 pixel completo final */
        wr16le(data + at, (1u << 12) | (1u - 1u));
        at += 2;
        memcpy(data + at, (uint8_t[]){200, 201, 202, 203}, 4);
        at += 4;

        pxr_put_header(file, PXR_MAGIC_LE, 1, 6, 2, 6, 2, 15, 0, 0x400);
        wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
        wr32le(file + PXR_TABLE_AT + 4, (uint32_t)at);
        memcpy(file + PXR_DATA_AT, data, at);
        size = PXR_DATA_AT + at;
        PxDocument *d = open_bytes("pxr_rle.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 6 && d->height == 2);
        if (d) {
            const uint8_t exp[12][4] = {{10, 20, 30, 40},  {50, 60, 70, 80},  {11, 22, 33, 44}, {11, 22, 33, 44},
                                        {55, 66, 77, 88},  {10, 20, 30, 128}, {40, 50, 60, 128}, {70, 80, 90, 128},
                                        {1, 2, 3, 64},     {1, 2, 3, 64},     {4, 5, 6, 64},     {200, 201, 202, 203}};
            for (int i = 0; i < 12; ++i)
                expect_pixel(d, i % 6, i / 6, exp[i][0], exp[i][1], exp[i][2], exp[i][3]);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 6) 16 bits codificado (modo 1), cinza (máscara 8): 2 pixels em um pacote literal. */
    {
        size_t at = 0;
        wr16le(data + at, (1u << 12) | (2u - 1u));
        at += 2;
        wr16le(data + at, 0x0400); /* 128 */
        at += 2;
        wr16le(data + at, 0x0800); /* 256 → 255 */
        at += 2;
        pxr_put_header(file, PXR_MAGIC_LE, 1, 2, 1, 2, 1, 8, 1, 0x400);
        wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
        wr32le(file + PXR_TABLE_AT + 4, (uint32_t)at);
        memcpy(file + PXR_DATA_AT, data, at);
        size = PXR_DATA_AT + at;
        put_file("pxr_rle16.pxr", file, size, path, sizeof path);
        note[0] = '\0';
        PxDocument *d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 128, 128, 128, 255);
            expect_pixel(d, 1, 0, 255, 255, 255, 255);
        }
        CHECK(strstr(note, "16 bits por canal convertidos para 8.") != NULL);
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 7) Opcode 0 (salto de alinhamento) e nova continuação no bloco seguinte. */
    {
        memset(data, 0, sizeof data);
        /* tile em 0x400 (alinhado a 0x400): pacote 1 no início; depois 0,0 e zeros até 0x400
         * relativo ao tile (absoluto 0x800); pacote 2 lá. */
        wr16le(data + 0, (1u << 12) | 0u); /* 1 pixel */
        memcpy(data + 2, (uint8_t[]){100, 110, 120}, 3);
        wr16le(data + 5, 0u); /* salto de alinhamento */
        wr16le(data + 0x400, (1u << 12) | 0u);
        memcpy(data + 0x402, (uint8_t[]){200, 210, 220}, 3);
        const size_t len = 0x405;
        pxr_put_header(file, PXR_MAGIC_LE, 1, 2, 1, 2, 1, 14, 0, 0x400);
        wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
        wr32le(file + PXR_TABLE_AT + 4, (uint32_t)len);
        memcpy(file + PXR_DATA_AT, data, len);
        size = PXR_DATA_AT + len;
        PxDocument *d = open_bytes("pxr_op0.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 100, 110, 120, 255);
            expect_pixel(d, 1, 0, 200, 210, 220, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 8) Vários tiles (5×3 em tiles de 3×2): dados de borda além da imagem são recortados. */
    {
        const unsigned tw = 3, th = 2, nx = 2, ny = 2, w = 5, h = 3;
        size_t at = PXR_DATA_AT;
        pxr_put_header(file, PXR_MAGIC_LE, 1, w, h, tw, th, 14, 2, 0x400);
        for (unsigned t = 0; t < nx * ny; ++t) {
            wr32le(file + PXR_TABLE_AT + 8u * t, (uint32_t)at);
            wr32le(file + PXR_TABLE_AT + 8u * t + 4u, tw * th * 3u);
            for (unsigned row = 0; row < th; ++row)
                for (unsigned col = 0; col < tw; ++col) {
                    file[at++] = (uint8_t)(10u + t * 20u + col * 2u);
                    file[at++] = (uint8_t)(100u + row);
                    file[at++] = (uint8_t)(50u + col);
                }
        }
        size = at;
        PxDocument *d = open_bytes("pxr_tiles.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == (int)w && d->height == (int)h);
        if (d) {
            for (int y = 0; y < (int)h; ++y)
                for (int x = 0; x < (int)w; ++x) {
                    const unsigned tx = (unsigned)x / tw, ty = (unsigned)y / th;
                    const unsigned t = ty * nx + tx, col = (unsigned)x % tw, row = (unsigned)y % th;
                    expect_pixel(d, x, y, 10u + t * 20u + col * 2u, 100u + row, 50u + col, 255);
                }
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 9) Versões 0 e 2, mágica big-endian e tile vazio (ponteiro 0,0). */
    {
        const uint8_t px[3] = {1, 2, 3};
        const uint8_t be16[4] = {0xE8, 0x80, 0x00, 0x00};
        const uint8_t be32[4] = {0x00, 0x00, 0xE8, 0x80};
        for (unsigned v = 0; v <= 2; ++v) {
            size = pxr_single_file(file, PXR_MAGIC_LE, v, 1, 1, 14, 2, px, 3);
            PxDocument *d = open_bytes("pxr_versao.pxr", file, size, err, sizeof err, path, sizeof path);
            CHECK(d && d->width == 1 && d->height == 1);
            if (d) expect_pixel(d, 0, 0, 1, 2, 3, 255);
            px_doc_free(d);
            CHECK(px_remove_file(path));
        }
        size = pxr_single_file(file, be16, 1, 1, 1, 14, 2, px, 3);
        PxDocument *d = open_bytes("pxr_be16.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 1 && d->height == 1);
        if (d) expect_pixel(d, 0, 0, 1, 2, 3, 255);
        px_doc_free(d);
        CHECK(px_remove_file(path));
        size = pxr_single_file(file, be32, 1, 1, 1, 14, 2, px, 3);
        d = open_bytes("pxr_be32.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 1 && d->height == 1);
        if (d) expect_pixel(d, 0, 0, 1, 2, 3, 255);
        px_doc_free(d);
        CHECK(px_remove_file(path));

        /* Tile vazio: tabela (0,0); pixels ficam zero (preto transparente com alfa). */
        pxr_put_header(file, PXR_MAGIC_LE, 1, 2, 1, 2, 1, 15, 2, 0x400);
        size = PXR_DATA_AT;
        d = open_bytes("pxr_vazio.pxr", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 0, 0, 0, 0);
            expect_pixel(d, 1, 0, 0, 0, 0, 0);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }
}

static void test_pxr_rejects(void) {
    uint8_t file[4096], data[4096];
    const uint8_t px[3] = {1, 2, 3};
    size_t size;

    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 2, px, 3);
    file[0] = 0x00;
    file[1] = 0x00;
    expect_fail("pxr mágica", "pxr_magica.pxr", file, size, "mágica");
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 2, px, 3);
    expect_fail("pxr truncado no cabeçalho", "pxr_curto.pxr", file, 1000, "truncado");
    file[4] = 3;
    file[5] = 0;
    expect_fail("pxr versão 3", "pxr_v3.pxr", file, size, "Versão");

    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 0, 1, 14, 2, px, 3);
    expect_fail("pxr largura zero", "pxr_w0.pxr", file, size, "Dimensões");
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 2, px, 3);
    wr16le(file + PXR_OFF_TW, 0);
    expect_fail("pxr tile zero", "pxr_tile0.pxr", file, size, "tile");
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 2, px, 3);
    wr16le(file + PXR_OFF_W, PX_MAX_DIM + 1);
    expect_fail("pxr largura grande", "pxr_grande.pxr", file, size, "grande demais");
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 2, px, 3);
    wr16le(file + PXR_OFF_TW, 2);
    expect_fail("pxr tile maior", "pxr_tilemaior.pxr", file, size, "tile");
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 0, 2, px, 3);
    expect_fail("pxr máscara zero", "pxr_mask0.pxr", file, size, "Máscara");
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 0x10, 2, px, 3);
    expect_fail("pxr máscara alta", "pxr_mask10.pxr", file, size, "Máscara");
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 4, px, 3);
    expect_fail("pxr modo 4", "pxr_modo4.pxr", file, size, "Modo");

    /* Tiles demais para a tabela (64 entradas). */
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 2, px, 3);
    wr16le(file + PXR_OFF_W, 100);
    wr16le(file + PXR_OFF_H, 100);
    wr16le(file + PXR_OFF_TW, 10);
    wr16le(file + PXR_OFF_TH, 10);
    expect_fail("pxr tiles demais", "pxr_tiles_demais.pxr", file, size, "Tiles Pixar demais");

    /* Tabela: ponteiro para dentro do cabeçalho e tile além do arquivo. */
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 2, px, 3);
    wr32le(file + PXR_TABLE_AT, 0x100);
    expect_fail("pxr ponteiro no cabeçalho", "pxr_ptr_hdr.pxr", file, size, "Tabela de tiles");
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 1, 1, 14, 2, px, 3);
    wr32le(file + PXR_TABLE_AT + 4, 100);
    expect_fail("pxr tile além do arquivo", "pxr_ptr_fim.pxr", file, size, "Tabela de tiles");

    /* Tile despejado truncado (faltam pixels). */
    size = pxr_single_file(file, PXR_MAGIC_LE, 1, 2, 1, 14, 2, px, 3);
    expect_fail("pxr dados curtos", "pxr_dados_curtos.pxr", file, size, "Tile Pixar truncado");

    /* RLE codificado: opcode inválido, pacote que excede o tile, truncado e op3 sem alfa. */
    size_t at = 0;
    wr16le(data + at, (5u << 12) | 0u);
    at += 2;
    pxr_put_header(file, PXR_MAGIC_LE, 1, 1, 1, 1, 1, 14, 0, 0x400);
    wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
    wr32le(file + PXR_TABLE_AT + 4, (uint32_t)at);
    memcpy(file + PXR_DATA_AT, data, at);
    expect_fail("pxr opcode 5", "pxr_op5.pxr", file, PXR_DATA_AT + at, "Opcode RLE Pixar 5");

    at = 0;
    wr16le(data + at, (1u << 12) | 2u); /* 3 pixels num tile de 1 */
    at += 2;
    memcpy(data + at, (uint8_t[]){1, 2, 3, 4, 5, 6, 7, 8, 9}, 9);
    at += 9;
    pxr_put_header(file, PXR_MAGIC_LE, 1, 1, 1, 1, 1, 14, 0, 0x400);
    wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
    wr32le(file + PXR_TABLE_AT + 4, (uint32_t)at);
    memcpy(file + PXR_DATA_AT, data, at);
    expect_fail("pxr pacote excede", "pxr_excede.pxr", file, PXR_DATA_AT + at, "excede");

    at = 0;
    wr16le(data + at, (1u << 12) | 1u); /* 2 pixels, só 1 pixel de dados */
    at += 2;
    memcpy(data + at, (uint8_t[]){1, 2, 3}, 3);
    at += 3;
    pxr_put_header(file, PXR_MAGIC_LE, 1, 2, 1, 2, 1, 14, 0, 0x400);
    wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
    wr32le(file + PXR_TABLE_AT + 4, (uint32_t)at);
    memcpy(file + PXR_DATA_AT, data, at);
    expect_fail("pxr rle truncado", "pxr_rle_trunc.pxr", file, PXR_DATA_AT + at, "truncado");

    at = 0;
    wr16le(data + at, (3u << 12) | 0u); /* op3: alfa fixo + 1 pixel de cor */
    at += 2;
    data[at++] = 128;
    memcpy(data + at, (uint8_t[]){1, 2, 3}, 3);
    at += 3;
    pxr_put_header(file, PXR_MAGIC_LE, 1, 1, 1, 1, 1, 14, 0, 0x400); /* máscara sem alfa */
    wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
    wr32le(file + PXR_TABLE_AT + 4, (uint32_t)at);
    memcpy(file + PXR_DATA_AT, data, at);
    expect_fail("pxr op3 sem alfa", "pxr_op3_sem_alfa.pxr", file, PXR_DATA_AT + at, "canal alfa");

    at = 0;
    wr16le(data + at, (2u << 12) | 1u); /* 2 repetições, só a primeira presente */
    at += 2;
    data[at++] = 0;
    memcpy(data + at, (uint8_t[]){1, 2, 3}, 3);
    at += 3;
    pxr_put_header(file, PXR_MAGIC_LE, 1, 2, 1, 2, 1, 14, 0, 0x400);
    wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
    wr32le(file + PXR_TABLE_AT + 4, (uint32_t)at);
    memcpy(file + PXR_DATA_AT, data, at);
    expect_fail("pxr rle repetição truncada", "pxr_rle_run_trunc.pxr", file, PXR_DATA_AT + at, "truncado");

    /* Salto de alinhamento além do fim do tile. */
    at = 0;
    wr16le(data + at, (1u << 12) | 0u); /* 1 pixel */
    at += 2;
    memcpy(data + at, (uint8_t[]){1, 2, 3}, 3);
    at += 3;
    wr16le(data + at, 0u);
    at += 2;
    pxr_put_header(file, PXR_MAGIC_LE, 1, 2, 1, 2, 1, 14, 0, 0x400);
    wr32le(file + PXR_TABLE_AT, PXR_DATA_AT);
    wr32le(file + PXR_TABLE_AT + 4, (uint32_t)at);
    memcpy(file + PXR_DATA_AT, data, at);
    expect_fail("pxr salto além", "pxr_salto.pxr", file, PXR_DATA_AT + at, "Salto de alinhamento");
}

static void test_pxr_export(void) {
    const int w = 13, h = 7;
    PxDocument *d = pattern_document(w, h);
    char path[512], err[256] = "", note[256] = "";
    temp_path(path, sizeof path, "legacy2_exporta.pxr");
    PxExportOptions o = px_export_defaults(PX_FORMAT_PIXAR);
    CHECK(px_image_format_for_path(path) == PX_FORMAT_PIXAR);
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "transparência") != NULL);

    const size_t data_len = (size_t)w * (size_t)h * 3u;
    const size_t padded = (data_len + 0x3FFu) & ~(size_t)0x3FFu;
    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    CHECK(file && size == 0x400u + padded);
    if (file) {
        CHECK(file[0] == 0x80 && file[1] == 0xE8 && file[2] == 0 && file[3] == 0);
        CHECK(rd16le(file + 4) == 1); /* versão 1 */
        CHECK(rd16le(file + PXR_OFF_H) == 7 && rd16le(file + PXR_OFF_W) == 13);
        CHECK(rd16le(file + PXR_OFF_TH) == 7 && rd16le(file + PXR_OFF_TW) == 13);
        CHECK(rd16le(file + PXR_OFF_MASK) == 14 && rd16le(file + PXR_OFF_MODE) == 2);
        CHECK(rd16le(file + PXR_OFF_BLOCK) == 0x400);
        CHECK(rd32le(file + PXR_TABLE_AT) == 0x400 && rd32le(file + PXR_TABLE_AT + 4) == data_len);
        PxRaster *flat = px_composite(d);
        bool same = flat != NULL;
        if (flat) {
            size_t at = 0x400;
            for (int y = 0; y < h && same; ++y)
                for (int x = 0; x < w && same; ++x) {
                    uint8_t rgb[3];
                    expected_rgb(x, y, w, rgb);
                    if (file[at] != rgb[0] || file[at + 1] != rgb[1] || file[at + 2] != rgb[2]) same = false;
                    at += 3;
                }
            px_raster_release(flat);
        }
        CHECK(same);
        /* Preenchimento com zeros até múltiplo de 0x400. */
        bool zeros = true;
        for (size_t i = 0x400u + data_len; i < size; ++i)
            if (file[i] != 0) zeros = false;
        CHECK(zeros);
    }
    free(file);
    PxDocument *back = px_io_open(path, err, sizeof err);
    CHECK(back && back->width == w && back->height == h);
    if (back) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint8_t rgb[3];
                expected_rgb(x, y, w, rgb);
                expect_pixel(back, x, y, rgb[0], rgb[1], rgb[2], 255);
            }
    }
    px_doc_free(back);
    CHECK(px_remove_file(path));

    double estimate = 0;
    CHECK(px_image_estimate(d, &o, &estimate) && estimate > 0);
    o.depth = 16;
    CHECK(!px_export_options_valid(&o));
    PxExportOptions op = px_export_defaults(PX_FORMAT_PIXAR);
    temp_path(path, sizeof path, "legacy2_exporta_erro.dpx");
    err[0] = '\0';
    CHECK(!px_image_export_options(d, path, &op, err, sizeof err));
    CHECK(strstr(err, "não corresponde") != NULL);
    px_doc_free(d);
}

/* ======================================================================
 * Cineon e DPX
 * ====================================================================== */

static void dpx_put_header(uint8_t *f, unsigned w, unsigned h, unsigned bits, unsigned packing, unsigned descriptor,
                           bool big, unsigned orientation, unsigned eol, uint32_t image_off, uint32_t item_off,
                           unsigned elements) {
    memset(f, 0, 0x800);
    memcpy(f, big ? "SDPX" : "XPDS", 4);
    put32(f + 4, image_off, big);
    memcpy(f + 8, "V2.0", 4);
    put32(f + 20, 1, big);
    put32(f + 24, 1664, big);
    put32(f + 28, 384, big);
    put16(f + 768, orientation, big);
    put16(f + 770, elements, big);
    put32(f + 772, w, big);
    put32(f + 776, h, big);
    const size_t e = 780;
    put32(f + e + 0, 0, big);
    f[e + 20] = (uint8_t)descriptor;
    f[e + 23] = (uint8_t)bits;
    put16(f + e + 24, packing, big);
    put16(f + e + 26, 0, big);
    put32(f + e + 28, item_off, big);
    put32(f + e + 32, eol, big);
}

static void cin_put_header(uint8_t *f, unsigned w, unsigned h, unsigned bits, unsigned channels, unsigned packing,
                           bool big, unsigned orientation, uint32_t image_off) {
    memset(f, 0, 0x800);
    put32(f + 0, 0x802A5FD7u, big); /* big: 80 2A 5F D7; little: D7 5F 2A 80 */
    put32(f + 4, image_off, big);
    put32(f + 8, 0x400, big);
    put32(f + 12, 0x400, big);
    put32(f + 16, 0, big);
    put32(f + 20, 0, big);
    memcpy(f + 24, "V4.5", 4);
    f[192] = (uint8_t)orientation;
    f[193] = (uint8_t)channels;
    for (unsigned i = 0; i < channels; ++i) {
        const size_t base = 196u + 28u * i;
        f[base + 1] = (uint8_t)(i + 1u);
        f[base + 2] = (uint8_t)bits;
        put32(f + base + 4, w, big);
        put32(f + base + 8, h, big);
    }
    f[680] = 0;      /* interleave pixel */
    f[681] = (uint8_t)packing;
    f[682] = 0;      /* unsigned */
    f[683] = 0;
}

/* 16 bits: amostras em ordem, com padding até 4 bytes quando align4. */
static size_t pack16_line(uint8_t *out, const uint16_t *samples, size_t count, bool big, bool align4) {
    size_t at = 0;
    for (size_t i = 0; i < count; ++i) {
        put16(out + at, samples[i], big);
        at += 2;
    }
    if (align4) {
        while (at & 3u) out[at++] = 0;
    }
    return at;
}

/* 10 bits: 3 amostras por palavra de 32 bits; método A (padding embaixo) ou B (em cima). */
static size_t pack10_line(uint8_t *out, const uint16_t *samples, size_t count, bool big, bool method_b) {
    size_t at = 0;
    const size_t words = (count + 2u) / 3u;
    for (size_t w = 0; w < words; ++w) {
        uint32_t word = 0;
        for (size_t k = 0; k < 3u; ++k) {
            const size_t idx = w * 3u + k;
            if (idx >= count) continue;
            const unsigned shift = (method_b ? 20u : 22u) - 10u * (unsigned)k;
            word |= (uint32_t)(samples[idx] & 0x3FFu) << shift;
        }
        put32(out + at, word, big);
        at += 4;
    }
    return at;
}

static unsigned code10(unsigned v) { return (v * 255u + 511u) / 1023u; }
static unsigned code16(unsigned v) { return (v * 255u + 32767u) / 65535u; }

/* Imagem 3×2 com cores distintas para orientação e leitura. */
static void orient_samples(unsigned samples[6][3]) {
    for (unsigned i = 0; i < 6; ++i) {
        samples[i][0] = 100u + i * 150u; /* 100, 250, 400, 550, 700, 850 em 10 bits */
        samples[i][1] = 200u + i * 100u;
        samples[i][2] = 50u + i * 170u;
    }
}

static void test_dpx_read(void) {
    uint8_t file[8192];
    char err[256] = "", path[512], note[256] = "";
    size_t at, size;

    /* 1) 16 bits RGB big-endian, 3×2, linhas alinhadas a 32 bits (largura ímpar). */
    {
        dpx_put_header(file, 3, 2, 16, 0, 50, true, 0, 0, 0x800, 0x800, 1);
        at = 0x800;
        const uint8_t rgb[6][3] = {{10, 20, 30}, {40, 50, 60}, {70, 80, 90},
                                   {100, 110, 120}, {130, 140, 150}, {160, 170, 180}};
        for (int y = 0; y < 2; ++y) {
            uint16_t row[9];
            for (int x = 0; x < 3; ++x)
                for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)(rgb[y * 3 + x][c] * 257u);
            at += pack16_line(file + at, row, 9, true, true);
        }
        size = at;
        put_file("dpx_16be.dpx", file, size, path, sizeof path);
        note[0] = '\0';
        PxDocument *d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
        CHECK(d && d->width == 3 && d->height == 2);
        if (d)
            for (int y = 0; y < 2; ++y)
                for (int x = 0; x < 3; ++x) {
                    const uint8_t *c = rgb[y * 3 + x];
                    expect_pixel(d, x, y, c[0], c[1], c[2], 255);
                }
        CHECK(strstr(note, "16 bits por canal convertidos para 8.") != NULL);
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 2) 16 bits RGB little-endian (XPDS), 2×2. */
    {
        dpx_put_header(file, 2, 2, 16, 0, 50, false, 0, 0, 0x800, 0x800, 1);
        at = 0x800;
        const uint8_t rgb[4][3] = {{1, 2, 3}, {254, 253, 252}, {0, 128, 255}, {64, 192, 32}};
        for (int y = 0; y < 2; ++y) {
            uint16_t row[6];
            for (int x = 0; x < 2; ++x)
                for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)(rgb[y * 2 + x][c] * 257u);
            at += pack16_line(file + at, row, 6, false, true);
        }
        size = at;
        PxDocument *d = open_bytes("dpx_16le.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 2);
        if (d)
            for (int y = 0; y < 2; ++y)
                for (int x = 0; x < 2; ++x) {
                    const uint8_t *c = rgb[y * 2 + x];
                    expect_pixel(d, x, y, c[0], c[1], c[2], 255);
                }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 3) 16 bits sem alinhamento de linha (arquivo mais curto que o alinhado): alternativa [A]. */
    {
        dpx_put_header(file, 3, 2, 16, 0, 50, true, 0, 0, 0x800, 0x800, 1);
        at = 0x800;
        uint16_t row[9];
        for (int x = 0; x < 3; ++x)
            for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)((x * 40 + c * 10 + 20) * 257u);
        at += pack16_line(file + at, row, 9, true, false); /* 18 bytes, sem padding */
        at += pack16_line(file + at, row, 9, true, false);
        size = at;
        PxDocument *d = open_bytes("dpx_16semalign.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 3 && d->height == 2);
        if (d) {
            expect_pixel(d, 0, 0, 20, 30, 40, 255);
            expect_pixel(d, 1, 0, 60, 70, 80, 255);
            expect_pixel(d, 2, 1, 100, 110, 120, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 4) 16 bits cinza (descritor 6) e RGBA (descritor 51). */
    {
        dpx_put_header(file, 2, 1, 16, 0, 6, true, 0, 0, 0x800, 0x800, 1);
        at = 0x800;
        uint16_t row[2] = {257u * 30u, 257u * 200u};
        at += pack16_line(file + at, row, 2, true, true);
        size = at;
        PxDocument *d = open_bytes("dpx_cinza.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 30, 30, 30, 255);
            expect_pixel(d, 1, 0, 200, 200, 200, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));

        dpx_put_header(file, 2, 1, 16, 0, 51, true, 0, 0, 0x800, 0x800, 1);
        at = 0x800;
        uint16_t row4[8] = {257u * 10u, 257u * 20u, 257u * 30u, 257u * 40u,
                            257u * 50u, 257u * 60u, 257u * 70u, 257u * 80u};
        at += pack16_line(file + at, row4, 8, true, true);
        size = at;
        d = open_bytes("dpx_rgba.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 10, 20, 30, 40);
            expect_pixel(d, 1, 0, 50, 60, 70, 80);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 5) 10 bits: método A (packing 1), método B (packing 2), little-endian e packing 0 como A. */
    {
        const uint16_t samples[6][3] = {{1023, 512, 256}, {4, 0, 1023}, {700, 300, 100},
                                        {1, 2, 3},      {1020, 10, 500}, {128, 129, 130}};
        const unsigned packings[3] = {1, 2, 0};
        for (int k = 0; k < 3; ++k) {
            const bool big = k != 1;
            const bool method_b = packings[k] == 2;
            dpx_put_header(file, 3, 2, 10, packings[k], 50, big, 0, 0, 0x800, 0x800, 1);
            at = 0x800;
            for (int y = 0; y < 2; ++y) {
                uint16_t row[9];
                for (int x = 0; x < 3; ++x)
                    for (int c = 0; c < 3; ++c) row[x * 3 + c] = samples[y * 3 + x][c];
                at += pack10_line(file + at, row, 9, big, method_b);
            }
            size = at;
            put_file("dpx_10bits.dpx", file, size, path, sizeof path);
            note[0] = '\0';
            PxDocument *d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
            CHECK(d && d->width == 3 && d->height == 2);
            if (d)
                for (int y = 0; y < 2; ++y)
                    for (int x = 0; x < 3; ++x) {
                        const uint16_t *s = samples[y * 3 + x];
                        expect_pixel(d, x, y, code10(s[0]), code10(s[1]), code10(s[2]), 255);
                    }
            CHECK(strcmp(note, "") == 0); /* 10 bits não marca depth_reduced [A] */
            px_doc_free(d);
            CHECK(px_remove_file(path));
        }
        /* valores do método A conferidos à mão: 1023→255, 512→128, 256→64 */
        CHECK(code10(1023) == 255 && code10(512) == 128 && code10(256) == 64);
    }

    /* 6) 10 bits cinza e RGBA (3 amostras por palavra, grupos de 3 e 4 amostras). */
    {
        dpx_put_header(file, 2, 1, 10, 1, 6, true, 0, 0, 0x800, 0x800, 1);
        at = 0x800;
        uint16_t row[2] = {1023, 512};
        at += pack10_line(file + at, row, 2, true, false);
        size = at;
        PxDocument *d = open_bytes("dpx_10cinza.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 255, 255, 255, 255);
            expect_pixel(d, 1, 0, 128, 128, 128, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));

        dpx_put_header(file, 1, 1, 10, 1, 51, true, 0, 0, 0x800, 0x800, 1);
        at = 0x800;
        uint16_t row4[4] = {1023, 512, 256, 768};
        at += pack10_line(file + at, row4, 4, true, false);
        size = at;
        d = open_bytes("dpx_10rgba.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 1 && d->height == 1);
        if (d) expect_pixel(d, 0, 0, 255, 128, 64, code10(768));
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 7) Orientação 0 a 7 (16 bits, 3×2; orientações 4 a 7 trocam largura e altura). */
    {
        unsigned s[6][3];
        orient_samples(s);
        for (unsigned o = 0; o < 8; ++o) {
            dpx_put_header(file, 3, 2, 16, 0, 50, true, o, 0, 0x800, 0x800, 1);
            at = 0x800;
            for (int y = 0; y < 2; ++y) {
                uint16_t row[9];
                for (int x = 0; x < 3; ++x)
                    for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)s[y * 3 + x][c];
                at += pack16_line(file + at, row, 9, true, true);
            }
            size = at;
            PxDocument *d = open_bytes("dpx_orient.dpx", file, size, err, sizeof err, path, sizeof path);
            const int ow = o >= 4u ? 2 : 3, oh = o >= 4u ? 3 : 2;
            CHECK(d && d->width == ow && d->height == oh);
            if (d) {
                for (int r = 0; r < 2; ++r)
                    for (int c = 0; c < 3; ++c) {
                        int x, y;
                        switch (o) {
                        case 0: x = c; y = r; break;
                        case 1: x = 2 - c; y = r; break;
                        case 2: x = c; y = 1 - r; break;
                        case 3: x = 2 - c; y = 1 - r; break;
                        case 4: x = r; y = c; break;
                        case 5: x = 1 - r; y = c; break;
                        case 6: x = r; y = 2 - c; break;
                        default: x = 1 - r; y = 2 - c; break;
                        }
                        const unsigned *v = s[r * 3 + c];
                        expect_pixel(d, x, y, code16(v[0]), code16(v[1]), code16(v[2]), 255);
                    }
            }
            px_doc_free(d);
            CHECK(px_remove_file(path));
        }
    }

    /* 8) End-of-line padding e deslocamento próprio do elemento. */
    {
        dpx_put_header(file, 2, 2, 16, 0, 50, true, 0, 8, 0x800, 0x800, 1);
        at = 0x800;
        const uint8_t rgb[4][3] = {{10, 20, 30}, {40, 50, 60}, {70, 80, 90}, {100, 110, 120}};
        for (int y = 0; y < 2; ++y) {
            uint16_t row[6];
            for (int x = 0; x < 2; ++x)
                for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)(rgb[y * 2 + x][c] * 257u);
            at += pack16_line(file + at, row, 6, true, true); /* 12 bytes */
            at += 8;                                          /* eol padding */
        }
        size = at;
        PxDocument *d = open_bytes("dpx_eol.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 2);
        if (d) {
            expect_pixel(d, 0, 0, 10, 20, 30, 255);
            expect_pixel(d, 1, 1, 100, 110, 120, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));

        /* End-of-line padding inválido (não múltiplo de 4 / enorme) é ignorado [A]. */
        dpx_put_header(file, 2, 2, 16, 0, 50, true, 0, 0xFFFFFFF0u, 0x800, 0x800, 1);
        file[0] = 'S';
        at = 0x800;
        for (int y = 0; y < 2; ++y) {
            uint16_t row[6];
            for (int x = 0; x < 2; ++x)
                for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)(rgb[y * 2 + x][c] * 257u);
            at += pack16_line(file + at, row, 6, true, true);
        }
        size = at;
        d = open_bytes("dpx_eol_lixo.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 2);
        if (d) expect_pixel(d, 0, 0, 10, 20, 30, 255);
        px_doc_free(d);
        CHECK(px_remove_file(path));

        /* image_offset zero, deslocamento do elemento em 0x900 (com folga antes). */
        dpx_put_header(file, 1, 1, 16, 0, 50, true, 0, 0, 0, 0x900, 1);
        at = 0x900;
        uint16_t row3[3] = {257u * 9u, 257u * 8u, 257u * 7u};
        at += pack16_line(file + at, row3, 3, true, true);
        size = at;
        d = open_bytes("dpx_itemoff.dpx", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 1 && d->height == 1);
        if (d) expect_pixel(d, 0, 0, 9, 8, 7, 255);
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }
}

static void test_cineon_read(void) {
    uint8_t file[8192];
    char err[256] = "", path[512], note[256] = "";
    size_t at, size;

    /* 1) Cineon 10 bits big-endian RGB (packing 5 = método A), 3×2. */
    {
        cin_put_header(file, 3, 2, 10, 3, 5, true, 0, 0x800);
        at = 0x800;
        const uint16_t s[6][3] = {{1023, 512, 256}, {4, 0, 1023}, {700, 300, 100},
                                  {1, 2, 3},      {1020, 10, 500}, {128, 129, 130}};
        for (int y = 0; y < 2; ++y) {
            uint16_t row[9];
            for (int x = 0; x < 3; ++x)
                for (int c = 0; c < 3; ++c) row[x * 3 + c] = s[y * 3 + x][c];
            at += pack10_line(file + at, row, 9, true, false);
        }
        size = at;
        put_file("cin_10be.cin", file, size, path, sizeof path);
        note[0] = '\0';
        PxDocument *d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
        CHECK(d && d->width == 3 && d->height == 2);
        if (d)
            for (int y = 0; y < 2; ++y)
                for (int x = 0; x < 3; ++x) {
                    const uint16_t *v = s[y * 3 + x];
                    expect_pixel(d, x, y, code10(v[0]), code10(v[1]), code10(v[2]), 255);
                }
        CHECK(strcmp(note, "") == 0);
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 1b) Cineon 10 bits little-endian (mágica D7 5F 2A 80, packing 5), 2×1. */
    {
        cin_put_header(file, 2, 1, 10, 3, 5, false, 0, 0x800);
        at = 0x800;
        const uint16_t s[2][3] = {{1023, 512, 256}, {1, 2, 3}};
        uint16_t row[6];
        for (int x = 0; x < 2; ++x)
            for (int c = 0; c < 3; ++c) row[x * 3 + c] = s[x][c];
        at += pack10_line(file + at, row, 6, false, false);
        size = at;
        PxDocument *d = open_bytes("cin_10le.cin", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 255, 128, 64, 255);
            expect_pixel(d, 1, 0, code10(1), code10(2), code10(3), 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 2) Cineon 10 bits método B (packing 6), 2×1, e cinza (1 canal). */
    {
        cin_put_header(file, 2, 1, 10, 3, 6, true, 0, 0x800);
        at = 0x800;
        const uint16_t s[2][3] = {{1023, 0, 512}, {256, 768, 1023}};
        uint16_t row[6];
        for (int x = 0; x < 2; ++x)
            for (int c = 0; c < 3; ++c) row[x * 3 + c] = s[x][c];
        at += pack10_line(file + at, row, 6, true, true);
        size = at;
        PxDocument *d = open_bytes("cin_10b.cin", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 255, 0, 128, 255);
            expect_pixel(d, 1, 0, 64, 191, 255, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));

        cin_put_header(file, 2, 1, 10, 1, 5, true, 0, 0x800);
        at = 0x800;
        uint16_t gray[2] = {1023, 512};
        at += pack10_line(file + at, gray, 2, true, false);
        size = at;
        d = open_bytes("cin_10cinza.cin", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 1);
        if (d) {
            expect_pixel(d, 0, 0, 255, 255, 255, 255);
            expect_pixel(d, 1, 0, 128, 128, 128, 255);
        }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }

    /* 3) Cineon 16 bits big-endian e little-endian; nota de redução. */
    {
        const uint8_t rgb[4][3] = {{5, 15, 25}, {250, 240, 230}, {0, 128, 255}, {64, 192, 32}};
        for (int little = 0; little < 2; ++little) {
            const bool big = little == 0;
            cin_put_header(file, 2, 2, 16, 3, 0, big, 0, 0x800);
            at = 0x800;
            for (int y = 0; y < 2; ++y) {
                uint16_t row[6];
                for (int x = 0; x < 2; ++x)
                    for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)(rgb[y * 2 + x][c] * 257u);
                at += pack16_line(file + at, row, 6, big, true);
            }
            size = at;
            put_file(little ? "cin_16le.cin" : "cin_16be.cin", file, size, path, sizeof path);
            note[0] = '\0';
            PxDocument *d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
            CHECK(d && d->width == 2 && d->height == 2);
            if (d)
                for (int y = 0; y < 2; ++y)
                    for (int x = 0; x < 2; ++x) {
                        const uint8_t *c = rgb[y * 2 + x];
                        expect_pixel(d, x, y, c[0], c[1], c[2], 255);
                    }
            CHECK(strstr(note, "16 bits por canal convertidos para 8.") != NULL);
            px_doc_free(d);
            CHECK(px_remove_file(path));
        }
    }

    /* 4) Cineon com orientação 2 (espelha verticalmente) e 4 (transpõe). */
    {
        unsigned s[6][3];
        orient_samples(s);
        cin_put_header(file, 3, 2, 16, 3, 0, true, 2, 0x800);
        at = 0x800;
        for (int y = 0; y < 2; ++y) {
            uint16_t row[9];
            for (int x = 0; x < 3; ++x)
                for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)s[y * 3 + x][c];
            at += pack16_line(file + at, row, 9, true, true);
        }
        size = at;
        PxDocument *d = open_bytes("cin_orient2.cin", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 3 && d->height == 2);
        if (d)
            for (int r = 0; r < 2; ++r)
                for (int c = 0; c < 3; ++c) {
                    const unsigned *v = s[r * 3 + c];
                    expect_pixel(d, c, 1 - r, code16(v[0]), code16(v[1]), code16(v[2]), 255);
                }
        px_doc_free(d);
        CHECK(px_remove_file(path));

        cin_put_header(file, 3, 2, 16, 3, 0, true, 4, 0x800);
        at = 0x800;
        for (int y = 0; y < 2; ++y) {
            uint16_t row[9];
            for (int x = 0; x < 3; ++x)
                for (int c = 0; c < 3; ++c) row[x * 3 + c] = (uint16_t)s[y * 3 + x][c];
            at += pack16_line(file + at, row, 9, true, true);
        }
        size = at;
        d = open_bytes("cin_orient4.cin", file, size, err, sizeof err, path, sizeof path);
        CHECK(d && d->width == 2 && d->height == 3);
        if (d)
            for (int r = 0; r < 2; ++r)
                for (int c = 0; c < 3; ++c) {
                    const unsigned *v = s[r * 3 + c];
                    expect_pixel(d, r, c, code16(v[0]), code16(v[1]), code16(v[2]), 255);
                }
        px_doc_free(d);
        CHECK(px_remove_file(path));
    }
}

static void test_cineon_dpx_rejects(void) {
    uint8_t file[8192];
    char err[256] = "", path[512], err2[256] = "";
    size_t at, size;

    /* mágica desconhecida e cabeçalhos truncados */
    memset(file, 0, sizeof file);
    memcpy(file, "NOPE", 4);
    expect_fail("cineon/dpx mágica", "dp_cineon_magica.dpx", file, 64, "não reconhecido");
    cin_put_header(file, 1, 1, 16, 3, 0, true, 0, 0x800);
    expect_fail("cineon truncado", "dp_cineon_trunc.cin", file, 200, "truncado");
    dpx_put_header(file, 1, 1, 16, 0, 50, true, 0, 0, 0x800, 0x800, 1);
    expect_fail("dpx truncado", "dp_dpx_trunc.dpx", file, 700, "truncado");

    /* Cineon: offset inválido, canais, profundidade, entrelaçamento, sinal, packing, orientação */
    cin_put_header(file, 1, 1, 16, 3, 0, true, 0, 0x300);
    expect_fail("cineon offset baixo", "dp_cin_off.cin", file, 0x800, "Offset");
    cin_put_header(file, 1, 1, 16, 2, 0, true, 0, 0x800);
    expect_fail("cineon canais 2", "dp_cin_ch2.cin", file, 0x800, "canais");
    cin_put_header(file, 1, 1, 8, 3, 0, true, 0, 0x800);
    expect_fail("cineon 8 bits", "dp_cin_8.cin", file, 0x800, "Profundidade");
    cin_put_header(file, 1, 1, 16, 3, 0, true, 0, 0x800);
    file[680] = 1;
    expect_fail("cineon interleave", "dp_cin_inter.cin", file, 0x800, "Entrelaçamento");
    cin_put_header(file, 1, 1, 16, 3, 0, true, 0, 0x800);
    file[682] = 1;
    expect_fail("cineon sinal", "dp_cin_sign.cin", file, 0x800, "sinal");
    cin_put_header(file, 1, 1, 10, 3, 4, true, 0, 0x800);
    expect_fail("cineon packing 4", "dp_cin_pack4.cin", file, 0x800, "Empacotamento");
    cin_put_header(file, 1, 1, 16, 3, 0, true, 8, 0x800);
    expect_fail("cineon orientação 8", "dp_cin_orient8.cin", file, 0x800, "Orientação");
    cin_put_header(file, 1, 1, 16, 3, 0, true, 0, 0x800);
    put32(file + 200, PX_MAX_DIM + 1, true); /* largura grande */
    expect_fail("cineon grande", "dp_cin_grande.cin", file, 0x800, "grande demais");
    cin_put_header(file, 1, 1, 16, 3, 0, true, 0, 0x800);
    put32(file + 200, 0, true);
    expect_fail("cineon largura zero", "dp_cin_zero.cin", file, 0x800, "Dimensões");

    /* Cineon: dados truncados */
    cin_put_header(file, 3, 2, 16, 3, 0, true, 0, 0x800);
    at = 0x800;
    memset(file + at, 0, 0x20);
    size = at + 0x20; /* faltam linhas */
    expect_fail("cineon dados truncados", "dp_cin_dados.cin", file, size, "truncados");
    cin_put_header(file, 3, 1, 10, 3, 5, true, 0, 0x800);
    at = 0x800;
    memset(file + at, 0, 8); /* uma linha de 3 pixels precisa de 12 bytes */
    size = at + 8;
    expect_fail("cineon 10 bits truncado", "dp_cin_10trunc.cin", file, size, "truncados");

    /* DPX: orientação, elementos, descritor, sinal, profundidade, encoding, packing, offset */
    dpx_put_header(file, 1, 1, 16, 0, 50, true, 8, 0, 0x800, 0x800, 1);
    expect_fail("dpx orientação 8", "dp_dpx_orient8.dpx", file, 0x800, "Orientação");
    dpx_put_header(file, 1, 1, 16, 0, 50, true, 0, 0, 0x800, 0x800, 0);
    expect_fail("dpx elementos 0", "dp_dpx_elem0.dpx", file, 0x800, "elementos");
    dpx_put_header(file, 1, 1, 16, 0, 50, true, 0, 0, 0x800, 0x800, 9);
    expect_fail("dpx elementos 9", "dp_dpx_elem9.dpx", file, 0x800, "elementos");
    dpx_put_header(file, 1, 1, 16, 0, 1, true, 0, 0, 0x800, 0x800, 1);
    expect_fail("dpx descritor 1", "dp_dpx_desc1.dpx", file, 0x800, "Descritor");
    dpx_put_header(file, 1, 1, 16, 0, 50, true, 0, 0, 0x800, 0x800, 1);
    put32(file + 780, 1, true); /* data sign = 1 */
    expect_fail("dpx sinal", "dp_dpx_sign.dpx", file, 0x800, "sinal");
    dpx_put_header(file, 1, 1, 12, 0, 50, true, 0, 0, 0x800, 0x800, 1);
    expect_fail("dpx 12 bits", "dp_dpx_12.dpx", file, 0x800, "Profundidade");
    dpx_put_header(file, 1, 1, 16, 0, 50, true, 0, 0, 0x800, 0x800, 1);
    put16(file + 780 + 26, 1, true); /* encoding RLE */
    expect_fail("dpx encoding 1", "dp_dpx_enc1.dpx", file, 0x800, "Codificação");
    dpx_put_header(file, 1, 1, 10, 3, 50, true, 0, 0, 0x800, 0x800, 1);
    expect_fail("dpx packing 3", "dp_dpx_pack3.dpx", file, 0x800, "Empacotamento");
    dpx_put_header(file, 1, 1, 16, 1, 50, true, 0, 0, 0x800, 0x800, 1);
    expect_fail("dpx packing 1 em 16 bits", "dp_dpx_pack16.dpx", file, 0x800, "Empacotamento");
    dpx_put_header(file, 1, 1, 16, 0, 50, true, 0, 0, 0x400, 0x400, 1);
    expect_fail("dpx offset no cabeçalho", "dp_dpx_off.dpx", file, 0x800, "Offset");
    dpx_put_header(file, 1, 1, 16, 0, 50, true, 0, 0, 0x800, 0x800, 1);
    put32(file + 772, PX_MAX_DIM + 1, true);
    expect_fail("dpx grande", "dp_dpx_grande.dpx", file, 0x800, "grande demais");
    dpx_put_header(file, 2, 2, 16, 0, 50, true, 0, 0, 0x800, 0x800, 1);
    at = 0x800;
    memset(file + at, 0, 16);
    size = at + 16; /* faltam linhas */
    expect_fail("dpx dados truncados", "dp_dpx_dados.dpx", file, size, "truncados");
    dpx_put_header(file, 3, 1, 10, 1, 50, true, 0, 0, 0x800, 0x800, 1);
    at = 0x800;
    memset(file + at, 0, 8);
    size = at + 8;
    expect_fail("dpx 10 bits truncado", "dp_dpx_10trunc.dpx", file, size, "truncados");

    /* Extensão que não corresponde ao formato escolhido na exportação */
    PxDocument *d = pattern_document(2, 2);
    PxExportOptions o = px_export_defaults(PX_FORMAT_CINEON);
    temp_path(path, sizeof path, "legacy2_exporta_erro.dpx");
    err2[0] = '\0';
    CHECK(!px_image_export_options(d, path, &o, err2, sizeof err2));
    CHECK(strstr(err2, "não corresponde") != NULL);
    o = px_export_defaults(PX_FORMAT_DPX);
    temp_path(path, sizeof path, "legacy2_exporta_erro.cin");
    err2[0] = '\0';
    CHECK(!px_image_export_options(d, path, &o, err2, sizeof err2));
    CHECK(strstr(err2, "não corresponde") != NULL);
    px_doc_free(d);
    (void)err;
}

static void test_cineon_dpx_export(void) {
    const int w = 13, h = 7;
    PxDocument *d = pattern_document(w, h);
    char path[512], err[256] = "", note[256] = "";
    const size_t line_bytes = (((size_t)w * 6u) + 3u) & ~(size_t)3u; /* 78 → 80 */
    const size_t total = 0x800u + line_bytes * (size_t)h;

    /* --- DPX --- */
    temp_path(path, sizeof path, "legacy2_exporta.dpx");
    PxExportOptions od = px_export_defaults(PX_FORMAT_DPX);
    CHECK(px_image_format_for_path(path) == PX_FORMAT_DPX);
    CHECK(px_image_export_noted(d, path, &od, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "transparência") != NULL && strstr(note, "DPX") != NULL);
    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    CHECK(file && size == total);
    if (file) {
        CHECK(memcmp(file, "SDPX", 4) == 0);
        CHECK(rd32be(file + 4) == 0x800 && rd32be(file + 16) == total);
        CHECK(memcmp(file + 8, "V2.0", 4) == 0);
        CHECK(rd32be(file + 24) == 1664 && rd32be(file + 28) == 384);
        CHECK(rd16be(file + 768) == 0 && rd16be(file + 770) == 1);
        CHECK(rd32be(file + 772) == (uint32_t)w && rd32be(file + 776) == (uint32_t)h);
        const size_t e = 780;
        CHECK(file[e + 20] == 50 && file[e + 23] == 16);
        CHECK(rd16be(file + e + 24) == 0 && rd16be(file + e + 26) == 0);
        CHECK(rd32be(file + e + 28) == 0x800 && rd32be(file + e + 32) == 0);
        /* linha 0: (0,0) alfa 0 vermelho → branco (65535); (1,0) branco; (2,0) vermelho */
        CHECK(rd16be(file + 0x800) == 0xFFFF && rd16be(file + 0x802) == 0xFFFF && rd16be(file + 0x804) == 0xFFFF);
        CHECK(rd16be(file + 0x800 + 6) == 0xFFFF);                 /* (1,0) R */
        CHECK(rd16be(file + 0x800 + 12) == 0xFFFF);                /* (2,0) R */
        CHECK(rd16be(file + 0x800 + 14) == 0 && rd16be(file + 0x800 + 16) == 0); /* (2,0) G e B */
        /* linha 1, pixel (0,1): índice 13 % 8 = 5 → (10, 20, 30) */
        CHECK(rd16be(file + 0x800 + line_bytes + 0) == 10u * 257u);
        CHECK(rd16be(file + 0x800 + line_bytes + 2) == 20u * 257u);
        CHECK(rd16be(file + 0x800 + line_bytes + 4) == 30u * 257u);
        /* padding da linha (78..80) é zero */
        CHECK(file[0x800 + 78] == 0 && file[0x800 + 79] == 0);
    }
    free(file);
    PxDocument *back = px_io_open(path, err, sizeof err);
    CHECK(back && back->width == w && back->height == h);
    if (back) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint8_t rgb[3];
                expected_rgb(x, y, w, rgb);
                expect_pixel(back, x, y, rgb[0], rgb[1], rgb[2], 255);
            }
    }
    px_doc_free(back);
    CHECK(px_remove_file(path));

    /* --- Cineon --- */
    temp_path(path, sizeof path, "legacy2_exporta.cin");
    PxExportOptions oc = px_export_defaults(PX_FORMAT_CINEON);
    CHECK(px_image_format_for_path(path) == PX_FORMAT_CINEON);
    note[0] = '\0';
    CHECK(px_image_export_noted(d, path, &oc, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "transparência") != NULL && strstr(note, "Cineon") != NULL);
    file = px_read_file(path, &size);
    CHECK(file && size == total);
    if (file) {
        CHECK(rd32be(file + 0) == 0x802A5FD7u);
        CHECK(rd32be(file + 4) == 0x800 && rd32be(file + 20) == total);
        CHECK(memcmp(file + 24, "V4.5", 4) == 0);
        CHECK(file[192] == 0 && file[193] == 3);
        CHECK(file[198] == 16 && rd32be(file + 200) == (uint32_t)w && rd32be(file + 204) == (uint32_t)h);
        CHECK(file[680] == 0 && file[681] == 0 && file[682] == 0);
        CHECK(memcmp(file + 452, "OpenPix Studio", 9) == 0);
        CHECK(rd16be(file + 0x800) == 0xFFFF && rd16be(file + 0x802) == 0xFFFF && rd16be(file + 0x804) == 0xFFFF);
        CHECK(rd16be(file + 0x800 + 12) == 0xFFFF && rd16be(file + 0x800 + 14) == 0);
        CHECK(file[0x800 + 78] == 0 && file[0x800 + 79] == 0);
    }
    free(file);
    back = px_io_open(path, err, sizeof err);
    CHECK(back && back->width == w && back->height == h);
    if (back) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint8_t rgb[3];
                expected_rgb(x, y, w, rgb);
                expect_pixel(back, x, y, rgb[0], rgb[1], rgb[2], 255);
            }
    }
    px_doc_free(back);
    CHECK(px_remove_file(path));

    double estimate = 0;
    CHECK(px_image_estimate(d, &od, &estimate) && estimate > 0);
    od.depth = 16;
    CHECK(!px_export_options_valid(&od));
    px_doc_free(d);
}

/* ======================================================================
 * Integração: extensões, formato, orçamento
 * ====================================================================== */

static void test_paths_and_budget(void) {
    CHECK(px_hdr_is_path("a.hdr") && px_hdr_is_path("a.PIC") && !px_hdr_is_path("a.png"));
    CHECK(px_pxr_is_path("a.pxr") && !px_pxr_is_path("a.hdr"));
    CHECK(px_cineon_is_path("a.cin") && px_cineon_is_path("a.DPX") && !px_cineon_is_path("a.pxr"));
    CHECK(px_cineon_variant_for_path("a.cin") == PX_CINEON_CIN);
    CHECK(px_cineon_variant_for_path("a.DPX") == PX_CINEON_DPX);
    CHECK(px_cineon_variant_for_path("a.png") < 0);
    CHECK(px_image_format_for_path("a.hdr") == PX_FORMAT_HDR);
    CHECK(px_image_format_for_path("a.HDR") == PX_FORMAT_HDR);
    CHECK(px_image_format_for_path("a.pic") == PX_FORMAT_HDR);
    CHECK(px_image_format_for_path("a.pxr") == PX_FORMAT_PIXAR);
    CHECK(px_image_format_for_path("a.PXR") == PX_FORMAT_PIXAR);
    CHECK(px_image_format_for_path("a.cin") == PX_FORMAT_CINEON);
    CHECK(px_image_format_for_path("a.dpx") == PX_FORMAT_DPX);
    CHECK(px_image_format_for_path("a.DPX") == PX_FORMAT_DPX);
    CHECK(px_image_is_export_path("a.hdr") && px_image_is_export_path("a.pic") && px_image_is_export_path("a.pxr") &&
          px_image_is_export_path("a.cin") && px_image_is_export_path("a.dpx"));
    for (int f = PX_FORMAT_HDR; f <= PX_FORMAT_DPX; ++f) {
        PxExportOptions o = px_export_defaults((PxImageFormat)f);
        CHECK(o.depth == 8 && px_export_options_valid(&o));
        CHECK(!px_export_depth_allowed((PxImageFormat)f, 16));
        o.depth = 16;
        CHECK(!px_export_options_valid(&o));
    }
    CHECK(PX_FORMAT_COUNT == 13);

    /* Orçamento: o arquivo cabe, a decodificação não; depois o mesmo arquivo abre. */
    const int w = 8, h = 8;
    PxDocument *d = pattern_document(w, h);
    static const struct {
        const char *name;
        PxImageFormat format;
    } cases[] = {
        {"legacy2_orc.hdr", PX_FORMAT_HDR},  {"legacy2_orc.pxr", PX_FORMAT_PIXAR},
        {"legacy2_orc.cin", PX_FORMAT_CINEON}, {"legacy2_orc.dpx", PX_FORMAT_DPX},
    };
    for (size_t i = 0; i < PX_ARRAY_LEN(cases); ++i) {
        char path[512], err[256] = "";
        temp_path(path, sizeof path, cases[i].name);
        PxExportOptions o = px_export_defaults(cases[i].format);
        CHECK(px_image_export_options(d, path, &o, err, sizeof err));
        size_t file_size = 0;
        uint8_t *bytes = px_read_file(path, &file_size);
        CHECK(bytes != NULL && file_size > 0);
        free(bytes);
        px_memory_budget_set(file_size + 1u);
        err[0] = '\0';
        PxDocument *bad = px_io_open(path, err, sizeof err);
        if (bad || err[0] == '\0' || !strstr(err, "memória")) {
            fprintf(stderr, "    %s: orçamento %llu não recusou (err=\"%s\")\n", cases[i].name,
                    (unsigned long long)(file_size + 1u), err);
        }
        CHECK(bad == NULL && err[0] != '\0' && strstr(err, "memória") != NULL);
        px_doc_free(bad);
        px_memory_budget_set(0);
        err[0] = '\0';
        PxDocument *ok = px_io_open(path, err, sizeof err);
        CHECK(ok != NULL && ok->width == w && ok->height == h);
        px_doc_free(ok);
        CHECK(px_remove_file(path));
    }

    /* px_image_export deriva o formato da extensão (rota da CLI, das ações e do Salvar cópia). */
    {
        static const char *auto_paths[] = {"legacy2_auto.hdr", "legacy2_auto.pic", "legacy2_auto.pxr",
                                           "legacy2_auto.cin", "legacy2_auto.dpx"};
        for (size_t i = 0; i < PX_ARRAY_LEN(auto_paths); ++i) {
            char path[512], err[256] = "";
            temp_path(path, sizeof path, auto_paths[i]);
            CHECK(px_image_export(d, path, 90, err, sizeof err));
            PxDocument *back = px_io_open(path, err, sizeof err);
            CHECK(back && back->width == w && back->height == h);
            px_doc_free(back);
            CHECK(px_remove_file(path));
        }
    }

    /* Orçamento na exportação: a codificação recusa antes de alocar. */
    PxRaster *flat = px_composite(d);
    CHECK(flat != NULL);
    if (flat) {
        for (int f = PX_FORMAT_HDR; f <= PX_FORMAT_DPX; ++f) {
            PxExportOptions o = px_export_defaults((PxImageFormat)f);
            uint8_t *out = NULL;
            size_t out_size = 0;
            char err[256] = "";
            px_memory_budget_set(256u);
            err[0] = '\0';
            const bool ok = px_image_encode(flat, &o, &out, &out_size, err, sizeof err);
            px_memory_budget_set(0);
            if (ok || err[0] == '\0' || !strstr(err, "memória")) {
                fprintf(stderr, "    formato %d: orçamento de exportação não recusou (err=\"%s\")\n", f, err);
            }
            CHECK(!ok && out == NULL && out_size == 0 && err[0] != '\0' && strstr(err, "memória") != NULL);
            free(out);
        }
        px_raster_release(flat);
    }
    px_doc_free(d);
}

int main(void) {
    run_test("hdr: RGBE/XYZE, RLE novo e antigo, orientação", test_hdr_read);
    run_test("hdr: recusas e truncamentos", test_hdr_rejects);
    run_test("hdr: exportar RGBE e reabrir", test_hdr_export);
    run_test("pxr: 8/16 bits, canais, tiles e RLE", test_pxr_read);
    run_test("pxr: recusas e truncamentos", test_pxr_rejects);
    run_test("pxr: exportar 8 bits RGB e reabrir", test_pxr_export);
    run_test("dpx: 10/16 bits, big/little-endian, canais e orientação", test_dpx_read);
    run_test("cineon: 10/16 bits, endian, canais e orientação", test_cineon_read);
    run_test("cineon/dpx: recusas e malformados", test_cineon_dpx_rejects);
    run_test("cineon/dpx: exportar 16 bits RGB e reabrir", test_cineon_dpx_export);
    run_test("integração: extensões, formato e orçamento", test_paths_and_budget);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
