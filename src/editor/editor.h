/*
 * editor.h — o editor: documentos abertos, ferramenta ativa, opções, cores,
 * área de transferência e preferências.
 *
 * Não depende de janela, OpenGL nem da biblioteca de interface. Recebe eventos
 * já traduzidos (ed_input.h) e pede serviços ao hospedeiro (host.h).
 * Operações de edição: edit_ops.h. Comandos de menu/atalho: commands.h.
 */
#ifndef PX_EDITOR_H
#define PX_EDITOR_H

#include "core/px_effect.h"
#include "core/px_fill.h"
#include "core/px_paint.h"
#include "core/px_liquify.h"
#include "core/px_lut.h"
#include "core/px_refine.h"
#include "core/px_style.h"
#include "editor/ed_input.h"
#include "editor/host.h"
#include "editor/overlay.h"
#include "editor/session.h"
#include "editor/tools/tool.h"
#include "io/px_image.h"

#define EDITOR_MAX_SESSIONS 32
#define EDITOR_MAX_TIPS 64     /* pontas amostradas (especificacao/19) */
#define EDITOR_MAX_PATTERNS 64 /* padrões */
#define EDITOR_PATTERN_NAME_MAX 64

typedef enum Theme {
    THEME_DARK,
    THEME_LIGHT
} Theme;

typedef struct Preferences {
    Theme theme;
    bool show_panels;
    int jpeg_quality;
    /* Encaixe (especificacao/17): a interface diz quando a grade está visível. */
    bool snap, snap_guides, snap_grid, snap_bounds;
    int grid_step; /* px do documento */
} Preferences;

/* Opções que a barra de opções edita. */
typedef struct ToolSettings {
    PxColor8 fg, bg;
    PxBrush brush, pencil, eraser, clone;
    /* retoque (especificacao/18): opacidade = exposição, fluxo da esponja ou intensidade */
    PxBrush spot_heal, heal, dodge, burn, sponge, blur, sharpen, smudge;
    PxToneRange tone_range; /* superexposição e subexposição */
    bool sponge_saturate;   /* esponja: satura (true) ou dessatura */
    bool smudge_finger;     /* borrar: pintura com o dedo */
    PxSelOp selection_mode;
    int wand_tolerance;
    bool wand_contiguous, wand_all_layers;
    int bucket_tolerance;
    bool bucket_contiguous, bucket_all_layers;
    float bucket_opacity;
    PxGradientKind gradient_kind;
    bool gradient_to_transparent;
    bool gradient_reverse; /* troca a cor inicial pela final */
    float gradient_opacity;
    PxGradient gradient_stops; /* count 0 = da cor da frente à de fundo (ou transparente) */
    bool eyedropper_all_layers;
    float shape_opacity;  /* formas: 0..1 */
    float line_width;     /* linha: px da imagem */
    bool shape_new_layer; /* cada forma numa camada nova acima da ativa */
    bool shape_vector;    /* especificacao/26: camada de forma (caminho) em vez de pixels */
    float corner_radius;  /* retângulo: px */
    int polygon_sides;    /* polígono: 3..100 */
    float polygon_star;   /* 0 = polígono; 0,01..0,99 = recuo das pontas da estrela */
    bool pen_shape;       /* caneta: o caminho fechado vira camada de forma em vez de seleção */
    /* leva 3b (especificacao/19) */
    PxBrush history, bg_eraser, color_replace, quick_select, pattern_stamp;
    int symmetry; /* PX_SYMMETRY_*: pincel, lápis, borracha e substituição de cor */
    int bg_tolerance;
    bool bg_contiguous, bg_sample_once, bg_protect_fg;
    int replace_tolerance;
    bool replace_contiguous, replace_sample_once;
    int magic_tolerance;
    bool magic_contiguous, magic_all_layers;
    float magic_opacity;
    float red_eye_pupil;  /* 0.01..1: fração da área que conta como pupila */
    float red_eye_darken; /* 0.01..1 */
    float lasso_width;    /* px da imagem em volta do ponteiro onde a borda é procurada */
    float lasso_contrast; /* 0.01..1: força mínima da borda */
    int lasso_frequency;  /* 0..100: quanto maior, mais âncoras automáticas */
    bool quick_all_layers;
    int pattern;          /* índice na biblioteca de padrões do editor */
    bool pattern_aligned; /* carimbo de padrão: o padrão fica preso ao documento */
} ToolSettings;

typedef struct CropState {
    bool active;
    PxRect rect;
} CropState;

/* Ajuste/filtro aberto num diálogo, com prévia ao vivo na camada. */
typedef struct EffectPreview {
    bool active;
    bool enabled;      /* caixa "Prévia" marcada */
    PxEffect fx;       /* parâmetros sendo editados */
    PxEffect applied;  /* parâmetros da prévia exibida */
    bool has_applied;
    PxRaster *original; /* pixels da camada antes do efeito */
    PxDocument *document_before; /* ajuste nao destrutivo: cancelamento atomico */
    bool adjustment_edit;
    uint32_t session_id;
    int layer;
    /* Prévia em blocos (preview.c): efeitos de alcance finito recalculam só `region`
     * (camada ∩ seleção), bloco a bloco, os da vista primeiro. */
    PxRect region;     /* área da camada que o efeito pode mudar (coordenadas da camada) */
    int budget_ms;     /* 0 = calcula tudo de uma vez; > 0 = fatias de até esse tempo */
    int tile, reach;   /* lado do bloco e folga lida em volta dele */
    int tiles_x, tiles_y;
    int pending;       /* blocos ainda com os parâmetros antigos */
    uint8_t *todo;     /* tiles_x × tiles_y: 1 = falta calcular */
} EffectPreview;

/* Estilo de camada em edição (diálogo aberto): a camada mostra o estilo novo sem histórico. */
typedef struct StylePreview {
    bool active;
    uint32_t session_id;
    int layer;
    bool had_style;
    PxLayerStyle before;
} StylePreview;

/* Refinar seleção em edição (diálogo aberto): a seleção mostra o resultado sem histórico. */
typedef struct RefinePreview {
    bool active;
    uint32_t session_id;
    PxMask *original; /* a seleção de antes (referência própria) */
    int view;         /* EDIT_REFINE_VIEW_*: como a tela mostra o resultado */
} RefinePreview;

/* Liquefazer aberto: a camada original, o campo e a imagem deformada (especificacao/25). */
typedef struct LiquifyState {
    bool active;
    uint32_t session_id;
    int layer;
    PxRect area;       /* no documento: camada ∪ tela, o espaço do campo */
    PxRaster *source;  /* a camada recortada em `area` */
    PxRaster *preview; /* `source` deformada pelo campo */
    PxLiquify *field;
} LiquifyState;

/* Partes de uma mensagem do editor, para a interface mostrá-la no idioma dela.
 *
 * `format` é o texto como está escrito no código, em português: é a chave da
 * tradução. `args` traz cada argumento já convertido pelo motor, na ordem em que
 * aparece, então a interface só põe cada um no lugar do especificador
 * correspondente do formato traduzido. `count` em -1 diz que o formato usa algo
 * fora do suportado (%s, %d e %.0f); aí a interface mostra o texto já montado.
 * O texto montado continua em `status`/`message`: é o que a linha de comando lê
 * (especificacao/20). */
#define EDITOR_MSG_ARGS 8       /* argumentos que uma mensagem pode carregar */
#define EDITOR_MSG_ARG_MAX 192  /* bytes de um argumento convertido, com o zero final */

typedef struct EditorMessageParts {
    char format[256];
    char args[EDITOR_MSG_ARGS][EDITOR_MSG_ARG_MAX];
    int count;
} EditorMessageParts;

typedef struct Editor {
    EditorHost host;

    Session *sessions[EDITOR_MAX_SESSIONS];
    int session_count;
    int active; /* -1 = nenhum documento */
    uint32_t next_session_id;
    int untitled_count;

    ToolId tool;
    ToolSettings ts;
    void *tool_state[TOOL_COUNT];

    /* gesto do mouse em andamento */
    bool dragging;
    ToolId drag_tool;
    EdButton drag_button;
    bool hovering;
    float hover_x, hover_y; /* posição do mouse na imagem */
    bool space_held;
    float pointer_pressure; /* pressão do próximo evento do ponteiro (1 sem caneta) */
    bool last_paint_valid;
    float last_paint_x, last_paint_y;

    CropState crop;
    EffectPreview preview;
    StylePreview style_preview;
    RefinePreview refine_preview;
    LiquifyState liquify;
    PxEffect last_fx[PX_FX_COUNT];
    PxRaster *clipboard;
    PxLut *lut; /* Consulta de cores (especificacao/29): a tabela carregada por último */
    int clip_x, clip_y;   /* de onde o conteúdo saiu: colar devolve ao mesmo lugar */
    bool clip_external;   /* veio de fora do editor (outro programa): colar centraliza */
    uint32_t clip_serial; /* muda a cada conteúdo novo; o hospedeiro usa para espelhar no sistema */
    const char *pending_label; /* alteração contínua a gravar quando o mouse for solto */

    /* bibliotecas da sessão de trabalho (especificacao/19); a interface as grava em disco */
    PxMask *tips[EDITOR_MAX_TIPS];
    int tip_count;
    PxRaster *patterns[EDITOR_MAX_PATTERNS];
    char pattern_names[EDITOR_MAX_PATTERNS][EDITOR_PATTERN_NAME_MAX];
    int pattern_count;

    Preferences prefs;
    bool modal;                /* há um diálogo aberto: comandos e ferramentas pausam */
    float viewport_w, viewport_h;

    char status[256];
    uint32_t status_seq; /* muda a cada mensagem nova */
    EditorMessageParts status_parts; /* a mesma mensagem em partes, para a interface traduzir */
    char message[512];   /* texto do diálogo de mensagem */
    EditorMessageParts message_parts;
    int close_index;     /* documento aguardando confirmação para fechar */
} Editor;

/* ---- ciclo de vida ---- */
void editor_init(Editor *ed, const EditorHost *host);
void editor_free(Editor *ed);
/* Uma vez por quadro: ajustes pendentes da vista etc. */
void editor_update(Editor *ed);
void editor_set_viewport(Editor *ed, float width, float height);

/* ---- documentos ---- */
Session *editor_session(const Editor *ed);
void editor_add_session(Editor *ed, PxDocument *doc, const char *path, const char *name, const char *label);
void editor_activate(Editor *ed, int index);
/* Sem force, um documento modificado pede confirmação ao hospedeiro. true se fechou. */
bool editor_close(Editor *ed, int index, bool force);
int editor_modified_count(const Editor *ed);

/* ---- arquivos (editor_files.c) ---- */
void editor_new_document(Editor *ed, int width, int height, PxColor8 background, float ppi);
/* Como editor_new_document, com nome (vazio ou NULL = "Sem título-N"; truncado sem
 * cortar UTF-8). Lados fora de 1..PX_MAX_DIM ou ppi fora de 1..10000 recusam. */
bool editor_new_document_named(Editor *ed, int width, int height, PxColor8 background, float ppi, const char *name);
bool editor_open_path(Editor *ed, const char *path);
void editor_open_dialog(Editor *ed);
bool editor_save(Editor *ed, bool save_as);
void editor_export(Editor *ed);
/* Sem caixa de diálogo: o hospedeiro já escolheu o caminho. Em falha, o documento,
 * o caminho e o estado "modificado" ficam como estavam e a mensagem vai para o hospedeiro. */
bool editor_save_path(Editor *ed, const char *path);
bool editor_export_path(Editor *ed, const char *path);
/* Exporta com as opções do diálogo Exportar. A extensão do caminho precisa
 * corresponder ao formato; a qualidade JPEG usada vira o padrão da sessão. */
bool editor_export_with(Editor *ed, const char *path, const PxExportOptions *options);
/* Tamanho aproximado do arquivo exportado, em bytes; false sem documento ou com opções inválidas. */
bool editor_export_estimate(const Editor *ed, const PxExportOptions *options, double *bytes);
/* Grava o projeto em outro arquivo sem trocar o caminho nem o estado "modificado" do documento. */
bool editor_save_copy_path(Editor *ed, const char *path);
/* Recuperação (especificacao/19): cópia .opx da sessão `index` sem mensagens nem mudança
 * de caminho; false durante um gesto ou uma prévia, ou se a gravação falhar. */
bool editor_save_recovery(Editor *ed, int index, const char *path);
/* Abre a cópia de recuperação como documento alterado, com o caminho original (NULL ou
 * vazio = ainda sem arquivo) e o nome dados. */
bool editor_open_recovery(Editor *ed, const char *recovery_path, const char *original_path, const char *name);
/* Colocar: abre a imagem (qualquer formato de px_io_open), achata e insere como camada nova
 * acima da ativa, com o nome do arquivo. `center` centraliza no documento; senão o canto
 * superior esquerdo vai para (x, y). Um estado no histórico; falha não muda o documento. */
bool editor_place_path(Editor *ed, const char *path, int x, int y, bool center);
/* Objeto inteligente (especificacao/32): troca o conteúdo pela imagem do arquivo (achatada)
 * ou grava o conteúdo original num arquivo de imagem (formato pela extensão). Erro: mensagem. */
bool editor_smart_replace_path(Editor *ed, const char *path);
bool editor_smart_export_path(Editor *ed, const char *path);
/* Carrega um .cube como a tabela da Consulta de cores (troca a anterior). Erro: mensagem. */
bool editor_lut_load(Editor *ed, const char *path);
/* Solta a tabela carregada. */
void editor_lut_clear(Editor *ed);

/* ---- entrada (editor_input.c); coordenadas relativas à área do documento ---- */
void editor_pointer_press(Editor *ed, float sx, float sy, EdButton button, int mods);
void editor_pointer_move(Editor *ed, float sx, float sy, int mods, bool inside);
void editor_pointer_release(Editor *ed, float sx, float sy, EdButton button, int mods);
void editor_scroll(Editor *ed, float sx, float sy, float amount);
void editor_cancel_gesture(Editor *ed);
void editor_set_space(Editor *ed, bool held);
/* Pressão da caneta para os próximos eventos do ponteiro; fora de 0..1 ou NaN vira 1. */
void editor_set_pressure(Editor *ed, float pressure);
/* Atalhos, troca de ferramenta, D/X, [ / ] e setas. true se a tecla foi usada. */
bool editor_key(Editor *ed, int key, int mods);
/* Só a ferramenta ativa: true se ela usou a tecla. */
bool editor_tool_key(Editor *ed, int key, int mods);
void editor_overlays(const Editor *ed, OverlayList *out);
/* Grava a alteração contínua pendente (chamar quando o botão do mouse estiver solto). */
void editor_flush_pending(Editor *ed);

/* ---- mensagens ---- */
void editor_status(Editor *ed, const char *fmt, ...);
void editor_message(Editor *ed, const char *fmt, ...);
/* false (e avisa na barra de status) se os pixels da camada ativa não puderem ser
 * alterados: camada bloqueada ou camada de texto ainda não rasterizada. */
bool editor_require_unlocked(Editor *ed);
/* Só o bloqueio: mover a camada vale também para camadas de texto. */
bool editor_require_movable(Editor *ed);
void editor_set_tool(Editor *ed, ToolId tool);
/* Abandona o que a ferramenta ativa tiver em construção entre cliques (ToolOps.deactivate). */
void editor_tool_reset(Editor *ed);
PxBrush *editor_brush(Editor *ed, ToolId tool); /* NULL se a ferramenta não pinta */

/* ---- pincel do histórico, pontas e padrões (editor_library.c, especificacao/19) ---- */
/* Estado do histórico (índice) de onde o pincel do histórico pinta. */
bool editor_set_history_source(Editor *ed, int index);
/* Retém a ponta; devolve o número dela (1..) ou 0 com a biblioteca cheia. */
int editor_tip_add(Editor *ed, PxMask *tip);
/* Remove; pincéis que usavam a ponta voltam à redonda. */
bool editor_tip_remove(Editor *ed, int number);
/* Ponta nova a partir da imagem visível na seleção (ou na tela); vira a ponta da ferramenta. */
int editor_define_tip(Editor *ed);
/* Ponta do pincel em uso (NULL = redonda). */
PxMask *editor_tip_for(const Editor *ed, const PxBrush *brush);
/* Retém o padrão; devolve o índice dele ou -1 com a biblioteca cheia. */
int editor_pattern_add(Editor *ed, PxRaster *pattern, const char *name);
bool editor_pattern_remove(Editor *ed, int index);
/* Padrão novo com a imagem visível no retângulo da seleção (ou a tela); vira o padrão em uso. */
int editor_define_pattern(Editor *ed, const char *name);
/* Padrão em uso (NULL se a biblioteca estiver vazia). */
PxRaster *editor_pattern(const Editor *ed);

/* ---- hospedeiro (com proteção contra funções ausentes) ---- */
bool editor_host_choose_file(Editor *ed, EdFileKind kind, const char *suggested, char *out, size_t out_size);
void editor_host_dialog(Editor *ed, EdDialog dialog);
void editor_host_preferences_changed(Editor *ed);
void editor_host_quit(Editor *ed);

#endif
