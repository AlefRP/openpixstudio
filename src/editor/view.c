#include "editor/view.h"

#include <math.h>

static const float k_levels[] = {0.01f, 0.02f, 0.03f, 0.04f, 0.05f, 0.0625f, 0.0833f, 0.125f, 0.1667f,
                                 0.25f, 0.3333f, 0.5f,  0.6667f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f,
                                 5.0f,  6.0f,  8.0f,  12.0f, 16.0f, 24.0f, 32.0f};
#define LEVEL_COUNT ((int)(sizeof k_levels / sizeof k_levels[0]))

static float clamp_zoom(float z) { return z < VIEW_ZOOM_MIN ? VIEW_ZOOM_MIN : (z > VIEW_ZOOM_MAX ? VIEW_ZOOM_MAX : z); }

void view_set_zoom(View *v, float zoom, float ax, float ay) {
    float x, y;
    view_to_image(v, ax, ay, &x, &y);
    v->zoom = clamp_zoom(zoom);
    /* arredonda a posição para a imagem cair em pixels inteiros (nitidez a 100 %) */
    v->pan_x = floorf(ax - x * v->zoom);
    v->pan_y = floorf(ay - y * v->zoom);
}

void view_zoom_step(View *v, int direction, float ax, float ay) {
    float next = v->zoom;
    if (direction > 0) {
        for (int i = 0; i < LEVEL_COUNT; ++i)
            if (k_levels[i] > v->zoom * 1.001f) {
                next = k_levels[i];
                break;
            }
    } else if (direction < 0) {
        for (int i = LEVEL_COUNT - 1; i >= 0; --i)
            if (k_levels[i] < v->zoom * 0.999f) {
                next = k_levels[i];
                break;
            }
    }
    view_set_zoom(v, next, ax, ay);
}

void view_fit(View *v, float area_w, float area_h, int image_w, int image_h, float margin, bool limit_100) {
    if (area_w <= 2 * margin || area_h <= 2 * margin || image_w <= 0 || image_h <= 0) return;
    float zx = (area_w - 2 * margin) / (float)image_w;
    float zy = (area_h - 2 * margin) / (float)image_h;
    float z = zx < zy ? zx : zy;
    if (limit_100 && z > 1.0f) z = 1.0f;
    v->zoom = clamp_zoom(z);
    v->pan_x = floorf((area_w - (float)image_w * v->zoom) * 0.5f);
    v->pan_y = floorf((area_h - (float)image_h * v->zoom) * 0.5f);
}
