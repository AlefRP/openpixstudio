#include "editor/edit_arrange.h"

/* Documento livre para uma operação de documento inteiro; NULL com o motivo na barra de status. */
static Session *begin(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active) {
        editor_status(ed, "Conclua a operação atual antes de continuar.");
        return NULL;
    }
    return s;
}

/* O tamanho da tela mudou: a vista se reajusta e ferramentas em andamento são abandonadas. */
static void commit_resized(Editor *ed, Session *s, const char *label) {
    ed->crop.active = false;
    ed->last_paint_valid = false;
    editor_tool_reset(ed);
    s->fit_pending = true;
    session_commit(s, label);
}

bool edit_layer_align(Editor *ed, EdAlign how) {
    Session *s = begin(ed);
    if (!s || (unsigned)how >= ED_ALIGN_COUNT || !editor_require_movable(ed)) return false;
    PxDocument *d = s->doc;
    PxLayer *l = px_doc_active_layer(d);
    PxRect content;
    if (!px_raster_content_bounds(l->pixels, &content)) {
        editor_status(ed, "A camada \"%s\" está vazia: não há o que alinhar.", l->name);
        return false;
    }
    PxRect target = px_doc_rect(d);
    px_doc_selection_bounds(d, &target); /* com seleção, ela é a referência */

    /* posição atual dos pixels no documento e quanto falta para a posição pedida */
    int64_t left = (int64_t)l->x + content.x, top = (int64_t)l->y + content.y;
    int64_t dx = 0, dy = 0;
    switch (how) {
    case ED_ALIGN_LEFT: dx = target.x - left; break;
    case ED_ALIGN_HCENTER: dx = target.x + (target.w - content.w) / 2 - left; break;
    case ED_ALIGN_RIGHT: dx = (int64_t)target.x + target.w - content.w - left; break;
    case ED_ALIGN_TOP: dy = target.y - top; break;
    case ED_ALIGN_VCENTER: dy = target.y + (target.h - content.h) / 2 - top; break;
    default: dy = (int64_t)target.y + target.h - content.h - top; break;
    }
    int x = px_layer_offset_clamp(l->x + dx, l->pixels->width);
    int y = px_layer_offset_clamp(l->y + dy, l->pixels->height);
    if (x == l->x && y == l->y) {
        editor_status(ed, "A camada já está alinhada.");
        return false;
    }
    editor_flush_pending(ed);
    l->x = x;
    l->y = y;
    session_commit(s, "Alinhar camada");
    return true;
}

bool edit_trim(Editor *ed, PxTrimBasis basis, int sides) {
    Session *s = begin(ed);
    if (!s || (unsigned)basis >= PX_TRIM_COUNT || !(sides & ED_TRIM_ALL) || (sides & ~ED_TRIM_ALL)) return false;
    PxDocument *d = s->doc;
    PxRect keep;
    if (!px_doc_trim_rect(d, basis, &keep)) {
        editor_status(ed, "A imagem inteira é sobra: não há o que manter ao aparar.");
        return false;
    }
    /* lado não pedido fica onde a tela termina hoje */
    int x0 = (sides & ED_TRIM_LEFT) ? keep.x : 0, y0 = (sides & ED_TRIM_TOP) ? keep.y : 0;
    int x1 = (sides & ED_TRIM_RIGHT) ? keep.x + keep.w : d->width;
    int y1 = (sides & ED_TRIM_BOTTOM) ? keep.y + keep.h : d->height;
    if (x0 == 0 && y0 == 0 && x1 == d->width && y1 == d->height) {
        editor_status(ed, "Não há margem para aparar.");
        return false;
    }
    editor_flush_pending(ed);
    px_doc_crop(d, px_rect(x0, y0, x1 - x0, y1 - y0));
    commit_resized(ed, s, "Aparar");
    editor_status(ed, "Imagem aparada: %d × %d px", d->width, d->height);
    return true;
}

bool edit_reveal_all(Editor *ed) {
    Session *s = begin(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    PxRect all = px_doc_layers_bounds(d);
    if (all.x == 0 && all.y == 0 && all.w == d->width && all.h == d->height) {
        editor_status(ed, "Nenhuma camada tem pixels fora da tela.");
        return false;
    }
    if (all.w > PX_MAX_DIM || all.h > PX_MAX_DIM) {
        editor_status(ed, "Revelar tudo passaria do limite de %d pixels por lado.", PX_MAX_DIM);
        return false;
    }
    editor_flush_pending(ed);
    px_doc_crop(d, all);
    commit_resized(ed, s, "Revelar tudo");
    editor_status(ed, "Tela ampliada: %d × %d px", d->width, d->height);
    return true;
}
