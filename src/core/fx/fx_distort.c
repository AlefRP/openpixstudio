/*
 * fx_distort.c — distorções. Todas funcionam "de trás para frente": para cada
 * pixel do resultado, calcula-se de onde ele vem na imagem original e lê-se
 * aquele ponto com interpolação bilinear.
 */
#include "fx_common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* De onde vem o pixel (x, y) do resultado: preenche (*sx, *sy). */
typedef void (*SourceFn)(const void *ctx, float x, float y, float *sx, float *sy);

static void remap(const PxRaster *src, PxRaster *dst, SourceFn source, const void *ctx, FxEdge edge) {
    const int w = src->width, h = src->height;
    float *buf = fx_to_premultiplied(src);
    float *out = px_malloc((size_t)w * (size_t)h * 4u * sizeof(float));
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float sx, sy;
            source(ctx, (float)x + 0.5f, (float)y + 0.5f, &sx, &sy);
            fx_sample(buf, w, h, sx, sy, edge, out + ((size_t)y * w + x) * 4u);
        }
    }
    fx_from_premultiplied(out, dst);
    free(out);
    free(buf);
}

/* Centro e raio do maior círculo que cabe na imagem. */
typedef struct Radial {
    float cx, cy, radius;
    float strength;
} Radial;

static Radial radial_for(const PxRaster *src, float strength) {
    Radial r;
    r.cx = (float)src->width * 0.5f;
    r.cy = (float)src->height * 0.5f;
    r.radius = px_maxf(1.0f, (float)px_mini(src->width, src->height) * 0.5f);
    r.strength = strength;
    return r;
}

/* ---------------------------------------------------------------------------
 * Redemoinho: gira a imagem, mais no centro e nada na borda do círculo.
 * ------------------------------------------------------------------------- */

enum { TW_ANGLE };

static void twirl_source(const void *ctx, float x, float y, float *sx, float *sy) {
    const Radial *r = ctx;
    float dx = x - r->cx, dy = y - r->cy;
    float dist = sqrtf(dx * dx + dy * dy) / r->radius;
    if (dist >= 1.0f) {
        *sx = x;
        *sy = y;
        return;
    }
    float fall = 1.0f - dist;
    float angle = r->strength * fall * fall;
    float c = cosf(angle), s = sinf(angle);
    *sx = r->cx + dx * c - dy * s;
    *sy = r->cy + dx * s + dy * c;
}

static void twirl(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    Radial r = radial_for(src, e->v[TW_ANGLE] * (float)M_PI / 180.0f);
    remap(src, dst, twirl_source, &r, FX_EDGE_CLAMP);
}

const PxEffectInfo px_fx_twirl = {
    .id = "twirl",
    .name = "Redemoinho",
    .group = PX_FXG_DISTORT,
    .run = twirl,
    .param_count = 1,
    .params = {{"angle", "Ângulo", PX_PARAM_INT, -999, 999, 90, 1, "°", NULL}},
};

/* ---------------------------------------------------------------------------
 * Pinçar/Esferizar: valores positivos apertam a imagem para o centro; negativos
 * a incham como numa esfera.
 * ------------------------------------------------------------------------- */

enum { PN_AMOUNT };

static void pinch_source(const void *ctx, float x, float y, float *sx, float *sy) {
    const Radial *r = ctx;
    float dx = x - r->cx, dy = y - r->cy;
    float dist = sqrtf(dx * dx + dy * dy) / r->radius;
    if (dist >= 1.0f || dist <= 1e-6f) {
        *sx = x;
        *sy = y;
        return;
    }
    /* r->strength é o expoente: < 1 lê de mais longe (aperta), > 1 lê de mais perto (incha) */
    float scale = powf(dist, r->strength - 1.0f);
    *sx = r->cx + dx * scale;
    *sy = r->cy + dy * scale;
}

static void pinch(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float amount = px_clampf(e->v[PN_AMOUNT], -100.0f, 100.0f) / 100.0f;
    Radial r = radial_for(src, powf(2.0f, -1.5f * amount));
    remap(src, dst, pinch_source, &r, FX_EDGE_CLAMP);
}

const PxEffectInfo px_fx_pinch = {
    .id = "pinch",
    .name = "Pinçar/Esferizar",
    .group = PX_FXG_DISTORT,
    .run = pinch,
    .param_count = 1,
    .params = {{"amount", "Intensidade (− esferiza, + pinça)", PX_PARAM_INT, -100, 100, 50, 1, "%", NULL}},
};

/* ---------------------------------------------------------------------------
 * Ondas
 * ------------------------------------------------------------------------- */

enum { WV_AMPLITUDE, WV_WAVELENGTH, WV_DIRECTION };

typedef struct Wave {
    float amplitude, frequency;
    bool horizontal, vertical;
} Wave;

static void wave_source(const void *ctx, float x, float y, float *sx, float *sy) {
    const Wave *w = ctx;
    *sx = x + (w->horizontal ? w->amplitude * sinf(y * w->frequency) : 0.0f);
    *sy = y + (w->vertical ? w->amplitude * sinf(x * w->frequency) : 0.0f);
}

static void wave(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    Wave w;
    w.amplitude = px_clampf(e->v[WV_AMPLITUDE], 0.0f, 200.0f);
    w.frequency = 2.0f * (float)M_PI / px_clampf(e->v[WV_WAVELENGTH], 4.0f, 999.0f);
    int direction = (int)e->v[WV_DIRECTION];
    w.horizontal = direction != 1;
    w.vertical = direction != 0;
    remap(src, dst, wave_source, &w, FX_EDGE_CLAMP);
}

const PxEffectInfo px_fx_wave = {
    .id = "wave",
    .name = "Ondas",
    .group = PX_FXG_DISTORT,
    .run = wave,
    .param_count = 3,
    .params = {{"amplitude", "Amplitude", PX_PARAM_INT, 0, 200, 10, 1, "px", NULL},
               {"wavelength", "Comprimento de onda", PX_PARAM_INT, 4, 999, 80, 1, "px", NULL},
               {"direction", "Direção", PX_PARAM_CHOICE, 0, 2, 2, 1, "", "Horizontal|Vertical|Ambas"}},
};

/* ---------------------------------------------------------------------------
 * Deslocamento: move a imagem por um número inteiro de pixels (cópia exata).
 * Com "Repetir" serve para conferir a emenda de texturas ladrilháveis.
 * ------------------------------------------------------------------------- */

enum { OF_DX, OF_DY, OF_EDGES };

static void offset(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    int dx = (int)lroundf(e->v[OF_DX]), dy = (int)lroundf(e->v[OF_DY]);
    int edges = (int)e->v[OF_EDGES]; /* 0 repetir como ladrilho, 1 transparente, 2 repetir a borda */
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int sx = x - dx, sy = y - dy;
            uint8_t *d = px_raster_at(dst, x, y);
            if (edges == 0) {
                sx = ((sx % w) + w) % w;
                sy = ((sy % h) + h) % h;
            } else if (edges == 2) {
                sx = px_clampi(sx, 0, w - 1);
                sy = px_clampi(sy, 0, h - 1);
            } else if (sx < 0 || sy < 0 || sx >= w || sy >= h) {
                memset(d, 0, 4);
                continue;
            }
            memcpy(d, px_raster_at(src, sx, sy), 4);
        }
    }
}

const PxEffectInfo px_fx_offset = {
    .id = "offset",
    .name = "Deslocamento",
    .group = PX_FXG_OTHER,
    .run = offset,
    .param_count = 3,
    .params = {{"dx", "Horizontal", PX_PARAM_INT, -8192, 8192, 0, 1, "px", NULL},
               {"dy", "Vertical", PX_PARAM_INT, -8192, 8192, 0, 1, "px", NULL},
               {"edges", "Áreas vazias", PX_PARAM_CHOICE, 0, 2, 0, 1, "",
                "Repetir como ladrilho|Transparente|Repetir a borda"}},
};

/* ---------------------------------------------------------------------------
 * Leva 4 (especificacao/22): Coordenadas polares, Ondulação, Cisalhamento,
 * Esferizar e Ziguezague.
 * ------------------------------------------------------------------------- */

/* Centro e semieixos da imagem: o mapeamento polar ocupa a elipse inscrita. */
typedef struct Polar {
    float cx, cy, rx, ry, w, h;
    int mode;
} Polar;

static void polar_source(const void *ctx, float x, float y, float *sx, float *sy) {
    const Polar *p = ctx;
    if (p->mode == 0) { /* retangular para polar: a borda de cima vai para o centro */
        float dx = (x - p->cx) / p->rx, dy = (y - p->cy) / p->ry;
        float turns = atan2f(dx, -dy) / (2.0f * (float)M_PI); /* a partir do meio-dia, horário */
        if (turns < 0.0f) turns += 1.0f;
        *sx = turns * p->w;
        *sy = sqrtf(dx * dx + dy * dy) * p->h;
    } else { /* polar para retangular: cada coluna é um ângulo, cada linha um raio */
        float angle = x / p->w * 2.0f * (float)M_PI, radius = y / p->h;
        *sx = p->cx + radius * p->rx * sinf(angle);
        *sy = p->cy - radius * p->ry * cosf(angle);
    }
}

static void polar_coordinates(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    Polar p = {(float)src->width * 0.5f, (float)src->height * 0.5f, px_maxf(0.5f, (float)src->width * 0.5f),
               px_maxf(0.5f, (float)src->height * 0.5f), (float)src->width, (float)src->height,
               px_clampi((int)lroundf(e->v[0]), 0, 1)};
    remap(src, dst, polar_source, &p, FX_EDGE_CLAMP);
}

const PxEffectInfo px_fx_polar_coordinates = {
    .id = "polar_coordinates",
    .name = "Coordenadas polares",
    .group = PX_FXG_DISTORT,
    .run = polar_coordinates,
    .param_count = 1,
    .params = {{"mode", "Conversão", PX_PARAM_CHOICE, 0, 1, 0, 1, "",
                "Retangular para polar|Polar para retangular"}},
};

/* Ondulação: senoide cruzada, comprimento de onda pelo tamanho. */
enum { RP_AMOUNT, RP_SIZE };

static void ripple_source(const void *ctx, float x, float y, float *sx, float *sy) {
    const Wave *w = ctx;
    *sx = x + w->amplitude * sinf(y * w->frequency);
    *sy = y + w->amplitude * sinf(x * w->frequency);
}

static void ripple(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    static const float wavelength[3] = {8.0f, 16.0f, 32.0f};
    float lambda = wavelength[px_clampi((int)lroundf(e->v[RP_SIZE]), 0, 2)];
    Wave w = {px_clampf(e->v[RP_AMOUNT], -999.0f, 999.0f) / 100.0f * lambda * 0.25f, 2.0f * (float)M_PI / lambda,
              true, true};
    if (w.amplitude == 0.0f) {
        fx_copy(src, dst);
        return;
    }
    remap(src, dst, ripple_source, &w, FX_EDGE_CLAMP);
}

const PxEffectInfo px_fx_ripple = {
    .id = "ripple",
    .name = "Ondulação",
    .group = PX_FXG_DISTORT,
    .run = ripple,
    .param_count = 2,
    .params = {{"amount", "Quantidade", PX_PARAM_INT, -999, 999, 100, 1, "%", NULL},
               {"size", "Tamanho", PX_PARAM_CHOICE, 0, 2, 1, 1, "", "Pequena|Média|Grande"}},
};

/* Cisalhamento: cada linha anda na horizontal por uma parábola de y. */
enum { SH_CURVE, SH_UNDEFINED };

typedef struct Shear {
    float amount, h;
} Shear;

static void shear_source(const void *ctx, float x, float y, float *sx, float *sy) {
    const Shear *s = ctx;
    float t = 2.0f * y / s->h - 1.0f;
    *sx = x - s->amount * (1.0f - t * t);
    *sy = y;
}

static void shear(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    Shear s = {px_clampf(e->v[SH_CURVE], -100.0f, 100.0f) / 100.0f * (float)src->width * 0.5f,
               px_maxf(1.0f, (float)src->height)};
    if (s.amount == 0.0f) {
        fx_copy(src, dst);
        return;
    }
    remap(src, dst, shear_source, &s, (int)lroundf(e->v[SH_UNDEFINED]) == 0 ? FX_EDGE_WRAP : FX_EDGE_CLAMP);
}

const PxEffectInfo px_fx_shear = {
    .id = "shear",
    .name = "Cisalhamento",
    .group = PX_FXG_DISTORT,
    .run = shear,
    .param_count = 2,
    .params = {{"curve", "Curvatura", PX_PARAM_INT, -100, 100, 50, 1, "", NULL},
               {"undefined", "Áreas indefinidas", PX_PARAM_CHOICE, 0, 1, 0, 1, "", "Dar a volta|Repetir a borda"}},
};

/* Esferizar: projeção de um hemisfério no círculo (ou na faixa) inscrito. */
enum { SP_AMOUNT, SP_MODE };

typedef struct Sphere {
    float cx, cy, rx, ry, amount;
    int mode;
} Sphere;

/* Raio de origem (0..1) do raio de destino r (0..1). */
static float sphere_radius(float r, float q) {
    if (q > 0.0f) return r + q * (2.0f / (float)M_PI * asinf(r) - r);
    return r - q * (sinf(r * (float)M_PI * 0.5f) - r);
}

static void spherize_source(const void *ctx, float x, float y, float *sx, float *sy) {
    const Sphere *s = ctx;
    float dx = (x - s->cx) / s->rx, dy = (y - s->cy) / s->ry;
    if (s->mode == 1) dy = 0.0f;
    if (s->mode == 2) dx = 0.0f;
    float r = sqrtf(dx * dx + dy * dy);
    *sx = x;
    *sy = y;
    if (r >= 1.0f || r <= 1e-6f) return;
    float k = sphere_radius(r, s->amount) / r;
    if (s->mode != 2) *sx = s->cx + dx * k * s->rx;
    if (s->mode != 1) *sy = s->cy + dy * k * s->ry;
}

static void spherize(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    Sphere s;
    s.mode = px_clampi((int)lroundf(e->v[SP_MODE]), 0, 2);
    s.cx = (float)src->width * 0.5f;
    s.cy = (float)src->height * 0.5f;
    float radius = px_maxf(0.5f, (float)px_mini(src->width, src->height) * 0.5f);
    s.rx = s.mode == 0 ? radius : px_maxf(0.5f, s.cx); /* faixa: a largura (ou a altura) toda */
    s.ry = s.mode == 0 ? radius : px_maxf(0.5f, s.cy);
    s.amount = px_clampf(e->v[SP_AMOUNT], -100.0f, 100.0f) / 100.0f;
    if (s.amount == 0.0f) {
        fx_copy(src, dst);
        return;
    }
    remap(src, dst, spherize_source, &s, FX_EDGE_CLAMP);
}

const PxEffectInfo px_fx_spherize = {
    .id = "spherize",
    .name = "Esferizar",
    .group = PX_FXG_DISTORT,
    .run = spherize,
    .param_count = 2,
    .params = {{"amount", "Quantidade", PX_PARAM_INT, -100, 100, 100, 1, "%", NULL},
               {"mode", "Modo", PX_PARAM_CHOICE, 0, 2, 0, 1, "", "Normal|Só horizontal|Só vertical"}},
};

/* Ziguezague: ondas concêntricas que giram, empurram para fora ou os dois. */
enum { ZZ_AMOUNT, ZZ_RIDGES, ZZ_STYLE };

typedef struct Zigzag {
    Radial r;
    float ridges;
    int style;
} Zigzag;

static void zigzag_source(const void *ctx, float x, float y, float *sx, float *sy) {
    const Zigzag *z = ctx;
    float dx = x - z->r.cx, dy = y - z->r.cy, dist = sqrtf(dx * dx + dy * dy) / z->r.radius;
    *sx = x;
    *sy = y;
    if (dist >= 1.0f || dist <= 1e-6f) return;
    float wave = sinf(dist * z->ridges * (float)M_PI) * (1.0f - dist);
    float angle = z->style != 1 ? z->r.strength * wave * (float)M_PI * (z->style == 2 ? 0.125f : 0.25f) : 0.0f;
    float push = z->style != 0 ? 1.0f + z->r.strength * wave * 0.15f : 1.0f;
    float c = cosf(angle) * push, s = sinf(angle) * push;
    *sx = z->r.cx + dx * c - dy * s;
    *sy = z->r.cy + dx * s + dy * c;
}

static void zigzag(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    Zigzag z;
    z.r = radial_for(src, px_clampf(e->v[ZZ_AMOUNT], -100.0f, 100.0f) / 100.0f);
    z.ridges = px_clampf(e->v[ZZ_RIDGES], 0.0f, 20.0f);
    z.style = px_clampi((int)lroundf(e->v[ZZ_STYLE]), 0, 2);
    if (z.r.strength == 0.0f || z.ridges == 0.0f) {
        fx_copy(src, dst);
        return;
    }
    remap(src, dst, zigzag_source, &z, FX_EDGE_CLAMP);
}

const PxEffectInfo px_fx_zigzag = {
    .id = "zigzag",
    .name = "Ziguezague",
    .group = PX_FXG_DISTORT,
    .run = zigzag,
    .param_count = 3,
    .params = {{"amount", "Quantidade", PX_PARAM_INT, -100, 100, 10, 1, "", NULL},
               {"ridges", "Ondas", PX_PARAM_INT, 0, 20, 5, 1, "", NULL},
               {"style", "Estilo", PX_PARAM_CHOICE, 0, 2, 2, 1, "",
                "Em volta do centro|Para fora do centro|Ondas de lago"}},
};
