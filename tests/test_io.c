#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "io/px_io.h"
#include "io/px_library.h"
#include "io/px_swatch.h"
#include "io/px_tiff.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

/* Fixtures TIFF validadas contra o libtiff/Pillow: 5x3 RGBA e 64x32 RGBA (LZW). */
#include "tiff_fixtures.h"

/* Arquivos de teste ficam na pasta atual (a de build, pelo CTest) ou em OPENPIXSTUDIO_TEST_DIR. */
static void temp_path(char *out, size_t size, const char *name) {
    const char *dir = getenv("OPENPIXSTUDIO_TEST_DIR");
    snprintf(out, size, "%s/%s", dir ? dir : ".", name);
}

static PxDocument *sample_document(void) {
    PxDocument *d = px_doc_new(7, 5, px_rgba(10, 20, 30, 255));
    int top = px_doc_add_layer(d, "Ação ç");
    PxLayer *l = &d->layers[top];
    memcpy(px_raster_at(l->pixels, 3, 2), (uint8_t[]){1, 2, 3, 4}, 4);
    l->blend = PX_BLEND_SOFT_LIGHT;
    l->opacity = 0.25f;
    l->x = -3;
    l->y = 9;
    l->visible = false;
    PxMask *m = px_mask_new(7, 5);
    px_mask_fill_rect(m, px_rect(1, 1, 2, 2));
    px_doc_apply_selection(d, m, PX_SEL_REPLACE);
    return d;
}

static void check_sample(const PxDocument *r) {
    CHECK(r->width == 7 && r->height == 5 && r->layer_count == 2 && r->active == 1);
    const PxLayer *rl = &r->layers[1];
    CHECK(strcmp(rl->name, "Ação ç") == 0);
    CHECK(rl->blend == PX_BLEND_SOFT_LIGHT && !rl->visible && rl->x == -3 && rl->y == 9);
    CHECK_NEAR(rl->opacity, 0.25, 1e-6);
    CHECK(memcmp(px_raster_at(rl->pixels, 3, 2), (uint8_t[]){1, 2, 3, 4}, 4) == 0);
    CHECK(memcmp(px_raster_at(r->layers[0].pixels, 6, 4), (uint8_t[]){10, 20, 30, 255}, 4) == 0);
    CHECK(r->selection && px_mask_get(r->selection, 1, 1) == 255 && px_mask_get(r->selection, 0, 0) == 0);
}

static void test_apx_memory_roundtrip(void) {
    PxDocument *d = sample_document();
    uint8_t *data;
    size_t size;
    CHECK(px_opx_encode(d, &data, &size));
    char err[256] = "";
    PxDocument *r = px_opx_decode(data, size, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        check_sample(r);
        px_doc_free(r);
    }
    /* qualquer truncamento deve falhar sem travar */
    for (size_t cut = 0; cut < size; cut += size / 17 + 1) {
        PxDocument *bad = px_opx_decode(data, cut, err, sizeof err);
        CHECK(bad == NULL);
        px_doc_free(bad);
    }
    free(data);
    px_doc_free(d);
}

static void test_apx_file_utf8_name(void) {
    PxDocument *d = sample_document();
    char path[512], err[256] = "";
    temp_path(path, sizeof path, "openpixstudio_teste_é.opx");
    CHECK(px_opx_save(d, path, err, sizeof err));
    PxDocument *r = px_io_open(path, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        check_sample(r);
        px_doc_free(r);
    }
    CHECK(px_remove_file(path));
    px_doc_free(d);
}

/* Cada nome que o projeto já teve: a gravação é sempre OPX1, mas um arquivo com a
 * assinatura antiga (.apx do Alpha Pix, .phx do PhotoX) continua abrindo igual. */
static void test_legacy_project(void) {
    static const struct {
        const char *magic;
        const char *name;
    } older[] = {{"APX1", "openpixstudio_antigo.apx"}, {"PHX1", "openpixstudio_antigo.phx"}};
    PxDocument *d = sample_document();
    for (size_t i = 0; i < sizeof older / sizeof *older; ++i) {
        uint8_t *data;
        size_t size;
        CHECK(px_opx_encode(d, &data, &size));
        CHECK(size > 4 && memcmp(data, "OPX1", 4) == 0);
        memcpy(data, older[i].magic, 4);
        char path[512], err[256] = "";
        temp_path(path, sizeof path, older[i].name);
        CHECK(px_write_file(path, data, size));
        PxDocument *r = px_io_open(path, err, sizeof err);
        CHECK(r != NULL);
        if (r) {
            check_sample(r);
            px_doc_free(r);
        }
        CHECK(px_remove_file(path));
        free(data);
    }
    px_doc_free(d);
}

/* Posição da camada 0 dentro do arquivo: cabeçalho de 32 bytes, nome, 2 bytes, modo, opacidade. */
static size_t first_layer_offset_field(const uint8_t *data) {
    size_t pos = 32;
    pos += 4 + (size_t)data[pos];     /* nome (curto: o tamanho cabe no primeiro byte) */
    pos += 2;                         /* visível, bloqueada */
    pos += 4 + (size_t)data[pos] + 4; /* modo de mesclagem e opacidade */
    return pos;
}

/* Arquivo hostil: posição no limite de int e resolução não finita. Abre, mas dentro da faixa. */
static void test_hostile_values(void) {
    PxDocument *d = sample_document();
    uint8_t *data;
    size_t size;
    char err[256] = "";
    CHECK(px_opx_encode(d, &data, &size));
    size_t field = first_layer_offset_field(data);
    memcpy(data + field, (uint8_t[]){0xff, 0xff, 0xff, 0x7f}, 4);     /* x = INT32_MAX */
    memcpy(data + field + 4, (uint8_t[]){0x00, 0x00, 0x00, 0x80}, 4); /* y = INT32_MIN */
    memcpy(data + 16, (uint8_t[]){0x00, 0x00, 0xc0, 0x7f}, 4);        /* ppi = NaN */
    PxDocument *r = px_opx_decode(data, size, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        const PxLayer *l = &r->layers[0];
        CHECK(l->x == PX_LAYER_OFFSET_LIMIT - l->pixels->width && l->y == -PX_LAYER_OFFSET_LIMIT);
        CHECK(r->ppi == 72.0f);
        PxRaster *flat = px_composite(r); /* a composição não pode estourar com a camada longe */
        CHECK(flat != NULL);
        px_raster_release(flat);
        px_doc_free(r);
    }
    free(data);
    px_doc_free(d);

    /* PNG maior que o limite por lado é recusado pelo cabeçalho, sem alocar a imagem */
    const int wide = PX_MAX_DIM + 1;
    uint8_t *row = calloc((size_t)wide, 1), *png = NULL;
    size_t png_size = 0;
    int w = 0, h = 0;
    CHECK(px_png_encode(row, wide, 1, 1, &png, &png_size));
    CHECK(px_png_decode(png, png_size, 1, &w, &h) == NULL);
    free(png);
    CHECK(px_png_encode(row, PX_MAX_DIM, 1, 1, &png, &png_size));
    uint8_t *ok = px_png_decode(png, png_size, 1, &w, &h);
    CHECK(ok != NULL && w == PX_MAX_DIM && h == 1);
    free(ok);
    free(png);
    free(row);
}

static unsigned long test_pid(void) {
#ifdef _WIN32
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

static bool file_exists(const char *path) {
    FILE *f = px_fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

#define TEMP_CANDIDATES 512 /* nomes `<caminho>-<pid>-<n>.tmp` conferidos pelo teste */

static int leftover_temporaries(const char *path) {
    char temporary[600];
    int found = 0;
    for (int n = 1; n <= TEMP_CANDIDATES; ++n) {
        snprintf(temporary, sizeof temporary, "%s-%lu-%d.tmp", path, test_pid(), n);
        found += file_exists(temporary);
    }
    return found;
}

/* Salvar por cima troca o arquivo de uma vez e não deixa o temporário para trás. */
static void test_atomic_save(void) {
    PxDocument *d = sample_document();
    char path[512], temporary[600], err[256] = "";
    temp_path(path, sizeof path, "openpixstudio_atômico.opx");
    /* um "<caminho>.tmp" do usuário (o nome fixo antigo) não é tocado */
    snprintf(temporary, sizeof temporary, "%s.tmp", path);
    CHECK(px_write_file(temporary, "meu", 3));
    CHECK(px_opx_save(d, path, err, sizeof err));
    d->layers[1].opacity = 0.75f;
    CHECK(px_opx_save(d, path, err, sizeof err)); /* substitui o que já existe */
    CHECK(leftover_temporaries(path) == 0);
    size_t kept_size = 0;
    uint8_t *kept = px_read_file(temporary, &kept_size);
    CHECK(kept != NULL && kept_size == 3 && memcmp(kept, "meu", 3) == 0);
    free(kept);
    CHECK(px_remove_file(temporary));

    /* todos os nomes temporários ocupados: a gravação falha sem sobrescrever nenhum */
    for (int n = 1; n <= TEMP_CANDIDATES; ++n) {
        snprintf(temporary, sizeof temporary, "%s-%lu-%d.tmp", path, test_pid(), n);
        CHECK(px_write_file(temporary, "x", 1));
    }
    err[0] = '\0';
    CHECK(!px_opx_save(d, path, err, sizeof err) && err[0] != '\0');
    for (int n = 1; n <= TEMP_CANDIDATES; ++n) {
        snprintf(temporary, sizeof temporary, "%s-%lu-%d.tmp", path, test_pid(), n);
        size_t size = 0;
        uint8_t *data = px_read_file(temporary, &size);
        CHECK(data != NULL && size == 1 && data[0] == 'x');
        free(data);
        CHECK(px_remove_file(temporary));
    }
    PxDocument *r = px_io_open(path, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        CHECK_NEAR(r->layers[1].opacity, 0.75, 1e-6);
        px_doc_free(r);
    }
    CHECK(px_remove_file(path));

    /* destino impossível: falha limpa, com mensagem e sem temporário */
    temp_path(path, sizeof path, "pasta_que_nao_existe/projeto.opx");
    err[0] = '\0';
    CHECK(!px_opx_save(d, path, err, sizeof err) && err[0] != '\0');
    px_doc_free(d);
}

static void test_not_a_project(void) {
    char err[256] = "";
    PxDocument *r = px_opx_decode((const uint8_t *)"PNG?", 4, err, sizeof err);
    CHECK(r == NULL && err[0] != '\0');
}

/* Limite exato do orçamento: igual passa, 1 byte a mais não passa. */
static void test_memory_budget(void) {
    px_memory_budget_set(1024);
    CHECK(px_memory_budget() == 1024);
    CHECK(px_budget_allows(1024));
    CHECK(!px_budget_allows(1025));
    px_memory_budget_set(0); /* automático de novo */
    CHECK(px_memory_budget() >= (size_t)256 * 1024 * 1024); /* piso de 256 MiB */
    size_t automatic = px_memory_budget();
    CHECK(px_budget_allows(automatic));
    CHECK(!px_budget_allows(automatic + 1));
}

/* Orçamento estourado: a leitura falha limpa; com o orçamento de volta, o mesmo
 * arquivo abre (prova de que o orçamento era o único motivo). */
static void test_apx_budget(void) {
    PxDocument *d = sample_document();
    uint8_t *data;
    size_t size;
    char err[256] = "";
    CHECK(px_opx_encode(d, &data, &size));
    px_memory_budget_set(1);
    err[0] = '\0';
    PxDocument *r = px_opx_decode(data, size, err, sizeof err);
    CHECK(r == NULL && err[0] != '\0'); /* falha como arquivo inválido, sem abortar */
    px_memory_budget_set(0);
    err[0] = '\0';
    r = px_opx_decode(data, size, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        check_sample(r);
        px_doc_free(r);
    }
    free(data);
    px_doc_free(d);
}

/* Idem para a decodificação de imagem (PNG gravado em disco, como nos demais testes). */
static void test_image_budget(void) {
    PxDocument *d = px_doc_new(5, 3, px_rgba(0, 0, 0, 0));
    char path[512], err[256] = "";
    temp_path(path, sizeof path, "openpixstudio_orcamento.png");
    CHECK(px_image_export(d, path, 90, err, sizeof err));
    px_memory_budget_set(1);
    err[0] = '\0';
    PxDocument *r = px_io_open(path, err, sizeof err);
    CHECK(r == NULL && err[0] != '\0'); /* recusa limpa, sem abortar */
    px_memory_budget_set(0);
    err[0] = '\0';
    r = px_io_open(path, err, sizeof err);
    CHECK(r != NULL && r->width == 5 && r->height == 3);
    if (r) px_doc_free(r);
    CHECK(px_remove_file(path));
    px_doc_free(d);
}

/* Idem para a exportação: codificar com orçamento estourado falha com erro limpo. */
static void test_export_budget(void) {
    PxDocument *d = px_doc_new(5, 3, px_rgba(0, 0, 0, 0));
    char path[512], err[256] = "";
    temp_path(path, sizeof path, "openpixstudio_orcamento_saida.png");
    px_memory_budget_set(1);
    err[0] = '\0';
    CHECK(!px_image_export(d, path, 90, err, sizeof err) && err[0] != '\0');
    px_memory_budget_set(0);
    err[0] = '\0';
    CHECK(px_image_export(d, path, 90, err, sizeof err));
    CHECK(px_remove_file(path));
    px_doc_free(d);
}

/* ---- tabela de fronteira: todos os pontos de entrada de arquivo diante do orçamento ---- */

static bool open_document(const char *path, char *err, size_t err_size) {
    PxDocument *d = px_io_open(path, err, err_size);
    if (d) px_doc_free(d);
    return d != NULL;
}

static bool open_tip(const char *path, char *err, size_t err_size) {
    PxMask *m = px_tip_load(path, err, err_size);
    if (m) px_mask_release(m);
    return m != NULL;
}

static bool open_pattern(const char *path, char *err, size_t err_size) {
    PxRaster *r = px_pattern_load(path, err, err_size);
    if (r) px_raster_release(r);
    return r != NULL;
}

static bool open_swatches(const char *path, char *err, size_t err_size) {
    int count = 0;
    PxSwatch *s = px_swatches_load(path, &count, err, err_size);
    free(s);
    return s != NULL;
}

/* Arquivo de cada formato a partir de um documento 64x64 liso. */
static bool write_case(const char *path, int kind, char *err, size_t err_size) {
    PxDocument *d = px_doc_new(64, 64, px_rgba(40, 90, 160, 255));
    bool ok = false;
    if (kind == 0) {
        ok = px_opx_save(d, path, err, err_size);
    } else if (kind == 1) {
        ok = px_image_export(d, path, 90, err, err_size);
    } else if (kind == 2) {
        PxMask *tip = px_mask_new(64, 64);
        ok = px_tip_save(tip, path, err, err_size);
        px_mask_release(tip);
    } else if (kind == 3) {
        ok = px_pattern_save(d->layers[0].pixels, path, err, err_size);
    } else {
        const PxSwatch swatches[2] = {{{255, 0, 0}, "vermelho"}, {{0, 0, 255}, "azul"}};
        ok = px_swatches_save(path, swatches, 2, PX_SWATCH_ACO, err, err_size);
    }
    px_doc_free(d);
    return ok;
}

typedef struct BudgetCase {
    const char *name;
    int kind; /* write_case */
    bool (*open)(const char *path, char *err, size_t err_size);
    bool decodes; /* os pixels decodificados ocupam mais que o arquivo */
} BudgetCase;

/* Todo ponto de entrada recusa limpo (NULL + mensagem, documento nenhum) quando o
 * orçamento não comporta o arquivo e, se decodifica pixels, também quando comporta
 * o arquivo mas não a decodificação; com o orçamento automático, o mesmo arquivo abre. */
static void test_budget_table(void) {
    static const BudgetCase cases[] = {
        {"openpixstudio_orc_tabela.opx", 0, open_document, true},
        {"openpixstudio_orc_tabela.png", 1, open_document, true},
        {"openpixstudio_orc_tabela.jpg", 1, open_document, true},
        {"openpixstudio_orc_tabela.bmp", 1, open_document, false}, /* BMP 32 bits: o arquivo já é maior que os pixels */
        {"openpixstudio_orc_tabela.tga", 1, open_document, true},
        {"openpixstudio_orc_tabela.tif", 1, open_document, true},
        {"openpixstudio_orc_ponta.png", 2, open_tip, true},
        {"openpixstudio_orc_padrao.png", 3, open_pattern, true},
        {"openpixstudio_orc_amostras.aco", 4, open_swatches, false},
    };
    for (size_t i = 0; i < PX_ARRAY_LEN(cases); ++i) {
        const BudgetCase *c = &cases[i];
        char path[512], err[256] = "";
        temp_path(path, sizeof path, c->name);
        px_memory_budget_set(0);
        CHECK(write_case(path, c->kind, err, sizeof err));
        size_t file_bytes = 0;
        uint8_t *bytes = px_read_file(path, &file_bytes);
        CHECK(bytes != NULL && file_bytes > 0);
        free(bytes);

        px_memory_budget_set(1); /* nem o arquivo cabe */
        err[0] = '\0';
        bool opened = c->open(path, err, sizeof err);
        if (opened || err[0] == '\0') fprintf(stderr, "    %s: orçamento 1 não recusou\n", c->name);
        CHECK(!opened && err[0] != '\0');

        if (c->decodes) { /* o arquivo cabe; a decodificação, não */
            px_memory_budget_set(file_bytes);
            err[0] = '\0';
            opened = c->open(path, err, sizeof err);
            if (opened || err[0] == '\0') fprintf(stderr, "    %s: orçamento do arquivo não recusou\n", c->name);
            CHECK(!opened && err[0] != '\0');
        }

        px_memory_budget_set(0);
        err[0] = '\0';
        CHECK(c->open(path, err, sizeof err));
        CHECK(px_remove_file(path));
    }

    /* buffers em memória: PNG embutido e fluxo zlib */
    uint8_t *pixels = calloc(64u * 64u, 4);
    uint8_t *png = NULL;
    size_t png_size = 0;
    int w = 0, h = 0;
    CHECK(px_png_encode(pixels, 64, 64, 4, &png, &png_size));
    px_memory_budget_set(png_size);
    CHECK(px_png_decode(png, png_size, 4, &w, &h) == NULL);
    px_memory_budget_set(0);
    uint8_t *back = px_png_decode(png, png_size, 4, &w, &h);
    CHECK(back != NULL && w == 64 && h == 64);
    free(back);
    free(png);
    free(pixels);
    px_memory_budget_set(0);
}

/* Bloco zlib "stored" com `n` bytes: zlib(78 01) + cabeçalho do bloco + LEN/NLEN + dados.
 * O decodificador do stb não confere o Adler-32, que fica zerado. */
static size_t stored_zlib(uint8_t *out, uint16_t n) {
    size_t k = 0;
    out[k++] = 0x78;
    out[k++] = 0x01;
    out[k++] = 0x01; /* BFINAL=1, BTYPE=00 */
    out[k++] = (uint8_t)(n & 0xff);
    out[k++] = (uint8_t)(n >> 8);
    out[k++] = (uint8_t)(~n & 0xff);
    out[k++] = (uint8_t)((uint16_t)~n >> 8);
    for (uint16_t i = 0; i < n; ++i) out[k++] = (uint8_t)i;
    for (int i = 0; i < 4; ++i) out[k++] = 0;
    return k;
}

/* Tamanho esperado conhecido: o fluxo que descomprime além dele é recusado em vez
 * de crescer o buffer (o que uma bomba de compressão exploraria). */
static void test_zlib_expected_size(void) {
    uint8_t stream[256];
    size_t size = stored_zlib(stream, 100);
    size_t got = 0;
    uint8_t *exact = px_zlib_inflate(stream, size, 100, &got);
    CHECK(exact != NULL && got == 100 && exact[99] == 99);
    free(exact);
    got = 0;
    CHECK(px_zlib_inflate(stream, size, 10, &got) == NULL && got == 0);
    px_memory_budget_set(64); /* o próprio tamanho esperado já passa do orçamento */
    CHECK(px_zlib_inflate(stream, size, 100, &got) == NULL);
    px_memory_budget_set(0);
}

static void test_export_and_import(void) {
    PxDocument *d = px_doc_new(5, 3, px_rgba(0, 0, 0, 0));
    memcpy(px_raster_at(d->layers[0].pixels, 4, 2), (uint8_t[]){255, 128, 0, 200}, 4);
    char path[512], err[256] = "";
    temp_path(path, sizeof path, "openpixstudio_export.png");
    CHECK(px_image_export(d, path, 90, err, sizeof err));
    PxDocument *r = px_io_open(path, err, sizeof err);
    CHECK(r && r->width == 5 && r->height == 3);
    if (r) {
        CHECK(memcmp(px_raster_at(r->layers[0].pixels, 4, 2), (uint8_t[]){255, 128, 0, 200}, 4) == 0);
        px_doc_free(r);
    }
    CHECK(px_remove_file(path));
    const char *others[] = {"openpixstudio_export.jpg", "openpixstudio_export.bmp", "openpixstudio_export.tga"};
    for (size_t i = 0; i < 3; ++i) {
        temp_path(path, sizeof path, others[i]);
        CHECK(px_image_export(d, path, 90, err, sizeof err));
        CHECK(px_remove_file(path));
    }
    temp_path(path, sizeof path, "openpixstudio_export.xyz");
    CHECK(!px_image_export(d, path, 90, err, sizeof err));
    px_doc_free(d);
}

static void test_paths(void) {
    CHECK(px_path_has_ext("a/b/Foto.OPX", ".opx")); /* a comparação ignora a caixa */
    CHECK(!px_path_has_ext("opx", ".opx"));          /* sem ponto não é extensão */
    CHECK(px_path_has_ext("a/b/antigo.apx", PX_LEGACY_PROJECT_EXT));
    CHECK(px_path_has_ext("a/b/antigo.phx", PX_OLDEST_PROJECT_EXT));
    CHECK(strcmp(px_path_basename("C:\\x\\y\\nome.png"), "nome.png") == 0);
    CHECK(strcmp(px_path_basename("a/b/c.jpg"), "c.jpg") == 0);
}

/* Lê uma fixture gravada em disco e compara pixel a pixel com o esperado. */
static void tiff_fixture(const uint8_t *data, size_t size, const char *name, int w, int h,
                         const uint8_t *expected) {
    char path[512], err[256] = "";
    temp_path(path, sizeof path, name);
    CHECK(px_write_file(path, data, size));
    PxDocument *d = px_io_open(path, err, sizeof err);
    CHECK(d != NULL);
    if (d) {
        CHECK(d->width == w && d->height == h);
        CHECK(memcmp(d->layers[0].pixels->data, expected, (size_t)w * (size_t)h * 4u) == 0);
        px_doc_free(d);
    }
    CHECK(px_remove_file(path));
}

static void test_tiff_roundtrip(void) {
    PxDocument *d = px_doc_new(5, 3, px_rgba(0, 0, 0, 0));
    memcpy(px_raster_at(d->layers[0].pixels, 4, 2), (uint8_t[]){255, 128, 0, 200}, 4);
    char path[512], err[256] = "";
    const char *names[] = {"openpixstudio_tiff.tif", "openpixstudio_tiff.tiff"};
    for (size_t i = 0; i < 2; ++i) {
        temp_path(path, sizeof path, names[i]);
        CHECK(px_image_export(d, path, 90, err, sizeof err));
        PxDocument *r = px_io_open(path, err, sizeof err);
        CHECK(r && r->width == 5 && r->height == 3);
        if (r) {
            CHECK(memcmp(px_raster_at(r->layers[0].pixels, 4, 2), (uint8_t[]){255, 128, 0, 200}, 4) == 0);
            px_doc_free(r);
        }
        CHECK(px_remove_file(path));
    }
    px_doc_free(d);
}

/* Quatro codificações do mesmo conteúdo, geradas fora do projeto. */
static void test_tiff_read_compressions(void) {
    tiff_fixture(tiff_none, sizeof tiff_none, "openpixstudio_tiff_none.tif", 5, 3, tiff_expected);
    tiff_fixture(tiff_packbits, sizeof tiff_packbits, "openpixstudio_tiff_packbits.tif", 5, 3, tiff_expected);
    tiff_fixture(tiff_deflate, sizeof tiff_deflate, "openpixstudio_tiff_deflate.tif", 5, 3, tiff_expected);
    tiff_fixture(tiff_lzw, sizeof tiff_lzw, "openpixstudio_tiff_lzw.tif", 5, 3, tiff_expected);
}

/* 64x32 força mais de 512 códigos LZW: exercita a passagem de 9 para 10 bits. */
static void test_tiff_lzw_wide_codes(void) {
    const int w = 64, h = 32;
    uint8_t *expected = px_malloc((size_t)w * (size_t)h * 4u);
    CHECK(expected != NULL);
    if (!expected) return;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t *p = expected + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            p[0] = (uint8_t)(x * 7 + y * 13);
            p[1] = (uint8_t)(x * 3 + y * 29);
            p[2] = (uint8_t)(x * 17 + y * 5);
            p[3] = (x * y) % 5 == 0 ? 100 : 255;
        }
    }
    tiff_fixture(tiff_lzw_big, sizeof tiff_lzw_big, "openpixstudio_tiff_lzw_big.tif", w, h, expected);
    free(expected);
}

/* Entrada hostil: cabeçalho truncado falha com mensagem, sem estourar. */
static void test_tiff_rejects(void) {
    char path[512], err[256] = "";
    temp_path(path, sizeof path, "openpixstudio_tiff_curto.tif");
    CHECK(px_write_file(path, "II*\0", 4));
    err[0] = '\0';
    PxDocument *d = px_io_open(path, err, sizeof err);
    CHECK(d == NULL && err[0] != '\0');
    px_doc_free(d);
    CHECK(px_remove_file(path));
}

/* ---- 16 bits por canal ---- */

typedef struct Buf {
    uint8_t *data;
    size_t size, cap;
} Buf;

static void buf_put(Buf *b, const void *p, size_t n) {
    if (b->size + n > b->cap) {
        b->cap = (b->size + n) * 2 + 64;
        b->data = realloc(b->data, b->cap);
    }
    memcpy(b->data + b->size, p, n);
    b->size += n;
}

static void buf_be16(Buf *b, unsigned v) { buf_put(b, (uint8_t[]){(uint8_t)(v >> 8), (uint8_t)v}, 2); }
static void buf_be32(Buf *b, uint32_t v) {
    buf_be16(b, v >> 16);
    buf_be16(b, v & 0xFFFFu);
}
static uint32_t rd_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static uint32_t crc32_update(uint32_t c, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}

static void png_put_chunk(Buf *b, const char *type, const uint8_t *data, size_t n) {
    buf_be32(b, (uint32_t)n);
    buf_put(b, type, 4);
    if (n) buf_put(b, data, n);
    buf_be32(b, crc32_update(crc32_update(0xFFFFFFFFu, (const uint8_t *)type, 4), data, n) ^ 0xFFFFFFFFu);
}

/* Fluxo zlib com um único bloco "stored" (sem compressão): n ≤ 65535. */
static void zlib_stored(Buf *b, const uint8_t *p, size_t n) {
    buf_put(b, (uint8_t[]){0x78, 0x01, 0x01, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)~n, (uint8_t)(~n >> 8)}, 7);
    buf_put(b, p, n);
    uint32_t a = 1, s2 = 0;
    for (size_t i = 0; i < n; ++i) {
        a = (a + p[i]) % 65521u;
        s2 = (s2 + a) % 65521u;
    }
    buf_be32(b, s2 << 16 | a);
}

/*
 * 2 × 2 RGBA de 16 bits com valores fora da forma v·257. Reduzir com arredondamento
 * dá EXPECTED16; truncar (v >> 8) daria 0 em vez de 1 e 255 em vez de 254.
 */
static const uint16_t SAMPLES16[16] = {0x0081, 0xFF00, 0x1234, 0xFFFF, 0xFFFF, 0x0000, 0x8000, 0x8000,
                                       0x0A0A, 0x7F7F, 0x0000, 0xFFFF, 0x0080, 0xFF7F, 0x3333, 0xFFFF};
static const uint8_t EXPECTED16[16] = {1, 254, 18, 255, 255, 0, 128, 128, 10, 127, 0, 255, 0, 255, 51, 255};

static void open_expecting_16(const char *name, const Buf *file) {
    char path[512], err[256] = "", note[256] = "";
    temp_path(path, sizeof path, name);
    CHECK(px_write_file(path, file->data, file->size));
    PxDocument *d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    CHECK(d != NULL);
    if (d) {
        CHECK(d->width == 2 && d->height == 2);
        CHECK(memcmp(d->layers[0].pixels->data, EXPECTED16, sizeof EXPECTED16) == 0);
        CHECK(strcmp(note, "16 bits por canal convertidos para 8.") == 0);
        px_doc_free(d);
    } else {
        fprintf(stderr, "  %s: %s\n", name, err);
    }
    CHECK(px_remove_file(path));
}

/* PNG 16 bits de outro gravador (montado à mão): leitura com arredondamento e aviso. */
static void test_png16_read(void) {
    Buf raw = {0}, png = {0}, z = {0};
    for (int y = 0; y < 2; ++y) {
        buf_put(&raw, (uint8_t[]){0}, 1); /* filtro 0 */
        for (int i = 0; i < 8; ++i) buf_be16(&raw, SAMPLES16[y * 8 + i]);
    }
    zlib_stored(&z, raw.data, raw.size);
    buf_put(&png, "\x89PNG\r\n\x1a\n", 8);
    Buf ihdr = {0};
    buf_be32(&ihdr, 2);
    buf_be32(&ihdr, 2);
    buf_put(&ihdr, (uint8_t[]){16, 6, 0, 0, 0}, 5);
    png_put_chunk(&png, "IHDR", ihdr.data, ihdr.size);
    png_put_chunk(&png, "IDAT", z.data, z.size);
    png_put_chunk(&png, "IEND", NULL, 0);
    open_expecting_16("openpixstudio_16.png", &png);
    free(raw.data);
    free(png.data);
    free(z.data);
    free(ihdr.data);
}

static void tiff_entry_be(Buf *b, unsigned tag, unsigned type, uint32_t count, uint32_t value) {
    buf_be16(b, tag);
    buf_be16(b, type);
    buf_be32(b, count);
    if (type == 3 && count == 1) { /* SHORT embutido: nos dois primeiros bytes */
        buf_be16(b, value);
        buf_be16(b, 0);
    } else {
        buf_be32(b, value);
    }
}

/* TIFF 16 bits big-endian, Deflate com preditor horizontal: a soma é por amostra de 16 bits. */
static void test_tiff16_read(void) {
    uint16_t predicted[16];
    for (int y = 0; y < 2; ++y)
        for (int i = 0; i < 8; ++i) {
            const int at = y * 8 + i;
            predicted[at] = i < 4 ? SAMPLES16[at] : (uint16_t)(SAMPLES16[at] - SAMPLES16[at - 4]);
        }
    Buf strip = {0}, z = {0}, f = {0};
    for (int i = 0; i < 16; ++i) buf_be16(&strip, predicted[i]);
    zlib_stored(&z, strip.data, strip.size);
    const uint32_t ifd_size = 2 + 11 * 12 + 4, bits_at = 8 + ifd_size, data_at = bits_at + 8;
    buf_put(&f, "MM", 2);
    buf_be16(&f, 42);
    buf_be32(&f, 8);
    buf_be16(&f, 11);
    tiff_entry_be(&f, 256, 3, 1, 2);
    tiff_entry_be(&f, 257, 3, 1, 2);
    tiff_entry_be(&f, 258, 3, 4, bits_at);
    tiff_entry_be(&f, 259, 3, 1, 8); /* Deflate */
    tiff_entry_be(&f, 262, 3, 1, 2);
    tiff_entry_be(&f, 273, 4, 1, data_at);
    tiff_entry_be(&f, 277, 3, 1, 4);
    tiff_entry_be(&f, 278, 4, 1, 2);
    tiff_entry_be(&f, 279, 4, 1, (uint32_t)z.size);
    tiff_entry_be(&f, 317, 3, 1, 2); /* preditor horizontal */
    tiff_entry_be(&f, 338, 3, 1, 2);
    buf_be32(&f, 0);
    for (int c = 0; c < 4; ++c) buf_be16(&f, 16);
    buf_put(&f, z.data, z.size);
    open_expecting_16("openpixstudio_16.tif", &f);

    /* profundidades misturadas ou de 12 bits: recusa com mensagem */
    f.data[bits_at + 3] = 8; /* BitsPerSample = 16, 8, 16, 16 */
    char path[512], err[256] = "";
    temp_path(path, sizeof path, "openpixstudio_16_misto.tif");
    CHECK(px_write_file(path, f.data, f.size));
    PxDocument *d = px_io_open(path, err, sizeof err);
    CHECK(d == NULL && strstr(err, "8 ou 16 bits"));
    px_doc_free(d);
    CHECK(px_remove_file(path));
    free(strip.data);
    free(z.data);
    free(f.data);
}

/* Linhas variadas: ruído, degradê horizontal, repetição e diagonal (cada filtro PNG ganha em alguma). */
static PxDocument *varied_document(int w, int h) {
    PxDocument *d = px_doc_new(w, h, px_rgba(0, 0, 0, 0));
    uint32_t seed = 12345u;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(d->layers[0].pixels, x, y);
            switch (y % 4) {
            case 0:
                for (int c = 0; c < 4; ++c) {
                    seed = seed * 1664525u + 1013904223u;
                    p[c] = (uint8_t)(seed >> 24);
                }
                break;
            case 1: p[0] = (uint8_t)(x * 3); p[1] = (uint8_t)(x * 5); p[2] = (uint8_t)x; p[3] = 255; break;
            case 2: memcpy(p, px_raster_at(d->layers[0].pixels, x, y - 1), 4); break;
            default: p[0] = (uint8_t)(x + y); p[1] = (uint8_t)(x * 2 + y); p[2] = (uint8_t)(y * 3); p[3] = (uint8_t)(128 + x % 64); break;
            }
        }
    return d;
}

static void test_png16_export(void) {
    const int w = 37, h = 24;
    PxDocument *d = varied_document(w, h);
    char path[512], err[256] = "", note[256] = "";
    temp_path(path, sizeof path, "openpixstudio_exporta_16.png");
    PxExportOptions o = px_export_defaults(PX_FORMAT_PNG);
    o.depth = 16;
    CHECK(px_image_export_options(d, path, &o, err, sizeof err));
    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    CHECK(file && size > 33 && memcmp(file + 12, "IHDR", 4) == 0);
    if (file && size > 33) {
        CHECK(rd_be32(file + 16) == (uint32_t)w && rd_be32(file + 20) == (uint32_t)h);
        CHECK(file[24] == 16 && file[25] == 6); /* 16 bits, RGBA */
        CHECK(rd_be32(file + 29) == (crc32_update(0xFFFFFFFFu, file + 12, 17) ^ 0xFFFFFFFFu));
        /* IDAT: v·257 em big-endian e mais de um tipo de filtro escolhido */
        Buf idat = {0};
        for (size_t at = 8; at + 12 <= size;) {
            const uint32_t n = rd_be32(file + at);
            if (memcmp(file + at + 4, "IDAT", 4) == 0) buf_put(&idat, file + at + 8, n);
            at += 12u + n;
        }
        size_t got = 0;
        const size_t line = 1u + (size_t)w * 8u;
        uint8_t *rows = px_zlib_inflate(idat.data, idat.size, line * (size_t)h, &got);
        CHECK(rows && got == line * (size_t)h);
        if (rows) {
            bool used[5] = {false};
            for (int y = 0; y < h; ++y) used[rows[(size_t)y * line] < 5 ? rows[(size_t)y * line] : 0] = true;
            int kinds = 0;
            for (int k = 0; k < 5; ++k) kinds += used[k];
            CHECK(kinds >= 3);
        }
        free(rows);
        free(idat.data);
    }
    free(file);
    PxDocument *back = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    CHECK(back && back->width == w && back->height == h);
    PxRaster *flat = px_composite(d); /* o que a exportação grava (alfa 0 sem cor, por exemplo) */
    if (back)
        CHECK(memcmp(back->layers[0].pixels->data, flat->data, (size_t)w * (size_t)h * 4u) == 0);
    px_raster_release(flat);
    CHECK(strstr(note, "16 bits por canal convertidos para 8.") != NULL);
    px_doc_free(back);

    /* sem transparência: RGB de 16 bits com a mesma composição sobre branco do PNG de 8 bits */
    o.transparent = false;
    CHECK(px_image_export_options(d, path, &o, err, sizeof err));
    file = px_read_file(path, &size);
    CHECK(file && size > 26 && file[24] == 16 && file[25] == 2);
    free(file);
    back = px_io_open(path, err, sizeof err);
    char path8[512];
    temp_path(path8, sizeof path8, "openpixstudio_exporta_8.png");
    o.depth = 8;
    CHECK(px_image_export_options(d, path8, &o, err, sizeof err));
    PxDocument *back8 = px_io_open(path8, err, sizeof err);
    CHECK(back && back8);
    if (back && back8)
        CHECK(memcmp(back->layers[0].pixels->data, back8->layers[0].pixels->data, (size_t)w * (size_t)h * 4u) == 0);
    px_doc_free(back);
    px_doc_free(back8);
    CHECK(px_remove_file(path));
    CHECK(px_remove_file(path8));
    px_doc_free(d);
}

static void test_tiff16_export(void) {
    PxDocument *d = varied_document(9, 7);
    PxRaster *flat = px_composite(d);
    uint8_t *data = NULL;
    size_t size = 0;
    char err[256] = "";
    CHECK(px_tiff_encode_depth(flat, 16, &data, &size, err, sizeof err));
    CHECK(data && size >= 9u * 7u * 8u);
    if (data) {
        /* BitsPerSample: 4 SHORT de 16 no deslocamento da 3ª entrada */
        const size_t entry = 8 + 2 + 2 * 12;
        const uint32_t at = (uint32_t)data[entry + 8] | (uint32_t)data[entry + 9] << 8;
        CHECK(data[entry] == 0x02 && data[entry + 1] == 0x01 && at + 8 <= size);
        if (at + 8 <= size)
            for (int c = 0; c < 4; ++c) CHECK(data[at + 2 * c] == 16 && data[at + 2 * c + 1] == 0);
        /* amostras v·257 em little-endian: os dois bytes de cada uma são iguais */
        const uint8_t *px = data + size - 9u * 7u * 8u;
        CHECK(px[0] == flat->data[0] && px[1] == flat->data[0] && px[7] == flat->data[3]);
    }
    char path[512];
    temp_path(path, sizeof path, "openpixstudio_exporta_16.tif");
    CHECK(data && px_write_file(path, data, size));
    char note[256] = "";
    PxDocument *back = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    CHECK(back && memcmp(back->layers[0].pixels->data, flat->data, 9u * 7u * 4u) == 0);
    CHECK(strcmp(note, "16 bits por canal convertidos para 8.") == 0);
    px_doc_free(back);
    CHECK(px_remove_file(path));
    free(data);
    CHECK(!px_tiff_encode_depth(flat, 12, &data, &size, err, sizeof err) && data == NULL);
    /* TIFF sem compressão: 16 bits somam exatamente mais 4 bytes por pixel */
    PxExportOptions o = px_export_defaults(PX_FORMAT_TIFF);
    double e8 = 0, e16 = 0;
    CHECK(px_image_estimate(d, &o, &e8));
    o.depth = 16;
    CHECK(px_image_estimate(d, &o, &e16));
    CHECK_NEAR(e16 - e8, 9.0 * 7.0 * 4.0, 0.5);
    px_raster_release(flat);
    px_doc_free(d);
}

static void test_depth_options(void) {
    for (int f = 0; f < PX_FORMAT_COUNT; ++f) {
        PxExportOptions o = px_export_defaults((PxImageFormat)f);
        CHECK(o.depth == 8 && px_export_options_valid(&o));
        o.depth = 16;
        const bool wide = f == PX_FORMAT_PNG || f == PX_FORMAT_TIFF || f == PX_FORMAT_PSD;
        CHECK(px_export_options_valid(&o) == wide && px_export_depth_allowed((PxImageFormat)f, 16) == wide);
        o.depth = 12;
        CHECK(!px_export_options_valid(&o));
        o.depth = 0;
        CHECK(!px_export_options_valid(&o));
    }
}

void run_io_tests(void) {
    run_test("projeto .opx: memória e truncamento", test_apx_memory_roundtrip);
    run_test("projeto .opx: arquivo com nome acentuado", test_apx_file_utf8_name);
    run_test("projeto .phx antigo: assinatura PHX1", test_legacy_project);
    run_test("projeto .opx: assinatura inválida", test_not_a_project);
    run_test("orçamento de memória: limite exato", test_memory_budget);
    run_test("projeto .opx: orçamento estourado recusa a leitura", test_apx_budget);
    run_test("imagem: orçamento estourado recusa a decodificação", test_image_budget);
    run_test("imagem: orçamento estourado recusa a exportação", test_export_budget);
    run_test("orçamento: todos os pontos de entrada de arquivo recusam limpo", test_budget_table);
    run_test("zlib: fluxo além do tamanho esperado é recusado", test_zlib_expected_size);
    run_test("projeto .opx: valores hostis ficam na faixa", test_hostile_values);
    run_test("projeto .opx: gravação atômica", test_atomic_save);
    run_test("exportar PNG/JPEG/BMP/TGA e reabrir", test_export_and_import);
    run_test("TIFF: exportar e reabrir (.tif e .tiff)", test_tiff_roundtrip);
    run_test("TIFF: ler sem compressão, PackBits, Deflate e LZW", test_tiff_read_compressions);
    run_test("TIFF: LZW acima de 512 códigos", test_tiff_lzw_wide_codes);
    run_test("TIFF: arquivo truncado é recusado", test_tiff_rejects);
    run_test("16 bits: PNG de outro gravador lido com arredondamento", test_png16_read);
    run_test("16 bits: TIFF big-endian com Deflate e preditor", test_tiff16_read);
    run_test("16 bits: exportar PNG (RGBA e RGB) e reabrir igual", test_png16_export);
    run_test("16 bits: exportar TIFF e reabrir igual", test_tiff16_export);
    run_test("16 bits: só PNG, TIFF e PSD aceitam a profundidade", test_depth_options);
    run_test("caminhos", test_paths);
}
