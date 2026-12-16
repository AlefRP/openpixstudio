/*
 * px_psd.h — Photoshop (.psd e .psb) com camadas.
 * Implementado a partir da especificação pública "Adobe Photoshop File Formats
 * Specification" [P]; não deriva de material de engenharia reversa.
 *
 * Leitura: RGB e tons de cinza, 8 ou 16 bits por canal (16 vira 8). Camadas de
 * pixels com nome, opacidade, visibilidade, modo, recorte, bloqueio e máscara;
 * grupos; camadas de cor sólida, com ou sem máscara vetorial (viram camadas de
 * preenchimento ou de forma). Compressão RAW, RLE e ZIP (com ou sem predição).
 * Sem camadas, abre a imagem composta. Canais alfa extras viram canais do documento.
 *
 * Gravação: PSD RGB de 8 ou 16 bits por canal com camadas (RLE) e a imagem
 * composta, para que visualizadores sem suporte a camadas mostrem o resultado
 * certo. Em 16 bits as camadas vão no bloco Lr16 e cada valor v de 8 bits vira
 * v·257 (a edição continua em 8 bits; 255 vira 65535).
 */
#ifndef PX_PSD_H
#define PX_PSD_H

#include "core/px_document.h"
#include "core/px_icc.h"

/* O que não teve equivalente exato. px_psd_report_text resume em português. */
typedef struct PxPsdReport {
    int skipped;          /* leitura: ajustes e camadas sem equivalente; gravação: camadas de ajuste */
    int rasterized;       /* gravação: texto, preenchimento, forma e objeto inteligente gravados como pixels */
    int styles_baked;     /* gravação: estilos de camada incorporados aos pixels */
    int styles_dropped;   /* gravação: estilos de grupo deixados de fora */
    int masks_dropped;    /* leitura: máscaras de grupo descartadas */
    bool merged_only;     /* leitura: arquivo sem camadas utilizáveis; veio a imagem composta */
    bool depth_reduced;   /* leitura: 16 bits por canal reduzidos a 8 */
    PxColorReport color;  /* leitura: perfil ICC (recurso 1039) convertido ou ignorado */
} PxPsdReport;

/* Documento do arquivo em memória; NULL com a mensagem em err. report pode ser NULL. */
PxDocument *px_psd_decode(const uint8_t *data, size_t size, PxPsdReport *report, char *err, size_t err_size);
PxDocument *px_psd_load(const char *path, PxPsdReport *report, char *err, size_t err_size);

/* PSD em memória (libere *out com free()). report pode ser NULL. */
bool px_psd_encode(const PxDocument *d, uint8_t **out, size_t *out_size, PxPsdReport *report, char *err,
                   size_t err_size);
/* Idem com 8 ou 16 bits por canal (outro valor falha). */
bool px_psd_encode_depth(const PxDocument *d, int depth, uint8_t **out, size_t *out_size, PxPsdReport *report,
                         char *err, size_t err_size);
/* Grava de forma atômica: uma falha no meio preserva o arquivo que já existia. */
bool px_psd_save(const PxDocument *d, const char *path, PxPsdReport *report, char *err, size_t err_size);
bool px_psd_save_depth(const PxDocument *d, int depth, const char *path, PxPsdReport *report, char *err,
                       size_t err_size);

/* .psd ou .psb */
bool px_psd_is_path(const char *path);

/* Frase curta sobre o relatório ("" se não houver nada a dizer). */
void px_psd_report_text(const PxPsdReport *r, bool saving, char *out, size_t size);

#endif
