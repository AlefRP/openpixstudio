/*
 * bench_engine.c — banco de medição do motor, sem Qt (plano de melhoria, P2-0).
 *
 * Mede os pontos quentes que a revisão de 09/12/2026 apontou por leitura, em
 * documentos sintéticos quadrados (2048, 4096 e 8192 px por padrão):
 *
 *   composite_full       composição inteira (px_composite)            base de comparação
 *   pixels_after_dab     qx_pixels depois de um carimbo pequeno       região suja (P2-6)
 *   frame_copy           cópia do quadro inteiro, como o canvas faz   P2-6
 *   state_json           qx_state (JSON completo)                     P2-4
 *   effect_preview_*     prévia de efeito a cada mudança de parâmetro P2-1
 *   effect_slice_*       a mesma mudança em fatias de 30 ms: até a 1ª imagem e até o fim
 *   transform_preview    um quadro da prévia de transformação         P2-2
 *   transform_preview_small  idem, objeto de 1/8 do lado; _full = composto inteiro (como antes)
 *   quick_select_move    um movimento da seleção rápida               P2-3
 *   quick_select_frame   movimento + imagem + contorno + estado       P2-3
 *   state_json_selection qx_state com seleção (limites da seleção)    P2-4
 *   brush_stroke         um traço de pincel de 100 px                 P2-5
 *
 * Cada medida é a mediana de N repetições, em milissegundos. A saída é JSON em
 * stdout (tools/bench.ps1 grava em artifacts/bench/). Não é teste: não roda no
 * ctest e não falha; o número só vale comparado com outro da mesma máquina.
 *
 *   openpixstudio_bench [lado ...] [--reps N]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bridge/bridge_internal.h"
#include "core/px_composite.h"
#include "editor/preview.h"
#include "editor/edit_transform.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static double now_ms(void) {
    static LARGE_INTEGER frequency;
    LARGE_INTEGER t;
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / (double)frequency.QuadPart;
}
#else
#include <time.h>
static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}
#endif

/* Definidas em src/bridge (compiladas junto deste executável). */
Bridge *qx_create(void);
void qx_destroy(Bridge *b);
const unsigned char *qx_pixels(Bridge *b);
const float *qx_outline(Bridge *b, int *count);

#define MAX_REPS 64

static int compare(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static double median(double *v, int n) {
    qsort(v, (size_t)n, sizeof *v, compare);
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

static bool first_entry = true;

static void report(int side, const char *name, double ms, const char *note) {
    printf("%s\n    {\"side\": %d, \"name\": \"%s\", \"median_ms\": %.3f, \"note\": \"%s\"}", first_entry ? "" : ",",
           side, name, ms, note);
    first_entry = false;
    fflush(stdout);
    fprintf(stderr, "  %5d  %-26s %10.3f ms  %s\n", side, name, ms, note);
}

/* Fundo em degradê com ruído e uma camada de pixels com um quadro semitransparente:
 * documento sem estrutura (sem grupos nem ajustes), o caso comum de uma foto. */
static PxDocument *synthetic(int side) {
    PxDocument *d = px_doc_new(side, side, px_rgba(255, 255, 255, 255));
    uint32_t seed = 12345u;
    for (int y = 0; y < side; ++y) {
        uint8_t *row = px_raster_at(d->layers[0].pixels, 0, y);
        for (int x = 0; x < side; ++x) {
            seed = seed * 1664525u + 1013904223u;
            row[x * 4 + 0] = (uint8_t)(x * 255 / side);
            row[x * 4 + 1] = (uint8_t)(y * 255 / side);
            row[x * 4 + 2] = (uint8_t)(seed >> 24);
            row[x * 4 + 3] = 255;
        }
    }
    int top = px_doc_add_layer(d, "Quadro");
    PxLayer *l = &d->layers[top];
    for (int y = side / 4; y < side * 3 / 4; ++y)
        for (int x = side / 4; x < side * 3 / 4; ++x) memcpy(px_raster_at(l->pixels, x, y), (uint8_t[]){200, 40, 90, 180}, 4);
    d->active = top;
    return d;
}

static Session *open_document(Bridge *b, int side) {
    editor_set_viewport(&b->ed, (float)side, (float)side);
    editor_add_session(&b->ed, synthetic(side), NULL, "Banco", "Novo");
    Session *s = editor_session(&b->ed);
    s->view.zoom = 1.0f;
    s->view.pan_x = s->view.pan_y = 0.0f;
    s->fit_pending = false;
    b->ed.prefs.snap = false;
    return s;
}

static void stroke(Editor *ed, float x0, float y0, float x1, float y1, int steps) {
    editor_pointer_press(ed, x0, y0, ED_BUTTON_PRIMARY, 0);
    for (int i = 1; i <= steps; ++i) {
        float t = (float)i / (float)steps;
        editor_pointer_move(ed, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 0, true);
    }
    editor_pointer_release(ed, x1, y1, ED_BUTTON_PRIMARY, 0);
}

static void bench_side(int side, int reps) {
    Bridge *b = qx_create();
    Editor *ed = &b->ed;
    Session *s = open_document(b, side);
    double t[MAX_REPS];
    char note[128];

    for (int i = 0; i < reps; ++i) {
        double t0 = now_ms();
        PxRaster *flat = px_composite(s->doc);
        t[i] = now_ms() - t0;
        px_raster_release(flat);
    }
    report(side, "composite_full", median(t, reps), "documento inteiro");

    qx_pixels(b); /* cache cheio: daqui em diante só a região suja */
    editor_set_tool(ed, TOOL_BRUSH);
    ed->ts.brush.size = 20.0f;
    for (int i = 0; i < reps; ++i) {
        stroke(ed, 100.0f + (float)i, 100.0f, 101.0f + (float)i, 100.0f, 1);
        double t0 = now_ms();
        qx_pixels(b);
        t[i] = now_ms() - t0;
    }
    report(side, "pixels_after_dab", median(t, reps), "carimbo de 20 px: recompõe só a região suja");

    {
        const size_t bytes = (size_t)side * (size_t)side * 4u;
        uint8_t *copy = px_malloc(bytes);
        const uint8_t *frame = qx_pixels(b);
        for (int i = 0; i < reps; ++i) {
            double t0 = now_ms();
            memcpy(copy, frame, bytes);
            t[i] = now_ms() - t0;
        }
        free(copy);
        snprintf(note, sizeof note, "%.0f MiB por quadro", (double)bytes / 1048576.0);
        report(side, "frame_copy", median(t, reps), note);
    }

    size_t json_bytes = 0;
    for (int i = 0; i < reps; ++i) {
        double t0 = now_ms();
        json_bytes = strlen(bridge_state_json(b));
        t[i] = now_ms() - t0;
    }
    snprintf(note, sizeof note, "%lu bytes, %d estados no histórico", (unsigned long)json_bytes, s->history.count);
    report(side, "state_json", median(t, reps), note);

    static const struct {
        PxEffectKind kind;
        const char *name;
    } effects[] = {{PX_FX_BRIGHTNESS_CONTRAST, "effect_preview_brightness"},
                   {PX_FX_GAUSSIAN_BLUR, "effect_preview_gaussian"}};
    for (size_t e = 0; e < PX_ARRAY_LEN(effects); ++e) {
        if (!preview_begin(ed, effects[e].kind)) continue;
        preview_update(ed);
        qx_pixels(b);
        double apply[MAX_REPS], recompose[MAX_REPS];
        for (int i = 0; i < reps; ++i) {
            ed->preview.fx.v[0] += (i % 2) ? -1.0f : 1.0f; /* o controle foi arrastado um passo */
            double t0 = now_ms();
            preview_update(ed);
            double t1 = now_ms();
            qx_pixels(b);
            t[i] = now_ms() - t0;
            apply[i] = t1 - t0;
            recompose[i] = t[i] - apply[i];
        }
        preview_cancel(ed);
        qx_pixels(b);
        snprintf(note, sizeof note, "por passo do controle: efeito %.1f ms + recomposição %.1f ms", median(apply, reps),
                 median(recompose, reps));
        report(side, effects[e].name, median(t, reps), note);

        /* fatias de 30 ms (o diálogo do efeito): a 1ª imagem sai depois de uma fatia; o
         * resto vem em chamadas seguintes, com a interface respondendo entre elas */
        if (!preview_begin(ed, effects[e].kind)) continue;
        preview_step(ed, 30);
        preview_update(ed);
        while (preview_step(ed, 30)) qx_pixels(b);
        qx_pixels(b);
        double total[MAX_REPS];
        int slices = 0;
        for (int i = 0; i < reps; ++i) {
            ed->preview.fx.v[0] += (i % 2) ? -1.0f : 1.0f;
            double t0 = now_ms();
            preview_update(ed);
            qx_pixels(b);
            t[i] = now_ms() - t0;
            slices = 1;
            while (preview_step(ed, 30)) {
                qx_pixels(b);
                ++slices;
            }
            qx_pixels(b);
            total[i] = now_ms() - t0;
        }
        preview_cancel(ed);
        qx_pixels(b);
        char name[64];
        snprintf(name, sizeof name, "effect_slice_%s", effects[e].name + strlen("effect_preview_"));
        snprintf(note, sizeof note, "1a imagem; prévia inteira em %.1f ms, %d fatias", median(total, reps), slices);
        report(side, name, median(t, reps), note);
    }

    {
        /* moldura reaproveitada, como a ponte faz durante o arraste: o 1º quadro compõe tudo */
        EditPreviewFrame f = {0};
        edit_layer_transform_preview_frame(ed, &(PxTransform){1.0, 1.0, 5.0}, 3, 2, &f);
        for (int i = 0; i < reps; ++i) {
            PxTransform transform = {1.0 + 0.01 * i, 1.0 + 0.01 * i, 6.0 + i};
            double t0 = now_ms();
            edit_layer_transform_preview_frame(ed, &transform, 3, 2, &f);
            t[i] = now_ms() - t0;
        }
        report(side, "transform_preview", median(t, reps), "um quadro: escala + rotação da camada ativa (do tamanho do documento)");

        /* o caso comum: um objeto colado (um oitavo do lado) sendo girado e arrastado */
        int small = px_doc_add_layer_with_pixels(
            s->doc, px_raster_new_filled(side / 8, side / 8, px_rgba(30, 160, 90, 255)), side / 3, side / 3, "Objeto");
        s->doc->active = small;
        session_invalidate_all(s);
        edit_layer_transform_preview_frame(ed, &(PxTransform){1.0, 1.0, 5.0}, 3, 2, &f);
        for (int i = 0; i < reps; ++i) {
            PxTransform transform = {1.0 + 0.01 * i, 1.0 + 0.01 * i, 6.0 + i};
            double t0 = now_ms();
            edit_layer_transform_preview_frame(ed, &transform, 3 + 4 * i, 2 + 3 * i, &f);
            t[i] = now_ms() - t0;
        }
        snprintf(note, sizeof note, "um quadro, objeto de %d px: refaz %d x %d px", side / 8, f.changed.w, f.changed.h);
        report(side, "transform_preview_small", median(t, reps), note);
        for (int i = 0; i < reps; ++i) {
            PxTransform transform = {1.0 + 0.01 * i, 1.0 + 0.01 * i, 6.0 + i};
            double t0 = now_ms();
            PxRaster *whole = edit_layer_transform_preview(ed, &transform, 3 + 4 * i, 2 + 3 * i);
            t[i] = now_ms() - t0;
            px_raster_release(whole);
        }
        report(side, "transform_preview_small_full", median(t, reps), "o mesmo quadro composto inteiro (como antes)");
        edit_preview_frame_release(&f);
        px_doc_delete_layer(s->doc, small);
        s->doc->active = 1;
        session_invalidate_all(s);
    }

    editor_set_tool(ed, TOOL_QUICK_SELECT);
    ed->ts.quick_select.size = 30.0f;
    {
        const float y = (float)side / 2.0f;
        float x = (float)side / 3.0f;
        double frame[MAX_REPS];
        int segments = 0;
        editor_pointer_press(ed, x, y, ED_BUTTON_PRIMARY, 0);
        qx_pixels(b);
        qx_outline(b, &segments);
        for (int i = 0; i < reps; ++i) {
            x += 6.0f;
            double t0 = now_ms();
            editor_pointer_move(ed, x, y, 0, true);
            t[i] = now_ms() - t0;
            /* o que a interface faz a cada movimento: imagem, contorno e estado */
            qx_pixels(b);
            qx_outline(b, &segments);
            bridge_state_json(b);
            frame[i] = now_ms() - t0;
        }
        editor_pointer_release(ed, x, y, ED_BUTTON_PRIMARY, 0);
        report(side, "quick_select_move", median(t, reps), "um movimento do ponteiro, pincel de 30 px");
        report(side, "quick_select_frame", median(frame, reps), "movimento + imagem + contorno + estado");
    }

    for (int i = 0; i < reps; ++i) {
        double t0 = now_ms();
        json_bytes = strlen(bridge_state_json(b));
        t[i] = now_ms() - t0;
    }
    report(side, "state_json_selection", median(t, reps), "qx_state com seleção feita");

    editor_set_tool(ed, TOOL_BRUSH);
    ed->ts.brush.size = 100.0f;
    ed->ts.brush.hardness = 0.8f;
    for (int i = 0; i < reps; ++i) {
        const float y = 50.0f + (float)(i * 7 % (side - 100));
        double t0 = now_ms();
        stroke(ed, 60.0f, y, 60.0f + (float)side / 2.0f, y, 64);
        t[i] = now_ms() - t0;
    }
    snprintf(note, sizeof note, "traço de %d px com pincel de 100 px (64 movimentos)", side / 2);
    report(side, "brush_stroke", median(t, reps), note);

    qx_destroy(b);
}

int main(int argc, char **argv) {
    int sides[8], count = 0, reps = 7;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--reps") == 0 && i + 1 < argc) {
            reps = atoi(argv[++i]);
        } else if (count < 8) {
            int side = atoi(argv[i]);
            if (side >= 256 && side <= PX_MAX_DIM) sides[count++] = side;
        }
    }
    if (reps < 1 || reps > MAX_REPS) reps = 7;
    if (!count) {
        sides[0] = 2048, sides[1] = 4096, sides[2] = 8192;
        count = 3;
    }
    printf("{\"reps\": %d, \"results\": [", reps);
    for (int i = 0; i < count; ++i) bench_side(sides[i], reps);
    printf("\n]}\n");
    return 0;
}
