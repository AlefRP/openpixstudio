/*
 * test_gpu_compute.c - acelerador OpenCL opcional (bridge/bridge_gpu.c).
 *
 * Confere que o gancho devolve o mesmo raster que o CPU nos efeitos suportados
 * (desfoque gaussiano com sigma >= 2 e desfoque de caixa) e que, sem OpenCL/GPU,
 * a API responde false e o núcleo continua no CPU. Roda em qualquer máquina:
 * sem dispositivo OpenCL o teste de paridade é pulado.
 */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "bridge/bridge_gpu.h"
#include "core/px_composite.h"
#include "core/px_effect.h"
#include "core/px_gpu.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

/* Textura com alfa variado, inclusive RGB escondido em pixel transparente. */
static PxRaster *texture(int w, int h) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(r, x, y);
            unsigned v = (unsigned)(x * 7919u + y * 104729u);
            v ^= v >> 13;
            p[0] = (uint8_t)((x / 7 + y / 11) % 2 ? 230 : 20);
            p[1] = (uint8_t)(x * 255 / w);
            p[2] = (uint8_t)(v & 0xff);
            p[3] = (uint8_t)(((x / 31 + y / 17) % 3) ? 255 : (((x + y) % 5) ? 140 : 0));
        }
    return r;
}

static int worst_diff(const PxRaster *a, const PxRaster *b) {
    if (a->width != b->width || a->height != b->height) return 256;
    int worst = 0;
    for (size_t i = 0; i < px_raster_bytes(a); ++i) {
        int d = abs((int)a->data[i] - (int)b->data[i]);
        if (d > worst) worst = d;
    }
    return worst;
}

static void check_effect(PxEffectKind kind, const char *param, float value, int w, int h) {
    PxRaster *src = texture(w, h);
    PxRaster *cpu = px_raster_new(w, h);
    PxRaster *gpu = px_raster_new(w, h);
    PxEffect e;
    px_effect_init(&e, kind);
    CHECK(px_effect_set(&e, param, value));

    px_gpu_set_effect_hook(NULL);
    px_effect_run(&e, src, cpu);
    bridge_gpu_install();
    px_effect_run(&e, src, gpu);
    int diff = worst_diff(cpu, gpu);
    if (diff > 1)
        printf("  %s: diferença máxima CPU/GPU = %d\n", px_effect_info(kind)->id, diff);
    CHECK(diff <= 1);
    px_raster_release(src);
    px_raster_release(cpu);
    px_raster_release(gpu);
}

static void test_gpu_matches_cpu(void) {
    if (!bridge_gpu_available()) {
        printf("  [skip] sem contexto OpenCL de GPU; o CPU segue como fallback\n");
        return;
    }
    check_effect(PX_FX_GAUSSIAN_BLUR, "radius", 2.0f, 640, 480);
    check_effect(PX_FX_GAUSSIAN_BLUR, "radius", 6.0f, 641, 479);
    check_effect(PX_FX_GAUSSIAN_BLUR, "radius", 31.0f, 512, 256);
    check_effect(PX_FX_BOX_BLUR, "radius", 3.0f, 640, 480);
    check_effect(PX_FX_BOX_BLUR, "radius", 37.0f, 512, 320);
    /* Abaixo do limiar e efeito não suportado continuam no CPU. */
    check_effect(PX_FX_GAUSSIAN_BLUR, "radius", 6.0f, 256, 128);
    PxEffect blur, invert;
    px_effect_init(&blur, PX_FX_GAUSSIAN_BLUR);
    px_effect_init(&invert, PX_FX_INVERT);
    if (!getenv("OPENPIXSTUDIO_GPU_VRAM_MB")) {
        CHECK(px_gpu_prefers_whole(&blur, 2048, 2048));
        CHECK(!px_gpu_prefers_whole(&blur, 1400, 1100));
        CHECK(!px_gpu_prefers_whole(&invert, 2048, 2048));
    }
}

static PxRaster *compose_texture(int w, int h, int seed) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(r, x, y);
            unsigned v = (unsigned)(x * 2654435761u ^ y * 2246822519u ^ (unsigned)seed * 3266489917u);
            v ^= v >> 15;
            p[0] = (uint8_t)((x * 255 / w) ^ (v & 63));
            p[1] = (uint8_t)((y * 255 / h) ^ ((v >> 8) & 63));
            p[2] = (uint8_t)(v >> 16);
            p[3] = (uint8_t)(((x / 29 + y / 23) % 4) ? 255 : (((x + y) % 5) ? 160 : 0));
        }
    return r;
}

static void test_gpu_composite_matches_cpu(void) {
    if (!bridge_gpu_available()) {
        printf("  [skip] sem contexto OpenCL de GPU; o CPU segue como fallback\n");
        return;
    }
    const int w = 2000, h = 1000; /* 2 000 000 px: limiar da composição na GPU */
    PxDocument *d = px_doc_new(w, h, px_rgba(0, 0, 0, 0));
    px_raster_release(d->layers[0].pixels);
    d->layers[0].pixels = compose_texture(w, h, 1);
    PxRaster *top = compose_texture(w, h, 2);
    int ti = px_doc_add_layer_with_pixels(d, top, -31, 17, "Topo");
    CHECK(ti >= 0);
    d->layers[ti].opacity = 0.73f;
    d->layers[ti].mask = px_mask_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            d->layers[ti].mask->data[(size_t)y * w + x] = (uint8_t)((x * 11 + y * 7) & 255);
    d->layers[ti].mask_enabled = true;

    PxRaster *cpu = px_raster_new(w, h), *gpu = px_raster_new(w, h);
    const PxRect region = px_doc_rect(d);
    for (int mode = 0; mode < PX_BLEND_COUNT; ++mode) {
        d->layers[ti].blend = (PxBlendMode)mode;
        px_gpu_set_composite_hook(NULL);
        px_composite_region(d, region, cpu->data, (size_t)w * 4u);
        bridge_gpu_install();
        px_composite_region(d, region, gpu->data, (size_t)w * 4u);
        int diff = worst_diff(cpu, gpu);
        if (diff > 1) printf("  composição, modo %d: diferença máxima CPU/GPU = %d\n", mode, diff);
        CHECK(diff <= 1);
    }
    /* Sem máscara também: o caminho de máscara opcional precisa bater. */
    d->layers[ti].mask_enabled = false;
    d->layers[ti].blend = PX_BLEND_SOFT_LIGHT;
    px_gpu_set_composite_hook(NULL);
    px_composite_region(d, region, cpu->data, (size_t)w * 4u);
    bridge_gpu_install();
    px_composite_region(d, region, gpu->data, (size_t)w * 4u);
    CHECK(worst_diff(cpu, gpu) <= 1);

    /* Região com stride maior que a largura (ponte compõe numa faixa do quadro). */
    d->layers[ti].mask_enabled = true;
    d->layers[ti].blend = PX_BLEND_OVERLAY;
    px_gpu_set_composite_hook(NULL);
    px_composite_region(d, region, cpu->data, (size_t)w * 4u);
    const size_t padded_stride = (size_t)w * 4u + 32u;
    uint8_t *padded = (uint8_t *)calloc((size_t)h, padded_stride);
    CHECK(padded != NULL);
    if (padded) {
        bridge_gpu_install();
        px_composite_region(d, region, padded, padded_stride);
        int worst = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w * 4; ++x)
                worst = worst > abs((int)padded[(size_t)y * padded_stride + (size_t)x] -
                                    (int)cpu->data[(size_t)y * (size_t)w * 4u + (size_t)x])
                            ? worst
                            : abs((int)padded[(size_t)y * padded_stride + (size_t)x] -
                                  (int)cpu->data[(size_t)y * (size_t)w * 4u + (size_t)x]);
        CHECK(worst <= 1);
        free(padded);
    }

    px_raster_release(cpu);
    px_raster_release(gpu);
    px_doc_free(d);
}

int main(void) {
    run_test("gpu: desfoques batem com o oráculo CPU", test_gpu_matches_cpu);
    run_test("gpu: composição plana (27 modos, máscara) bate com o CPU", test_gpu_composite_matches_cpu);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
