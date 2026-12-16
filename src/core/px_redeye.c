#include "px_redeye.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

float px_redness(const uint8_t *p) {
    int other = p[1] > p[2] ? p[1] : p[2];
    return p[0] > other ? (float)(p[0] - other) / 255.0f * px_unit(p[3]) : 0.0f;
}

/*
 * Mancha escolhida: componentes ligados (vizinhança de 8) dos pixels acima do limiar;
 * vence a de maior soma de vermelhidão ponderada pela proximidade do centro da área.
 * A mancha cresce depois pelos vizinhos acima de metade do limiar (bordas suaves).
 */
bool px_red_eye(PxDocument *d, PxRect area, float pupil, float darken, PxRect *dirty) {
    if (!d || d->active < 0 || d->active >= d->layer_count) return false;
    PxLayer *l = px_doc_active_layer(d);
    if (!px_layer_accepts_pixels(l)) return false;
    area = px_rect_intersect(px_rect_intersect(area, px_doc_rect(d)), px_layer_rect(l));
    if (px_rect_is_empty(area)) return false;
    pupil = px_clampf(isfinite(pupil) ? pupil : 0.5f, 0.01f, 1.0f);
    darken = px_clamp01(isfinite(darken) ? darken : 0.5f);
    const float threshold = 0.30f - 0.25f * pupil;

    const size_t n = (size_t)area.w * (size_t)area.h;
    float *red = px_malloc(n * sizeof(float));
    int *label = px_malloc(n * sizeof(int));
    int *queue = px_malloc(n * sizeof(int));
    for (int y = 0; y < area.h; ++y)
        for (int x = 0; x < area.w; ++x) {
            const uint8_t *p = px_raster_at(l->pixels, area.x + x - l->x, area.y + y - l->y);
            red[(size_t)y * (size_t)area.w + (size_t)x] = px_redness(p) * px_doc_selection_weight(d, area.x + x, area.y + y);
        }
    for (size_t i = 0; i < n; ++i) label[i] = -1;

    const float cx = (area.w - 1) * 0.5f, cy = (area.h - 1) * 0.5f;
    const float reach = sqrtf(cx * cx + cy * cy) + 1.0f;
    int best = -1, next_label = 0;
    float best_score = 0.0f;
    for (size_t start = 0; start < n; ++start) {
        if (label[start] >= 0 || red[start] < threshold) continue;
        int id = next_label++;
        size_t head = 0, tail = 0;
        float score = 0.0f;
        label[start] = id;
        queue[tail++] = (int)start;
        while (head < tail) {
            int i = queue[head++], x = i % area.w, y = i / area.w;
            float closeness = 1.0f - hypotf((float)x - cx, (float)y - cy) / reach;
            score += red[i] * closeness;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= area.w || ny >= area.h) continue;
                    int j = ny * area.w + nx;
                    if (label[j] < 0 && red[j] >= threshold) {
                        label[j] = id;
                        queue[tail++] = j;
                    }
                }
        }
        if (score > best_score) {
            best_score = score;
            best = id;
        }
    }

    bool changed = false;
    if (best >= 0) {
        /* histerese: a mancha escolhida avança pelos vizinhos com mais da metade do limiar */
        uint8_t *inside = px_calloc(n, 1);
        size_t head = 0, tail = 0;
        for (size_t i = 0; i < n; ++i)
            if (label[i] == best) {
                inside[i] = 1;
                queue[tail++] = (int)i;
            }
        while (head < tail) {
            int i = queue[head++], x = i % area.w, y = i / area.w;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= area.w || ny >= area.h) continue;
                    int j = ny * area.w + nx;
                    if (!inside[j] && red[j] >= threshold * 0.5f) {
                        inside[j] = 1;
                        queue[tail++] = j;
                    }
                }
        }
        px_doc_prepare_layer_edit(d, d->active);
        l = px_doc_active_layer(d);
        PxRect touched = px_rect(0, 0, 0, 0);
        for (int y = 0; y < area.h; ++y)
            for (int x = 0; x < area.w; ++x) {
                size_t i = (size_t)y * (size_t)area.w + (size_t)x;
                if (!inside[i]) continue;
                /* peso: 0 na metade do limiar, 1 no limiar e acima */
                float w = px_clamp01((red[i] - threshold * 0.5f) / (threshold * 0.5f));
                if (w <= 0.0f) continue;
                uint8_t *p = px_raster_at(l->pixels, area.x + x - l->x, area.y + y - l->y);
                float r = px_unit(p[0]), g = px_unit(p[1]), b = px_unit(p[2]);
                float gray = (g + b) * 0.5f;
                float k = 1.0f - darken * 0.8f * w;
                uint8_t out[3] = {px_byte((r + (gray - r) * w) * k), px_byte(g * k), px_byte(b * k)};
                if (memcmp(out, p, 3)) {
                    memcpy(p, out, 3);
                    changed = true;
                    touched = px_rect_union(touched, px_rect(area.x + x, area.y + y, 1, 1));
                }
            }
        free(inside);
        if (dirty) *dirty = touched;
    }
    free(red);
    free(label);
    free(queue);
    return changed;
}
