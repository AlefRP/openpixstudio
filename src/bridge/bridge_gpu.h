/* Acelerador GPU opcional da ponte (OpenCL carregado em tempo de execução). */
#ifndef OPENPIXSTUDIO_BRIDGE_GPU_H
#define OPENPIXSTUDIO_BRIDGE_GPU_H

#include "core/px_effect.h"

/* Registra o gancho no núcleo; idempotente. Não inicializa o OpenCL ainda. */
void bridge_gpu_install(void);
/* Solta os buffers de imagem em cache (chamado ao destruir a ponte). */
void bridge_gpu_release_cache(void);
/* true se um contexto OpenCL de GPU foi criado e os kernels compilaram. */
bool bridge_gpu_available(void);
/* Executa um efeito suportado na GPU; false = o chamador deve usar o CPU. */
bool bridge_gpu_apply(const PxEffect *e, const PxRaster *src, PxRaster *dst);

#endif
