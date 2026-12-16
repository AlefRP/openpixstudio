/*
 * px_content.h — operações sensíveis ao conteúdo (especificacao/24):
 *
 *   px_inpaint      preenche um buraco com retalhos tirados do resto da imagem
 *                   (completação por PatchMatch em pirâmide: Barnes et al., 2009;
 *                   Wexler, Shechtman & Irani, 2007);
 *   px_seam_carve   muda largura e altura tirando ou duplicando as costuras de
 *                   menor energia (Avidan & Shamir, 2007).
 *
 * Só algoritmos sobre rasters RGBA8 de alfa não premultiplicado; sem documento,
 * seleção nem histórico (isso fica no editor). As duas são determinísticas.
 */
#ifndef PX_CONTENT_H
#define PX_CONTENT_H

#include "px_base.h"
#include "px_raster.h"

#define PX_INPAINT_PATCH 7      /* lado do retalho (ímpar) */
#define PX_SEAM_MAX_FACTOR 2.0f /* aumento de até 2× por chamada */

/*
 * Preenche os pixels de `img` com `hole[i] != 0` (largura × altura, linha a
 * linha) usando retalhos centrados onde `source[i] != 0` (NULL: em qualquer
 * pixel fora do buraco). Os pixels fora do buraco não mudam. false, sem mexer
 * em `img`, se o buraco estiver vazio ou não houver retalho de origem inteiro.
 */
bool px_inpaint(PxRaster *img, const uint8_t *hole, const uint8_t *source, uint32_t seed);

/*
 * Raster novo de `width` × `height` a partir de `src`, tirando (ou, para
 * aumentar, duplicando) costuras de oito vizinhos de menor energia; primeiro na
 * largura, depois na altura. `protect` (largura × altura de `src`, 0..255, NULL
 * = nada) aumenta a energia e afasta as costuras dessas áreas. NULL se o tamanho
 * pedido for menor que 1 ou maior que PX_SEAM_MAX_FACTOR vezes o original.
 */
PxRaster *px_seam_carve(const PxRaster *src, int width, int height, const uint8_t *protect);

#endif
