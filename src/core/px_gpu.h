/*
 * px_gpu.h - gancho opcional para executar efeitos e composição na GPU.
 *
 * O núcleo continua sem conhecer Qt, OpenGL ou OpenCL: a ponte registra ganchos
 * (`px_gpu_set_*_hook`) e o núcleo só os chama quando existe um acelerador. Se o
 * gancho recusar ou falhar, o efeito ou a composição seguem no CPU.
 */
#ifndef PX_GPU_H
#define PX_GPU_H

#include "px_effect.h"

typedef bool (*PxGpuEffectHook)(const PxEffect *e, const PxRaster *src, PxRaster *dst);
/* Consulta de capacidade: true se vale calcular a região inteira na GPU em vez de blocos. */
typedef bool (*PxGpuProbeHook)(const PxEffect *e, int width, int height);
/* Composição plana (sem grupos/ajustes/estilos ativos) na GPU; false = CPU. */
typedef bool (*PxGpuCompositeHook)(const PxDocument *d, PxRect region, uint8_t *out, size_t out_stride);

void px_gpu_set_effect_hook(PxGpuEffectHook hook);
void px_gpu_set_probe_hook(PxGpuProbeHook hook);
void px_gpu_set_composite_hook(PxGpuCompositeHook hook);
bool px_gpu_try_effect(const PxEffect *e, const PxRaster *src, PxRaster *dst);
bool px_gpu_prefers_whole(const PxEffect *e, int width, int height);
bool px_gpu_try_composite(const PxDocument *d, PxRect region, uint8_t *out, size_t out_stride);

#endif
