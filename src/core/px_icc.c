/* px_icc.c — perfis ICC de matriz e curvas e conversão para sRGB (ver px_icc.h). */
#include "px_icc.h"
#include "px_fill.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* sRGB → XYZ D50 (primárias e branco D65 de IEC 61966-2-1, adaptação de Bradford para o
 * branco D50 da conexão ICC [P]); a inversa é calculada na primeira conversão. */
static const double SRGB_D50[9] = {
    0.4360747, 0.3850649, 0.1430804, /* X */
    0.2225045, 0.7168786, 0.0606169, /* Y */
    0.0139322, 0.0971045, 0.7141733, /* Z */
};

static double linear_to_srgb(double v) {
    v = v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v;
    return v <= 0.0031308 ? v * 12.92 : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
}

static bool invert3(const double m[9], double out[9]) {
    const double det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) +
                       m[2] * (m[3] * m[7] - m[4] * m[6]);
    if (!isfinite(det) || fabs(det) < 1e-9) return false;
    const double k = 1.0 / det;
    out[0] = (m[4] * m[8] - m[5] * m[7]) * k;
    out[1] = (m[2] * m[7] - m[1] * m[8]) * k;
    out[2] = (m[1] * m[5] - m[2] * m[4]) * k;
    out[3] = (m[5] * m[6] - m[3] * m[8]) * k;
    out[4] = (m[0] * m[8] - m[2] * m[6]) * k;
    out[5] = (m[2] * m[3] - m[0] * m[5]) * k;
    out[6] = (m[3] * m[7] - m[4] * m[6]) * k;
    out[7] = (m[1] * m[6] - m[0] * m[7]) * k;
    out[8] = (m[0] * m[4] - m[1] * m[3]) * k;
    return true;
}

static void multiply3(const double a[9], const double b[9], double out[9]) {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) out[r * 3 + c] = a[r * 3] * b[c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c];
}

/* ---- leitura ---- */

typedef struct Bytes {
    const uint8_t *data;
    size_t size;
} Bytes;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static double s15f16(const uint8_t *p) { return (double)(int32_t)be32(p) / 65536.0; }

/* Corpo da etiqueta `sig` ou {NULL, 0}; a tabela de etiquetas já foi conferida. */
static Bytes find_tag(Bytes profile, const char *sig) {
    const uint32_t count = be32(profile.data + 128);
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *e = profile.data + 132 + (size_t)i * 12u;
        if (memcmp(e, sig, 4) == 0) return (Bytes){profile.data + be32(e + 4), be32(e + 8)};
    }
    return (Bytes){NULL, 0};
}

static bool read_xyz(Bytes tag, double out[3]) {
    if (!tag.data || tag.size < 20 || memcmp(tag.data, "XYZ ", 4) != 0) return false;
    for (int i = 0; i < 3; ++i) {
        out[i] = s15f16(tag.data + 8 + i * 4);
        if (!isfinite(out[i]) || fabs(out[i]) > 4.0) return false;
    }
    return true;
}

static bool read_curve(Bytes tag, PxIccCurve *c) {
    memset(c, 0, sizeof *c);
    if (!tag.data || tag.size < 12) return false;
    if (memcmp(tag.data, "curv", 4) == 0) {
        const uint32_t n = be32(tag.data + 8);
        if (n > PX_ICC_CURVE_MAX || tag.size < 12u + (size_t)n * 2u) return false;
        c->kind = 1;
        c->function = 0;
        if (n == 0) {
            c->params[0] = 1.0f; /* identidade */
        } else if (n == 1) {
            c->params[0] = (float)be16(tag.data + 12) / 256.0f; /* u8Fixed8 */
            if (!(c->params[0] > 0.0f)) return false;
        } else {
            c->kind = 0;
            c->count = (int)n;
            c->table = malloc((size_t)n * sizeof(float));
            if (!c->table) return false;
            for (uint32_t i = 0; i < n; ++i) c->table[i] = (float)be16(tag.data + 12 + i * 2u) / 65535.0f;
        }
        return true;
    }
    if (memcmp(tag.data, "para", 4) == 0) {
        static const int PARAMS[5] = {1, 3, 4, 5, 7};
        const int function = be16(tag.data + 8);
        if (function > 4 || tag.size < 12u + (size_t)PARAMS[function] * 4u) return false;
        c->kind = 1;
        c->function = function;
        for (int i = 0; i < PARAMS[function]; ++i) {
            const double v = s15f16(tag.data + 12 + i * 4);
            if (!isfinite(v)) return false;
            c->params[i] = (float)v;
        }
        return c->params[0] > 0.0f && c->params[0] < 32.0f;
    }
    return false;
}

static void ascii_name(const uint8_t *s, size_t n, char *out, size_t size) {
    size_t o = 0;
    for (size_t i = 0; i < n && s[i] && o + 1 < size; ++i) out[o++] = s[i] >= 32 && s[i] < 127 ? (char)s[i] : '?';
    while (o > 0 && out[o - 1] == ' ') o--;
    out[o] = '\0';
}

/* UTF-16BE (plano básico) → UTF-8, sem caracteres de controle. */
static void utf16_name(const uint8_t *s, size_t units, char *out, size_t size) {
    size_t o = 0;
    for (size_t i = 0; i < units; ++i) {
        uint32_t u = be16(s + i * 2u);
        if (u == 0) break;
        if (u < 32 || (u >= 0x7f && u < 0xa0) || (u >= 0xd800 && u < 0xe000)) u = '?';
        char b[3];
        size_t n = 0;
        if (u < 0x80) b[n++] = (char)u;
        else if (u < 0x800) b[n++] = (char)(0xc0 | u >> 6), b[n++] = (char)(0x80 | (u & 0x3f));
        else b[n++] = (char)(0xe0 | u >> 12), b[n++] = (char)(0x80 | ((u >> 6) & 0x3f)), b[n++] = (char)(0x80 | (u & 0x3f));
        if (o + n + 1 > size) break;
        memcpy(out + o, b, n);
        o += n;
    }
    while (o > 0 && out[o - 1] == ' ') o--;
    out[o] = '\0';
}

static void read_name(Bytes profile, char *out, size_t size) {
    if (!out || !size) return;
    out[0] = '\0';
    Bytes t = find_tag(profile, "desc");
    if (!t.data || t.size < 12) return;
    if (memcmp(t.data, "desc", 4) == 0) {
        const uint32_t n = be32(t.data + 8);
        if (n <= t.size - 12) ascii_name(t.data + 12, n, out, size);
    } else if (memcmp(t.data, "mluc", 4) == 0 && t.size >= 16) {
        const uint32_t records = be32(t.data + 8), record_size = be32(t.data + 12);
        if (record_size < 12 || records == 0 || records > (t.size - 16) / record_size) return;
        uint32_t pick = 0;
        for (uint32_t i = 0; i < records; ++i)
            if (memcmp(t.data + 16 + (size_t)i * record_size, "en", 2) == 0) {
                pick = i;
                break;
            }
        const uint8_t *r = t.data + 16 + (size_t)pick * record_size;
        const uint32_t length = be32(r + 4), offset = be32(r + 8);
        if (offset <= t.size && length <= t.size - offset) utf16_name(t.data + offset, length / 2u, out, size);
    }
}

void px_icc_free(PxIcc *icc) {
    if (!icc) return;
    for (int i = 0; i < 3; ++i) free(icc->curve[i].table);
    free(icc);
}

PxIcc *px_icc_parse(const uint8_t *data, size_t size, bool *unsupported, char *name, size_t name_size, char *err,
                    size_t err_size) {
    if (unsupported) *unsupported = false;
    if (name && name_size) name[0] = '\0';
#define FAIL(...)                                                                                                     \
    do {                                                                                                              \
        if (err && err_size) snprintf(err, err_size, __VA_ARGS__);                                                    \
        px_icc_free(icc);                                                                                             \
        return NULL;                                                                                                  \
    } while (0)
    PxIcc *icc = NULL;
    if (!data || size < 132 || size > PX_ICC_MAX_BYTES) FAIL("Perfil ICC com tamanho inválido.");
    const uint32_t declared = be32(data);
    if (declared < 132 || declared > size || memcmp(data + 36, "acsp", 4) != 0) FAIL("Perfil ICC sem cabeçalho válido.");
    const Bytes profile = {data, declared};
    const uint32_t count = be32(data + 128);
    if (count > (declared - 132) / 12u) FAIL("Perfil ICC com tabela de etiquetas inválida.");
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *e = data + 132 + (size_t)i * 12u;
        const uint32_t offset = be32(e + 4), length = be32(e + 8);
        if (offset > declared || length > declared - offset) FAIL("Perfil ICC com etiqueta fora do arquivo.");
    }
    read_name(profile, name, name_size);
    const uint8_t *space = data + 16, *pcs = data + 20;
    const bool xyz_pcs = memcmp(pcs, "XYZ ", 4) == 0, lab_pcs = memcmp(pcs, "Lab ", 4) == 0;
    icc = calloc(1, sizeof *icc);
    if (!icc) FAIL("Sem memória para o perfil ICC.");
    if (memcmp(space, "GRAY", 4) == 0 && (xyz_pcs || lab_pcs)) {
        if (!read_curve(find_tag(profile, "kTRC"), &icc->curve[0])) {
            if (unsupported) *unsupported = true;
            FAIL("Perfil de cinza sem curva kTRC.");
        }
        icc->gray = true;
        if (lab_pcs) { /* a curva dá L* / 100: guardamos a luminância Y numa tabela */
            PxIccCurve y = {0, 0, {0}, 1024, malloc(1024 * sizeof(float))};
            if (!y.table) FAIL("Sem memória para o perfil ICC.");
            for (int i = 0; i < 1024; ++i) {
                const double l = 100.0 * px_icc_curve_eval(&icc->curve[0], (float)i / 1023.0f);
                const double fy = (l + 16.0) / 116.0;
                y.table[i] = (float)(fy > 6.0 / 29.0 ? fy * fy * fy : (l / 903.2963));
            }
            free(icc->curve[0].table);
            icc->curve[0] = y;
        }
        return icc;
    }
    double r[3], g[3], b[3];
    if (memcmp(space, "RGB ", 4) != 0 || !xyz_pcs || !read_xyz(find_tag(profile, "rXYZ"), r) ||
        !read_xyz(find_tag(profile, "gXYZ"), g) || !read_xyz(find_tag(profile, "bXYZ"), b)) {
        if (unsupported) *unsupported = true;
        FAIL("Perfil ICC sem matriz RGB (tabelas, CMYK ou Lab não são convertidos).");
    }
    static const char *TRC[3] = {"rTRC", "gTRC", "bTRC"};
    for (int c = 0; c < 3; ++c)
        if (!read_curve(find_tag(profile, TRC[c]), &icc->curve[c])) {
            if (unsupported) *unsupported = true;
            FAIL("Perfil ICC RGB sem as três curvas.");
        }
    for (int i = 0; i < 3; ++i) {
        icc->matrix[i * 3 + 0] = r[i];
        icc->matrix[i * 3 + 1] = g[i];
        icc->matrix[i * 3 + 2] = b[i];
    }
    double inverse[9];
    if (!invert3(icc->matrix, inverse)) FAIL("Perfil ICC com matriz degenerada.");
    return icc;
#undef FAIL
}

/* ---- avaliação ---- */

float px_icc_curve_eval(const PxIccCurve *c, float x) {
    x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    double y;
    if (c->kind == 0) {
        const float p = x * (float)(c->count - 1);
        const int i = p >= (float)(c->count - 1) ? c->count - 2 : (int)p;
        const float f = p - (float)i;
        y = c->table[i] * (1.0f - f) + c->table[i + 1] * f;
    } else {
        const double g = c->params[0], a = c->params[1], b = c->params[2], cc = c->params[3], d = c->params[4],
                     e = c->params[5], f = c->params[6];
        switch (c->function) {
        case 0: y = pow(x, g); break;
        case 1: y = a * x + b > 0.0 ? pow(a * x + b, g) : 0.0; break;
        case 2: y = (a * x + b > 0.0 ? pow(a * x + b, g) : 0.0) + cc; break;
        case 3: y = x >= d ? (a * x + b > 0.0 ? pow(a * x + b, g) : 0.0) : cc * x; break;
        default: y = x >= d ? (a * x + b > 0.0 ? pow(a * x + b, g) : 0.0) + e : cc * x + f; break;
        }
    }
    return !isfinite(y) ? 0.0f : y < 0.0 ? 0.0f : y > 1.0 ? 1.0f : (float)y;
}

bool px_icc_is_srgb(const PxIcc *icc) {
    if (!icc->gray)
        for (int i = 0; i < 9; ++i)
            if (fabs(icc->matrix[i] - SRGB_D50[i]) > 0.003) return false;
    for (int c = 0; c < (icc->gray ? 1 : 3); ++c)
        for (int i = 0; i < 256; ++i) {
            const double v = linear_to_srgb(px_icc_curve_eval(&icc->curve[c], (float)i / 255.0f)) * 255.0;
            if (fabs(v - i) >= 0.5) return false;
        }
    return true;
}

/* Matriz do perfil (RGB linear) para sRGB linear. */
static void to_srgb_matrix(const PxIcc *icc, double out[9]) {
    double inverse[9];
    invert3(SRGB_D50, inverse);
    multiply3(inverse, icc->matrix, out);
}

static void convert_float(const PxIcc *icc, const double m[9], const float in[3], float out[3]) {
    if (icc->gray) {
        for (int c = 0; c < 3; ++c) out[c] = (float)linear_to_srgb(px_icc_curve_eval(&icc->curve[0], in[c]));
        return;
    }
    double lin[3];
    for (int c = 0; c < 3; ++c) lin[c] = px_icc_curve_eval(&icc->curve[c], in[c]);
    for (int r = 0; r < 3; ++r)
        out[r] = (float)linear_to_srgb(m[r * 3] * lin[0] + m[r * 3 + 1] * lin[1] + m[r * 3 + 2] * lin[2]);
}

PxColor8 px_icc_convert_color(const PxIcc *icc, PxColor8 c) {
    double m[9];
    to_srgb_matrix(icc, m);
    const float in[3] = {px_unit(c.r), px_unit(c.g), px_unit(c.b)};
    float out[3];
    convert_float(icc, m, in, out);
    return (PxColor8){px_byte(out[0]), px_byte(out[1]), px_byte(out[2]), c.a};
}

#define ENCODE_STEPS 16384

void px_icc_convert_raster(const PxIcc *icc, PxRaster *r) {
    if (!icc || !r) return;
    double m[9];
    to_srgb_matrix(icc, m);
    float lin[3][256];
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < 256; ++i) lin[c][i] = px_icc_curve_eval(&icc->curve[icc->gray ? 0 : c], (float)i / 255.0f);
    uint8_t *encode = malloc(ENCODE_STEPS + 1);
    if (!encode) return;
    for (int i = 0; i <= ENCODE_STEPS; ++i) encode[i] = px_byte((float)linear_to_srgb((double)i / ENCODE_STEPS));
    const float mf[9] = {(float)m[0], (float)m[1], (float)m[2], (float)m[3], (float)m[4],
                         (float)m[5], (float)m[6], (float)m[7], (float)m[8]};
    const bool gray = icc->gray;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < r->height; ++y) {
        uint8_t *p = r->data + (size_t)y * (size_t)r->width * 4u;
        for (int x = 0; x < r->width; ++x, p += 4) {
            const float a = lin[0][p[0]], b = lin[1][p[1]], c = lin[2][p[2]];
            float o[3];
            if (gray) {
                o[0] = a, o[1] = b, o[2] = c;
            } else {
                o[0] = mf[0] * a + mf[1] * b + mf[2] * c;
                o[1] = mf[3] * a + mf[4] * b + mf[5] * c;
                o[2] = mf[6] * a + mf[7] * b + mf[8] * c;
            }
            for (int k = 0; k < 3; ++k) {
                const float v = o[k] > 0.0f ? (o[k] < 1.0f ? o[k] : 1.0f) : 0.0f; /* NaN vira 0 */
                p[k] = encode[(int)(v * ENCODE_STEPS + 0.5f)];
            }
        }
    }
    free(encode);
}

/* ---- documento ---- */

static void convert_spec_color(const PxIcc *icc, const double m[9], float color[4]) {
    float out[3];
    convert_float(icc, m, color, out);
    memcpy(color, out, sizeof out);
}

void px_icc_apply_embedded(PxDocument *d, const uint8_t *data, size_t size, PxColorReport *report) {
    PxColorReport local;
    if (!report) report = &local;
    memset(report, 0, sizeof *report);
    if (!d || !data || size == 0) return;
    bool unsupported = false;
    char err[128];
    PxIcc *icc = px_icc_parse(data, size, &unsupported, report->name, sizeof report->name, err, sizeof err);
    if (!icc) {
        report->status = unsupported ? PX_COLOR_UNSUPPORTED : PX_COLOR_INVALID;
        return;
    }
    if (px_icc_is_srgb(icc)) {
        report->status = PX_COLOR_SRGB;
        px_icc_free(icc);
        return;
    }
    double m[9];
    to_srgb_matrix(icc, m);
    for (int i = 0; i < d->layer_count; ++i) {
        PxLayer *l = &d->layers[i];
        if (l->kind == PX_LAYER_FILL && l->fill) {
            PxFillSpec spec;
            px_fill_spec_copy(&spec, l->fill);
            convert_spec_color(icc, m, spec.color);
            convert_spec_color(icc, m, spec.color2);
            for (int s = 0; s < spec.stops.count && s < PX_GRADIENT_MAX_STOPS; ++s)
                convert_spec_color(icc, m, spec.stops.stops[s].color);
            px_doc_set_fill(d, i, &spec);
            px_fill_spec_clear(&spec);
        } else if (l->kind == PX_LAYER_RASTER && l->pixels) {
            px_raster_make_unique(&l->pixels);
            px_icc_convert_raster(icc, l->pixels);
        }
    }
    report->status = PX_COLOR_CONVERTED;
    px_icc_free(icc);
}

void px_color_report_text(const PxColorReport *r, char *out, size_t size) {
    if (!out || !size) return;
    out[0] = '\0';
    if (!r) return;
    char quoted[PX_ICC_NAME_MAX + 8] = "";
    if (r->name[0]) snprintf(quoted, sizeof quoted, " \xe2\x80\x9c%s\xe2\x80\x9d", r->name);
    switch (r->status) {
    case PX_COLOR_CONVERTED: snprintf(out, size, "Perfil de cor%s convertido para sRGB.", quoted[0] ? quoted : " embutido"); break;
    case PX_COLOR_UNSUPPORTED:
        snprintf(out, size, "Perfil de cor%s não convertido (tipo sem suporte): as cores entram como estão.", quoted);
        break;
    case PX_COLOR_INVALID: snprintf(out, size, "Perfil de cor danificado ignorado: as cores entram como estão."); break;
    default: break;
    }
    if (r->depth_reduced) {
        const size_t used = strlen(out);
        if (used + 1 < size)
            snprintf(out + used, size - used, "%s16 bits por canal convertidos para 8.", used ? " " : "");
    }
}
