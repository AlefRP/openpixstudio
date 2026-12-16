/*
 * test_legacy_formats.c — PCX, WBMP e PNM/PAM/PFM (ficha 05): leitura e
 * gravação próprias. Fixtures montadas à mão no próprio teste (sem amostras
 * externas), ida e volta pelo disco e recusas de arquivos truncados ou
 * malformados.
 *
 * `ctest -R openpixstudio_legacy_formats_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "io/px_file.h"
#include "io/px_image.h"
#include "io/px_io.h"
#include "io/px_pcx.h"
#include "io/px_pnm.h"
#include "io/px_wbmp.h"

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

static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t float_bits(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return bits;
}

static void wr_f32le(uint8_t *p, float f) { wr32le(p, float_bits(f)); }

static void wr_f32be(uint8_t *p, float f) {
    const uint32_t bits = float_bits(f);
    p[0] = (uint8_t)(bits >> 24);
    p[1] = (uint8_t)(bits >> 16);
    p[2] = (uint8_t)(bits >> 8);
    p[3] = (uint8_t)bits;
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

static unsigned expected_luma(int x, int y, int w) {
    uint8_t rgb[3];
    expected_rgb(x, y, w, rgb);
    return (299u * rgb[0] + 587u * rgb[1] + 114u * rgb[2] + 500u) / 1000u;
}

/* ---- PCX ---- */

static void pcx_header(uint8_t h[128], unsigned version, unsigned bits, unsigned planes, int w, int height,
                       unsigned bytes_per_line, unsigned palette_type, const uint8_t pal16[16][3]) {
    memset(h, 0, 128);
    h[0] = 0x0Au;
    h[1] = (uint8_t)version;
    h[2] = 1u;
    h[3] = (uint8_t)bits;
    wr16le(h + 4, 0);
    wr16le(h + 6, 0);
    wr16le(h + 8, (unsigned)(w - 1));
    wr16le(h + 10, (unsigned)(height - 1));
    wr16le(h + 12, 72);
    wr16le(h + 14, 72);
    if (pal16) memcpy(h + 16, pal16, 48);
    h[65] = (uint8_t)planes;
    wr16le(h + 66, bytes_per_line);
    wr16le(h + 68, palette_type);
}

static size_t pcx_rle_row(uint8_t *out, size_t at, const uint8_t *row, size_t n) {
    for (size_t i = 0; i < n;) {
        const uint8_t v = row[i];
        size_t run = 1;
        while (i + run < n && run < 63u && row[i + run] == v) run++;
        if (run > 1u || v >= 0xC0u) {
            out[at++] = (uint8_t)(0xC0u | run);
            out[at++] = v;
        } else {
            out[at++] = v;
        }
        i += run;
    }
    return at;
}

/* Monta cabeçalho + linhas (cada uma com row_len bytes, codificados em RLE) + paleta final opcional. */
static size_t pcx_build_rows(uint8_t *file, const uint8_t header[128], const uint8_t *const *rows, int height,
                             size_t row_len, const uint8_t *tail, size_t tail_len) {
    memcpy(file, header, 128);
    size_t at = 128;
    for (int y = 0; y < height; ++y) at = pcx_rle_row(file, at, rows[y], row_len);
    if (tail) {
        memcpy(file + at, tail, tail_len);
        at += tail_len;
    }
    return at;
}

static void test_pcx_read(void) {
    uint8_t pal16[16][3];
    for (unsigned i = 0; i < 16u; ++i) {
        pal16[i][0] = (uint8_t)(i * 16u);
        pal16[i][1] = (uint8_t)(255u - i * 15u);
        pal16[i][2] = (uint8_t)(i * 7u);
    }
    uint8_t h[128], file[4096];
    char err[256] = "", path[512];
    size_t size;

    /* 1 bit, 1 plano: 10 × 2, RLE com literais, repetição e valores >= 0xC0 escapados. */
    pcx_header(h, 5, 1, 1, 10, 2, 2, 1, pal16);
    const uint8_t bit0[2] = {0x4E, 0x80}, bit1[2] = {0xFF, 0xC0};
    const uint8_t *bit_rows[] = {bit0, bit1};
    size = pcx_build_rows(file, h, bit_rows, 2, 2, NULL, 0);
    PxDocument *d = open_bytes("pcx_1bit.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 10 && d->height == 2 && d->layer_count == 1);
    if (d) {
        expect_pixel(d, 0, 0, pal16[0][0], pal16[0][1], pal16[0][2], 255);
        expect_pixel(d, 1, 0, pal16[1][0], pal16[1][1], pal16[1][2], 255);
        expect_pixel(d, 4, 0, pal16[1][0], pal16[1][1], pal16[1][2], 255);
        expect_pixel(d, 8, 0, pal16[1][0], pal16[1][1], pal16[1][2], 255);
        expect_pixel(d, 9, 0, pal16[0][0], pal16[0][1], pal16[0][2], 255);
        expect_pixel(d, 9, 1, pal16[1][0], pal16[1][1], pal16[1][2], 255);
        CHECK_NEAR(d->ppi, 72.0, 1e-6);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* 4 bits: 5 × 2; linha 1 com repetição de 3 bytes 0xCC e 0xC0 escapado. */
    pcx_header(h, 5, 4, 1, 5, 2, 4, 1, pal16);
    const uint8_t nib0[4] = {0x01, 0x5C, 0xF0, 0x00}, nib1[4] = {0xCC, 0xCC, 0xCC, 0x00};
    const uint8_t *nib_rows[] = {nib0, nib1};
    size = pcx_build_rows(file, h, nib_rows, 2, 4, NULL, 0);
    d = open_bytes("pcx_4bit.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 5 && d->height == 2);
    if (d) {
        expect_pixel(d, 0, 0, pal16[0][0], pal16[0][1], pal16[0][2], 255);
        expect_pixel(d, 1, 0, pal16[1][0], pal16[1][1], pal16[1][2], 255);
        expect_pixel(d, 2, 0, pal16[5][0], pal16[5][1], pal16[5][2], 255);
        expect_pixel(d, 3, 0, pal16[12][0], pal16[12][1], pal16[12][2], 255);
        expect_pixel(d, 4, 0, pal16[15][0], pal16[15][1], pal16[15][2], 255);
        for (int x = 0; x < 5; ++x) expect_pixel(d, x, 1, pal16[12][0], pal16[12][1], pal16[12][2], 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* 8 bits indexado com paleta de 256 cores no fim (0x0C + 768). */
    pcx_header(h, 5, 8, 1, 3, 2, 4, 1, NULL);
    const uint8_t idx0[4] = {5, 200, 255, 0}, idx1[4] = {0, 0, 0, 0};
    const uint8_t *idx_rows[] = {idx0, idx1};
    uint8_t tail[769];
    tail[0] = 0x0Cu;
    for (unsigned i = 0; i < 256u; ++i) {
        tail[1 + i * 3] = (uint8_t)i;
        tail[2 + i * 3] = (uint8_t)(255u - i);
        tail[3 + i * 3] = (uint8_t)((i * 3u) & 255u);
    }
    size = pcx_build_rows(file, h, idx_rows, 2, 4, tail, sizeof tail);
    CHECK(size >= 769 && file[size - 769] == 0x0Cu);
    d = open_bytes("pcx_8bit.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 3 && d->height == 2);
    if (d) {
        expect_pixel(d, 0, 0, 5, 250, 15, 255);
        expect_pixel(d, 1, 0, 200, 55, 88, 255);
        expect_pixel(d, 2, 0, 255, 0, 253, 255);
        for (int x = 0; x < 3; ++x) expect_pixel(d, x, 1, 0, 255, 0, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* 8 bits com paleta tipo 2 (cinza), sem paleta final. */
    pcx_header(h, 5, 8, 1, 2, 1, 2, 2, NULL);
    const uint8_t grayrow[2] = {10, 200};
    const uint8_t *gray_rows[] = {grayrow};
    size = pcx_build_rows(file, h, gray_rows, 1, 2, NULL, 0);
    d = open_bytes("pcx_cinza.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 10, 10, 10, 255);
        expect_pixel(d, 1, 0, 200, 200, 200, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* Planar: 2 planos de 1 bit → índices de 2 bits (plano 0 = bit menos significativo). */
    pcx_header(h, 5, 1, 2, 5, 1, 2, 1, pal16);
    const uint8_t planar2[2] = {0xA0, 0x60};
    const uint8_t *planar2_rows[] = {planar2};
    size = pcx_build_rows(file, h, planar2_rows, 1, 2, NULL, 0);
    d = open_bytes("pcx_planar2.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 5 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, pal16[1][0], pal16[1][1], pal16[1][2], 255);
        expect_pixel(d, 1, 0, pal16[2][0], pal16[2][1], pal16[2][2], 255);
        expect_pixel(d, 2, 0, pal16[3][0], pal16[3][1], pal16[3][2], 255);
        expect_pixel(d, 3, 0, pal16[0][0], pal16[0][1], pal16[0][2], 255);
        expect_pixel(d, 4, 0, pal16[0][0], pal16[0][1], pal16[0][2], 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* 24 bits: 3 planos de 8 bits, 3 × 1 (bytes por linha 10, com um byte de sobra). */
    pcx_header(h, 5, 8, 3, 3, 1, 10, 1, NULL);
    const uint8_t rgbrow[10] = {10, 20, 30, 40, 50, 60, 70, 80, 90, 0};
    const uint8_t *rgb_rows[] = {rgbrow};
    size = pcx_build_rows(file, h, rgb_rows, 1, 10, NULL, 0);
    d = open_bytes("pcx_rgb.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 3 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 10, 40, 70, 255);
        expect_pixel(d, 1, 0, 20, 50, 80, 255);
        expect_pixel(d, 2, 0, 30, 60, 90, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* Versão 3 sem paleta no cabeçalho: usa a paleta EGA fixa (índices 1 e 14). */
    pcx_header(h, 3, 4, 1, 2, 1, 2, 1, NULL);
    const uint8_t egarow[2] = {0x1E, 0x00};
    const uint8_t *ega_rows[] = {egarow};
    size = pcx_build_rows(file, h, ega_rows, 1, 2, NULL, 0);
    d = open_bytes("pcx_ega.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0x00, 0x00, 0xA8, 255);
        expect_pixel(d, 1, 0, 0xFC, 0xFC, 0x54, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* Versões 0 e 2 aceitas; tipo de paleta 0 normalizado para 1. */
    pcx_header(h, 0, 1, 1, 1, 1, 2, 0, pal16);
    const uint8_t onebit[2] = {0x80, 0x00};
    const uint8_t *one_rows[] = {onebit};
    size = pcx_build_rows(file, h, one_rows, 1, 2, NULL, 0);
    d = open_bytes("pcx_v0.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 1 && d->height == 1);
    if (d) expect_pixel(d, 0, 0, pal16[1][0], pal16[1][1], pal16[1][2], 255);
    px_doc_free(d);
    CHECK(px_remove_file(path));

    pcx_header(h, 2, 1, 1, 1, 1, 2, 0, pal16);
    size = pcx_build_rows(file, h, one_rows, 1, 2, NULL, 0);
    d = open_bytes("pcx_v2.pcx", file, size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 1 && d->height == 1);
    if (d) expect_pixel(d, 0, 0, pal16[1][0], pal16[1][1], pal16[1][2], 255);
    px_doc_free(d);
    CHECK(px_remove_file(path));
}

static void test_pcx_rejects(void) {
    uint8_t pal16[16][3];
    memset(pal16, 0, sizeof pal16);
    pal16[1][0] = pal16[1][1] = pal16[1][2] = 255;
    uint8_t h[128], file[2048], body[256];
    const uint8_t row[2] = {0x80, 0x00};
    const uint8_t *rows[] = {row};

    pcx_header(h, 5, 1, 1, 8, 1, 2, 1, pal16);
    size_t base = pcx_build_rows(body, h, rows, 1, 2, NULL, 0);

    /* assinatura, versão, codificação, profundidade e paleta */
    memcpy(file, body, base);
    file[0] = 0x0B;
    expect_fail("pcx assinatura", "pcx_bad_sig.pcx", file, base, "marca");

    memcpy(file, body, base);
    file[1] = 1;
    expect_fail("pcx versão 1", "pcx_v1.pcx", file, base, "Versão");

    memcpy(file, body, base);
    file[1] = 6;
    expect_fail("pcx versão 6", "pcx_v6.pcx", file, base, "Versão");

    memcpy(file, body, base);
    file[2] = 0;
    expect_fail("pcx sem RLE", "pcx_enc0.pcx", file, base, "Codificação");

    memcpy(file, body, base);
    file[3] = 3;
    expect_fail("pcx 3 bits", "pcx_bits3.pcx", file, base, "Profundidade");

    memcpy(file, body, base);
    wr16le(file + 68, 3);
    expect_fail("pcx paleta tipo 3", "pcx_pal3.pcx", file, base, "Tipo de paleta");

    /* cabeçalho incompleto e truncado */
    expect_fail("pcx vazio", "pcx_empty.pcx", file, 0, "truncado");
    expect_fail("pcx só cabeçalho", "pcx_short.pcx", file, 128, "truncado");

    /* combinações de bits/planos e bytes por linha */
    memcpy(file, body, base);
    h[3] = 8;
    h[65] = 2;
    wr16le(h + 66, 2);
    memcpy(file, h, 128);
    expect_fail("pcx 8 bits 2 planos", "pcx_8_2.pcx", file, 128 + 6, "planos");

    pcx_header(h, 5, 1, 1, 8, 1, 2, 1, pal16);
    wr16le(h + 66, 3);
    memcpy(file, h, 128);
    memcpy(file + 128, row, 2);
    expect_fail("pcx bpl ímpar", "pcx_bpl.pcx", file, 130, "Bytes por linha");

    pcx_header(file, 5, 8, 1, 3, 1, 2, 1, NULL);
    memcpy(file + 128, (uint8_t[]){1, 2, 3}, 3);
    expect_fail("pcx bpl pequeno", "pcx_bpl_small.pcx", file, 131, "Bytes por linha");

    /* retângulo inválido e dimensão acima do limite */
    pcx_header(h, 5, 1, 1, 8, 1, 2, 1, pal16);
    wr16le(h + 8, 0);
    wr16le(h + 4, 5);
    memcpy(file, h, 128);
    expect_fail("pcx retângulo", "pcx_rect.pcx", file, 130, "Retângulo");

    pcx_header(h, 5, 1, 1, 8, 1, 2, 1, pal16);
    wr16le(h + 8, PX_MAX_DIM);
    memcpy(file, h, 128);
    expect_fail("pcx largura grande", "pcx_big.pcx", file, 130, "grande demais");

    /* RLE: truncamento, repetição além da linha e contagem zero */
    pcx_header(h, 5, 1, 1, 8, 2, 2, 1, pal16);
    memcpy(file, h, 128);
    memcpy(file + 128, row, 2);
    expect_fail("pcx faltou linha", "pcx_trunc_rle.pcx", file, 130, "truncado ou RLE");

    memcpy(file + 128, (uint8_t[]){0xC5, 0x00}, 2);
    expect_fail("pcx repetição longa", "pcx_run.pcx", file, 130, "truncado ou RLE");

    memcpy(file + 128, (uint8_t[]){0xC0, 0x00}, 2);
    expect_fail("pcx contagem zero", "pcx_zero.pcx", file, 130, "truncado ou RLE");

    memcpy(file + 128, (uint8_t[]){0xC1}, 1);
    expect_fail("pcx valor ausente", "pcx_val.pcx", file, 129, "truncado ou RLE");

    /* 8 bits indexado: paleta final ausente ou deslocada */
    pcx_header(h, 5, 8, 1, 3, 1, 4, 1, NULL);
    memcpy(file, h, 128);
    memcpy(file + 128, (uint8_t[]){0xC4, 0x00}, 2);
    expect_fail("pcx sem paleta 256", "pcx_no_tail.pcx", file, 130, "paleta de 256");

    uint8_t tail[769];
    memset(tail, 0, sizeof tail);
    tail[0] = 0x0Cu;
    size_t with_tail = pcx_build_rows(file, h, rows, 0, 4, tail, sizeof tail);
    file[with_tail] = 0; /* um byte depois da paleta desloca o marcador */
    expect_fail("pcx paleta deslocada", "pcx_tail_shift.pcx", file, with_tail + 1, "paleta de 256");
}

static void test_pcx_export(void) {
    const int w = 13, h = 7;
    PxDocument *d = pattern_document(w, h);
    char path[512], err[256] = "", note[256] = "";
    temp_path(path, sizeof path, "legacy_exporta.pcx");
    PxExportOptions o = px_export_defaults(PX_FORMAT_PCX);
    CHECK(px_image_format_for_path(path) == PX_FORMAT_PCX);
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "transparência") != NULL);

    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    CHECK(file && size > 128);
    if (file && size > 128) {
        CHECK(file[0] == 0x0A && file[1] == 5 && file[2] == 1 && file[3] == 8);
        CHECK(file[4] == 0 && file[5] == 0 && file[6] == 0 && file[7] == 0);
        CHECK(file[8] == (uint8_t)(w - 1) && file[9] == 0);
        CHECK(file[10] == (uint8_t)(h - 1) && file[11] == 0);
        CHECK(file[12] == 72 && file[14] == 72);
        CHECK(file[65] == 3);
        CHECK(file[66] == (uint8_t)(((w * 3 + 1) & ~1)) && file[67] == 0);
        CHECK(file[68] == 1);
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
    px_doc_free(d);
}

/* ---- WBMP ---- */

static void test_wbmp_read(void) {
    uint8_t file[2048];
    char err[256] = "", path[512];

    /* 10 × 2: arquivo 0 = branco, 1 = preto; complemento na leitura. */
    const uint8_t simple[] = {0x00, 0x00, 10, 2, 0x40, 0xC0, 0x00, 0x00};
    PxDocument *d = open_bytes("wbmp_simples.wbmp", simple, sizeof simple, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 10 && d->height == 2 && d->layer_count == 1);
    if (d) {
        CHECK_NEAR(d->ppi, 72.0, 1e-6);
        expect_pixel(d, 0, 0, 255, 255, 255, 255);
        expect_pixel(d, 1, 0, 0, 0, 0, 255);
        expect_pixel(d, 8, 0, 0, 0, 0, 255);
        expect_pixel(d, 9, 0, 0, 0, 0, 255);
        for (int x = 0; x < 10; ++x) expect_pixel(d, x, 1, 255, 255, 255, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* Largura 130 em base 128 (0x81 0x02): 17 bytes por linha; padding branco. */
    int size = 0;
    file[size++] = 0x00;
    file[size++] = 0x00;
    file[size++] = 0x81;
    file[size++] = 0x02;
    file[size++] = 1; /* altura 1 */
    file[size++] = 0xFF; /* x = 0..7 pretos */
    for (int i = 0; i < 15; ++i) file[size++] = 0x00; /* x = 8..127 brancos */
    file[size++] = 0x80; /* x = 128 preto; x = 129 e padding brancos */
    d = open_bytes("wbmp_largo.wbmp", file, (size_t)size, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 130 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0, 0, 0, 255);
        expect_pixel(d, 7, 0, 0, 0, 0, 255);
        expect_pixel(d, 8, 0, 255, 255, 255, 255);
        expect_pixel(d, 128, 0, 0, 0, 0, 255);
        expect_pixel(d, 129, 0, 255, 255, 255, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));
}

static void test_wbmp_export(void) {
    const int w = 11, h = 5;
    PxDocument *d = pattern_document(w, h);
    char path[512], err[256] = "", note[256] = "";
    temp_path(path, sizeof path, "legacy_exporta.wbmp");
    PxExportOptions o = px_export_defaults(PX_FORMAT_WBMP);
    CHECK(px_image_format_for_path(path) == PX_FORMAT_WBMP);
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "1 bit") != NULL);

    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    const size_t row_bytes = ((size_t)w + 7u) / 8u;
    CHECK(file && size == 2u + 1u + 1u + row_bytes * (size_t)h);
    if (file && size >= 4u + row_bytes) {
        CHECK(file[0] == 0x00 && file[1] == 0x00 && file[2] == w && file[3] == h);
        /* linha 0 esperada: branco, branco, preto, branco, preto, preto, branco, preto, preto, branco, preto */
        CHECK(file[4] == 0x2D && file[5] == 0xA0);
    }
    free(file);

    PxDocument *back = px_io_open(path, err, sizeof err);
    CHECK(back && back->width == w && back->height == h);
    if (back) {
        CHECK_NEAR(back->ppi, 72.0, 1e-6);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const bool white = expected_luma(x, y, w) >= 128u;
                expect_pixel(back, x, y, white ? 255u : 0u, white ? 255u : 0u, white ? 255u : 0u, 255u);
            }
    }
    px_doc_free(back);
    CHECK(px_remove_file(path));
    double estimate = 0;
    CHECK(px_image_estimate(d, &o, &estimate) && estimate > 0);
    px_doc_free(d);
}

static void test_wbmp_rejects(void) {
    /* tipo diferente de 0 */
    {
        const uint8_t v[] = {0x01, 0x00, 0x01, 0x01, 0x00};
        expect_fail("wbmp tipo 1", "wbmp_type.wbmp", v, sizeof v, "Tipo WBMP");
    }
    /* campo fixo diferente de 0 */
    {
        const uint8_t v[] = {0x00, 0x01, 0x01, 0x01, 0x00};
        expect_fail("wbmp campo fixo", "wbmp_fixed.wbmp", v, sizeof v, "Campo fixo");
    }
    /* campo fixo com mais de 5 bytes de continuação */
    {
        const uint8_t v[] = {0x00, 0x80, 0x80, 0x80, 0x80, 0x80, 0x00, 0x01, 0x01, 0x00};
        expect_fail("wbmp fixo longo", "wbmp_fixed_long.wbmp", v, sizeof v, "mais de 5");
    }
    /* largura com mais de 5 bytes */
    {
        const uint8_t v[] = {0x00, 0x00, 0x80, 0x80, 0x80, 0x80, 0x80, 0x00, 0x01, 0x00};
        expect_fail("wbmp largura longa", "wbmp_width_long.wbmp", v, sizeof v, "mais de 5");
    }
    /* cabeçalho truncado */
    {
        const uint8_t v[] = {0x00, 0x00, 0x01};
        expect_fail("wbmp altura ausente", "wbmp_trunc_hdr.wbmp", v, sizeof v, "truncado");
    }
    {
        const uint8_t v[] = {0x00};
        expect_fail("wbmp curto", "wbmp_short.wbmp", v, sizeof v, "truncado");
    }
    /* dimensão zero e acima do limite */
    {
        const uint8_t v[] = {0x00, 0x00, 0x00, 0x01, 0x00};
        expect_fail("wbmp largura zero", "wbmp_zero.wbmp", v, sizeof v, "Dimensões");
    }
    {
        const uint8_t v[] = {0x00, 0x00, 0x81, 0x9C, 0x21, 0x01, 0x00};
        expect_fail("wbmp largura grande", "wbmp_big.wbmp", v, sizeof v, "grande demais");
    }
    /* raster truncado */
    {
        const uint8_t v[] = {0x00, 0x00, 0x08, 0x02, 0x00};
        expect_fail("wbmp raster curto", "wbmp_trunc_img.wbmp", v, sizeof v, "truncado");
    }
    /* valor de 5 bytes que não cabe em 32 bits */
    {
        const uint8_t v[] = {0x00, 0x00, 0x90, 0x80, 0x80, 0x80, 0x00, 0x01, 0x00};
        expect_fail("wbmp 32 bits", "wbmp_overflow.wbmp", v, sizeof v, NULL);
    }
}

/* ---- PNM / PAM / PFM ---- */

static void test_pnm_ascii_and_binary(void) {
    char err[256] = "", note[256] = "", path[512];
    const char *p1_text = "P1\n# comentario\n3 2\n0 1 0\n1 0 1\n";
    PxDocument *d =
        open_bytes("pnm_p1.pbm", (const uint8_t *)p1_text, strlen(p1_text), err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 3 && d->height == 2);
    if (d) {
        expect_pixel(d, 0, 0, 255, 255, 255, 255);
        expect_pixel(d, 1, 0, 0, 0, 0, 255);
        expect_pixel(d, 2, 0, 255, 255, 255, 255);
        expect_pixel(d, 0, 1, 0, 0, 0, 255);
        expect_pixel(d, 1, 1, 255, 255, 255, 255);
        expect_pixel(d, 2, 1, 0, 0, 0, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    const char *p1_cont = "P1\n3 1\n011\n"; /* bits contíguos, sem espaços */
    d = open_bytes("pnm_p1b.pbm", (const uint8_t *)p1_cont, strlen(p1_cont), err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 3 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 255, 255, 255, 255);
        expect_pixel(d, 1, 0, 0, 0, 0, 255);
        expect_pixel(d, 2, 0, 0, 0, 0, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* P4: 10 × 2, MSB primeiro; 1 = preto, 0 = branco; bits de sobra ignorados. */
    const char p4_head[] = "P4\n# c\n10 2\n";
    uint8_t p4[sizeof p4_head - 1 + 4];
    memcpy(p4, p4_head, sizeof p4_head - 1);
    memcpy(p4 + sizeof p4_head - 1, (uint8_t[]){0x55, 0x40, 0xFF, 0xC0}, 4);
    d = open_bytes("pnm_p4.pbm", p4, sizeof p4, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 10 && d->height == 2);
    if (d) {
        expect_pixel(d, 0, 0, 255, 255, 255, 255);
        expect_pixel(d, 1, 0, 0, 0, 0, 255);
        expect_pixel(d, 8, 0, 255, 255, 255, 255);
        expect_pixel(d, 9, 0, 0, 0, 0, 255);
        for (int x = 0; x < 10; ++x) expect_pixel(d, x, 1, 0, 0, 0, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* P2 ASCII: MAXVAL 100 → 0, 50, 100 viram 0, 128, 255. */
    const char *p2_text = "P2\n# c\n3 1\n100\n0 50 100\n";
    d = open_bytes("pnm_p2.pgm", (const uint8_t *)p2_text, strlen(p2_text), err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 3 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0, 0, 0, 255);
        expect_pixel(d, 1, 0, 128, 128, 128, 255);
        expect_pixel(d, 2, 0, 255, 255, 255, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* P3 ASCII com MAXVAL 15 e comentário no meio. */
    const char *p3_text = "P3\n2 1\n15\n0 15 7 # fim\n15 0 8\n";
    d = open_bytes("pnm_p3.ppm", (const uint8_t *)p3_text, strlen(p3_text), err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0, 255, 119, 255);
        expect_pixel(d, 1, 0, 255, 0, 136, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* P5 de 8 bits. */
    const char p5_head[] = "P5\n4 1\n255\n";
    uint8_t p5[sizeof p5_head - 1 + 4];
    memcpy(p5, p5_head, sizeof p5_head - 1);
    memcpy(p5 + sizeof p5_head - 1, (uint8_t[]){0, 64, 128, 255}, 4);
    d = open_bytes("pnm_p5.pgm", p5, sizeof p5, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 4 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0, 0, 0, 255);
        expect_pixel(d, 1, 0, 64, 64, 64, 255);
        expect_pixel(d, 2, 0, 128, 128, 128, 255);
        expect_pixel(d, 3, 0, 255, 255, 255, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* P5 de 16 bits (MAXVAL 1000, big-endian): reescala e avisa a redução. */
    const char p5w_head[] = "P5\n3 1\n1000\n";
    uint8_t p5w[sizeof p5w_head - 1 + 6];
    memcpy(p5w, p5w_head, sizeof p5w_head - 1);
    wr16be(p5w + sizeof p5w_head - 1 + 0, 0);
    wr16be(p5w + sizeof p5w_head - 1 + 2, 500);
    wr16be(p5w + sizeof p5w_head - 1 + 4, 1000);
    put_file("pnm_p5_16.pgm", p5w, sizeof p5w, path, sizeof path);
    d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    CHECK(d && d->width == 3 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0, 0, 0, 255);
        expect_pixel(d, 1, 0, 128, 128, 128, 255);
        expect_pixel(d, 2, 0, 255, 255, 255, 255);
    }
    CHECK(strstr(note, "16 bits por canal convertidos para 8.") != NULL);
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* P6 de 16 bits (MAXVAL 65535, big-endian). */
    const char p6w_head[] = "P6\n1 1\n65535\n";
    uint8_t p6w[sizeof p6w_head - 1 + 6];
    memcpy(p6w, p6w_head, sizeof p6w_head - 1);
    wr16be(p6w + sizeof p6w_head - 1 + 0, 0);
    wr16be(p6w + sizeof p6w_head - 1 + 2, 0x8000);
    wr16be(p6w + sizeof p6w_head - 1 + 4, 0xFFFF);
    put_file("pnm_p6_16.ppm", p6w, sizeof p6w, path, sizeof path);
    note[0] = '\0';
    d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    CHECK(d && d->width == 1 && d->height == 1);
    if (d) expect_pixel(d, 0, 0, 0, 128, 255, 255);
    CHECK(strstr(note, "16 bits por canal convertidos para 8.") != NULL);
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* P6 de 8 bits com MAXVAL 100. */
    const char p6_head[] = "P6\n2 1\n100\n";
    uint8_t p6[sizeof p6_head - 1 + 6];
    memcpy(p6, p6_head, sizeof p6_head - 1);
    memcpy(p6 + sizeof p6_head - 1, (uint8_t[]){100, 50, 0, 0, 50, 100}, 6);
    d = open_bytes("pnm_p6.ppm", p6, sizeof p6, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 255, 128, 0, 255);
        expect_pixel(d, 1, 0, 0, 128, 255, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));
}

static void test_pnm_pam(void) {
    char err[256] = "", note[256] = "", path[512];
    PxDocument *d;

    /* RGB, 4 canais, 16 bits, cinza+alfa e BLACKANDWHITE com CRLF/comentários. */
    const char pam_rgb[] = "P7\n# c\nWIDTH 2\nHEIGHT 1\nDEPTH 3\nMAXVAL 255\nTUPLTYPE RGB\nENDHDR\n";
    uint8_t buf[512];
    memcpy(buf, pam_rgb, sizeof pam_rgb - 1);
    memcpy(buf + sizeof pam_rgb - 1, (uint8_t[]){10, 20, 30, 40, 50, 60}, 6);
    d = open_bytes("pnm_pam_rgb.pam", buf, sizeof pam_rgb - 1 + 6, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 10, 20, 30, 255);
        expect_pixel(d, 1, 0, 40, 50, 60, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* Sem TUPLTYPE declarado: o DEPTH decide (1 cinza, 2 cinza+alfa, 3 RGB, 4 RGBA). */
    const char pam_notuple[] = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 3\nMAXVAL 255\nENDHDR\n";
    memcpy(buf, pam_notuple, sizeof pam_notuple - 1);
    memcpy(buf + sizeof pam_notuple - 1, (uint8_t[]){1, 2, 3}, 3);
    d = open_bytes("pnm_pam_notuple.pam", buf, sizeof pam_notuple - 1 + 3, err, sizeof err, path, sizeof path);
    CHECK(d != NULL);
    if (d) expect_pixel(d, 0, 0, 1, 2, 3, 255);
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* GRAYSCALE_ALPHA com MAXVAL 1. */
    const char pam_ga[] = "P7\nWIDTH 2\nHEIGHT 1\nDEPTH 2\nMAXVAL 1\nTUPLTYPE GRAYSCALE_ALPHA\nENDHDR\n";
    const uint8_t ga_data[] = {0, 0, 1, 1};
    memcpy(buf, pam_ga, sizeof pam_ga - 1);
    memcpy(buf + sizeof pam_ga - 1, ga_data, sizeof ga_data);
    d = open_bytes("pnm_pam_ga.pam", buf, sizeof pam_ga - 1 + sizeof ga_data, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0, 0, 0, 0);
        expect_pixel(d, 1, 0, 255, 255, 255, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* RGB_ALPHA com MAXVAL 100: os quatro canais são reescalados. */
    const char pam_ra[] = "P7\nWIDTH 2\nHEIGHT 1\nDEPTH 4\nMAXVAL 100\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
    const uint8_t ra_data[] = {100, 0, 50, 50, 0, 100, 0, 100};
    memcpy(buf, pam_ra, sizeof pam_ra - 1);
    memcpy(buf + sizeof pam_ra - 1, ra_data, sizeof ra_data);
    d = open_bytes("pnm_pam_ra.pam", buf, sizeof pam_ra - 1 + sizeof ra_data, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 255, 0, 128, 128);
        expect_pixel(d, 1, 0, 0, 255, 0, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* PAM de 16 bits (RGB_ALPHA, MAXVAL 65535): amostras big-endian e aviso de redução. */
    const char pam16[] = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 4\nMAXVAL 65535\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
    memcpy(buf, pam16, sizeof pam16 - 1);
    uint8_t *at = buf + sizeof pam16 - 1;
    wr16be(at + 0, 0xFFFF);
    wr16be(at + 2, 0x0000);
    wr16be(at + 4, 0x8000);
    wr16be(at + 6, 0xFFFF);
    put_file("pnm_pam16.pam", buf, sizeof pam16 - 1 + 8, path, sizeof path);
    note[0] = '\0';
    d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    CHECK(d && d->width == 1 && d->height == 1);
    if (d) expect_pixel(d, 0, 0, 255, 0, 128, 255);
    CHECK(strstr(note, "16 bits por canal convertidos para 8.") != NULL);
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* Comentários e CRLF: BLACKANDWHITE de 2 pixels (0 = preto, 1 = branco). */
    const char pam_bw[] =
        "P7\r\nWIDTH 2 # largura\r\nHEIGHT 1\r\nDEPTH 1 # canal\r\nMAXVAL 1\r\nTUPLTYPE BLACKANDWHITE\r\nENDHDR\r\n";
    const uint8_t bw_data[] = {0, 1};
    memcpy(buf, pam_bw, sizeof pam_bw - 1);
    memcpy(buf + sizeof pam_bw - 1, bw_data, sizeof bw_data);
    d = open_bytes("pnm_pam_bw.pam", buf, sizeof pam_bw - 1 + sizeof bw_data, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0, 0, 0, 255);
        expect_pixel(d, 1, 0, 255, 255, 255, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));
}

static void test_pnm_pfm(void) {
    char err[256] = "", path[512];
    PxDocument *d;
    uint8_t buf[512];

    /* PF 2 × 2, escala -1.0000 (little-endian), linhas de baixo para cima; NaN e infinitos. */
    const char pf_head[] = "PF\n2 2\n-1.0000\n";
    memcpy(buf, pf_head, sizeof pf_head - 1);
    uint8_t *at = buf + sizeof pf_head - 1;
    /* linha de baixo (y = 1): (0, 0.5, 1) e (NaN, +inf, -inf) */
    wr_f32le(at + 0, 0.0f);
    wr_f32le(at + 4, 0.5f);
    wr_f32le(at + 8, 1.0f);
    wr32le(at + 12, 0x7FC00000u); /* NaN */
    wr32le(at + 16, 0x7F800000u); /* +inf */
    wr32le(at + 20, 0xFF800000u); /* -inf */
    /* linha de cima (y = 0): (0.25, 0.75, 0.5) e (0, 0.5, 1) */
    wr_f32le(at + 24, 0.25f);
    wr_f32le(at + 28, 0.75f);
    wr_f32le(at + 32, 0.5f);
    wr_f32le(at + 36, 0.0f);
    wr_f32le(at + 40, 0.5f);
    wr_f32le(at + 44, 1.0f);
    d = open_bytes("pnm_pf.pfm", buf, sizeof pf_head - 1 + 48, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 2);
    if (d) {
        expect_pixel(d, 0, 0, 64, 191, 128, 255);
        expect_pixel(d, 1, 0, 0, 128, 255, 255);
        expect_pixel(d, 0, 1, 0, 128, 255, 255);
        expect_pixel(d, 1, 1, 0, 255, 0, 255); /* NaN → 0, +inf → 255, -inf → 0 */
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));

    /* Pf 2 × 1 com escala positiva: big-endian; cinza. */
    const char pfg_head[] = "Pf\n2 1\n1.0\n";
    memcpy(buf, pfg_head, sizeof pfg_head - 1);
    at = buf + sizeof pfg_head - 1;
    wr_f32be(at + 0, 0.0f);
    wr_f32be(at + 4, 1.0f);
    d = open_bytes("pnm_pf_gray.pfm", buf, sizeof pfg_head - 1 + 8, err, sizeof err, path, sizeof path);
    CHECK(d && d->width == 2 && d->height == 1);
    if (d) {
        expect_pixel(d, 0, 0, 0, 0, 0, 255);
        expect_pixel(d, 1, 0, 255, 255, 255, 255);
    }
    px_doc_free(d);
    CHECK(px_remove_file(path));
}

static void test_pnm_export(void) {
    const int w = 4, h = 2;
    PxDocument *d = pattern_document(w, h);
    char path[512], err[256] = "", note[256] = "";
    PxExportOptions o = px_export_defaults(PX_FORMAT_PNM);
    CHECK(px_image_format_for_path("a.pbm") == PX_FORMAT_PNM && px_image_format_for_path("a.PFM") == PX_FORMAT_PNM);

    /* PPM (e .pnm, que grava P6). */
    temp_path(path, sizeof path, "legacy_exporta.ppm");
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "transparência") != NULL);
    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    CHECK(file && size == 11u + (size_t)w * (size_t)h * 3u && memcmp(file, "P6\n4 2\n255\n", 11) == 0);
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

    temp_path(path, sizeof path, "legacy_exporta.pnm");
    CHECK(px_image_export_options(d, path, &o, err, sizeof err));
    file = px_read_file(path, &size);
    CHECK(file && memcmp(file, "P6\n4 2\n255\n", 11) == 0);
    free(file);
    CHECK(px_remove_file(path));

    /* PGM: cinza por luminância Rec. 601. */
    temp_path(path, sizeof path, "legacy_exporta.pgm");
    note[0] = '\0';
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "cinza") != NULL);
    file = px_read_file(path, &size);
    CHECK(file && size == 11u + (size_t)w * (size_t)h && memcmp(file, "P5\n4 2\n255\n", 11) == 0);
    if (file && size == 11u + (size_t)w * (size_t)h) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                CHECK(file[11 + y * w + x] == (uint8_t)expected_luma(x, y, w));
    }
    free(file);
    back = px_io_open(path, err, sizeof err);
    CHECK(back && back->width == w && back->height == h);
    if (back) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const unsigned v = expected_luma(x, y, w);
                expect_pixel(back, x, y, v, v, v, 255);
            }
    }
    px_doc_free(back);
    CHECK(px_remove_file(path));

    /* PBM: 1 bit, 1 = preto, 0 = branco; sobra branca. */
    temp_path(path, sizeof path, "legacy_exporta.pbm");
    note[0] = '\0';
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "1 bit") != NULL);
    file = px_read_file(path, &size);
    CHECK(file && size == 9u && memcmp(file, "P4\n4 2\n", 7) == 0);
    if (file && size == 9u) {
        CHECK(file[7] == 0x20); /* 0010: branco, branco, preto, branco */
        CHECK(file[8] == 0xD0); /* 1101: preto, preto, branco, preto */
    }
    free(file);
    back = px_io_open(path, err, sizeof err);
    CHECK(back && back->width == w && back->height == h);
    if (back) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const bool white = expected_luma(x, y, w) >= 128u;
                expect_pixel(back, x, y, white ? 255u : 0u, white ? 255u : 0u, white ? 255u : 0u, 255u);
            }
    }
    px_doc_free(back);
    CHECK(px_remove_file(path));

    /* PAM: P7 RGB (DEPTH 3, 3 canais, sem alfa). */
    temp_path(path, sizeof path, "legacy_exporta.pam");
    const char pam_header[] = "P7\nWIDTH 4\nHEIGHT 2\nDEPTH 3\nMAXVAL 255\nTUPLTYPE RGB\nENDHDR\n";
    note[0] = '\0';
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "PAM") != NULL && strstr(note, "transparência") != NULL);
    file = px_read_file(path, &size);
    CHECK(file && size == sizeof pam_header - 1 + (size_t)w * (size_t)h * 3u &&
          memcmp(file, pam_header, sizeof pam_header - 1) == 0);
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

    /* PFM: PF, float 32 bits little-endian (escala -1.0000), linhas de baixo para cima. */
    temp_path(path, sizeof path, "legacy_exporta.pfm");
    const char pfm_header[] = "PF\n4 2\n-1.0000\n";
    note[0] = '\0';
    CHECK(px_image_export_noted(d, path, &o, note, sizeof note, err, sizeof err));
    CHECK(strstr(note, "transparência") != NULL);
    file = px_read_file(path, &size);
    CHECK(file && size == sizeof pfm_header - 1 + (size_t)w * (size_t)h * 3u * 4u &&
          memcmp(file, pfm_header, sizeof pfm_header - 1) == 0);
    if (file && size >= sizeof pfm_header - 1 + 12u) {
        /* primeiro pixel do arquivo = canto inferior esquerdo da imagem (0, 1): azul → (0, 0, 1) */
        const uint8_t *px = file + sizeof pfm_header - 1;
        CHECK(rd32le(px) == float_bits(0.0f) && rd32le(px + 4) == float_bits(0.0f) &&
              rd32le(px + 8) == float_bits(1.0f));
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
    CHECK(px_image_estimate(d, &o, &estimate) && estimate > 0);
    o.depth = 16;
    CHECK(!px_export_options_valid(&o));
    px_doc_free(d);
}

static void test_pnm_rejects(void) {
    char err[256] = "", path[512];
    uint8_t buf[512];

    const char *bad_p8 = "P8\n1 1\n255\n0\n";
    expect_fail("pnm P8", "pnm_p8.pnm", (const uint8_t *)bad_p8, strlen(bad_p8), "P8");
    const char *bad_p0 = "P0\n1 1\n";
    expect_fail("pnm P0", "pnm_p0.pnm", (const uint8_t *)bad_p0, strlen(bad_p0), "P0");
    const char *not_pnm = "BMxxxx";
    expect_fail("pnm mágica", "pnm_not.pnm", (const uint8_t *)not_pnm, strlen(not_pnm), "não é PNM");
    const char *bad_magic = "P6x";
    expect_fail("pnm mágica colada", "pnm_magic.pnm", (const uint8_t *)bad_magic, strlen(bad_magic), "Mágica");

    const char *short_hdr = "P5\n4";
    expect_fail("pnm cabeçalho curto", "pnm_short.pgm", (const uint8_t *)short_hdr, strlen(short_hdr), "truncado");

    const char *p1_bad = "P1\n3 1\n01x";
    expect_fail("pnm p1 caractere", "pnm_p1bad.pbm", (const uint8_t *)p1_bad, strlen(p1_bad), "Raster PBM");
    const char *p1_extra = "P1\n2 1\n010\n";
    expect_fail("pnm p1 excedente", "pnm_p1extra.pbm", (const uint8_t *)p1_extra, strlen(p1_extra), "excedentes");

    const char *p2_high = "P2\n2 1\n255\n0 999\n";
    expect_fail("pnm p2 acima do maxval", "pnm_p2high.pgm", (const uint8_t *)p2_high, strlen(p2_high),
                "acima do MAXVAL");
    const char *p2_short = "P2\n2 1\n255\n0\n";
    expect_fail("pnm p2 curto", "pnm_p2short.pgm", (const uint8_t *)p2_short, strlen(p2_short), "truncado");
    const char *p2_extra = "P2\n1 1\n255\n0 5\n";
    expect_fail("pnm p2 excedente", "pnm_p2extra.pgm", (const uint8_t *)p2_extra, strlen(p2_extra), "excedentes");

    const char *p4_short = "P4\n10 2\n\x55";
    expect_fail("pnm p4 curto", "pnm_p4short.pbm", (const uint8_t *)p4_short, 9, "truncado");

    const char *p5_zero = "P5\n2 1\n0\n\0\0";
    expect_fail("pnm p5 maxval zero", "pnm_p5zero.pgm", (const uint8_t *)p5_zero, 12, "MAXVAL");
    const char *p5_big = "P5\n2 1\n70000\n\0\0";
    expect_fail("pnm p5 maxval grande", "pnm_p5big.pgm", (const uint8_t *)p5_big, 17, "MAXVAL");

    const char p5_head[] = "P5\n2 1\n100\n";
    memcpy(buf, p5_head, sizeof p5_head - 1);
    memcpy(buf + sizeof p5_head - 1, (uint8_t[]){100, 200}, 2);
    expect_fail("pnm p5 amostra alta", "pnm_p5high.pgm", buf, sizeof p5_head - 1 + 2, "acima do MAXVAL");

    const char p6_head[] = "P6\n2 1\n255\n";
    memcpy(buf, p6_head, sizeof p6_head - 1);
    memcpy(buf + sizeof p6_head - 1, (uint8_t[]){1, 2, 3}, 3);
    expect_fail("pnm p6 curto", "pnm_p6short.ppm", buf, sizeof p6_head - 1 + 3, "truncado");

    /* PAM: token desconhecido, sem ENDHDR, profundidade e TUPLTYPE inválidos, MAXVAL e raster. */
    const char *pam_unknown = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 1\nMAXVAL 255\nFOO 1\nENDHDR\n";
    expect_fail("pam token desconhecido", "pnm_pam_unk.pam", (const uint8_t *)pam_unknown, strlen(pam_unknown),
                "desconhecido");
    const char *pam_no_end = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 1\nMAXVAL 255\n";
    expect_fail("pam sem endhdr", "pnm_pam_noend.pam", (const uint8_t *)pam_no_end, strlen(pam_no_end), "sem ENDHDR");
    const char *pam_depth = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 5\nMAXVAL 255\nENDHDR\n";
    expect_fail("pam depth 5", "pnm_pam_depth.pam", (const uint8_t *)pam_depth, strlen(pam_depth), "profundidade");
    const char *pam_tuple = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 3\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
    expect_fail("pam tuple/depth", "pnm_pam_tuple.pam", (const uint8_t *)pam_tuple, strlen(pam_tuple), "não corresponde");
    const char *pam_tuple_unk = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 3\nMAXVAL 255\nTUPLTYPE CMYK\nENDHDR\n";
    expect_fail("pam tuple desconhecido", "pnm_pam_cmyk.pam", (const uint8_t *)pam_tuple_unk,
                strlen(pam_tuple_unk), "TUPLTYPE");
    const char *pam_max0 = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 1\nMAXVAL 0\nENDHDR\n";
    expect_fail("pam maxval zero", "pnm_pam_max0.pam", (const uint8_t *)pam_max0, strlen(pam_max0), "MAXVAL");
    const char *pam_short = "P7\nWIDTH 2\nHEIGHT 1\nDEPTH 3\nMAXVAL 255\nTUPLTYPE RGB\nENDHDR\nabc";
    expect_fail("pam raster curto", "pnm_pam_short.pam", (const uint8_t *)pam_short, strlen(pam_short), "truncado");
    const char *pam_missing = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 1\nENDHDR\n";
    expect_fail("pam sem maxval", "pnm_pam_missing.pam", (const uint8_t *)pam_missing, strlen(pam_missing),
                "incompleto");

    /* PFM: escala, raster e dimensão. */
    const char *pfm_zero = "PF\n1 1\n0.0\n";
    memcpy(buf, pfm_zero, strlen(pfm_zero));
    memset(buf + strlen(pfm_zero), 0, 12);
    expect_fail("pfm escala zero", "pnm_pfm_zero.pfm", buf, strlen(pfm_zero) + 12, "escala");
    const char *pfm_abc = "PF\n1 1\nabc\n";
    expect_fail("pfm escala inválida", "pnm_pfm_abc.pfm", (const uint8_t *)pfm_abc, strlen(pfm_abc), "escala");
    const char *pfm_short = "PF\n2 2\n-1.0\n";
    memcpy(buf, pfm_short, strlen(pfm_short));
    memset(buf + strlen(pfm_short), 0, 4);
    expect_fail("pfm raster curto", "pnm_pfm_short.pfm", buf, strlen(pfm_short) + 4, "truncado");
    const char *pfm_big = "PF\n20001 1\n-1.0\n";
    expect_fail("pfm grande", "pnm_pfm_big.pfm", (const uint8_t *)pfm_big, strlen(pfm_big), "grande demais");

    /* Extensão de exportação PNM que não é da família. */
    PxDocument *d = pattern_document(2, 2);
    PxExportOptions o = px_export_defaults(PX_FORMAT_PNM);
    temp_path(path, sizeof path, "legacy_exporta_erro.png");
    err[0] = '\0';
    CHECK(!px_image_export_options(d, path, &o, err, sizeof err));
    CHECK(strstr(err, "não corresponde ao formato PNM") != NULL);
    px_doc_free(d);
}

/* ---- integração: extensões, formato, orçamento ---- */

static void test_paths_and_budget(void) {
    CHECK(px_image_format_for_path("a.pcx") == PX_FORMAT_PCX);
    CHECK(px_image_format_for_path("a.PCX") == PX_FORMAT_PCX);
    CHECK(px_image_format_for_path("a.wbmp") == PX_FORMAT_WBMP);
    CHECK(px_image_format_for_path("a.WBMP") == PX_FORMAT_WBMP);
    CHECK(px_image_format_for_path("a.pbm") == PX_FORMAT_PNM);
    CHECK(px_image_format_for_path("a.pgm") == PX_FORMAT_PNM);
    CHECK(px_image_format_for_path("a.ppm") == PX_FORMAT_PNM);
    CHECK(px_image_format_for_path("a.pnm") == PX_FORMAT_PNM);
    CHECK(px_image_format_for_path("a.pam") == PX_FORMAT_PNM);
    CHECK(px_image_format_for_path("a.PFM") == PX_FORMAT_PNM);
    CHECK(px_image_format_for_path("a.webp") < 0);
    CHECK(px_image_is_export_path("a.pcx") && px_image_is_export_path("a.pfm"));
    CHECK(px_pnm_variant_for_path("a.pbm") == PX_PNM_PBM && px_pnm_variant_for_path("a.pgm") == PX_PNM_PGM &&
          px_pnm_variant_for_path("a.ppm") == PX_PNM_PPM && px_pnm_variant_for_path("a.pnm") == PX_PNM_PPM &&
          px_pnm_variant_for_path("a.pam") == PX_PNM_PAM && px_pnm_variant_for_path("a.pfm") == PX_PNM_PFM &&
          px_pnm_variant_for_path("a.png") < 0);
    CHECK(px_pcx_is_path("x.pcx") && !px_pcx_is_path("x.pgm"));
    CHECK(px_wbmp_is_path("x.wbmp") && !px_wbmp_is_path("x.pcx"));
    for (int f = PX_FORMAT_PCX; f <= PX_FORMAT_PNM; ++f) {
        PxExportOptions o = px_export_defaults((PxImageFormat)f);
        CHECK(o.depth == 8 && px_export_options_valid(&o));
        CHECK(!px_export_depth_allowed((PxImageFormat)f, 16));
        o.depth = 16;
        CHECK(!px_export_options_valid(&o));
    }

    /* Orçamento: o arquivo cabe, a decodificação não; depois o mesmo arquivo abre. */
    const int w = 8, h = 8;
    PxDocument *d = pattern_document(w, h);
    static const char *const names[] = {"legacy_orc.pcx", "legacy_orc.wbmp", "legacy_orc.pbm", "legacy_orc.pgm",
                                        "legacy_orc.ppm", "legacy_orc.pam", "legacy_orc.pfm"};
    for (size_t i = 0; i < PX_ARRAY_LEN(names); ++i) {
        char path[512], err[256] = "";
        temp_path(path, sizeof path, names[i]);
        PxExportOptions o = px_export_defaults((PxImageFormat)(i == 0 ? PX_FORMAT_PCX
                                                             : i == 1 ? PX_FORMAT_WBMP
                                                                       : PX_FORMAT_PNM));
        CHECK(px_image_export_options(d, path, &o, err, sizeof err));
        size_t file_size = 0;
        uint8_t *bytes = px_read_file(path, &file_size);
        CHECK(bytes != NULL && file_size > 0);
        free(bytes);
        px_memory_budget_set(file_size + 1u);
        err[0] = '\0';
        PxDocument *bad = px_io_open(path, err, sizeof err);
        if (bad || err[0] == '\0' || !strstr(err, "memória")) {
            fprintf(stderr, "    %s: orçamento %llu não recusou (err=\"%s\")\n", names[i],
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
    px_doc_free(d);
}

int main(void) {
    run_test("pcx: 1/4/8 bits, planar, RGB, cinza, EGA e versões", test_pcx_read);
    run_test("pcx: recusas e truncamentos", test_pcx_rejects);
    run_test("pcx: exportar 24 bits e reabrir", test_pcx_export);
    run_test("wbmp: leitura, polaridade e multi-byte", test_wbmp_read);
    run_test("wbmp: exportar e reabrir", test_wbmp_export);
    run_test("wbmp: recusas e truncamentos", test_wbmp_rejects);
    run_test("pnm: P1–P6, MAXVAL e ordem de bytes", test_pnm_ascii_and_binary);
    run_test("pam: P7, profundidades, TUPLTYPE e 16 bits", test_pnm_pam);
    run_test("pfm: PF/Pf, linhas e escala", test_pnm_pfm);
    run_test("pnm: exportar P4/P5/P6/P7/PF e reabrir", test_pnm_export);
    run_test("pnm: recusas e malformados", test_pnm_rejects);
    run_test("integração: extensões, formato e orçamento", test_paths_and_budget);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
