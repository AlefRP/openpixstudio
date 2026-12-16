/*
 * px_liquify.c — Liquefazer (especificacao/25).
 *
 * Cada ferramenta geométrica define, para o pixel p sob o pincel, o ponto q de
 * onde o conteúdo vem: depois do toque, saída(p) = saída anterior(q). Como
 * saída(p) = original(p + D(p)), o campo novo é D'(p) = D(q) + (q − p), com D(q)
 * bilinear no campo de antes. O peso w(p) escala o movimento: empurrar
 * q = p − w·Δ; girar q = c + R(∓w·0,35 rad)(p − c); contrair
 * q = c + (p − c)(1 + 0,1·w); inflar q = c + (p − c)(1 − 0,1·w); reconstruir
 * D' = D·(1 − 0,5·w).
 */
#include "px_liquify.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TWIRL_STEP 0.35f /* rad por toque com peso 1 */
#define SCALE_STEP 0.10f
#define RESTORE_STEP 0.5f

PxLiquify *px_liquify_new(int width, int height) {
    if (width <= 0 || height <= 0) return NULL;
    PxLiquify *f = px_malloc(sizeof *f);
    f->width = width;
    f->height = height;
    f->dx = px_calloc((size_t)width * (size_t)height, sizeof(float));
    f->dy = px_calloc((size_t)width * (size_t)height, sizeof(float));
    return f;
}

void px_liquify_free(PxLiquify *f) {
    if (!f) return;
    free(f->dx);
    free(f->dy);
    free(f);
}

static bool in_range(float v, float lo, float hi) { return isfinite(v) && v >= lo && v <= hi; }

bool px_liquify_brush_valid(const PxLiquifyBrush *b) {
    return b && in_range(b->size, 2.0f, PX_LIQUIFY_MAX_SIZE) && in_range(b->pressure, 0.0f, 1.0f) &&
           in_range(b->density, 0.0f, 1.0f);
}

bool px_liquify_is_identity(const PxLiquify *f) {
    const size_t n = (size_t)f->width * (size_t)f->height;
    for (size_t i = 0; i < n; ++i)
        if (f->dx[i] != 0.0f || f->dy[i] != 0.0f) return false;
    return true;
}

void px_liquify_reset(PxLiquify *f) {
    const size_t n = (size_t)f->width * (size_t)f->height;
    memset(f->dx, 0, n * sizeof(float));
    memset(f->dy, 0, n * sizeof(float));
}

/* Queda do pincel: 1 até `density`·0,9 do raio, depois suave até 0 na borda. */
static float falloff(float t, float density) {
    if (t >= 1.0f) return 0.0f;
    const float inner = density * 0.9f;
    if (t <= inner) return 1.0f;
    const float u = (t - inner) / (1.0f - inner);
    return 1.0f - u * u * (3.0f - 2.0f * u);
}

/* Campo de antes (cópia de `area`), bilinear; fora da cópia, o campo atual (não mudou). */
typedef struct Snapshot {
    PxRect area;
    float *dx, *dy;
} Snapshot;

static float field_at(const PxLiquify *f, const Snapshot *s, bool want_x, int x, int y) {
    x = px_clampi(x, 0, f->width - 1);
    y = px_clampi(y, 0, f->height - 1);
    if (x >= s->area.x && y >= s->area.y && x < s->area.x + s->area.w && y < s->area.y + s->area.h) {
        const size_t i = (size_t)(y - s->area.y) * (size_t)s->area.w + (size_t)(x - s->area.x);
        return want_x ? s->dx[i] : s->dy[i];
    }
    const size_t i = (size_t)y * (size_t)f->width + (size_t)x;
    return want_x ? f->dx[i] : f->dy[i];
}

static void sample_field(const PxLiquify *f, const Snapshot *s, float x, float y, float *ox, float *oy) {
    const float fx = floorf(x), fy = floorf(y), tx = x - fx, ty = y - fy;
    const int x0 = (int)fx, y0 = (int)fy;
    for (int k = 0; k < 2; ++k) {
        const bool want_x = k == 0;
        const float a = field_at(f, s, want_x, x0, y0), b = field_at(f, s, want_x, x0 + 1, y0);
        const float c = field_at(f, s, want_x, x0, y0 + 1), d = field_at(f, s, want_x, x0 + 1, y0 + 1);
        const float v = (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
        if (want_x) *ox = v;
        else *oy = v;
    }
}

void px_liquify_dab(PxLiquify *f, PxLiquifyTool tool, const PxLiquifyBrush *b, float x, float y, float mx, float my,
                    PxRect *dirty) {
    *dirty = px_rect(0, 0, 0, 0);
    if (!f || !px_liquify_brush_valid(b) || (unsigned)tool >= PX_LIQUIFY_TOOL_COUNT || !isfinite(x) || !isfinite(y) ||
        b->pressure <= 0.0f)
        return;
    const float r = b->size * 0.5f;
    if (tool == PX_LIQUIFY_PUSH) { /* toque com arrasto de no máximo meio raio */
        if (!isfinite(mx) || !isfinite(my)) return;
        const float len = hypotf(mx, my), cap = r * 0.5f;
        if (len <= 1e-4f) return;
        if (len > cap) mx *= cap / len, my *= cap / len;
    }
    const PxRect bounds = px_rect(0, 0, f->width, f->height);
    const PxRect area = px_rect_intersect(
        px_rect((int)floorf(x - r), (int)floorf(y - r), (int)ceilf(2.0f * r) + 2, (int)ceilf(2.0f * r) + 2), bounds);
    if (px_rect_is_empty(area)) return;
    const int margin = (int)ceilf(r * 0.5f) + 2;
    Snapshot s = {px_rect_intersect(px_rect(area.x - margin, area.y - margin, area.w + 2 * margin, area.h + 2 * margin),
                                    bounds),
                  NULL, NULL};
    const size_t sn = (size_t)s.area.w * (size_t)s.area.h;
    s.dx = px_malloc(sn * sizeof(float));
    s.dy = px_malloc(sn * sizeof(float));
    for (int row = 0; row < s.area.h; ++row) {
        const size_t from = (size_t)(s.area.y + row) * (size_t)f->width + (size_t)s.area.x;
        memcpy(s.dx + (size_t)row * s.area.w, f->dx + from, (size_t)s.area.w * sizeof(float));
        memcpy(s.dy + (size_t)row * s.area.w, f->dy + from, (size_t)s.area.w * sizeof(float));
    }
    const float angle = tool == PX_LIQUIFY_TWIRL_CW ? -TWIRL_STEP : TWIRL_STEP;
#pragma omp parallel for schedule(static)
    for (int py = area.y; py < area.y + area.h; ++py)
        for (int px = area.x; px < area.x + area.w; ++px) {
            const float ox = (float)px - x, oy = (float)py - y;
            const float w = b->pressure * falloff(sqrtf(ox * ox + oy * oy) / r, b->density);
            if (w <= 0.0f) continue;
            const size_t i = (size_t)py * (size_t)f->width + (size_t)px;
            if (tool == PX_LIQUIFY_RECONSTRUCT) {
                const float keep = 1.0f - RESTORE_STEP * w;
                f->dx[i] = field_at(f, &s, true, px, py) * keep;
                f->dy[i] = field_at(f, &s, false, px, py) * keep;
                continue;
            }
            float qx, qy;
            switch (tool) {
            case PX_LIQUIFY_PUSH:
                qx = (float)px - w * mx;
                qy = (float)py - w * my;
                break;
            case PX_LIQUIFY_TWIRL_CW:
            case PX_LIQUIFY_TWIRL_CCW: {
                const float a = angle * w, c = cosf(a), sn2 = sinf(a);
                qx = x + c * ox - sn2 * oy;
                qy = y + sn2 * ox + c * oy;
                break;
            }
            case PX_LIQUIFY_PUCKER:
                qx = x + ox * (1.0f + SCALE_STEP * w);
                qy = y + oy * (1.0f + SCALE_STEP * w);
                break;
            default: /* inflar */
                qx = x + ox * (1.0f - SCALE_STEP * w);
                qy = y + oy * (1.0f - SCALE_STEP * w);
                break;
            }
            float fx, fy;
            sample_field(f, &s, qx, qy, &fx, &fy);
            f->dx[i] = fx + (qx - (float)px);
            f->dy[i] = fy + (qy - (float)py);
        }
    free(s.dx);
    free(s.dy);
    *dirty = area;
}

PxRect px_liquify_stroke(PxLiquify *f, PxLiquifyTool tool, const PxLiquifyBrush *b, float x0, float y0, float x1,
                         float y1) {
    PxRect changed = px_rect(0, 0, 0, 0);
    if (!f || !px_liquify_brush_valid(b) || !isfinite(x0) || !isfinite(y0) || !isfinite(x1) || !isfinite(y1))
        return changed;
    const float spacing = px_maxf(1.0f, b->size * 0.125f); /* ¼ do raio */
    const float dx = x1 - x0, dy = y1 - y0, len = hypotf(dx, dy);
    const int steps = px_maxi(1, (int)ceilf(len / spacing));
    for (int k = 1; k <= steps; ++k) {
        const float t = (float)k / (float)steps;
        PxRect dirty;
        px_liquify_dab(f, tool, b, x0 + dx * t, y0 + dy * t, dx / (float)steps, dy / (float)steps, &dirty);
        if (px_rect_is_empty(dirty)) continue;
        changed = px_rect_is_empty(changed) ? dirty : px_rect_union(changed, dirty);
    }
    return changed;
}

/* Valor premultiplicado do pixel (x, y) de src; fora do raster, transparente. */
static void premul_at(const PxRaster *src, int x, int y, float out[4]) {
    if (x < 0 || y < 0 || x >= src->width || y >= src->height) {
        out[0] = out[1] = out[2] = out[3] = 0.0f;
        return;
    }
    const uint8_t *p = px_raster_at(src, x, y);
    const float a = p[3] / 255.0f;
    out[0] = p[0] * a;
    out[1] = p[1] * a;
    out[2] = p[2] * a;
    out[3] = p[3];
}

void px_liquify_render(const PxLiquify *f, const PxRaster *src, PxRaster *out, PxRect area) {
    area = px_rect_intersect(area, px_rect(0, 0, f->width, f->height));
#pragma omp parallel for schedule(static)
    for (int y = area.y; y < area.y + area.h; ++y)
        for (int x = area.x; x < area.x + area.w; ++x) {
            const size_t i = (size_t)y * (size_t)f->width + (size_t)x;
            uint8_t *o = px_raster_at(out, x, y);
            if (f->dx[i] == 0.0f && f->dy[i] == 0.0f) {
                memcpy(o, px_raster_at(src, x, y), 4);
                continue;
            }
            const float sx = (float)x + f->dx[i], sy = (float)y + f->dy[i];
            const float fx = floorf(sx), fy = floorf(sy), tx = sx - fx, ty = sy - fy;
            const int x0 = (int)fx, y0 = (int)fy;
            float a[4], b[4], c[4], d[4], v[4];
            premul_at(src, x0, y0, a);
            premul_at(src, x0 + 1, y0, b);
            premul_at(src, x0, y0 + 1, c);
            premul_at(src, x0 + 1, y0 + 1, d);
            for (int k = 0; k < 4; ++k) {
                const float top = a[k] + (b[k] - a[k]) * tx, bottom = c[k] + (d[k] - c[k]) * tx;
                v[k] = top + (bottom - top) * ty;
            }
            const float alpha = px_clampf(v[3], 0.0f, 255.0f);
            o[3] = (uint8_t)lrintf(alpha);
            for (int k = 0; k < 3; ++k)
                o[k] = alpha > 0.5f ? (uint8_t)lrintf(px_clampf(v[k] * 255.0f / alpha, 0.0f, 255.0f)) : 0;
        }
}
