/* px_clone.h - active-layer cloning with an immutable per-stroke source.
 * Owns the shared brush engine's stroke resources; call end after a successful
 * begin. Coordinates and source offsets are in document pixels. No history/UI.
 */
#ifndef PX_CLONE_H
#define PX_CLONE_H

#include "px_paint.h"

typedef struct PxCloneStroke {
    PxStroke paint;
    PxDocument *document; /* borrowed; must outlive the stroke */
    PxRaster *original; /* retained to restore a no-op without changing bounds */
    PxMask *original_mask; /* expansion must be reverted along with a no-op raster */
    int original_x, original_y;
} PxCloneStroke;

/* Samples the same active layer before this stroke; alpha-over, not erasing.
 * Fails on a locked layer or invalid parameters. Selection weights apply at
 * the destination. Out-of-source samples do not alter destination pixels. */
bool px_clone_begin(PxCloneStroke *s, PxDocument *d, const PxBrush *brush, int source_dx, int source_dy);
void px_clone_to(PxCloneStroke *s, PxDocument *d, float x, float y);
PxRect px_clone_take_dirty(PxCloneStroke *s);
bool px_clone_changed(const PxCloneStroke *s);
void px_clone_end(PxCloneStroke *s);

#endif
