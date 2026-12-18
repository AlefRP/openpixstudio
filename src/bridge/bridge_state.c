/*
 * JSON presentation of editor state; pixel algorithms remain in the core.
 *
 * A saída é sempre JSON válido em UTF-8: nomes vêm de arquivos e caminhos que o
 * motor não controla, e um único byte inválido faria a interface inteira parar
 * de atualizar. Texto inválido vira U+FFFD; número não finito vira 0.
 */
#include "bridge_internal.h"
#include "core/px_smart.h"
#include "core/px_style.h"
#include "editor/commands.h"
#include "editor/edit_document.h"
#include "editor/edit_multi.h"
#include "editor/edit_selection.h"
#include "editor/editor_settings.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Escrita no buffer da ponte
 * ------------------------------------------------------------------------- */

static void append(Bridge *b, const char *data, size_t size) {
    size_t required = b->used + size + 1;
    if (required > b->capacity) {
        size_t cap = b->capacity ? b->capacity : 8192;
        while (cap < required) cap *= 2;
        b->json = px_realloc(b->json, cap);
        b->capacity = cap;
    }
    memcpy(b->json + b->used, data, size);
    b->used += size;
    b->json[b->used] = '\0';
}

static void text(Bridge *b, const char *literal) { append(b, literal, strlen(literal)); }

/* Só para inteiros e texto fixo: números reais passam por number(). */
static void emit(Bridge *b, const char *fmt, ...) {
    char small[256];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(small, sizeof small, fmt, args);
    va_end(args);
    if (n > 0) append(b, small, (size_t)n < sizeof small ? (size_t)n : sizeof small - 1);
}

/* `prefix` seguido do número. JSON não tem NaN nem infinito, e o separador é sempre ponto. */
static void number(Bridge *b, const char *prefix, double value) {
    char buffer[40];
    int n = snprintf(buffer, sizeof buffer, "%g", isfinite(value) ? value : 0.0);
    for (int i = 0; i < n; ++i)
        if (buffer[i] == ',') buffer[i] = '.'; /* localidade com vírgula decimal */
    text(b, prefix);
    if (n > 0) append(b, buffer, (size_t)n);
}

/* Tamanho da sequência UTF-8 bem formada em p (1 a 4), ou 0 se o byte não inicia uma. */
static size_t utf8_sequence(const unsigned char *p) {
    if (p[0] < 0x80) return 1;
    size_t length;
    uint32_t code, minimum;
    if ((p[0] & 0xE0) == 0xC0) {
        length = 2, code = p[0] & 0x1Fu, minimum = 0x80;
    } else if ((p[0] & 0xF0) == 0xE0) {
        length = 3, code = p[0] & 0x0Fu, minimum = 0x800;
    } else if ((p[0] & 0xF8) == 0xF0) {
        length = 4, code = p[0] & 0x07u, minimum = 0x10000;
    } else {
        return 0;
    }
    for (size_t i = 1; i < length; ++i) { /* o '\0' final não é continuação: a leitura para nele */
        if ((p[i] & 0xC0) != 0x80) return 0;
        code = code << 6 | (p[i] & 0x3Fu);
    }
    if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) return 0;
    return length;
}

static void quoted(Bridge *b, const char *value) {
    text(b, "\"");
    const unsigned char *p = (const unsigned char *)value;
    while (*p) {
        size_t length = utf8_sequence(p);
        if (length == 0) {
            text(b, "\xEF\xBF\xBD"); /* U+FFFD no lugar do byte inválido */
            p++;
        } else if (*p == '"' || *p == '\\') {
            emit(b, "\\%c", *p++);
        } else if (*p < 32) {
            emit(b, "\\u%04x", *p++);
        } else {
            append(b, (const char *)p, length);
            p += length;
        }
    }
    text(b, "\"");
}

static void separator(Bridge *b, int index) {
    if (index) text(b, ",");
}

/* ---------------------------------------------------------------------------
 * Catálogo de efeitos
 * ------------------------------------------------------------------------- */

static void emit_param(Bridge *b, const PxParam *p, const char *when) {
    text(b, "{\"id\":");
    quoted(b, p->id);
    text(b, ",\"label\":");
    quoted(b, p->label);
    text(b, ",\"type\":");
    quoted(b, px_param_type_name(p->type));
    number(b, ",\"min\":", p->min);
    number(b, ",\"max\":", p->max);
    number(b, ",\"default\":", p->def);
    number(b, ",\"step\":", p->step);
    text(b, ",\"unit\":");
    quoted(b, p->unit ? p->unit : "");
    text(b, ",\"choices\":");
    quoted(b, p->choices ? p->choices : "");
    text(b, ",\"when\":"); /* "id=valor": só aparece quando a lista `id` vale `valor` */
    quoted(b, when ? when : "");
    text(b, "}");
}

static const char *setting_kind(EdSettingKind kind) {
    switch (kind) {
    case ED_SETTING_FLOAT: return "float";
    case ED_SETTING_INT: return "int";
    case ED_SETTING_BOOL: return "bool";
    }
    return "bool";
}

const char *bridge_catalog_json(Bridge *b) {
    b->used = 0;
    text(b, "{\"effects\":[");
    for (int kind = 0; kind < PX_FX_COUNT; kind++) {
        const PxEffectInfo *f = px_effect_info((PxEffectKind)kind);
        separator(b, kind);
        emit(b, "{\"kind\":%d,\"command\":%d,\"id\":", kind, CMD_EFFECT_FIRST + kind);
        quoted(b, f->id);
        text(b, ",\"label\":");
        quoted(b, f->name);
        emit(b, ",\"group\":%d,\"group_label\":", f->group);
        quoted(b, px_effect_group_name(f->group));
        emit(b, ",\"curves\":%d,\"colors\":%d,\"section\":%d,\"layout\":\"%s\",\"params\":[", f->uses_curves,
             f->uses_colors, f->starts_section, f->layout == PX_FX_LAYOUT_KERNEL5 ? "kernel5" : "list");
        for (int i = 0; i < f->param_count; i++) {
            separator(b, i);
            emit_param(b, &f->params[i], f->when[i]);
        }
        text(b, "]}");
    }
    /* opções de ferramenta e de preferência: nome, tipo, faixa e se aparecem no estado */
    int count = 0;
    const EdSettingInfo *table = ed_settings(&count);
    text(b, "],\"settings\":[");
    for (int i = 0; i < count; ++i) {
        separator(b, i);
        text(b, "{\"name\":");
        quoted(b, table[i].name);
        emit(b, ",\"kind\":\"%s\"", setting_kind(table[i].kind));
        number(b, ",\"min\":", table[i].min);
        number(b, ",\"max\":", table[i].max);
        emit(b, ",\"in_state\":%d}", table[i].in_state);
    }
    text(b, "]}");
    return b->json;
}

/* ---------------------------------------------------------------------------
 * Estado do editor
 * ------------------------------------------------------------------------- */

/* A mensagem em partes, ao lado do texto já montado: "<nome>_format" é a chave da
 * tradução e "<nome>_args" os argumentos na ordem. Formato não suportado
 * (count < 0) sai como chave vazia, e a interface mostra o texto montado. */
static void emit_message_parts(Bridge *b, const char *name, const EditorMessageParts *parts) {
    emit(b, ",\"%s_format\":", name);
    quoted(b, parts->count < 0 ? "" : parts->format);
    emit(b, ",\"%s_args\":[", name);
    for (int i = 0; i < parts->count; i++) {
        if (i) text(b, ",");
        quoted(b, parts->args[i]);
    }
    text(b, "]");
}

static void emit_sessions(Bridge *b, const Editor *e) {
    text(b, ",\"sessions\":[");
    for (int i = 0; i < e->session_count; i++) {
        const Session *a = e->sessions[i];
        separator(b, i);
        emit(b, "{\"id\":%u,\"name\":", a->id);
        quoted(b, a->name);
        text(b, ",\"path\":");
        quoted(b, a->path);
        emit(b, ",\"dirty\":%d,\"serial\":%u}", session_is_modified(a), px_history_serial(&a->history));
    }
    text(b, "]");
}

static void emit_commands(Bridge *b, Editor *e) {
    text(b, ",\"commands\":[");
    for (int i = 1; i < CMD_COUNT; i++) {
        char label[128], key[64] = "";
        command_label((CommandId)i, label, sizeof label);
        command_shortcut((CommandId)i, key, sizeof key);
        separator(b, i - 1);
        emit(b, "{\"id\":%d,\"enabled\":%d,\"label\":", i, command_enabled(e, (CommandId)i));
        quoted(b, label);
        text(b, ",\"key\":");
        quoted(b, key);
        text(b, "}");
    }
    text(b, "],\"blends\":[");
    for (int i = 0; i < PX_BLEND_COUNT; i++) {
        separator(b, i);
        quoted(b, px_blend_name((PxBlendMode)i));
    }
    /* O rótulo acima é para a tela e muda de idioma; o id é o que a linha de
       comando aceita e o que o .opx grava. Mesma ordem, mesmo índice. */
    text(b, "],\"blend_ids\":[");
    for (int i = 0; i < PX_BLEND_COUNT; i++) {
        separator(b, i);
        quoted(b, px_blend_id((PxBlendMode)i));
    }
    emit(b, "],\"effect_first\":%d", CMD_EFFECT_FIRST);
}

static void emit_floats(Bridge *b, const char *prefix, const float *v, int n) {
    text(b, prefix);
    for (int i = 0; i < n; ++i) number(b, i ? "," : "[", v[i]);
    text(b, "]");
}

/* prefix + [[posição,r,g,b,a],...]; vazio quando o degradê usa só as duas cores. */
static void emit_stops(Bridge *b, const char *prefix, const PxGradient *g) {
    text(b, prefix);
    text(b, "[");
    for (int i = 0; i < g->count; ++i) {
        const PxGradientStop *s = &g->stops[i];
        const float v[5] = {s->position, s->color[0], s->color[1], s->color[2], s->color[3]};
        emit_floats(b, i ? "," : "", v, 5);
    }
    text(b, "]");
}

/* Opções da ferramenta ativa, na ordem da tabela (editor/editor_settings.c). */
static void emit_settings(Bridge *b, Editor *e) {
    int count = 0;
    const EdSettingInfo *table = ed_settings(&count);
    bool first = true;
    text(b, ",\"settings\":{");
    for (int i = 0; i < count; ++i) {
        if (!table[i].in_state) continue;
        const float value = ed_setting_get(e, &table[i]);
        text(b, first ? "\"" : ",\"");
        text(b, table[i].name);
        text(b, "\":");
        if (table[i].kind == ED_SETTING_FLOAT) number(b, "", value);
        else emit(b, "%d", (int)value);
        first = false;
    }
    emit_stops(b, ",\"gradient_stops\":", &e->ts.gradient_stops);
    text(b, "}");
}

static void emit_fill(Bridge *b, const PxFillSpec *f) {
    emit(b, ",\"fill\":{\"kind\":%d,\"gradient\":%d,\"reverse\":%d", f->kind, f->gradient, f->reverse);
    emit_floats(b, ",\"color\":", f->color, 4);
    emit_floats(b, ",\"color2\":", f->color2, 4);
    number(b, ",\"angle\":", f->angle);
    number(b, ",\"scale\":", f->scale);
    emit_stops(b, ",\"stops\":", &f->stops);
    if (f->pattern) emit(b, ",\"pattern\":[%d,%d]", f->pattern->width, f->pattern->height);
    text(b, "}");
}

static void emit_layer(Bridge *b, const PxDocument *d, int index) {
    const PxLayer *l = &d->layers[index];
    text(b, "{\"name\":");
    quoted(b, l->name);
    emit(b, ",\"visible\":%d,\"locked\":%d", l->visible, l->locked);
    number(b, ",\"opacity\":", l->opacity);
    emit(b, ",\"blend\":%d,\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d", l->blend, l->x, l->y, l->pixels->width,
         l->pixels->height);
    emit(b, ",\"id\":%u,\"parent_id\":%u,\"kind\":%d,\"depth\":%d,\"effective_locked\":%d", l->id, l->parent_id,
         l->kind, px_doc_layer_depth(d, index), px_doc_layer_locked(d, index));
    if (l->adjustment) emit(b, ",\"adjustment_kind\":%d", l->adjustment->kind);
    emit(b, ",\"clipped\":%d,\"clip_base\":%d", l->clipped && px_doc_clip_base(d, index) >= 0,
         px_doc_is_clip_base(d, index));
    /* várias camadas (especificacao/21): escolhida no painel e número do vínculo (0 = sem) */
    emit(b, ",\"picked\":%d,\"link\":%u", edit_layer_is_picked(editor_session(&b->ed), index), l->link);
    if (l->fill) emit_fill(b, l->fill);
    emit(b, ",\"style\":%d", px_style_active(l->style)); /* estilo de camada (especificacao/23): selo fx */
    emit(b, ",\"shape\":%d", l->path != NULL); /* camada de forma (especificacao/26) */
    /* objeto inteligente (especificacao/32): tamanho do original e cantos no documento, para as alças */
    emit(b, ",\"smart\":%d", l->smart != NULL);
    if (l->smart) {
        emit(b, ",\"smart_size\":[%d,%d],\"smart_quad\":[", l->smart->original->width, l->smart->original->height);
        for (int i = 0; i < 8; ++i) number(b, i ? "," : "", l->smart->quad[i] + (i % 2 ? l->y : l->x));
        text(b, "]");
    }
    /* máscara de camada e camada gerada (texto): a interface mostra selos e habilita os comandos */
    emit(b, ",\"mask\":%d,\"mask_enabled\":%d,\"generated\":%d}", l->mask != NULL, l->mask_enabled,
         l->source != NULL);
}

static void emit_document(Bridge *b, const Session *s) {
    const PxDocument *d = s->doc;
    emit(b, ",\"doc\":{\"id\":%u,\"version\":%u,\"w\":%d,\"h\":%d", s->id, s->version, d->width, d->height);
    number(b, ",\"ppi\":", d->ppi);
    /* há seleção agora? existe uma anterior para o comando Reselecionar? */
    emit(b, ",\"selection\":%d,\"can_reselect\":%d", d->selection != NULL, edit_selection_can_reselect(&b->ed));
    /* muda quando uma ferramenta mostra a seleção ainda em construção (o contorno é refeito) */
    emit(b, ",\"selection_preview\":%u", s->selection_preview);
    PxRect bounds;
    if (px_doc_selection_bounds(d, &bounds))
        emit(b, ",\"selection_bounds\":[%d,%d,%d,%d]", bounds.x, bounds.y, bounds.w, bounds.h);
    emit(b, ",\"quick_mask\":%d,\"paint_target\":%d", s->quick_mask, edit_effective_paint_target(&b->ed));
    text(b, ",\"guides\":[");
    for (int i = 0; i < d->guide_count; ++i) {
        separator(b, i);
        emit(b, "[%d", d->guides[i].vertical);
        number(b, ",", d->guides[i].position);
        text(b, "]");
    }
    text(b, "],\"channels\":[");
    for (int i = 0; i < d->channel_count; ++i) {
        separator(b, i);
        quoted(b, d->channels[i].name);
    }
    text(b, "]");
    number(b, ",\"zoom\":", s->view.zoom);
    number(b, ",\"x\":", s->view.pan_x);
    number(b, ",\"y\":", s->view.pan_y);
    emit(b, ",\"active\":%d,\"history_index\":%d,\"layers\":[", d->active, s->history.current);
    for (int i = 0; i < d->layer_count; i++) {
        separator(b, i);
        emit_layer(b, d, i);
    }
    text(b, "],\"history\":[");
    for (int i = 0; i < s->history.count; i++) {
        separator(b, i);
        quoted(b, s->history.entries[i].label);
    }
    emit(b, "],\"history_source\":%d,\"serial\":%u}", session_history_source(s), px_history_serial(&s->history));
}

/* Efeito em prévia: valores atuais dos parâmetros e pontos das curvas, se a caixa
 * Visualizar está ligada e se a edição é de uma camada de ajuste (prévia fixa). */
static void emit_effect(Bridge *b, const EffectPreview *p) {
    const PxEffect *fx = &p->fx;
    emit(b, ",\"effect\":{\"kind\":%d,\"preview\":%d,\"adjustment\":%d,\"values\":{", fx->kind, p->enabled,
         p->document_before != NULL);
    const PxEffectInfo *info = px_effect_info(fx->kind);
    for (int i = 0; info && i < info->param_count; i++) {
        separator(b, i);
        quoted(b, info->params[i].id);
        number(b, ":", fx->v[i]);
    }
    text(b, "},\"curves\":[");
    for (int c = 0; c < PX_CURVE_CHANNELS; c++) {
        const PxCurve *curve = &fx->curve[c];
        separator(b, c);
        text(b, "[");
        for (int i = 0; i < curve->count; i++) {
            separator(b, i);
            number(b, "[", curve->x[i]);
            number(b, ",", curve->y[i]);
            text(b, "]");
        }
        text(b, "]");
    }
    text(b, "]}");
}

static void emit_overlays(Bridge *b, Editor *e) {
    OverlayList list;
    editor_overlays(e, &list);
    text(b, ",\"overlays\":[");
    for (int i = 0; i < list.count; i++) {
        const Overlay *o = &list.items[i];
        separator(b, i);
        emit(b, "{\"kind\":%d", o->kind);
        number(b, ",\"rect\":[", o->x0);
        number(b, ",", o->y0);
        number(b, ",", o->x1);
        number(b, ",", o->y1);
        text(b, "],\"points\":[");
        for (int j = 0; j < o->count * 2; j++) {
            separator(b, j);
            number(b, "", o->points[j]);
        }
        text(b, "]}");
    }
    text(b, "]");
}

const char *bridge_state_json(Bridge *b) {
    Editor *e = &b->ed;
    editor_update(e);
    const Session *s = editor_session(e);
    b->used = 0;
    emit(b, "{\"active\":%d,\"tool\":%d,\"status\":", e->active, e->tool);
    quoted(b, e->status);
    emit_message_parts(b, "status", &e->status_parts);
    text(b, ",\"message\":");
    quoted(b, e->message);
    emit_message_parts(b, "message", &e->message_parts);
    emit(b, ",\"fg\":[%d,%d,%d],\"bg\":[%d,%d,%d]", e->ts.fg.r, e->ts.fg.g, e->ts.fg.b, e->ts.bg.r, e->ts.bg.g,
         e->ts.bg.b);
    /* a interface espelha a área de transferência no sistema quando o serial muda */
    emit(b, ",\"clipboard\":{\"serial\":%u,\"external\":%d,\"w\":%d,\"h\":%d}", e->clip_serial, e->clip_external,
         e->clipboard ? e->clipboard->width : 0, e->clipboard ? e->clipboard->height : 0);
    emit_sessions(b, e);
    emit(b, ",\"view\":{\"snap\":%d,\"snap_guides\":%d,\"snap_grid\":%d,\"snap_bounds\":%d,\"grid_step\":%d",
         e->prefs.snap, e->prefs.snap_guides, e->prefs.snap_grid, e->prefs.snap_bounds, e->prefs.grid_step);
    /* área de desenho em px de tela: a automação na janela aberta devolve a vista depois de um gesto */
    number(b, ",\"viewport_w\":", e->viewport_w);
    number(b, ",\"viewport_h\":", e->viewport_h);
    text(b, "}");
    emit(b, ",\"export\":{\"jpeg_quality\":%d}", e->prefs.jpeg_quality);
    emit_commands(b, e);
    emit_settings(b, e);
    /* bibliotecas do editor (especificacao/19): pontas numeradas a partir de 1 */
    emit(b, ",\"library\":{\"tips\":%d,\"patterns\":[", e->tip_count);
    for (int i = 0; i < e->pattern_count; ++i) {
        separator(b, i);
        quoted(b, e->pattern_names[i]);
    }
    text(b, "]}");
    if (s) emit_document(b, s);
    emit_effect(b, &e->preview);
    emit_overlays(b, e);
    text(b, "}");
    return b->json;
}
