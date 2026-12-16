/* fx_render.c — filtros que geram imagem em vez de transformar a que existe. */
#include "fx_common.h"

#include <math.h>
#include <stdlib.h>

/* ---------------------------------------------------------------------------
 * Nuvens: ruído suave em várias escalas somadas (cada "oitava" tem o dobro do
 * detalhe e metade da força), colorido entre a cor da frente e a de fundo.
 * ------------------------------------------------------------------------- */

enum { CL_SCALE, CL_DETAIL, CL_SEED };

float fx_clouds_value(float x, float y, float scale, int octaves, uint32_t seed) {
    float sum = 0.0f, total = 0.0f, strength = 0.5f, frequency = 1.0f / scale;
    for (int o = 0; o < octaves; ++o) {
        sum += strength * fx_value_noise(x * frequency, y * frequency, seed + (uint32_t)o * 101u);
        total += strength;
        strength *= 0.5f;
        frequency *= 2.0f;
    }
    return px_clamp01((sum / total - 0.5f) * 1.8f + 0.5f); /* um pouco mais de contraste */
}

static void clouds(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float scale = px_clampf(e->v[CL_SCALE], 8.0f, 2048.0f);
    int octaves = px_clampi((int)lroundf(e->v[CL_DETAIL]), 1, 8);
    uint32_t seed = (uint32_t)px_clampf(e->v[CL_SEED], 0.0f, 99999.0f) * 2654435761u + e->seed;
    float c0[3] = {px_unit(e->fg.r), px_unit(e->fg.g), px_unit(e->fg.b)};
    float c1[3] = {px_unit(e->bg.r), px_unit(e->bg.g), px_unit(e->bg.b)};
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            float t = fx_clouds_value((float)x, (float)y, scale, octaves, seed);
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) d[c] = px_byte(c0[c] + (c1[c] - c0[c]) * t);
            d[3] = 255;
        }
    }
}

const PxEffectInfo px_fx_clouds = {
    .id = "clouds",
    .name = "Nuvens",
    .group = PX_FXG_RENDER,
    .run = clouds,
    .uses_colors = true,
    .param_count = 3,
    .params = {{"scale", "Escala", PX_PARAM_INT, 8, 2048, 160, 1, "px", NULL},
               {"detail", "Detalhe", PX_PARAM_INT, 1, 8, 6, 1, "", NULL},
               {"seed", "Variação", PX_PARAM_INT, 0, 9999, 1, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Leva 4 (especificacao/22): Nuvens por diferença, Fibras, Reflexo de lente e
 * Efeitos de iluminação.
 * ------------------------------------------------------------------------- */

static void difference_clouds(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float scale = px_clampf(e->v[CL_SCALE], 8.0f, 2048.0f);
    int octaves = px_clampi((int)lroundf(e->v[CL_DETAIL]), 1, 8);
    uint32_t seed = (uint32_t)px_clampf(e->v[CL_SEED], 0.0f, 99999.0f) * 2654435761u + e->seed;
    float c0[3] = {px_unit(e->fg.r), px_unit(e->fg.g), px_unit(e->fg.b)};
    float c1[3] = {px_unit(e->bg.r), px_unit(e->bg.g), px_unit(e->bg.b)};
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            float t = fx_clouds_value((float)x, (float)y, scale, octaves, seed);
            const uint8_t *s = px_raster_at(src, x, y);
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) d[c] = px_byte(fabsf(px_unit(s[c]) - (c0[c] + (c1[c] - c0[c]) * t)));
            d[3] = s[3];
        }
    }
}

const PxEffectInfo px_fx_difference_clouds = {
    .id = "difference_clouds",
    .name = "Nuvens por diferença",
    .group = PX_FXG_RENDER,
    .run = difference_clouds,
    .uses_colors = true,
    .param_count = 3,
    .params = {{"scale", "Escala", PX_PARAM_INT, 8, 2048, 160, 1, "px", NULL},
               {"detail", "Detalhe", PX_PARAM_INT, 1, 8, 6, 1, "", NULL},
               {"seed", "Variação", PX_PARAM_INT, 0, 9999, 1, 1, "", NULL}},
};

/* Fibras: ruído esticado na vertical; a variação aperta as fibras na horizontal. */
enum { FB_VARIANCE, FB_STRENGTH };

static void fibers(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float fx = px_clampf(e->v[FB_VARIANCE], 1.0f, 64.0f) / 24.0f;
    float fy = 1.0f / (px_clampf(e->v[FB_STRENGTH], 1.0f, 64.0f) * 6.0f);
    uint32_t seed = e->seed * 2246822519u + 77u;
    float c0[3] = {px_unit(e->fg.r), px_unit(e->fg.g), px_unit(e->fg.b)};
    float c1[3] = {px_unit(e->bg.r), px_unit(e->bg.g), px_unit(e->bg.b)};
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            float t = 0.65f * fx_value_noise((float)x * fx, (float)y * fy, seed) +
                      0.35f * fx_value_noise((float)x * fx * 2.7f, (float)y * fy * 2.0f, seed + 31u);
            t = px_clamp01((t - 0.5f) * 2.2f + 0.5f);
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) d[c] = px_byte(c0[c] + (c1[c] - c0[c]) * t);
            d[3] = 255;
        }
    }
}

const PxEffectInfo px_fx_fibers = {
    .id = "fibers",
    .name = "Fibras",
    .group = PX_FXG_RENDER,
    .run = fibers,
    .uses_colors = true,
    .param_count = 2,
    .params = {{"variance", "Variação", PX_PARAM_INT, 1, 64, 16, 1, "", NULL},
               {"strength", "Intensidade", PX_PARAM_INT, 1, 64, 4, 1, "", NULL}},
};

/*
 * Reflexo de lente: brilho central, anel, raios e reflexos secundários ao longo
 * da reta do brilho ao centro da imagem; a luz é somada em modo Tela.
 */
enum { LF_BRIGHTNESS, LF_X, LF_Y, LF_LENS };

typedef struct FlareGhost {
    float t, radius, strength, tint[3];
} FlareGhost;

static void lens_flare(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height, lens = px_clampi((int)lroundf(e->v[LF_LENS]), 0, 3);
    const float gain = px_clampf(e->v[LF_BRIGHTNESS], 10.0f, 300.0f) / 100.0f;
    const float fx = px_clamp01(e->v[LF_X] / 100.0f) * (float)w, fy = px_clamp01(e->v[LF_Y] / 100.0f) * (float)h;
    const float size = px_maxf(8.0f, (float)px_maxi(w, h)), cx = (float)w * 0.5f, cy = (float)h * 0.5f;
    static const float glow_size[4] = {0.05f, 0.035f, 0.06f, 0.04f}, rays[4] = {6.0f, 8.0f, 5.0f, 0.0f};
    static const FlareGhost ghosts[] = {
        {0.45f, 0.020f, 0.30f, {0.6f, 0.8f, 1.0f}}, {0.70f, 0.045f, 0.18f, {0.5f, 1.0f, 0.6f}},
        {1.10f, 0.012f, 0.40f, {1.0f, 0.7f, 0.4f}}, {1.35f, 0.070f, 0.12f, {0.7f, 0.6f, 1.0f}},
        {1.70f, 0.030f, 0.22f, {1.0f, 0.5f, 0.5f}}, {2.00f, 0.090f, 0.08f, {0.6f, 0.9f, 1.0f}},
    };
    const int ghost_count = lens == 1 ? 3 : (int)(sizeof ghosts / sizeof ghosts[0]);
    const float glow = glow_size[lens] * size, ring = glow * 2.6f;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f, dx = px - fx, dy = py - fy;
            float d = sqrtf(dx * dx + dy * dy), light[3];
            float core = expf(-(d * d) / (2.0f * glow * glow)) + 0.25f * expf(-d / (glow * 4.0f));
            float band = (d - ring) / (glow * 0.35f), halo = 0.18f * expf(-band * band);
            float streak = 0.0f;
            if (rays[lens] > 0.0f) {
                float angle = atan2f(dy, dx);
                streak = powf(fabsf(cosf(angle * rays[lens] * 0.5f)), 40.0f) * expf(-d / (size * 0.18f)) * 0.5f;
            } else { /* cinema: um traço horizontal longo */
                streak = expf(-(dy * dy) / (2.0f * glow * glow * 0.04f)) * expf(-fabsf(dx) / (size * 0.45f)) * 0.6f;
            }
            light[0] = core + halo * 1.0f + streak;
            light[1] = core + halo * 0.8f + streak;
            light[2] = core * 0.9f + halo * 0.6f + streak;
            for (int g = 0; g < ghost_count; ++g) {
                float gx = fx + (cx - fx) * ghosts[g].t, gy = fy + (cy - fy) * ghosts[g].t;
                float gd = sqrtf((px - gx) * (px - gx) + (py - gy) * (py - gy)), gr = ghosts[g].radius * size;
                float disc = px_clamp01((gr - gd) / px_maxf(1.0f, gr * 0.25f)) * ghosts[g].strength;
                for (int c = 0; c < 3; ++c) light[c] += disc * ghosts[g].tint[c];
            }
            const uint8_t *s = px_raster_at(src, x, y);
            uint8_t *o = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                float l = px_clamp01(light[c] * gain), v = px_unit(s[c]);
                o[c] = px_byte(1.0f - (1.0f - v) * (1.0f - l));
            }
            o[3] = s[3];
        }
    }
}

const PxEffectInfo px_fx_lens_flare = {
    .id = "lens_flare",
    .name = "Reflexo de lente",
    .group = PX_FXG_RENDER,
    .run = lens_flare,
    .param_count = 4,
    .params = {{"brightness", "Brilho", PX_PARAM_INT, 10, 300, 100, 1, "%", NULL},
               {"center_x", "Centro horizontal", PX_PARAM_INT, 0, 100, 30, 1, "%", NULL},
               {"center_y", "Centro vertical", PX_PARAM_INT, 0, 100, 30, 1, "%", NULL},
               {"lens", "Lente", PX_PARAM_CHOICE, 0, 3, 0, 1, "", "Zoom 50–300 mm|35 mm|105 mm|Cinema"}},
};

/*
 * Efeitos de iluminação: a luma vira relevo (normal pelo gradiente) e uma luz
 * pontual, de holofote ou infinita ilumina por Lambert; v' = v·(ambiente + difusa·cor).
 */
enum { LT_TYPE, LT_X, LT_Y, LT_INTENSITY, LT_FOCUS, LT_ANGLE, LT_AMBIENT, LT_BUMP, LT_COLOR };

static void lighting(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height, type = px_clampi((int)lroundf(e->v[LT_TYPE]), 0, 2);
    const float size = px_maxf(1.0f, (float)px_maxi(w, h));
    const float lx = px_clamp01(e->v[LT_X] / 100.0f) * (float)w, ly = px_clamp01(e->v[LT_Y] / 100.0f) * (float)h;
    const float lz = size * 0.5f, intensity = px_clampf(e->v[LT_INTENSITY], -100.0f, 100.0f) / 50.0f;
    const float focus = px_clampf(e->v[LT_FOCUS], 1.0f, 100.0f) / 100.0f;
    const float angle = e->v[LT_ANGLE] * (float)M_PI / 180.0f;
    const float ambient = px_clampf(e->v[LT_AMBIENT], -100.0f, 100.0f) / 100.0f;
    const float bump = px_clampf(e->v[LT_BUMP], 0.0f, 100.0f) * 0.08f;
    uint32_t rgb = (uint32_t)px_clampf(e->v[LT_COLOR], 0.0f, 16777215.0f);
    const float color[3] = {(float)((rgb >> 16) & 255u) / 255.0f, (float)((rgb >> 8) & 255u) / 255.0f,
                            (float)(rgb & 255u) / 255.0f};
    /* direção do holofote (inclinado 45° para baixo) e da luz infinita */
    const float dir[3] = {cosf(angle) * 0.7071f, -sinf(angle) * 0.7071f, -0.7071f};
    const float cone = cosf((0.15f + 0.6f * focus) * (float)M_PI * 0.5f);
    float *lum = fx_luma_plane(src);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float gx = lum[(size_t)y * w + px_mini(x + 1, w - 1)] - lum[(size_t)y * w + px_maxi(x - 1, 0)];
            float gy = lum[(size_t)px_mini(y + 1, h - 1) * w + x] - lum[(size_t)px_maxi(y - 1, 0) * w + x];
            float n[3] = {-gx * bump, -gy * bump, 1.0f}, nl = sqrtf(n[0] * n[0] + n[1] * n[1] + 1.0f);
            for (int c = 0; c < 3; ++c) n[c] /= nl;
            float l[3], attenuation = 1.0f;
            if (type == 2) {
                l[0] = -dir[0];
                l[1] = -dir[1];
                l[2] = -dir[2];
            } else {
                l[0] = lx - ((float)x + 0.5f);
                l[1] = ly - ((float)y + 0.5f);
                l[2] = lz;
                float len = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
                for (int c = 0; c < 3; ++c) l[c] /= len;
                if (type == 0) { /* ponto: some com a distância, mais longe quanto maior o foco */
                    float reach = size * (0.2f + 0.8f * focus), flat = sqrtf(len * len - lz * lz);
                    attenuation = px_clamp01(1.0f - flat / reach);
                    attenuation *= attenuation;
                } else { /* holofote: cone em volta da direção */
                    float c = -(l[0] * dir[0] + l[1] * dir[1] + l[2] * dir[2]);
                    attenuation = px_clamp01((c - cone) / px_maxf(1e-3f, 1.0f - cone) * 2.0f);
                }
            }
            float diffuse = px_maxf(0.0f, n[0] * l[0] + n[1] * l[1] + n[2] * l[2]) * attenuation * intensity;
            const uint8_t *s = px_raster_at(src, x, y);
            uint8_t *o = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) o[c] = px_byte(px_unit(s[c]) * (ambient + diffuse * color[c]));
            o[3] = s[3];
        }
    }
    free(lum);
}

const PxEffectInfo px_fx_lighting = {
    .id = "lighting",
    .name = "Efeitos de iluminação",
    .group = PX_FXG_RENDER,
    .run = lighting,
    .param_count = 9,
    .params = {{"type", "Luz", PX_PARAM_CHOICE, 0, 2, 1, 1, "", "Ponto|Holofote|Infinita"},
               {"x", "Posição horizontal", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"y", "Posição vertical", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"intensity", "Intensidade", PX_PARAM_INT, -100, 100, 35, 1, "", NULL},
               {"focus", "Foco", PX_PARAM_INT, 1, 100, 70, 1, "%", NULL},
               {"angle", "Ângulo", PX_PARAM_ANGLE, 0, 360, 270, 1, "°", NULL},
               {"ambient", "Ambiente", PX_PARAM_INT, -100, 100, 30, 1, "", NULL},
               {"bump", "Relevo", PX_PARAM_INT, 0, 100, 10, 1, "", NULL},
               {"color", "Cor da luz", PX_PARAM_COLOR, 0, 16777215, 16777215, 1, "", NULL}},
};
