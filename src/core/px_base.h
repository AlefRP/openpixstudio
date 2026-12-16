/*
 * px_base.h — tipos e utilidades usados em todo o núcleo do OpenPix Studio.
 *
 * Convenções do núcleo (ver especificacao/01-arquitetura.md):
 *   - pixels RGBA de 8 bits, alfa NÃO pré-multiplicado, linhas contíguas;
 *   - cálculos em float normalizado 0..1;
 *   - funções com prefixo px_, tipos com prefixo Px.
 */
#ifndef PX_BASE_H
#define PX_BASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Nome do produto nas mensagens ao usuário (código: "openpixstudio"; prefixo C "px_" de "Pix"). */
#define PX_APP_NAME "OpenPix Studio"

/* Maior lado aceito para documentos e camadas. Acima da textura OpenGL comum
 * (16384); o canvas GPU desenha imagens grandes em blocos e mantém os produtos
 * largura * altura * 4 dentro do inteiro de 32 bits (1,6 GB por raster). */
#define PX_MAX_DIM 20000
/* Uma camada pode ficar fora do documento, mas só até aqui: a aritmética de
 * retângulos (x + largura) continua longe do limite de int. Vale para o editor e para arquivos. */
#define PX_LAYER_OFFSET_LIMIT (PX_MAX_DIM * 16)

#define PX_ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

/* Retângulo em pixels: canto (x, y) e tamanho (w, h). Fim exclusivo: x + w. */
typedef struct PxRect {
    int x, y, w, h;
} PxRect;

/* Cor de 8 bits por canal, alfa não pré-multiplicado. */
typedef struct PxColor8 {
    uint8_t r, g, b, a;
} PxColor8;

static inline PxRect px_rect(int x, int y, int w, int h) {
    PxRect r = {x, y, w, h};
    return r;
}

static inline PxColor8 px_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    PxColor8 c = {r, g, b, a};
    return c;
}

static inline bool px_rect_is_empty(PxRect r) { return r.w <= 0 || r.h <= 0; }

static inline bool px_rect_contains(PxRect r, int x, int y) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

PxRect px_rect_intersect(PxRect a, PxRect b);
/* União que ignora retângulos vazios. */
PxRect px_rect_union(PxRect a, PxRect b);
/* Retângulo normalizado entre dois cantos quaisquer (fim exclusivo). */
PxRect px_rect_from_corners(int x0, int y0, int x1, int y1);

static inline int px_mini(int a, int b) { return a < b ? a : b; }
static inline int px_maxi(int a, int b) { return a > b ? a : b; }
static inline int px_clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float px_minf(float a, float b) { return a < b ? a : b; }
static inline float px_maxf(float a, float b) { return a > b ? a : b; }
/* NaN vira o limite inferior: a comparação é escrita para falhar "para baixo", e assim
 * um valor inválido nunca chega a um pixel, a um parâmetro guardado ou ao arquivo. */
static inline float px_clampf(float v, float lo, float hi) { return v > lo ? (v > hi ? hi : v) : lo; }
static inline float px_clamp01(float v) { return v > 0.0f ? (v > 1.0f ? 1.0f : v) : 0.0f; }

/* Conversões entre 8 bits e float normalizado (arredonda ao mais próximo). */
static inline float px_unit(uint8_t v) { return (float)v * (1.0f / 255.0f); }
static inline uint8_t px_byte(float v) { return (uint8_t)(px_clamp01(v) * 255.0f + 0.5f); }

/*
 * Ruído determinístico: o mesmo (x, y, semente) sempre dá o mesmo número.
 * Usado no modo Dissolver e no filtro de ruído, para que a prévia não "ferva".
 */
static inline uint32_t px_hash3(uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t h = x * 0x8da6b343u ^ y * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

/* Número em [0, 1). */
static inline float px_noise01(int x, int y, uint32_t seed) {
    return (float)(px_hash3((uint32_t)x, (uint32_t)y, seed) >> 8) * (1.0f / 16777216.0f);
}

/*
 * Alocação: em falta de memória o programa termina com mensagem — de propósito.
 * C não tem exceções e os buffers de trabalho são pequenos; seguir adiante sem
 * memória seria pior que terminar. Documentos grandes são limitados por
 * PX_MAX_DIM e a fronteira de arquivos (io/) confere px_budget_allows antes de
 * alocar: abrir ou exportar um arquivo gigante é recusado com erro limpo,
 * nunca aborta por falta de memória.
 */
void *px_malloc(size_t size);
void *px_calloc(size_t count, size_t size);
void *px_realloc(void *ptr, size_t size);

/* Copia texto garantindo o terminador, mesmo se truncar. */
void px_strlcpy(char *dst, const char *src, size_t dst_size);

/*
 * Texto imutável com contagem de referências. Como os rasters, pode ser
 * compartilhado entre o documento e os estados do histórico sem cópia.
 */
typedef struct PxBlob {
    int refcount;
    size_t size; /* bytes, sem contar o terminador */
    char *text;  /* sempre terminado em '\0' */
} PxBlob;

PxBlob *px_blob_new(const char *text); /* NULL se text for NULL */
PxBlob *px_blob_retain(PxBlob *b);     /* aceita NULL */
void px_blob_release(PxBlob *b);       /* aceita NULL */

#endif
