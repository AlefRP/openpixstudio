#include "px_histogram.h"

#include <string.h>

/* Acima disto, o histograma usa um pixel a cada `step` em cada direção. */
#define HISTOGRAM_SAMPLE_TARGET 1000000u

void px_histogram_compute(const PxRaster *r, PxHistogram *out) {
    memset(out, 0, sizeof *out);
    size_t pixels = (size_t)r->width * (size_t)r->height;
    int step = 1;
    while (pixels / ((size_t)step * (size_t)step) > HISTOGRAM_SAMPLE_TARGET) ++step;

    for (int y = 0; y < r->height; y += step) {
        for (int x = 0; x < r->width; x += step) {
            const uint8_t *p = px_raster_at(r, x, y);
            if (p[3] == 0) continue;
            unsigned luma = (unsigned)(0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2] + 0.5f);
            out->bins[0][luma > 255u ? 255u : luma]++;
            out->bins[1][p[0]]++;
            out->bins[2][p[1]]++;
            out->bins[3][p[2]]++;
            out->total++;
        }
    }
    for (int c = 0; c < PX_HISTOGRAM_CHANNELS; ++c)
        for (int v = 0; v < 256; ++v)
            if (out->bins[c][v] > out->peak) out->peak = out->bins[c][v];
}
