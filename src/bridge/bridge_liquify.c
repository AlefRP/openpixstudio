/*
 * bridge_liquify.c — Liquefazer pela ABI (especificacao/25). A janela abre a
 * sessão, manda os traços e lê só a parte da prévia que mudou; o editor grava
 * um estado na confirmação. Pincel = tamanho, pressão, densidade.
 */
#include "bridge_internal.h"
#include "editor/edit_liquify.h"

#include <string.h>

static void put_rect(int *out, PxRect r) {
    if (!out) return;
    out[0] = r.x;
    out[1] = r.y;
    out[2] = r.w;
    out[3] = r.h;
}

/* Abre o Liquefazer na camada ativa; out = espaço da prévia no documento. */
QX_API(int, qx_liquify_begin, (Bridge *b, int *out)) {
    if (b->ed.dragging || !edit_liquify_begin(&b->ed)) return 0;
    put_rect(out, edit_liquify_area(&b->ed));
    return 1;
}

/* Um segmento do arrasto em coordenadas da prévia; out = área da prévia que mudou. */
QX_API(int, qx_liquify_stroke,
       (Bridge *b, int tool, const float *brush, float x0, float y0, float x1, float y1, int *out)) {
    if (!brush || tool < 0 || tool >= PX_LIQUIFY_TOOL_COUNT) return 0;
    const PxLiquifyBrush pb = {brush[0], brush[1], brush[2]};
    PxRect dirty;
    if (!edit_liquify_stroke(&b->ed, (PxLiquifyTool)tool, &pb, x0, y0, x1, y1, &dirty)) return 0;
    put_rect(out, dirty);
    return 1;
}

QX_API(int, qx_liquify_reset, (Bridge *b)) { return edit_liquify_reset(&b->ed); }

/* Copia o retângulo (x, y, w, h) da prévia, RGBA linha a linha, em out (size ≥ w·h·4). */
QX_API(int, qx_liquify_read, (Bridge *b, int x, int y, int w, int h, unsigned char *out, size_t size)) {
    const PxRaster *p = edit_liquify_preview(&b->ed);
    if (!p || !out || w <= 0 || h <= 0 || x < 0 || y < 0 || x > p->width - w || y > p->height - h ||
        size / 4 / (size_t)w < (size_t)h)
        return 0;
    for (int row = 0; row < h; ++row) memcpy(out + (size_t)row * w * 4, px_raster_at(p, x, y + row), (size_t)w * 4);
    return 1;
}

QX_API(int, qx_liquify_end, (Bridge *b, int commit)) { return edit_liquify_end(&b->ed, commit != 0); }
