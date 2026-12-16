/*
 * bridge_style.c — estilos de camada pela ABI (especificacao/23). O estilo passa
 * como QX_STYLE_VALUES floats (px_style_to_values); a ponte confere os números
 * (px_style_from_values) e o editor valida a camada e grava o histórico.
 */
#include "bridge_internal.h"
#include "editor/edit_style.h"

static bool busy(const Bridge *b) { return b->ed.dragging; }

/* Quantos floats tem um estilo (a interface confere antes de alocar). */
QX_API(int, qx_style_value_count, (Bridge *b)) { return b ? PX_STYLE_VALUES : 0; }

/*
 * Estilo da camada em `out`: 1 se ela tem estilo, 0 se não (out recebe os padrões),
 * -1 se não existe. index -1 devolve só os padrões (0), com ou sem documento.
 */
QX_API(int, qx_layer_style_get, (Bridge *b, int index, float *out)) {
    if (!b || !out) return -1;
    PxLayerStyle style;
    px_style_init(&style);
    if (index == -1) {
        px_style_to_values(&style, out);
        return 0;
    }
    const Session *s = editor_session(&b->ed);
    if (!s || index < 0 || index >= s->doc->layer_count) return -1;
    const PxLayer *l = &s->doc->layers[index];
    const bool styled = px_style_active(l->style);
    if (styled) style = *l->style;
    px_style_to_values(&style, out);
    return styled ? 1 : 0;
}

/* values NULL limpa o estilo. */
QX_API(int, qx_layer_style_set, (Bridge *b, int index, const float *values)) {
    if (busy(b)) return 0;
    if (!values) return edit_layer_style_set(&b->ed, index, NULL);
    PxLayerStyle style;
    return px_style_from_values(&style, values, PX_STYLE_VALUES) && edit_layer_style_set(&b->ed, index, &style);
}

QX_API(int, qx_layer_style_preview, (Bridge *b, int index, const float *values)) {
    PxLayerStyle style;
    if (busy(b) || !values || !px_style_from_values(&style, values, PX_STYLE_VALUES)) return 0;
    return edit_layer_style_preview(&b->ed, index, &style);
}

QX_API(int, qx_layer_style_end, (Bridge *b, int commit)) { return edit_layer_style_end(&b->ed, commit != 0); }

QX_API(int, qx_layer_style_bake, (Bridge *b, int index)) { return !busy(b) && edit_layer_style_bake(&b->ed, index); }
