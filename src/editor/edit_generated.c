#include "editor/edit_generated.h"

#include <string.h>

static bool fail(Editor *ed, const char *message) {
    editor_message(ed, "%s", message);
    return false;
}

bool edit_generated_layer_put(Editor *ed, int layer_index, const uint8_t *rgba, int width, int height, int x, int y,
                              const char *name, const char *source_json) {
    Session *s = editor_session(ed);
    if (!s) return fail(ed, "Abra um documento antes de inserir texto.");
    if (ed->dragging || ed->preview.active) return fail(ed, "Conclua a operação atual antes de inserir texto.");
    if (!rgba || width < 1 || height < 1 || width > PX_MAX_DIM || height > PX_MAX_DIM)
        return fail(ed, "A camada deve ter dimensões válidas de até 20000 pixels por lado.");
    if (x < -EDITOR_LAYER_OFFSET_LIMIT || y < -EDITOR_LAYER_OFFSET_LIMIT ||
        (int64_t)x + width > EDITOR_LAYER_OFFSET_LIMIT || (int64_t)y + height > EDITOR_LAYER_OFFSET_LIMIT)
        return fail(ed, "A posição da camada está além do limite permitido.");
    if (!source_json || !source_json[0] || strlen(source_json) > EDIT_GENERATED_SOURCE_MAX)
        return fail(ed, "Os dados da camada de texto estão ausentes ou são grandes demais.");

    PxDocument *d = s->doc;
    const bool replacing = layer_index >= 0;
    if (replacing) {
        if (layer_index >= d->layer_count) return fail(ed, "A camada de texto não existe mais.");
        const PxLayer *target = &d->layers[layer_index];
        if (!target->source) return fail(ed, "Esta camada não é uma camada de texto.");
        if (px_doc_layer_locked(d,layer_index)) return fail(ed, "Desbloqueie a camada antes de editar o texto.");
    }

    if(!replacing && px_doc_layer_locked(d,d->active))return fail(ed,"Desbloqueie o grupo antes de inserir texto.");

    /* tudo conferido: a partir daqui o documento muda */
    editor_flush_pending(ed);
    PxRaster *pixels = px_raster_from_rgba(width, height, rgba);
    if (replacing) {
        PxLayer *l = &d->layers[layer_index];
        /* a máscara, se houver, é recortada para acompanhar o novo retângulo da camada */
        PxMask *mask = NULL;
        if (l->mask) mask = px_mask_crop_fill(l->mask, px_rect(x - l->x, y - l->y, width, height), l->mask_default);
        px_layer_set_content(l, pixels, mask, x, y);
        px_layer_set_source(l, source_json);
        if (name && name[0]) px_strlcpy(l->name, name, sizeof l->name);
        d->active = layer_index;
    } else {
        int index = px_doc_add_layer_with_pixels(d, pixels, x, y, name && name[0] ? name : "Texto");
        px_layer_set_source(&d->layers[index], source_json);
    }
    ed->crop.active = false;
    ed->last_paint_valid = false;
    session_commit(s, replacing ? "Editar texto" : "Inserir texto");
    return true;
}
