/*
 * test_lut.c — Consulta de cores (especificacao/29): leitura de .cube (3D e 1D, domínio,
 * palavras desconhecidas, erros com a linha), consulta trilinear, aplicação na camada com
 * intensidade, seleção e bloqueio, e a operação do editor com um estado no histórico.
 *
 * `ctest -R openpixstudio_lut_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_lut.h"
#include "editor/edit_ops.h"
#include "editor/editor.h"
#include "io/px_file.h"
#include "io/px_io.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

/* LUT 3D de lado 2 que inverte as cores (vermelho varia mais rápido). */
static const char INVERT_CUBE[] =
    "# inverte\r\n"
    "TITLE \"Inverter teste\"\r\n"
    "LUT_3D_SIZE 2\r\n"
    "LUT_IN_VIDEO_RANGE\r\n" /* palavra-chave de outro programa: ignorada */
    "\r\n"
    "1 1 1\n0 1 1\n1 0 1\n0 0 1\n"
    "1 1 0\n0 1 0\n1 0 0\n0 0 0\n";

static PxLut *parse(const char *text, char *err, size_t err_size) {
    return px_lut_parse(text, strlen(text), err, err_size);
}

static void test_parse(void) {
    char err[256] = "";
    PxLut *lut = parse(INVERT_CUBE, err, sizeof err);
    CHECK(lut != NULL);
    if (!lut) {
        fprintf(stderr, "  %s\n", err);
        return;
    }
    CHECK(lut->is_3d && lut->size == 2 && strcmp(lut->title, "Inverter teste") == 0);
    float out[3];
    px_lut_sample(lut, (const float[3]){0.25f, 0.5f, 1.0f}, out);
    CHECK_NEAR(out[0], 0.75, 1e-6);
    CHECK_NEAR(out[1], 0.5, 1e-6);
    CHECK_NEAR(out[2], 0.0, 1e-6);
    px_lut_sample(lut, (const float[3]){-3.0f, 7.0f, 0.0f}, out); /* fora do domínio: borda */
    CHECK_NEAR(out[0], 1.0, 1e-6);
    CHECK_NEAR(out[1], 0.0, 1e-6);
    px_lut_release(lut);

    /* 1D com domínio 0..2: a entrada 1 cai no meio da tabela */
    lut = parse("LUT_1D_SIZE 3\nDOMAIN_MIN 0 0 0\nDOMAIN_MAX 2 2 2\n0 0 0\n0.2 0.4 0.6\n1 1 1\n", err, sizeof err);
    CHECK(lut && !lut->is_3d && lut->size == 3);
    if (lut) {
        px_lut_sample(lut, (const float[3]){1.0f, 1.0f, 0.5f}, out);
        CHECK_NEAR(out[0], 0.2, 1e-6);
        CHECK_NEAR(out[1], 0.4, 1e-6);
        CHECK_NEAR(out[2], 0.3, 1e-6);
        px_lut_release(lut);
    }

    /* números com ponto em qualquer locale; expoente e sinais */
    lut = parse("LUT_1D_SIZE 2\n-0.0 +0 0\n1.0E0 2.5e-1 .5\n", err, sizeof err);
    CHECK(lut != NULL);
    if (lut) {
        CHECK_NEAR(lut->rgb[3], 1.0, 1e-9);
        CHECK_NEAR(lut->rgb[4], 0.25, 1e-9);
        CHECK_NEAR(lut->rgb[5], 0.5, 1e-9);
        px_lut_release(lut);
    }

    struct {
        const char *text, *expect;
    } bad[] = {
        {"LUT_1D_SIZE 2\n0 0 0\n1 0,5 1\n", "Linha 3"}, /* vírgula decimal não é aceita */
        {"LUT_1D_SIZE 2\n0 0 0\n1 1e 1\n", "Linha 3"},
        {"LUT_1D_SIZE 2\n0 0 0\n1 1e999 1\n", "Linha 3"},
        {"LUT_1D_SIZE 2\n0 0 0\n1 - 1\n", "Linha 3"},
        {"0 0 0\n", "Linha 1"},
        {"LUT_3D_SIZE 1\n", "tamanho de LUT 3D"},
        {"LUT_3D_SIZE 200\n", "tamanho de LUT 3D"},
        {"LUT_3D_SIZE 2.5\n", "tamanho"},
        {"LUT_3D_SIZE 2\n0 0 0\n", "declara 8 entradas e o arquivo tem 1"},
        {"LUT_1D_SIZE 2\n0 0 0\n1 1 x\n", "Linha 3"},
        {"LUT_1D_SIZE 2\n0 0 0\n1 1 1\n1 1 1\n", "mais entradas"},
        {"LUT_1D_SIZE 2\n0 0\n1 1 1\n", "três números"},
        {"LUT_1D_SIZE 2\nDOMAIN_MIN 1 0 0\nDOMAIN_MAX 1 1 1\n0 0 0\n1 1 1\n", "Domínio"},
        {"LUT_1D_SIZE 2\nLUT_3D_SIZE 2\n", "duas vezes"},
        {"TITLE \"só título\"\n", "sem LUT_3D_SIZE"},
        {"LUT_1D_SIZE 2\n0 0 nan\n1 1 1\n", "Linha 2"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        err[0] = '\0';
        PxLut *b = parse(bad[i].text, err, sizeof err);
        CHECK(b == NULL);
        CHECK(strstr(err, bad[i].expect) != NULL);
        if (!strstr(err, bad[i].expect)) fprintf(stderr, "  caso %d: \"%s\"\n", (int)i, err);
        px_lut_release(b);
    }
    CHECK(px_lut_parse(NULL, 0, err, sizeof err) == NULL);
}

/* Trilinear numa LUT 17³ de uma curva suave fica perto da curva exata. */
static void test_trilinear_accuracy(void) {
    PxLut *lut = px_lut_identity(17);
    CHECK(lut != NULL);
    if (!lut) return;
    for (size_t i = 0; i < (size_t)17 * 17 * 17 * 3; ++i) lut->rgb[i] = powf(lut->rgb[i], 1.0f / 2.2f);
    float worst = 0.0f;
    uint32_t seed = 7;
    for (int k = 0; k < 2000; ++k) {
        float in[3], out[3];
        for (int c = 0; c < 3; ++c) {
            seed = seed * 1664525u + 1013904223u;
            in[c] = 0.125f + 0.875f * (float)(seed >> 8) / 16777216.0f; /* longe do 0, onde a curva é íngreme */
        }
        px_lut_sample(lut, in, out);
        for (int c = 0; c < 3; ++c) worst = fmaxf(worst, fabsf(out[c] - powf(in[c], 1.0f / 2.2f)));
    }
    CHECK(worst < 0.01f);
    PxLut *id = px_lut_identity(33);
    float out[3];
    px_lut_sample(id, (const float[3]){0.123f, 0.456f, 0.789f}, out);
    CHECK_NEAR(out[0], 0.123, 1e-5);
    CHECK_NEAR(out[1], 0.456, 1e-5);
    CHECK_NEAR(out[2], 0.789, 1e-5);
    CHECK(px_lut_identity(1) == NULL && px_lut_identity(PX_LUT_3D_MAX + 1) == NULL);
    px_lut_release(id);
    px_lut_release(lut);
}

static void test_apply_layer(void) {
    char err[256];
    PxLut *lut = parse(INVERT_CUBE, err, sizeof err);
    PxDocument *d = px_doc_new(8, 4, px_rgba(200, 100, 0, 255));
    d->layers[0].pixels->data[3] = 77; /* o alfa não muda */
    PxRaster *original = px_raster_retain(d->layers[0].pixels);
    CHECK(px_lut_apply_layer(d, 0, original, lut, 1.0f));
    const uint8_t *p = d->layers[0].pixels->data;
    CHECK(p[0] == 55 && p[1] == 155 && p[2] == 255 && p[3] == 77);
    CHECK(original->data[0] == 200); /* o raster original fica intacto (cópia na escrita) */
    px_raster_release(original);

    original = px_raster_retain(d->layers[0].pixels);
    CHECK(px_lut_apply_layer(d, 0, original, lut, 0.5f)); /* metade: volta ao meio do caminho */
    p = d->layers[0].pixels->data;
    CHECK(abs(p[0] - 128) <= 1 && abs(p[1] - 128) <= 1 && abs(p[2] - 128) <= 1);
    px_raster_release(original);

    /* seleção: só a metade esquerda muda */
    PxMask *m = px_mask_new(8, 4);
    px_mask_fill_rect(m, px_rect(0, 0, 4, 4));
    px_doc_apply_selection(d, m, PX_SEL_REPLACE);
    original = px_raster_retain(d->layers[0].pixels);
    const uint8_t right_before = original->data[(size_t)6 * 4];
    CHECK(px_lut_apply_layer(d, 0, original, lut, 1.0f));
    CHECK(d->layers[0].pixels->data[(size_t)6 * 4] == right_before);
    CHECK(d->layers[0].pixels->data[0] == 255 - original->data[0]);
    px_raster_release(original);

    /* camada deslocada 2 px: a seleção é do documento (0..3), então só as colunas 0 e 1 da
     * camada mudam; seleção suave a 50 % chega à metade do caminho */
    d->layers[0].x = 2;
    px_raster_release(d->layers[0].pixels);
    d->layers[0].pixels = px_raster_new(8, 4);
    memset(d->layers[0].pixels->data, 255, (size_t)8 * 4 * 4);
    PxMask *soft = px_mask_new(8, 4);
    for (int y = 0; y < 4; ++y) memset(soft->data + (size_t)y * 8, 128, 4);
    px_doc_apply_selection(d, soft, PX_SEL_REPLACE);
    original = px_raster_retain(d->layers[0].pixels);
    CHECK(px_lut_apply_layer(d, 0, original, lut, 1.0f));
    p = d->layers[0].pixels->data;
    CHECK(abs(p[0] - 127) <= 1 && abs(p[4] - 127) <= 1); /* doc x 2 e 3: meio caminho */
    CHECK(p[8] == 255 && p[3] == 255);                     /* doc x 4: fora; alfa intacto */
    px_raster_release(original);
    px_doc_apply_selection(d, NULL, PX_SEL_REPLACE);
    d->layers[0].x = 0;

    d->layers[0].locked = true;
    original = px_raster_retain(d->layers[0].pixels);
    CHECK(!px_lut_apply_layer(d, 0, original, lut, 1.0f));
    CHECK(!px_lut_apply_layer(d, 0, original, lut, NAN));
    CHECK(!px_lut_apply_layer(d, 5, original, lut, 1.0f));
    px_raster_release(original);
    px_doc_free(d);
    px_lut_release(lut);
}

static void test_editor(void) {
    const char *path = "lut_teste_inverter.cube";
    CHECK(px_write_file(path, INVERT_CUBE, sizeof INVERT_CUBE - 1));
    char err[256] = "";
    PxLut *loaded = px_lut_load(path, err, sizeof err);
    CHECK(loaded && loaded->size == 2);
    px_lut_release(loaded);
    CHECK(px_lut_load("nao-existe.cube", err, sizeof err) == NULL && err[0]);

    Editor ed;
    editor_init(&ed, NULL);
    editor_new_document(&ed, 16, 8, px_rgba(10, 20, 30, 255), 72);
    Session *s = editor_session(&ed);
    const int states = s->history.current;
    const uint64_t before = px_doc_fingerprint(s->doc);
    CHECK(!edit_color_lookup(&ed, 1.0f)); /* sem tabela carregada */
    CHECK(!editor_lut_load(&ed, "nao-existe.cube"));
    CHECK(ed.message[0] != '\0');
    CHECK(editor_lut_load(&ed, path));
    CHECK(ed.lut && ed.lut->size == 2);
    CHECK(!edit_color_lookup(&ed, 1.5f)); /* fora da faixa */
    CHECK(s->history.current == states);
    CHECK(edit_color_lookup(&ed, 1.0f));
    CHECK(s->history.current == states + 1);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Consulta de cores") == 0);
    CHECK(s->doc->layers[0].pixels->data[0] == 245);
    edit_undo(&ed);
    CHECK(px_doc_fingerprint(editor_session(&ed)->doc) == before);
    s = editor_session(&ed);
    s->doc->layers[0].locked = true;
    CHECK(!edit_color_lookup(&ed, 1.0f));
    s->doc->layers[0].locked = false;
    editor_lut_clear(&ed);
    CHECK(ed.lut == NULL && !edit_color_lookup(&ed, 1.0f));
    CHECK(editor_lut_load(&ed, path)); /* editor_free solta a tabela */
    editor_free(&ed);
    px_remove_file(path);
}

int main(void) {
    run_test("lut: leitura de .cube e erros com a linha", test_parse);
    run_test("lut: consulta trilinear", test_trilinear_accuracy);
    run_test("lut: aplicação com intensidade, seleção e bloqueio", test_apply_layer);
    run_test("lut: arquivo, editor e histórico", test_editor);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
