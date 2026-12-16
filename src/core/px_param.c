#include "px_param.h"

#include <math.h>

float px_param_clamp(const PxParam *p, float value) {
    if (!isfinite(value)) return p->def;
    switch (p->type) {
    case PX_PARAM_BOOL: return value != 0.0f ? 1.0f : 0.0f;
    case PX_PARAM_COLOR: return px_clampf(roundf(value), 0.0f, 16777215.0f);
    case PX_PARAM_INT:
    case PX_PARAM_CHOICE: return px_clampf(roundf(value), p->min, p->max);
    default: return px_clampf(value, p->min, p->max);
    }
}

const char *px_param_type_name(PxParamType type) {
    switch (type) {
    case PX_PARAM_INT: return "int";
    case PX_PARAM_FLOAT: return "float";
    case PX_PARAM_BOOL: return "bool";
    case PX_PARAM_CHOICE: return "choice";
    case PX_PARAM_ANGLE: return "angle";
    case PX_PARAM_COLOR: return "color";
    }
    return "float";
}
