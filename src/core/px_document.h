/*
 * px_document.h — documento, camadas e seleção (especificacao/02 e 04).
 *
 * Um PxDocument é barato de copiar com px_doc_snapshot(): a cópia compartilha os
 * rasters e as máscaras (contagem de referências). Toda função que altera pixels
 * garante antes que o raster seja exclusivo.
 */
#ifndef PX_DOCUMENT_H
#define PX_DOCUMENT_H

#include "px_base.h"
#include "px_blend.h"
#include "px_mask.h"
#include "px_path.h"
#include "px_raster.h"

#define PX_LAYER_NAME_MAX 64
#define PX_GROUP_MAX_DEPTH 64

/*
 * Tipos de camada. Camadas de preenchimento (especificacao/17) guardam os pixels
 * gerados pela especificação `fill`, sempre do tamanho da tela: para a composição,
 * a miniatura e as fusões elas são uma camada de pixels; pintura e efeitos as recusam.
 */
typedef enum PxLayerKind { PX_LAYER_RASTER, PX_LAYER_GROUP, PX_LAYER_ADJUSTMENT, PX_LAYER_FILL } PxLayerKind;
#define PX_LAYER_KIND_LAST PX_LAYER_FILL
struct PxEffect;
struct PxFillSpec;
struct PxLayerStyle;
struct PxSmart;

/* Guias do documento (especificacao/17): linhas de referência, não aparecem na imagem. */
#define PX_GUIDES_MAX 64
typedef struct PxGuide {
    bool vertical;  /* true: linha vertical em x = position; false: horizontal em y = position */
    float position; /* em pixels do documento; pode ficar fora da tela */
} PxGuide;

/* Canais alfa: seleções guardadas no documento (Salvar/Carregar seleção). */
#define PX_CHANNELS_MAX 32
#define PX_CHANNEL_NAME_MAX 64
typedef struct PxChannel {
    char name[PX_CHANNEL_NAME_MAX];
    PxMask *mask; /* do tamanho do documento; compartilhada entre estados do histórico */
} PxChannel;

typedef struct PxLayer {
    uint32_t id;
    uint32_t parent_id; /* 0 = raiz; referência ao id de um grupo */
    PxLayerKind kind;
    struct PxEffect *adjustment; /* parâmetros próprios, copiados nos snapshots */
    struct PxFillSpec *fill;     /* camada de preenchimento: como gerar os pixels; copiado nos snapshots */
    /* Camada de forma (especificacao/26): preenchimento recortado por este caminho, em
     * coordenadas do raster (anda com a camada). Só em camadas de preenchimento; NULL =
     * preenchimento comum. Imutável e compartilhado entre estados do histórico. */
    PxPath *path;
    /* Estilo de camada (especificacao/23): efeitos desenhados na composição a partir da
     * forma; pixels intactos. NULL = sem estilo. Copiado nos snapshots. Não vale em
     * camadas de ajuste. */
    struct PxLayerStyle *style;
    /*
     * Máscara de recorte: a camada só aparece onde a camada de base tem pixels. A
     * base é a camada irmã mais próxima abaixo que não está recortada; o grupo
     * inteiro herda a opacidade e o modo da base (px_doc_clip_base).
     */
    bool clipped;
    /* Vínculo (especificacao/21): camadas com o mesmo número (≠ 0) andam juntas no Mover. */
    uint32_t link;
    char name[PX_LAYER_NAME_MAX];
    bool visible;
    bool locked;
    float opacity; /* 0..1 */
    PxBlendMode blend;
    int x, y;         /* canto do raster no documento */
    PxRaster *pixels; /* nunca NULL */

    /*
     * Máscara de camada (especificacao/15): esconde partes da camada sem apagar
     * pixels. Tem sempre o tamanho de `pixels` e anda junto com ele. NULL = sem máscara.
     */
    PxMask *mask;
    bool mask_enabled;    /* desativada, ela continua guardada mas não esconde nada */
    uint8_t mask_default; /* valor que a máscara assume onde o raster crescer (0 ou 255) */

    /*
     * Camada gerada (hoje: texto). `source` guarda, em JSON definido pela
     * interface, o que é preciso para gerar os pixels de novo e reeditar. O
     * núcleo não interpreta: só guarda, copia e protege os pixels (ver
     * px_layer_accepts_pixels). NULL = camada comum.
     */
    PxBlob *source;

    /*
     * Objeto inteligente (especificacao/32): o conteúdo original e onde os cantos dele
     * estão, em coordenadas do raster (anda com a camada). Os pixels são sempre gerados
     * dele; transformar parte do original de novo. Só em camadas de pixels sem `source`.
     * NULL = camada comum. Imutável e compartilhado entre estados do histórico.
     */
    struct PxSmart *smart;
} PxLayer;

typedef struct PxDocument {
    int width, height;
    float ppi;
    PxLayer *layers; /* índice 0 = camada de baixo */
    int layer_count, layer_cap;
    int active;
    PxMask *selection; /* NULL = sem seleção (tudo editável) */
    uint32_t next_id;
    PxGuide guides[PX_GUIDES_MAX];
    int guide_count;
    PxChannel channels[PX_CHANNELS_MAX];
    int channel_count;
} PxDocument;

/* ---- criação e cópia ---- */

/* background.a == 0 → camada transparente "Camada 1"; senão camada "Fundo" com a cor. */
PxDocument *px_doc_new(int width, int height, PxColor8 background);
/* Documento sem camadas, para quem vai montar as camadas (ex.: leitor de arquivo). */
PxDocument *px_doc_new_empty(int width, int height);
/* Documento com uma camada; assume a referência de pixels. */
PxDocument *px_doc_from_raster(PxRaster *pixels, const char *layer_name);
PxDocument *px_doc_snapshot(const PxDocument *d);
void px_doc_free(PxDocument *d);
/* Impressão digital (FNV-1a de 64 bits) de tudo o que um estado do histórico guarda por
 * referência ou por valor: pixels, máscaras, seleção, canais, guias e os campos das
 * camadas. Dois documentos com o mesmo conteúdo têm a mesma; serve para provar que um
 * estado não mudou (cópia na escrita), não como hash criptográfico. */
uint64_t px_doc_fingerprint(const PxDocument *d);

static inline PxRect px_doc_rect(const PxDocument *d) { return px_rect(0, 0, d->width, d->height); }
static inline PxLayer *px_doc_active_layer(PxDocument *d) { return &d->layers[d->active]; }
static inline PxRect px_layer_rect(const PxLayer *l) {
    return px_rect(l->x, l->y, l->pixels->width, l->pixels->height);
}

/*
 * Posição de camada dentro da faixa aceita (PX_LAYER_OFFSET_LIMIT) para um raster
 * de `extent` pixels naquele eixo. Mover, redimensionar a tela e ler um arquivo
 * passam por aqui: uma camada pode sair do documento, mas não da aritmética de int.
 */
static inline int px_layer_offset_clamp(int64_t offset, int extent) {
    const int64_t low = -(int64_t)PX_LAYER_OFFSET_LIMIT, high = (int64_t)PX_LAYER_OFFSET_LIMIT - extent;
    return (int)(offset < low ? low : (offset > high ? high : offset));
}

/* true se pintura, preenchimento e efeitos podem alterar os pixels da camada. */
static inline bool px_layer_accepts_pixels(const PxLayer *l) {
    return l->kind == PX_LAYER_RASTER && !l->locked && !l->source && !l->smart;
}

/* Quanto a máscara deixa passar no ponto (lx, ly) do raster: 0..1; 1 sem máscara ativa. */
static inline float px_layer_mask_weight(const PxLayer *l, int lx, int ly) {
    if (!l->mask || !l->mask_enabled) return 1.0f;
    return px_unit(l->mask->data[(size_t)ly * (size_t)l->mask->width + (size_t)lx]);
}

/* ---- hierarquia; ordem de irmãos segue a lista de baixo para cima ---- */
int px_doc_find_layer(const PxDocument *d, uint32_t id);
int px_doc_layer_depth(const PxDocument *d, int index);
bool px_doc_layer_locked(const PxDocument *d, int index);
bool px_doc_is_descendant(const PxDocument *d, int index, uint32_t ancestor);
bool px_doc_validate_structure(const PxDocument *d);
bool px_doc_has_structure(const PxDocument *d);
int px_doc_group_layer(PxDocument *d, int index);
bool px_doc_ungroup(PxDocument *d, int index);
bool px_doc_reparent(PxDocument *d, int index, uint32_t parent_id);
int px_doc_add_adjustment(PxDocument *d, const struct PxEffect *fx);
/* Troca o estilo da camada (copiado; NULL ou sem efeito remove). false se a camada não aceita estilo. */
bool px_doc_set_style(PxDocument *d, int index, const struct PxLayerStyle *style);
/*
 * Rasteriza o estilo: a camada (de pixels ou de preenchimento) vira uma camada de
 * pixels com os efeitos desenhados, sem máscara e sem estilo; opacidade e modo
 * continuam. Os efeitos de fora entram como cor normal (o modo deles só vale
 * sobre o que está abaixo). false se a camada não tem estilo ou não pode virar pixels.
 */
bool px_doc_bake_style(PxDocument *d, int index);

/* ---- máscara de recorte e camadas de preenchimento (especificacao/17) ---- */

/*
 * Base da camada recortada `index`: a irmã mais próxima abaixo que não está
 * recortada. -1 se a camada não estiver recortada, se não houver irmã abaixo ou
 * se a base for uma camada de ajuste (sem pixels próprios para recortar): nesses
 * casos ela aparece como uma camada comum.
 */
int px_doc_clip_base(const PxDocument *d, int index);
/* A camada `index` é base de pelo menos uma camada recortada logo acima dela? */
bool px_doc_is_clip_base(const PxDocument *d, int index);
/*
 * Camada de preenchimento acima da ativa, com a especificação copiada. Havendo
 * seleção, ela vira a máscara da camada. Devolve o índice (a camada fica ativa)
 * ou -1 se a especificação for inválida.
 */
int px_doc_add_fill_layer(PxDocument *d, const struct PxFillSpec *spec, const char *name);
/* Troca a especificação de uma camada de preenchimento e gera os pixels de novo. */
bool px_doc_set_fill(PxDocument *d, int index, const struct PxFillSpec *spec);
/* Gera de novo os pixels de todas as camadas de preenchimento, cobrindo a tela atual. */
void px_doc_refresh_fills(PxDocument *d);
/*
 * Camada de forma acima da ativa (especificacao/26): preenchimento `spec` recortado por
 * `path`, dado em coordenadas do documento (copiado). A seleção não recorta a forma.
 * Devolve o índice (a camada fica ativa) ou -1.
 */
int px_doc_add_shape_layer(PxDocument *d, const struct PxFillSpec *spec, const PxPath *path, const char *name);
/* Troca o caminho da camada de forma (coordenadas do documento) e gera os pixels de novo. */
bool px_doc_set_shape_path(PxDocument *d, int index, const PxPath *path);
/* Caminho da camada em coordenadas do documento (nova referência), ou NULL. */
PxPath *px_doc_shape_path(const PxDocument *d, int index);

/* ---- guias ---- */

/* Índice da guia nova, ou -1 (posição não finita, fora de ±PX_LAYER_OFFSET_LIMIT ou limite de guias). */
int px_doc_add_guide(PxDocument *d, bool vertical, float position);
bool px_doc_move_guide(PxDocument *d, int index, float position);
bool px_doc_remove_guide(PxDocument *d, int index);

/* ---- canais alfa ---- */

/* Acrescenta um canal (assume a referência de mask, do tamanho do documento). Índice ou -1. */
int px_doc_add_channel(PxDocument *d, const char *name, PxMask *mask);
bool px_doc_remove_channel(PxDocument *d, int index);

/* ---- camadas ---- */

/* Acrescenta no topo (não muda a ativa). Assume a referência de pixels. Devolve o índice. */
int px_doc_push_layer(PxDocument *d, PxRaster *pixels, int x, int y, const char *name);
/* Nova camada transparente acima da ativa; ela vira a ativa. name NULL = "Camada N". */
int px_doc_add_layer(PxDocument *d, const char *name);
/* Camada com pixels (assume a referência) acima da ativa; vira a ativa. */
int px_doc_add_layer_with_pixels(PxDocument *d, PxRaster *pixels, int x, int y, const char *name);
int px_doc_duplicate_layer(PxDocument *d, int index);
bool px_doc_delete_layer(PxDocument *d, int index);
bool px_doc_move_layer(PxDocument *d, int from, int to);
bool px_doc_merge_down(PxDocument *d, int index);
/* Junta as camadas visíveis numa só (na posição da mais baixa); as ocultas ficam. false se houver menos de duas. */
bool px_doc_merge_visible(PxDocument *d);
void px_doc_flatten(PxDocument *d);

/*
 * Troca o raster da camada por outro de tamanho ou posição diferentes. Assume as
 * referências. `mask` deve acompanhar o novo raster (mesmo tamanho); passe NULL
 * se a camada não tiver máscara.
 */
void px_layer_set_content(PxLayer *l, PxRaster *pixels, PxMask *mask, int x, int y);
/* Define (ou limpa, com NULL) os dados de origem de uma camada gerada. */
void px_layer_set_source(PxLayer *l, const char *json);
/* Troca o objeto inteligente da camada (assume a referência; NULL = camada comum). */
void px_layer_set_smart(PxLayer *l, struct PxSmart *smart);

/* ---- imagem ---- */

void px_doc_crop(PxDocument *d, PxRect area);
void px_doc_resize_image(PxDocument *d, int width, int height, PxResample filter);
/* anchor_x/anchor_y: 0 = esquerda/topo, 1 = centro, 2 = direita/base. */
void px_doc_resize_canvas(PxDocument *d, int width, int height, int anchor_x, int anchor_y);
void px_doc_rotate(PxDocument *d, int quarter_turns_cw);
void px_doc_flip(PxDocument *d, bool horizontal);
bool px_doc_flip_layer(PxDocument *d, int index, bool horizontal);

/* O que conta como "sobra" ao aparar a imagem composta. */
typedef enum PxTrimBasis {
    PX_TRIM_TRANSPARENT,  /* pixels transparentes */
    PX_TRIM_TOP_LEFT,     /* pixels iguais ao do canto superior esquerdo */
    PX_TRIM_BOTTOM_RIGHT, /* pixels iguais ao do canto inferior direito */
    PX_TRIM_COUNT
} PxTrimBasis;

/*
 * Menor retângulo do documento que guarda tudo o que não é sobra, medido na
 * imagem composta. false se nada restar (imagem uniforme ou toda transparente).
 */
bool px_doc_trim_rect(const PxDocument *d, PxTrimBasis basis, PxRect *out);
/*
 * Retângulo que cobre o documento e os pixels (alfa > 0) de todas as camadas de
 * pixels, inclusive o que estiver fora da tela. Coordenadas do documento.
 */
PxRect px_doc_layers_bounds(const PxDocument *d);

/* ---- edição de pixels ---- */

/*
 * Prepara a camada para receber pixels: falha se ela não aceitar (bloqueada ou
 * gerada); expande o raster (e a máscara) para cobrir o documento e garante que
 * o raster seja exclusivo (cópia na escrita).
 */
bool px_doc_prepare_layer_edit(PxDocument *d, int index);
/* Raster e máscara passam a cobrir o documento inteiro, se ainda não cobrirem. */
void px_doc_grow_layer_to_canvas(PxDocument *d, int index);

/* Peso da seleção no ponto do documento: 0..1; 1 quando não há seleção. */
static inline float px_doc_selection_weight(const PxDocument *d, int x, int y) {
    if (!d->selection) return 1.0f;
    return px_unit(px_mask_get(d->selection, x, y));
}

/* ---- seleção ---- */

/* Combina uma nova máscara (assume a referência; pode ser NULL = vazia) com a seleção atual. */
void px_doc_apply_selection(PxDocument *d, PxMask *mask, PxSelOp op);
void px_doc_select_all(PxDocument *d);
void px_doc_deselect(PxDocument *d);
void px_doc_invert_selection(PxDocument *d);
bool px_doc_selection_bounds(const PxDocument *d, PxRect *out);
/* Difusão, expandir (pixels > 0) ou contrair (pixels < 0) e borda. false sem seleção. */
bool px_doc_feather_selection(PxDocument *d, float radius);
bool px_doc_grow_selection(PxDocument *d, float pixels);
bool px_doc_border_selection(PxDocument *d, float width);

#endif
