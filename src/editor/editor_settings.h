/*
 * editor_settings.h — as opções de ferramenta e de preferência, descritas uma vez.
 *
 * Cada opção tem nome (o que a interface e a automação usam), tipo, faixa e o campo
 * onde o valor fica. A ponte grava por esta tabela (qx_setting), o estado JSON lê por
 * ela e o catálogo a publica: mudar a faixa de uma opção é mudar uma linha.
 *
 * Opções que dependem da ferramenta ativa (tolerância, "contígua", "todas as
 * camadas", opacidade do preenchimento e amostra) escolhem o campo na hora; as
 * compartilhadas continuam sendo as da varinha, do balde e do conta-gotas.
 */
#ifndef PX_EDITOR_SETTINGS_H
#define PX_EDITOR_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>

#include "editor/editor.h"

typedef enum EdSettingKind { ED_SETTING_FLOAT, ED_SETTING_INT, ED_SETTING_BOOL } EdSettingKind;

typedef enum EdSettingSource {
    ED_SETTING_BRUSH, /* PxBrush da ferramenta ativa; NULL se ela não pinta */
    ED_SETTING_TOOL,  /* Editor.ts */
    ED_SETTING_PREFS  /* Editor.prefs */
} EdSettingSource;

typedef enum EdSettingVariant {
    ED_SETTING_PLAIN,        /* um campo só */
    ED_SETTING_TOLERANCE,    /* própria da ferramenta, ou a da varinha e do balde */
    ED_SETTING_CONTIGUOUS,   /* idem */
    ED_SETTING_ALL_LAYERS,   /* própria da ferramenta, ou a da varinha, do balde e do conta-gotas */
    ED_SETTING_FILL_OPACITY, /* borracha mágica, ou a do degradê e do balde */
    ED_SETTING_SAMPLE_ONCE,  /* substituição de cor ou borracha de fundo */
    ED_SETTING_TIP,          /* número da ponta: o máximo é a quantidade na biblioteca */
    ED_SETTING_PATTERN       /* índice do padrão: o máximo é a quantidade na biblioteca */
} EdSettingVariant;

typedef struct EdSettingInfo {
    const char *name;
    EdSettingKind kind;
    EdSettingSource source;
    EdSettingVariant variant;
    size_t offset;  /* campo na estrutura da fonte; ignorado quando a variante escolhe o campo */
    float min, max; /* faixa de clamp; o máximo de TIP e PATTERN vem da biblioteca */
    bool in_state;  /* aparece em "settings" no estado JSON */
} EdSettingInfo;

/* A tabela, na ordem em que o estado JSON publica as opções. */
const EdSettingInfo *ed_settings(int *count);
const EdSettingInfo *ed_setting_find(const char *name);
/* Grava a opção `name`; false se o nome é desconhecido, o valor não é finito ou a
 * ferramenta ativa não pinta (opções de pincel). O valor é limitado à faixa. */
bool ed_setting_set(Editor *ed, const char *name, float value);
/* Valor atual da opção, como o estado JSON o mostra. */
float ed_setting_get(Editor *ed, const EdSettingInfo *setting);

#endif
