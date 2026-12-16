/*
 * test_history_integrity.c — a cópia na escrita protege os estados do histórico.
 *
 * Os estados guardados compartilham rasters e máscaras com o documento atual. Este
 * teste percorre as ferramentas, os efeitos e os comandos do editor e, depois de cada
 * operação, confere byte a byte (pela impressão digital px_doc_fingerprint) que todo
 * estado já guardado continua igual, que desfazer devolve exatamente o estado anterior
 * e que refazer devolve exatamente o novo. Uma escrita num raster compartilhado sem
 * px_raster_make_unique aparece aqui como estado alterado.
 */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_history.h"
#include "editor/commands.h"
#include "editor/edit_layer_mask.h"
#include "editor/edit_ops.h"
#include "editor/editor.h"
#include "editor/preview.h"

int g_checks = 0, g_failures = 0;

#define DOC_W 64
#define DOC_H 48
#define MAX_STATES 128

typedef struct Before {
    int count;
    uint32_t serials[MAX_STATES];
    uint64_t prints[MAX_STATES];
    uint32_t current_serial;
    uint64_t current_print;
} Before;

static void fake_dialog(void *user, EdDialog d) {
    (void)user;
    (void)d;
}
static void fake_quit(void *user) { (void)user; }
static void fake_prefs(void *user) { (void)user; }

/* Fundo em degradê, camada semitransparente com máscara e um canal alfa: todos os
 * tipos de dado compartilhado entre estados aparecem no documento. */
static Session *setup(Editor *ed) {
    EditorHost host = {NULL, NULL, fake_dialog, fake_quit, fake_prefs};
    editor_init(ed, &host);
    ed->prefs.snap = false;
    editor_set_viewport(ed, (float)DOC_W, (float)DOC_H);
    PxDocument *d = px_doc_new(DOC_W, DOC_H, px_rgba(255, 255, 255, 255));
    for (int y = 0; y < DOC_H; ++y)
        for (int x = 0; x < DOC_W; ++x) {
            uint8_t *p = px_raster_at(d->layers[0].pixels, x, y);
            p[0] = (uint8_t)(x * 4);
            p[1] = (uint8_t)(y * 5);
            p[2] = (uint8_t)((x + y) * 2);
        }
    int top = px_doc_add_layer(d, "Meio");
    PxLayer *l = &d->layers[top];
    for (int y = 10; y < 30; ++y)
        for (int x = 12; x < 44; ++x) memcpy(px_raster_at(l->pixels, x - l->x, y - l->y), (uint8_t[]){200, 40, 90, 160}, 4);
    l->mask = px_mask_new(l->pixels->width, l->pixels->height);
    memset(l->mask->data, 255, (size_t)l->pixels->width * (size_t)l->pixels->height);
    l->mask_enabled = true;
    d->channel_count = 1;
    px_strlcpy(d->channels[0].name, "Alfa 1", sizeof d->channels[0].name);
    d->channels[0].mask = px_mask_new(DOC_W, DOC_H);
    px_mask_fill_rect(d->channels[0].mask, px_rect(4, 4, 20, 20));
    editor_add_session(ed, d, NULL, "Integridade", "Novo");
    Session *s = editor_session(ed);
    s->view.zoom = 1.0f;
    s->view.pan_x = s->view.pan_y = 0.0f;
    s->fit_pending = false;
    return s;
}

static void remember(const Session *s, Before *b) {
    b->count = s->history.count < MAX_STATES ? s->history.count : MAX_STATES;
    for (int i = 0; i < b->count; ++i) {
        b->serials[i] = s->history.entries[i].serial;
        b->prints[i] = px_doc_fingerprint(s->history.entries[i].state);
    }
    b->current_serial = px_history_serial(&s->history);
    b->current_print = px_doc_fingerprint(s->history.entries[s->history.current].state);
}

/* Todo estado que sobreviveu à operação está como antes, byte a byte. */
static bool states_intact(const Session *s, const Before *b, const char *what) {
    bool ok = true;
    for (int i = 0; i < s->history.count; ++i)
        for (int j = 0; j < b->count; ++j)
            if (s->history.entries[i].serial == b->serials[j] &&
                px_doc_fingerprint(s->history.entries[i].state) != b->prints[j]) {
                fprintf(stderr, "    %s: o estado \"%s\" mudou\n", what, s->history.entries[i].label);
                ok = false;
            }
    return ok;
}

typedef void (*Operation)(Editor *ed, int arg);

static int g_recorded; /* operações que gravaram estado: prova de que o teste exercitou algo */

/* Executa a operação e confere: estados intactos; se ela gravou um estado, o documento
 * é igual a ele, desfazer volta exatamente ao anterior e refazer ao novo. */
static void checked(Editor *ed, const char *what, Operation op, int arg) {
    Session *s = editor_session(ed);
    Before b;
    remember(s, &b);
    op(ed, arg);
    if (ed->dragging) editor_cancel_gesture(ed);
    s = editor_session(ed);
    CHECK(states_intact(s, &b, what));
    if (px_history_serial(&s->history) == b.current_serial) return; /* nada gravado */
    g_recorded++;
    const uint64_t after = px_doc_fingerprint(s->doc);
    bool same_as_state = after == px_doc_fingerprint(s->history.entries[s->history.current].state);
    if (!same_as_state) fprintf(stderr, "    %s: documento diferente do estado gravado\n", what);
    CHECK(same_as_state);
    /* a operação pode ter gravado mais de um estado (ex.: Alt+clique e o arrasto) */
    int added = s->history.current;
    for (int i = 0; i < s->history.count; ++i)
        if (s->history.entries[i].serial == b.current_serial) added = s->history.current - i;
    for (int i = 0; i < added; ++i) edit_undo(ed);
    bool undone = px_doc_fingerprint(s->doc) == b.current_print;
    if (!undone) fprintf(stderr, "    %s: desfazer %d estado(s) não devolveu o anterior\n", what, added);
    CHECK(undone);
    for (int i = 0; i < added; ++i) edit_redo(ed);
    bool redone = px_doc_fingerprint(s->doc) == after;
    if (!redone) fprintf(stderr, "    %s: refazer não devolveu o estado novo\n", what);
    CHECK(redone);
    CHECK(states_intact(s, &b, what)); /* desfazer e refazer também não escrevem nos estados */
    CHECK(px_history_first_changed(&s->history) == -1);
}

/* ---- operações ---- */

static void gesture(Editor *ed, float x0, float y0, float x1, float y1, int mods) {
    editor_pointer_press(ed, x0, y0, ED_BUTTON_PRIMARY, mods);
    for (int i = 1; i <= 8; ++i) {
        float t = (float)i / 8.0f;
        editor_pointer_move(ed, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, mods, true);
    }
    editor_pointer_release(ed, x1, y1, ED_BUTTON_PRIMARY, mods);
}

static void tool_stroke(Editor *ed, int tool) {
    editor_set_tool(ed, (ToolId)tool);
    /* carimbo e recuperação precisam de uma origem (Alt+clique) */
    editor_pointer_press(ed, 6, 6, ED_BUTTON_PRIMARY, ED_MOD_ALT);
    editor_pointer_release(ed, 6, 6, ED_BUTTON_PRIMARY, ED_MOD_ALT);
    gesture(ed, 14, 12, 50, 36, 0);
    if (ed->crop.active) edit_crop_cancel(ed); /* o recorte confirmado tem operação própria */
}

static void tool_click(Editor *ed, int tool) {
    editor_set_tool(ed, (ToolId)tool);
    editor_pointer_press(ed, 30, 20, ED_BUTTON_PRIMARY, 0);
    editor_pointer_release(ed, 30, 20, ED_BUTTON_PRIMARY, 0);
    if (ed->crop.active) edit_crop_cancel(ed);
}

static void apply_effect(Editor *ed, int kind) {
    if (preview_begin(ed, (PxEffectKind)kind)) preview_commit(ed);
}

static void run_command(Editor *ed, int id) { command_run(ed, (CommandId)id); }

static void select_rect(Editor *ed, int unused) {
    (void)unused;
    editor_set_tool(ed, TOOL_MARQUEE_RECT);
    gesture(ed, 16, 12, 40, 34, 0);
}

static void crop_apply(Editor *ed, int unused) {
    (void)unused;
    editor_set_tool(ed, TOOL_CROP);
    gesture(ed, 2, 2, 60, 44, 0);
    edit_crop_apply(ed);
}

static void resize_image(Editor *ed, int unused) {
    (void)unused;
    edit_resize_image(ed, DOC_W - 4, DOC_H - 4, PX_RESAMPLE_BILINEAR);
}

static void resize_canvas(Editor *ed, int unused) {
    (void)unused;
    Session *s = editor_session(ed);
    edit_resize_canvas(ed, s->doc->width + 4, s->doc->height + 4, 1, 1);
}

static void mask_op(Editor *ed, int which) {
    switch (which) {
    case 0: edit_layer_mask_invert(ed); break;
    case 1: edit_layer_mask_fill(ed, 128); break;
    case 2: edit_layer_mask_apply(ed); break;
    default: edit_layer_mask_add(ed, PX_MASK_FROM_SELECTION); break;
    }
}

static void mask_stroke(Editor *ed, int tool) {
    Session *s = editor_session(ed);
    if (!s->doc->layers[s->doc->active].mask) edit_layer_mask_add(ed, PX_MASK_REVEAL_ALL);
    s->paint_target = SESSION_TARGET_MASK;
    tool_stroke(ed, tool);
    s->paint_target = SESSION_TARGET_PIXELS;
}

static void quick_mask_stroke(Editor *ed, int tool) {
    Session *s = editor_session(ed);
    s->quick_mask = true;
    tool_stroke(ed, tool);
    s->quick_mask = false;
}

/* ---- casos ---- */

static void test_tools(void) {
    Editor ed;
    setup(&ed);
    char what[64];
    for (int tool = 0; tool < TOOL_COUNT; ++tool) {
        snprintf(what, sizeof what, "ferramenta %d (arrastar)", tool);
        checked(&ed, what, tool_stroke, tool);
        snprintf(what, sizeof what, "ferramenta %d (clique)", tool);
        checked(&ed, what, tool_click, tool);
    }
    /* de novo com seleção: as ferramentas recortam a escrita pela máscara */
    checked(&ed, "seleção retangular", select_rect, 0);
    for (int tool = 0; tool < TOOL_COUNT; ++tool) {
        snprintf(what, sizeof what, "ferramenta %d com seleção", tool);
        checked(&ed, what, tool_stroke, tool);
    }
    editor_free(&ed);
}

static void test_mask_and_quick_mask(void) {
    Editor ed;
    setup(&ed);
    static const ToolId painters[] = {TOOL_BRUSH, TOOL_PENCIL, TOOL_ERASER, TOOL_BUCKET, TOOL_GRADIENT, TOOL_SMUDGE};
    char what[64];
    for (size_t i = 0; i < PX_ARRAY_LEN(painters); ++i) {
        snprintf(what, sizeof what, "máscara de camada, ferramenta %d", (int)painters[i]);
        checked(&ed, what, mask_stroke, painters[i]);
        snprintf(what, sizeof what, "máscara rápida, ferramenta %d", (int)painters[i]);
        checked(&ed, what, quick_mask_stroke, painters[i]);
    }
    checked(&ed, "seleção retangular", select_rect, 0);
    for (int which = 0; which < 4; ++which) {
        snprintf(what, sizeof what, "máscara de camada, operação %d", which);
        checked(&ed, what, mask_op, which);
    }
    editor_free(&ed);
}

static void test_effects(void) {
    Editor ed;
    setup(&ed);
    char what[64];
    for (int kind = 0; kind < PX_FX_COUNT; ++kind) {
        snprintf(what, sizeof what, "efeito %d", kind);
        checked(&ed, what, apply_effect, kind);
    }
    checked(&ed, "seleção retangular", select_rect, 0);
    for (int kind = 0; kind < PX_FX_COUNT; ++kind) {
        snprintf(what, sizeof what, "efeito %d com seleção", kind);
        checked(&ed, what, apply_effect, kind);
    }
    CHECK(g_recorded >= PX_FX_COUNT); /* a maior parte dos efeitos se aplica à camada de pixels */
    editor_free(&ed);
}

/* Comandos do documento (os de arquivo, vista, tema e ajuda não mexem nos estados). */
static void test_commands(void) {
    static const CommandId commands[] = {
        CMD_SELECT_ALL,   CMD_COPY,          CMD_PASTE,           CMD_DESELECT,      CMD_FILL_FG,
        CMD_FILL_BG,      CMD_SELECT_ALL,    CMD_CLEAR,           CMD_SELECT_INVERT, CMD_CUT,
        CMD_DESELECT,     CMD_LAYER_NEW,     CMD_LAYER_DUPLICATE, CMD_LAYER_RAISE,   CMD_LAYER_LOWER,
        CMD_LAYER_FLIP_H, CMD_LAYER_FLIP_V,  CMD_LAYER_MERGE_DOWN, CMD_FLIP_H,       CMD_FLIP_V,
        CMD_ROTATE_CW,    CMD_ROTATE_180,    CMD_ROTATE_CCW,      CMD_LAYER_DELETE,  CMD_FLATTEN,
    };
    Editor ed;
    setup(&ed);
    char what[64];
    for (size_t i = 0; i < PX_ARRAY_LEN(commands); ++i) {
        snprintf(what, sizeof what, "comando %d", (int)commands[i]);
        checked(&ed, what, run_command, commands[i]);
    }
    checked(&ed, "seleção retangular", select_rect, 0);
    checked(&ed, "cortar pela seleção", run_command, CMD_CROP_SELECTION);
    checked(&ed, "ferramenta Corte", crop_apply, 0);
    checked(&ed, "tamanho da imagem", resize_image, 0);
    checked(&ed, "tamanho da tela", resize_canvas, 0);
    editor_free(&ed);
}

/* O próprio teste enxerga uma escrita sem cópia: alterar um raster compartilhado com
 * o estado atual muda a impressão digital desse estado. */
static void test_detects_shared_write(void) {
    Editor ed;
    Session *s = setup(&ed);
    Before b;
    remember(s, &b);
    s->doc->layers[0].pixels->data[0] ^= 0xff; /* sem px_raster_make_unique, de propósito */
    CHECK(!states_intact(s, &b, "escrita proposital (esperado)"));
    s->doc->layers[0].pixels->data[0] ^= 0xff;
    CHECK(states_intact(s, &b, "escrita desfeita"));
    editor_free(&ed);
}

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    g_recorded = 0;
    fn();
    printf("%s %s (%d operações gravaram estado)\n", g_failures == before ? "[ok]   " : "[FALHA]", name, g_recorded);
}

int main(void) {
    run_test("histórico: o próprio teste detecta escrita sem cópia", test_detects_shared_write);
    run_test("histórico: ferramentas não alteram estados guardados", test_tools);
    run_test("histórico: máscara de camada e máscara rápida", test_mask_and_quick_mask);
    run_test("histórico: efeitos não alteram estados guardados", test_effects);
    run_test("histórico: comandos, recorte e redimensionar", test_commands);
    printf("%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
