#include "core/px_gpu.h"

static PxGpuEffectHook g_effect_hook;
static PxGpuProbeHook g_probe_hook;
static PxGpuCompositeHook g_composite_hook;

void px_gpu_set_effect_hook(PxGpuEffectHook hook) { g_effect_hook = hook; }

void px_gpu_set_probe_hook(PxGpuProbeHook hook) { g_probe_hook = hook; }

void px_gpu_set_composite_hook(PxGpuCompositeHook hook) { g_composite_hook = hook; }

bool px_gpu_try_effect(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    return g_effect_hook && e && src && dst && g_effect_hook(e, src, dst);
}

bool px_gpu_prefers_whole(const PxEffect *e, int width, int height) {
    return g_probe_hook && e && width > 0 && height > 0 && g_probe_hook(e, width, height);
}

bool px_gpu_try_composite(const PxDocument *d, PxRect region, uint8_t *out, size_t out_stride) {
    return g_composite_hook && d && out && g_composite_hook(d, region, out, out_stride);
}
