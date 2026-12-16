#include "editor/edit_fill.h"

#include <math.h>

/* Documento pronto para receber pixels na camada ativa; NULL com o motivo na barra de status. */
static Session *begin(Editor *ed, const PxFillOptions *options) {
    Session *s = editor_session(ed);
    if (!s || !options) return NULL;
    if (ed->dragging || ed->preview.active) {
        editor_status(ed, "Conclua a operação atual antes de preencher.");
        return NULL;
    }
    if (!isfinite(options->opacity) || (unsigned)options->mode >= PX_BLEND_COUNT) {
        editor_status(ed, "Opacidade ou modo de mesclagem inválido.");
        return NULL;
    }
    if (options->opacity <= 0.0f || options->color.a == 0) { /* nada mudaria: não cria estado no histórico */
        editor_status(ed, "Com opacidade zero não há o que preencher.");
        return NULL;
    }
    if (!editor_require_unlocked(ed)) return NULL; /* avisa: bloqueada, de texto, grupo ou ajuste */
    return s;
}

bool edit_fill_options(Editor *ed, const PxFillOptions *options) {
    Session *s = begin(ed, options);
    if (!s) return false;
    PxFillOptions o = *options;
    o.ignore_selection = false;
    editor_flush_pending(ed); /* alteração contínua anterior é outro estado do histórico */
    PxRect dirty;
    if (!px_fill_blend(s->doc, NULL, &o, &dirty)) return false;
    session_commit_area(s, "Preencher", dirty);
    return true;
}

bool edit_stroke_selection(Editor *ed, const PxFillOptions *options, float width, PxStrokePosition position) {
    Session *s = begin(ed, options);
    if (!s) return false;
    if (!s->doc->selection) {
        editor_status(ed, "Faça uma seleção para contornar.");
        return false;
    }
    if (!isfinite(width) || width < 1.0f || width > EDIT_STROKE_MAX_WIDTH ||
        (unsigned)position > PX_STROKE_OUTSIDE) {
        editor_status(ed, "Use uma largura entre 1 e %.0f pixels.", (double)EDIT_STROKE_MAX_WIDTH);
        return false;
    }
    PxMask *band = px_mask_stroke(s->doc->selection, width, position);
    if (px_mask_is_empty(band)) {
        px_mask_release(band);
        editor_status(ed, "O contorno ficou vazio com essa largura e posição.");
        return false;
    }
    PxFillOptions o = *options;
    o.ignore_selection = true; /* o traço centrado ou por fora cai fora da seleção */
    editor_flush_pending(ed);
    PxRect dirty;
    bool ok = px_fill_blend(s->doc, band, &o, &dirty);
    px_mask_release(band);
    if (ok) session_commit_area(s, "Contornar", dirty);
    return ok;
}
