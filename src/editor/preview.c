#include "editor/preview.h"
#include "core/px_gpu.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

/*
 * Prévia em blocos. Um efeito de alcance finito (px_effect_reach >= 0) só muda a
 * camada dentro da seleção, e cada pixel só lê a vizinhança até o alcance: a
 * prévia recalcula a região bloco a bloco, cada bloco lido com essa folga, o que
 * dá o mesmo miolo que o efeito na camada inteira (tests/test_fx_leva4.c). Com
 * limite de tempo (budget_ms), cada chamada faz só os blocos que cabem, os mais
 * perto da vista primeiro, e a interface pede o resto em seguida (preview_step).
 * Os blocos ainda pendentes mostram o resultado anterior até serem refeitos;
 * confirmar termina todos antes de gravar o estado.
 */
#define PREVIEW_TILE 512

/* Sessão da prévia, se ainda for a ativa (a prévia nunca sobrevive a uma troca de aba). */
static Session *preview_session(Editor *ed) {
    Session *s = editor_session(ed);
    return (s && ed->preview.active && s->id == ed->preview.session_id) ? s : NULL;
}

static void release_tiles(EffectPreview *p) {
    free(p->todo);
    p->todo = NULL;
    p->pending = 0;
}

static void restore_original(Editor *ed, Session *s) {
    EffectPreview *p = &ed->preview;
    if (p->document_before) {
        px_doc_free(s->doc); s->doc=px_doc_snapshot(p->document_before);
        p->has_applied=false; session_invalidate_all(s); return;
    }
    if (!p->has_applied) return;
    PxLayer *l = &s->doc->layers[p->layer];
    px_raster_release(l->pixels);
    l->pixels = px_raster_retain(p->original);
    p->has_applied = false;
    p->pending = 0;
    session_invalidate_all(s);
}

static int64_t now_ms(void) {
    struct timespec t;
    if (!timespec_get(&t, TIME_UTC)) return 0;
    return (int64_t)t.tv_sec * 1000 + (int64_t)(t.tv_nsec / 1000000);
}

/* Prepara os blocos do efeito atual; false = calcular a camada inteira de uma vez
 * (efeito não local, Média com seleção ou camada que não aceita pixels). */
static bool tiles_setup(EffectPreview *p, const PxDocument *d) {
    const PxLayer *l = &d->layers[p->layer];
    const PxEffectInfo *info = px_effect_info(p->fx.kind);
    int reach = px_effect_reach(&p->fx);
    if (reach < 0 || !info || (info->run_weighted && d->selection) || !px_layer_accepts_pixels(l)) return false;
    if (l->pixels->width != p->original->width || l->pixels->height != p->original->height) return false;
    /* Documento grande com acelerador de GPU: a região inteira de uma vez tem mais
     * paralelismo e menos cópias do que blocos de 512 px. Sem GPU, segue em blocos. */
    if (px_gpu_prefers_whole(&p->fx, p->region.w, p->region.h)) return false;
    /* pontual e sem fatias: um bloco só (o resultado é exato de qualquer jeito); com
     * vizinhança, sempre os mesmos blocos, de uma vez ou em fatias: o resultado não depende
     * da vista nem do tempo */
    int tile = reach == 0 && p->budget_ms == 0 ? px_maxi(1, px_maxi(p->region.w, p->region.h))
                                               : px_maxi(PREVIEW_TILE, 4 * reach);
    int tiles_x = p->region.w > 0 ? (p->region.w + tile - 1) / tile : 0;
    int tiles_y = p->region.h > 0 ? (p->region.h + tile - 1) / tile : 0;
    size_t count = (size_t)tiles_x * (size_t)tiles_y;
    if (!p->todo || p->tile != tile || p->tiles_x != tiles_x || p->tiles_y != tiles_y) {
        free(p->todo);
        p->todo = count ? px_malloc(count) : NULL;
    }
    if (count) memset(p->todo, 1, count);
    p->tile = tile;
    p->reach = reach;
    p->tiles_x = tiles_x;
    p->tiles_y = tiles_y;
    p->pending = (int)count;
    return true;
}

/* Miolo do bloco (o que ele grava) e área lida (miolo + alcance), em coordenadas da camada. */
static void tile_rects(const EffectPreview *p, int index, PxRect *core, PxRect *area) {
    int tx = index % p->tiles_x, ty = index / p->tiles_x;
    *core = px_rect_intersect(px_rect(p->region.x + tx * p->tile, p->region.y + ty * p->tile, p->tile, p->tile),
                              p->region);
    *area = px_rect_intersect(
        px_rect(core->x - p->reach, core->y - p->reach, core->w + 2 * p->reach, core->h + 2 * p->reach),
        px_rect(0, 0, p->original->width, p->original->height));
}

/* O bloco é a camada inteira: o resultado vira a camada, sem recorte nem cópia de volta. */
static bool tile_replaces(const EffectPreview *p, PxRect core) {
    return core.x == 0 && core.y == 0 && core.w == p->original->width && core.h == p->original->height;
}

/*
 * Recalcula um bloco: lê o original com a folga do alcance e grava só o miolo, ponderado
 * pela seleção como em px_effect_apply. Fora do caso "camada inteira", a camada já tem de
 * ser dona única dos pixels: vários blocos rodam ao mesmo tempo (blocos diferentes gravam
 * linhas diferentes) e aqui nenhuma contagem de referências compartilhada muda.
 */
static void compute_tile(EffectPreview *p, PxDocument *d, int index) {
    PxLayer *l = &d->layers[p->layer];
    PxRect core, area;
    tile_rects(p, index, &core, &area);
    const bool whole = area.x == 0 && area.y == 0 && area.w == p->original->width && area.h == p->original->height;
    const bool replace = tile_replaces(p, core);
    PxRaster *crop = whole ? NULL : px_raster_crop(p->original, area);
    PxRaster *out = px_raster_new(area.w, area.h);
    px_effect_run(&p->fx, crop ? crop : p->original, out);
    PxRaster *dst = replace ? out : l->pixels;
    const bool selection = d->selection != NULL;
    if (selection || !replace) {
#pragma omp parallel for schedule(static)
        for (int y = core.y; y < core.y + core.h; ++y) {
            uint8_t *o = px_raster_at(dst, core.x, y);
            const uint8_t *e = px_raster_at(out, core.x - area.x, y - area.y);
            if (!selection) {
                memcpy(o, e, (size_t)core.w * 4u);
                continue;
            }
            const uint8_t *orig = px_raster_at(p->original, core.x, y);
            for (int x = 0; x < core.w; ++x, o += 4, e += 4, orig += 4) {
                float w = px_doc_selection_weight(d, core.x + x + l->x, y + l->y);
                if (w <= 0.0f) memcpy(o, orig, 4);
                else if (w >= 1.0f) {
                    if (o != e) memcpy(o, e, 4);
                } else
                    for (int c = 0; c < 4; ++c)
                        o[c] = (uint8_t)((float)orig[c] + ((float)e[c] - (float)orig[c]) * w + 0.5f);
            }
        }
    }
    if (replace) {
        px_raster_release(l->pixels);
        l->pixels = out;
    } else {
        px_raster_release(out);
    }
    px_raster_release(crop);
}

/* Contabiliza o bloco feito e suja a área dele (thread da interface). */
static void finish_tile(EffectPreview *p, Session *s, int index) {
    const PxLayer *l = &s->doc->layers[p->layer];
    PxRect core, area;
    tile_rects(p, index, &core, &area);
    p->todo[index] = 0;
    p->pending--;
    session_invalidate(s, px_rect(core.x + l->x, core.y + l->y, core.w, core.h));
}

static void run_tile(EffectPreview *p, Session *s, int index) {
    PxRect core, area;
    tile_rects(p, index, &core, &area);
    /* só copia na primeira vez: depois a camada é dona única */
    if (!tile_replaces(p, core)) px_raster_make_unique(&s->doc->layers[p->layer].pixels);
    compute_tile(p, s->doc, index);
    finish_tile(p, s, index);
}

/* Tudo de uma vez (sem fatias): os blocos rodam em paralelo entre si, cada um numa thread
 * (o OpenMP de dentro do efeito fica serial, sem aninhar). O resultado é o mesmo de um por
 * um: cada bloco lê só o original e grava só o próprio miolo. */
static void run_all_parallel(EffectPreview *p, Session *s) {
    const int count = p->tiles_x * p->tiles_y;
    int *list = px_malloc(sizeof *list * (size_t)count);
    int n = 0;
    for (int i = 0; i < count; ++i)
        if (p->todo[i]) list[n++] = i;
    px_raster_make_unique(&s->doc->layers[p->layer].pixels); /* vários blocos: nenhum é a camada inteira */
    PxDocument *d = s->doc;
#pragma omp parallel for schedule(dynamic, 1)
    for (int k = 0; k < n; ++k) compute_tile(p, d, list[k]);
    for (int k = 0; k < n; ++k) finish_tile(p, s, list[k]);
    free(list);
}

/*
 * Próximo bloco: os que a vista mostra primeiro; dentro de cada grupo, por faixas de
 * linhas a partir da linha do centro da vista, cada faixa da esquerda para a direita.
 * Blocos seguidos ficam vizinhos, e a área suja de uma fatia (um retângulo só, a união)
 * continua pequena: em anel em volta do centro ela viraria quase o documento inteiro.
 */
static int next_tile(const EffectPreview *p, const Editor *ed, const Session *s) {
    const PxLayer *l = &s->doc->layers[p->layer];
    const View *v = &s->view;
    float zoom = v->zoom > 0.0f ? v->zoom : 1.0f;
    float vx0 = -v->pan_x / zoom - (float)l->x, vy0 = -v->pan_y / zoom - (float)l->y;
    float vx1 = vx0 + ed->viewport_w / zoom, vy1 = vy0 + ed->viewport_h / zoom;
    float row = ((vy0 + vy1) * 0.5f - (float)p->region.y) / (float)p->tile;
    int center = px_clampi(row < 0.0f ? 0 : (int)row, 0, px_maxi(0, p->tiles_y - 1));
    int best = -1;
    int64_t best_key = 0;
    for (int i = 0; i < p->tiles_x * p->tiles_y; ++i) {
        if (!p->todo[i]) continue;
        int tx = i % p->tiles_x, ty = i / p->tiles_x;
        float x0 = (float)(p->region.x + tx * p->tile), y0 = (float)(p->region.y + ty * p->tile);
        float x1 = x0 + (float)p->tile, y1 = y0 + (float)p->tile;
        bool seen = x1 > vx0 && x0 < vx1 && y1 > vy0 && y0 < vy1;
        int64_t key = (((int64_t)(seen ? 0 : 1) * p->tiles_y + abs(ty - center)) * p->tiles_y + ty) * p->tiles_x + tx;
        if (best < 0 || key < best_key) {
            best = i;
            best_key = key;
        }
    }
    return best;
}

/* Calcula blocos pendentes até o limite (0 = todos); ao menos um por chamada. */
static void run_pending(Editor *ed, Session *s, int budget_ms) {
    EffectPreview *p = &ed->preview;
    if (budget_ms <= 0 && p->pending > 1) {
        run_all_parallel(p, s);
        return;
    }
    int64_t start = budget_ms > 0 ? now_ms() : 0;
    while (p->pending > 0) {
        int index = next_tile(p, ed, s);
        if (index < 0) {
            p->pending = 0;
            break;
        }
        run_tile(p, s, index);
        if (budget_ms > 0 && now_ms() - start >= budget_ms) break;
    }
}

static void apply(Editor *ed, Session *s) {
    EffectPreview *p = &ed->preview;
    if (p->document_before) {
        PxLayer *l=&s->doc->layers[p->layer];
        *l->adjustment=p->fx;p->applied=p->fx;p->has_applied=true;
        session_invalidate_all(s);return;
    }
    if (tiles_setup(p, s->doc)) {
        p->applied = p->fx;
        p->has_applied = true;
        run_pending(ed, s, p->budget_ms);
        return;
    }
    p->pending = 0;
    if (px_effect_apply(s->doc, p->layer, p->original, &p->fx)) {
        p->applied = p->fx;
        p->has_applied = true;
        session_invalidate_all(s);
    }
}

bool preview_begin(Editor *ed, PxEffectKind kind) {
    preview_cancel(ed);
    Session *s = editor_session(ed);
    if (!s || !editor_require_unlocked(ed)) return false;
    EffectPreview *p = &ed->preview;
    memset(p, 0, sizeof *p);
    p->active = true;
    p->enabled = true;
    p->fx = ed->last_fx[kind];
    p->fx.kind = kind;
    p->fx.fg = ed->ts.fg; /* efeitos como Mapa de degradê e Nuvens usam as cores atuais */
    p->fx.bg = ed->ts.bg;
    p->session_id = s->id;
    p->layer = s->doc->active;
    p->original = px_raster_retain(s->doc->layers[p->layer].pixels);
    /* o efeito só muda a camada dentro da seleção: a região dos blocos não sai daí */
    const PxLayer *l = &s->doc->layers[p->layer];
    p->region = px_rect(0, 0, p->original->width, p->original->height);
    PxRect bounds;
    if (s->doc->selection)
        p->region = px_doc_selection_bounds(s->doc, &bounds)
                        ? px_rect_intersect(px_rect(bounds.x - l->x, bounds.y - l->y, bounds.w, bounds.h), p->region)
                        : px_rect(0, 0, 0, 0);
    return true;
}

void preview_update(Editor *ed) {
    Session *s = preview_session(ed);
    if (!s) return;
    EffectPreview *p = &ed->preview;
    if (!p->enabled && !p->document_before) restore_original(ed, s);
    else if (!p->has_applied || !px_effect_equal(&p->applied, &p->fx)) apply(ed, s);
    else if (p->pending > 0) run_pending(ed, s, p->budget_ms);
}

bool preview_step(Editor *ed, int budget_ms) {
    EffectPreview *p = &ed->preview;
    if (!p->active) return false;
    p->budget_ms = px_clampi(budget_ms, 0, 10000);
    Session *s = preview_session(ed);
    if (!s || p->pending <= 0 || !p->has_applied) return false;
    run_pending(ed, s, p->budget_ms);
    return p->pending > 0;
}

void preview_commit(Editor *ed) {
    Session *s = preview_session(ed);
    if (!s) return;
    EffectPreview *p = &ed->preview;
    p->budget_ms = 0; /* confirmar termina todos os blocos */
    if (!p->has_applied || !px_effect_equal(&p->applied, &p->fx)) apply(ed, s);
    else if (p->pending > 0) run_pending(ed, s, 0);
    release_tiles(p);
    if(p->document_before) {
        bool changed=!p->adjustment_edit || !px_effect_equal(&p->fx,p->document_before->layers[p->layer].adjustment);
        px_doc_free(p->document_before);p->document_before=NULL;p->active=false;
        if(changed)session_commit(s,p->adjustment_edit ? "Editar camada de ajuste" : "Nova camada de ajuste");
        return;
    }
    ed->last_fx[p->fx.kind] = p->fx;
    px_raster_release(p->original);
    p->original = NULL;
    p->active = false;
    session_commit(s, px_effect_name(p->fx.kind));
}

void preview_cancel(Editor *ed) {
    EffectPreview *p = &ed->preview;
    if (!p->active) return;
    Session *s = preview_session(ed);
    if (s) restore_original(ed, s);
    release_tiles(p);
    px_raster_release(p->original);
    px_doc_free(p->document_before);
    memset(p, 0, sizeof *p);
}

/* Criar/editar ajustes conserva pixels, selecao e o documento ate confirmar. */
bool preview_adjustment_begin(Editor *ed,PxEffectKind kind,bool editing) {
    Session *s=editor_session(ed);
    if(!s || ed->modal || ed->dragging || ed->preview.active)return false;
    PxDocument *d=s->doc;int active=d->active;
    if(px_doc_layer_locked(d,active))return false;
    if(editing) {
        if(d->layers[active].kind!=PX_LAYER_ADJUSTMENT)return false;
        kind=d->layers[active].adjustment->kind;
    }
    if(kind<0 || kind>=PX_FX_FIRST_FILTER)return false;
    editor_flush_pending(ed);
    EffectPreview *p=&ed->preview;memset(p,0,sizeof *p);
    p->document_before=px_doc_snapshot(d);p->adjustment_edit=editing;
    p->session_id=s->id;p->active=true;p->enabled=true;
    if(editing)p->fx=*d->layers[active].adjustment;
    else {
        px_effect_init(&p->fx,kind);p->fx.fg=ed->ts.fg;p->fx.bg=ed->ts.bg;
        active=px_doc_add_adjustment(d,&p->fx);
    }
    p->layer=active;apply(ed,s);editor_host_dialog(ed,ED_DIALOG_EFFECT);return true;
}
