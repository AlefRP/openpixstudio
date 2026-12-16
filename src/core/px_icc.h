/*
 * px_icc.h — perfis de cor ICC embutidos em imagens (especificacao/30).
 *
 * Lê perfis de matriz e curvas (RGB com rXYZ/gXYZ/bXYZ e rTRC/gTRC/bTRC) e de tons de
 * cinza (kTRC), versões 2 e 4 da especificação ICC.1 [P], e converte os pixels para sRGB
 * na abertura do arquivo, pela conexão XYZ D50 do próprio formato. Perfis com tabelas
 * (A2B0, CMYK, Lab, dispositivo de saída sem matriz) não são convertidos: o motivo fica
 * no relatório e as cores entram como estão.
 */
#ifndef PX_ICC_H
#define PX_ICC_H

#include "px_document.h"

#define PX_ICC_NAME_MAX 64
#define PX_ICC_MAX_BYTES ((size_t)16 << 20) /* perfis de matriz têm poucos KB; os de tabela, até alguns MB */
#define PX_ICC_CURVE_MAX 65536               /* entradas de uma curva `curv` */

typedef struct PxIccCurve {
    int kind;         /* 0 = tabela (count entradas, count ≥ 2), 1 = paramétrica */
    int function;     /* `para`: 0..4 */
    float params[7];  /* g, a, b, c, d, e, f */
    int count;
    float *table;     /* tabela 0..1, alocada */
} PxIccCurve;

typedef struct PxIcc {
    bool gray;                /* kTRC: a mesma curva nos três canais, sem matriz */
    double matrix[9];         /* RGB linear → XYZ D50, linhas X, Y, Z; colunas r, g, b */
    PxIccCurve curve[3];      /* r, g, b (cinza: só a primeira) */
    char name[PX_ICC_NAME_MAX]; /* descrição do perfil (desc/mluc) em UTF-8; pode ser vazia */
} PxIcc;

/* Resultado da abertura, para a barra de status. */
typedef enum PxColorStatus {
    PX_COLOR_NONE,        /* sem perfil embutido */
    PX_COLOR_SRGB,        /* perfil equivalente a sRGB: nada a fazer */
    PX_COLOR_CONVERTED,   /* convertido para sRGB */
    PX_COLOR_UNSUPPORTED, /* perfil válido de um tipo que não convertemos */
    PX_COLOR_INVALID      /* perfil danificado: ignorado */
} PxColorStatus;

typedef struct PxColorReport {
    PxColorStatus status;
    char name[PX_ICC_NAME_MAX];
    bool depth_reduced; /* arquivo de 16 bits por canal lido em 8 (preenchido pelo leitor, depois do perfil) */
} PxColorReport;

/*
 * Perfil a partir dos bytes. NULL com o motivo em err; *unsupported diz se o perfil é
 * válido mas de um tipo sem conversão (CMYK, Lab, só tabelas). name recebe a descrição
 * mesmo nesse caso (pode ser NULL).
 */
PxIcc *px_icc_parse(const uint8_t *data, size_t size, bool *unsupported, char *name, size_t name_size, char *err,
                    size_t err_size);
void px_icc_free(PxIcc *icc);

/* Curva do perfil em x ∈ [0, 1]; o resultado fica em [0, 1]. */
float px_icc_curve_eval(const PxIccCurve *c, float x);
/* Matriz próxima da de sRGB (D50) e curvas a menos de meio nível de 8 bits da curva sRGB. */
bool px_icc_is_srgb(const PxIcc *icc);
/* Cor 8 bits do perfil → sRGB 8 bits (alfa intacto). */
PxColor8 px_icc_convert_color(const PxIcc *icc, PxColor8 c);
/* Converte o raster no lugar (o chamador garante que ele não é compartilhado). */
void px_icc_convert_raster(const PxIcc *icc, PxRaster *r);

/*
 * Aplica o perfil embutido ao documento recém-aberto: rasters das camadas e cores das
 * camadas de preenchimento e de forma. data pode ser NULL (sem perfil). Sempre preenche
 * report; o documento só muda com PX_COLOR_CONVERTED.
 */
void px_icc_apply_embedded(PxDocument *d, const uint8_t *data, size_t size, PxColorReport *report);
/* Frase da barra de status (vazia para NONE e SRGB sem redução de profundidade). */
void px_color_report_text(const PxColorReport *r, char *out, size_t size);

#endif
