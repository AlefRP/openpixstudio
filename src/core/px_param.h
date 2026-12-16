/*
 * px_param.h — descrição de um parâmetro editável.
 *
 * Ajustes, filtros, opções de ferramenta e comandos com diálogo descrevem seus
 * parâmetros com esta mesma estrutura. A interface lê a descrição e monta o
 * controle certo (deslizante, caixa, lista...) sem conhecer o efeito: para
 * acrescentar um filtro basta escrevê-lo no núcleo.
 *
 * Todo valor trafega como float. Cores usam 0xRRGGBB: um float de 32 bits tem
 * 24 bits de mantissa, então esse inteiro cabe sem perda.
 */
#ifndef PX_PARAM_H
#define PX_PARAM_H

#include "px_base.h"

typedef enum PxParamType {
    PX_PARAM_INT,    /* deslizante de inteiros */
    PX_PARAM_FLOAT,  /* deslizante decimal */
    PX_PARAM_BOOL,   /* caixa de seleção: 0 ou 1 */
    PX_PARAM_CHOICE, /* lista: o valor é o índice dentro de `choices` */
    PX_PARAM_ANGLE,  /* graus */
    PX_PARAM_COLOR   /* cor 0xRRGGBB */
} PxParamType;

typedef struct PxParam {
    const char *id;      /* identificador estável, em inglês (ex.: "radius") */
    const char *label;   /* rótulo para a interface (ex.: "Raio") */
    PxParamType type;
    float min, max, def;
    float step;          /* passo do controle; 0 = a interface escolhe */
    const char *unit;    /* "px", "%", "°" ou "" */
    const char *choices; /* PX_PARAM_CHOICE: opções separadas por '|' */
} PxParam;

/* Valor dentro dos limites do parâmetro; inteiros, caixas e listas são arredondados. */
float px_param_clamp(const PxParam *p, float value);
/* Nome do tipo para a interface: "int", "float", "bool", "choice", "angle", "color". */
const char *px_param_type_name(PxParamType type);

static inline float px_color_pack(PxColor8 c) {
    return (float)(((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.b);
}

static inline PxColor8 px_color_unpack(float packed) {
    uint32_t v = packed <= 0.0f ? 0u : (packed >= 16777215.0f ? 0xFFFFFFu : (uint32_t)(packed + 0.5f));
    return px_rgba((uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255);
}

#endif
