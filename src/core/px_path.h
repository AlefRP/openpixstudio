/*
 * px_path.h — caminhos de curvas de Bézier cúbicas (especificacao/26).
 *
 * Um caminho é uma lista de subcaminhos; cada ponto guarda a âncora e as duas
 * alças (entrada e saída) em coordenadas absolutas. Alça igual à âncora = canto.
 * O caminho é imutável depois de pronto e tem contagem de referências: estados
 * do histórico o compartilham; mudar a geometria cria outro.
 *
 * Forma serializada (ABI, .opx e automação), toda em float:
 *   [regra, n_sub, (fechado, n_pontos, n_pontos × 6 valores)…]
 * regra 0 = não-zero, 1 = par-ímpar; ponto = x, y, entrada x, entrada y, saída x, saída y.
 */
#ifndef PX_PATH_H
#define PX_PATH_H

#include "px_base.h"
#include "px_mask.h"

#define PX_PATH_MAX_POINTS 65536
#define PX_PATH_MAX_SUBPATHS 4096
#define PX_PATH_POINT_VALUES 6
#define PX_PATH_MAX_VALUES (2 + 2 * PX_PATH_MAX_SUBPATHS + PX_PATH_POINT_VALUES * PX_PATH_MAX_POINTS)
#define PX_PATH_RECT_RADIUS_MAX 100000.0f

typedef enum PxPathRule { PX_PATH_NONZERO, PX_PATH_EVENODD } PxPathRule;

typedef struct PxPathPoint {
    float x, y;
    float in_x, in_y;   /* alça de entrada (vem do ponto anterior) */
    float out_x, out_y; /* alça de saída (vai para o próximo) */
} PxPathPoint;

typedef struct PxSubpath {
    int start, count;
    bool closed; /* no preenchimento todo subcaminho fecha; o traço respeita */
} PxSubpath;

typedef struct PxPath {
    int refs;
    PxPathRule rule;
    PxPathPoint *points;
    int count;
    PxSubpath *subs;
    int sub_count;
} PxPath;

PxPath *px_path_retain(PxPath *p);
void px_path_release(PxPath *p);

/* Monta a partir da forma serializada; NULL se algo estiver fora do contrato (contagem,
 * números não finitos, coordenada além de ±PX_LAYER_OFFSET_LIMIT, sobra no fim). */
PxPath *px_path_decode(const float *values, size_t count);
size_t px_path_encoded_size(const PxPath *p);
/* Escreve px_path_encoded_size(p) valores em out. */
void px_path_encode(const PxPath *p, float *out);
/* Mesma geometria e regra? (NULL só é igual a NULL) */
bool px_path_equal(const PxPath *a, const PxPath *b);

/* Formas prontas, um subcaminho fechado cada; NULL se a medida não servir. */
PxPath *px_path_rect(float x, float y, float w, float h, float radius);
PxPath *px_path_ellipse(float x, float y, float w, float h);
/* Polígono regular de `sides` lados em volta de (cx, cy); star > 0 recolhe os pontos
 * intermediários para star × raio a menos (estrela); angle em graus, 0 = ponta para cima. */
PxPath *px_path_polygon(float cx, float cy, float radius, int sides, float star, float angle);
/* Segmento com largura: um quadrilátero. */
PxPath *px_path_line(float x0, float y0, float x1, float y1, float width);

/* Cópia transformada por x' = a·x + c·y + e, y' = b·x + d·y + f (m = a, b, c, d, e, f).
 * NULL se o resultado sair da faixa de coordenadas. */
PxPath *px_path_transformed(const PxPath *p, const double m[6]);
PxPath *px_path_translated(const PxPath *p, double dx, double dy);
/* Cópia projetiva: (X, Y) = (m0 x + m1 y + m2, m3 x + m4 y + m5) / (m6 x + m7 y + m8), aplicada a
 * âncoras e alças (exata para afins, aproximação boa para perspectiva leve). NULL se algum ponto
 * for para trás do horizonte ou sair da faixa de coordenadas. */
PxPath *px_path_projected(const PxPath *p, const double m[9]);
/* Caixa dos pontos e alças (contém a curva): x0, y0, x1, y1. false sem pontos. */
bool px_path_bounds(const PxPath *p, float out[4]);

/*
 * Cobertura 0..255 do caminho em m, com o caminho deslocado por (ox, oy) no espaço da
 * máscara: centro de cada pixel com 4 subamostras verticais e cobertura horizontal
 * exata. Escreve todos os pixels de m.
 */
void px_path_fill_mask(const PxPath *p, PxMask *m, float ox, float oy);
/* O pixel que contém (x, y) tem alguma cobertura? */
bool px_path_contains(const PxPath *p, float x, float y);
/* Contorno achatado para desenho: pares de pontos (x0, y0, x1, y1) por segmento, só fechando os
 * subcaminhos fechados. Reaproveita *buf (capacidade *cap, em pontos); devolve quantos pontos. */
int px_path_outline(const PxPath *p, float **buf, int *cap);
/* Área coberta (soma da cobertura / 255), para testes e automação. */
double px_path_area_in(const PxPath *p, int width, int height);

#endif
