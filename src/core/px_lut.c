/* px_lut.c — tabelas de consulta de cores .cube (ver px_lut.h). */
#include "px_lut.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static PxLut *lut_alloc(bool is_3d, int size) {
    const size_t entries = is_3d ? (size_t)size * (size_t)size * (size_t)size : (size_t)size;
    PxLut *lut = px_calloc(1, sizeof *lut);
    lut->refs = 1;
    lut->is_3d = is_3d;
    lut->size = size;
    lut->rgb = px_malloc(entries * 3u * sizeof *lut->rgb);
    for (int c = 0; c < 3; ++c) {
        lut->domain_min[c] = 0.0f;
        lut->domain_max[c] = 1.0f;
    }
    return lut;
}

PxLut *px_lut_retain(PxLut *lut) {
    if (lut) lut->refs++;
    return lut;
}

void px_lut_release(PxLut *lut) {
    if (!lut || --lut->refs > 0) return;
    free(lut->rgb);
    free(lut);
}

PxLut *px_lut_identity(int size) {
    if (size < 2 || size > PX_LUT_3D_MAX) return NULL;
    PxLut *lut = lut_alloc(true, size);
    size_t i = 0;
    for (int b = 0; b < size; ++b)
        for (int g = 0; g < size; ++g)
            for (int r = 0; r < size; ++r, i += 3) {
                lut->rgb[i] = (float)r / (float)(size - 1);
                lut->rgb[i + 1] = (float)g / (float)(size - 1);
                lut->rgb[i + 2] = (float)b / (float)(size - 1);
            }
    return lut;
}

/* ---- leitura ---- */

typedef struct Line {
    const char *text;
    size_t length;
    int number;
} Line;

static bool next_line(const char *text, size_t length, size_t *at, Line *line) {
    if (*at >= length) return false;
    const size_t start = *at;
    while (*at < length && text[*at] != '\n' && text[*at] != '\r') (*at)++;
    line->text = text + start;
    line->length = *at - start;
    line->number++;
    if (*at < length && text[*at] == '\r') (*at)++;
    if (*at < length && text[*at] == '\n') (*at)++;
    return true;
}

/* Números da linha (até `max`); quantos leu, ou -1 se sobrar algo que não é número. */
/* Número decimal com ponto, sempre: strtod segue o locale (vírgula em pt_BR quando a
 * interface o ativa), e o .cube é escrito com ponto em qualquer país. */
static bool parse_decimal(const char *s, double *out) {
    double sign = 1.0, value = 0.0;
    if (*s == '+' || *s == '-') sign = *s++ == '-' ? -1.0 : 1.0;
    int digits = 0;
    while (isdigit((unsigned char)*s)) value = value * 10.0 + (*s++ - '0'), digits++;
    if (*s == '.') {
        double scale = 0.1;
        for (++s; isdigit((unsigned char)*s); ++s, scale *= 0.1) value += (*s - '0') * scale, digits++;
    }
    if (!digits) return false;
    if (*s == 'e' || *s == 'E') {
        ++s;
        int esign = 1, exponent = 0, edigits = 0;
        if (*s == '+' || *s == '-') esign = *s++ == '-' ? -1 : 1;
        while (isdigit((unsigned char)*s)) {
            if (exponent < 1000) exponent = exponent * 10 + (*s - '0');
            ++s, edigits++;
        }
        if (!edigits) return false;
        value *= pow(10.0, esign * exponent);
    }
    if (*s != '\0' || !isfinite(value)) return false;
    *out = sign * value;
    return true;
}

static int read_numbers(const char *p, const char *end, double *out, int max) {
    char buffer[256];
    int count = 0;
    while (p < end) {
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p >= end) break;
        const char *start = p;
        while (p < end && !isspace((unsigned char)*p)) p++;
        const size_t n = (size_t)(p - start);
        if (n >= sizeof buffer || count >= max) return -1;
        memcpy(buffer, start, n);
        buffer[n] = '\0';
        double value = 0.0;
        if (!parse_decimal(buffer, &value)) return -1;
        out[count++] = value;
    }
    return count;
}

static bool keyword(const Line *line, const char *word, const char **rest) {
    const size_t n = strlen(word);
    if (line->length < n || memcmp(line->text, word, n) != 0) return false;
    if (line->length > n && !isspace((unsigned char)line->text[n])) return false;
    *rest = line->text + n;
    return true;
}

PxLut *px_lut_parse(const char *text, size_t length, char *err, size_t err_size) {
#define FAIL(...)                                                                                                     \
    do {                                                                                                              \
        if (err && err_size) snprintf(err, err_size, __VA_ARGS__);                                                    \
        px_lut_release(lut);                                                                                          \
        return NULL;                                                                                                  \
    } while (0)
    PxLut *lut = NULL;
    if (!text) FAIL("Arquivo .cube vazio.");
    char title[PX_LUT_TITLE_MAX] = "";
    double dmin[3] = {0, 0, 0}, dmax[3] = {1, 1, 1};
    size_t at = 0, filled = 0, entries = 0;
    Line line = {NULL, 0, 0};
    while (next_line(text, length, &at, &line)) {
        while (line.length && isspace((unsigned char)line.text[0])) line.text++, line.length--;
        while (line.length && isspace((unsigned char)line.text[line.length - 1])) line.length--;
        if (line.length == 0 || line.text[0] == '#') continue;
        const char *end = line.text + line.length, *rest = NULL;
        double v[3];
        if (keyword(&line, "TITLE", &rest)) {
            const char *open = memchr(rest, '"', (size_t)(end - rest));
            const char *close = open ? memchr(open + 1, '"', (size_t)(end - open - 1)) : NULL;
            if (open && close) {
                const size_t n = (size_t)(close - open - 1) < sizeof title - 1 ? (size_t)(close - open - 1) : sizeof title - 1;
                memcpy(title, open + 1, n);
                title[n] = '\0';
            }
        } else if (keyword(&line, "LUT_3D_SIZE", &rest) || keyword(&line, "LUT_1D_SIZE", &rest)) {
            const bool is_3d = line.text[4] == '3';
            if (lut) FAIL("Linha %d: o tamanho da LUT aparece duas vezes.", line.number);
            if (read_numbers(rest, end, v, 1) != 1 || v[0] != floor(v[0]) || v[0] < 2 ||
                v[0] > (is_3d ? PX_LUT_3D_MAX : PX_LUT_1D_MAX))
                FAIL("Linha %d: tamanho de LUT %s inválido (2 a %d).", line.number, is_3d ? "3D" : "1D",
                     is_3d ? PX_LUT_3D_MAX : PX_LUT_1D_MAX);
            lut = lut_alloc(is_3d, (int)v[0]);
            entries = is_3d ? (size_t)lut->size * (size_t)lut->size * (size_t)lut->size : (size_t)lut->size;
        } else if (keyword(&line, "DOMAIN_MIN", &rest) || keyword(&line, "DOMAIN_MAX", &rest)) {
            if (read_numbers(rest, end, v, 3) != 3) FAIL("Linha %d: o domínio precisa de três números.", line.number);
            memcpy(line.text[7] == 'M' && line.text[8] == 'I' ? dmin : dmax, v, sizeof v);
        } else if (keyword(&line, "LUT_3D_INPUT_RANGE", &rest) || keyword(&line, "LUT_1D_INPUT_RANGE", &rest)) {
            if (read_numbers(rest, end, v, 2) != 2) FAIL("Linha %d: a faixa de entrada precisa de dois números.", line.number);
            for (int c = 0; c < 3; ++c) {
                dmin[c] = v[0];
                dmax[c] = v[1];
            }
        } else if (isalpha((unsigned char)line.text[0])) {
            continue; /* palavra-chave de outro programa: ignorada, como a especificação pede */
        } else {
            if (!lut) FAIL("Linha %d: dados antes de LUT_3D_SIZE ou LUT_1D_SIZE.", line.number);
            if (filled >= entries) FAIL("Linha %d: há mais entradas que o tamanho declarado.", line.number);
            if (read_numbers(line.text, end, v, 3) != 3) FAIL("Linha %d: esperava três números.", line.number);
            for (int c = 0; c < 3; ++c) lut->rgb[filled * 3u + (size_t)c] = (float)v[c];
            filled++;
        }
    }
    if (!lut) FAIL("Arquivo .cube sem LUT_3D_SIZE nem LUT_1D_SIZE.");
    if (filled != entries)
        FAIL("A LUT declara %lu entradas e o arquivo tem %lu.", (unsigned long)entries, (unsigned long)filled);
    for (int c = 0; c < 3; ++c) {
        if (!(dmax[c] > dmin[c])) FAIL("Domínio inválido: o máximo precisa ser maior que o mínimo.");
        lut->domain_min[c] = (float)dmin[c];
        lut->domain_max[c] = (float)dmax[c];
    }
    px_strlcpy(lut->title, title, sizeof lut->title);
    return lut;
#undef FAIL
}

/* ---- consulta ---- */

/* Posição contínua 0..size-1 do valor no domínio do canal. */
static float lut_position(const PxLut *lut, int c, float x) {
    float t = (x - lut->domain_min[c]) / (lut->domain_max[c] - lut->domain_min[c]);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * (float)(lut->size - 1);
}

void px_lut_sample(const PxLut *lut, const float in[3], float out[3]) {
    if (!lut->is_3d) {
        for (int c = 0; c < 3; ++c) {
            const float p = lut_position(lut, c, in[c]);
            const int i = p >= (float)(lut->size - 1) ? lut->size - 2 : (int)p;
            const float f = p - (float)i;
            out[c] = lut->rgb[(size_t)i * 3u + (size_t)c] * (1.0f - f) + lut->rgb[(size_t)(i + 1) * 3u + (size_t)c] * f;
        }
        return;
    }
    int i0[3];
    float f[3];
    for (int c = 0; c < 3; ++c) {
        const float p = lut_position(lut, c, in[c]);
        i0[c] = p >= (float)(lut->size - 1) ? lut->size - 2 : (int)p;
        f[c] = p - (float)i0[c];
    }
    const size_t n = (size_t)lut->size;
    const size_t sr = 3u, sg = 3u * n, sb = 3u * n * n;
    const float *base = lut->rgb + (size_t)i0[0] * sr + (size_t)i0[1] * sg + (size_t)i0[2] * sb;
    for (int c = 0; c < 3; ++c) {
        const float *p = base + c;
        const float c00 = p[0] * (1.0f - f[0]) + p[sr] * f[0];
        const float c10 = p[sg] * (1.0f - f[0]) + p[sg + sr] * f[0];
        const float c01 = p[sb] * (1.0f - f[0]) + p[sb + sr] * f[0];
        const float c11 = p[sb + sg] * (1.0f - f[0]) + p[sb + sg + sr] * f[0];
        const float c0 = c00 * (1.0f - f[1]) + c10 * f[1];
        const float c1 = c01 * (1.0f - f[1]) + c11 * f[1];
        out[c] = c0 * (1.0f - f[2]) + c1 * f[2];
    }
}

bool px_lut_apply_layer(PxDocument *d, int layer_index, const PxRaster *original, const PxLut *lut, float amount) {
    if (!d || !lut || !original || layer_index < 0 || layer_index >= d->layer_count || !isfinite(amount)) return false;
    PxLayer *l = &d->layers[layer_index];
    if (!px_layer_accepts_pixels(l) || px_doc_layer_locked(d, layer_index)) return false;
    amount = amount < 0.0f ? 0.0f : amount > 1.0f ? 1.0f : amount;
    PxRaster *out = px_raster_new(original->width, original->height);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < out->height; ++y) {
        for (int x = 0; x < out->width; ++x) {
            const uint8_t *s = px_raster_at(original, x, y);
            uint8_t *o = px_raster_at(out, x, y);
            const float w = amount * (d->selection ? px_doc_selection_weight(d, x + l->x, y + l->y) : 1.0f);
            if (w <= 0.0f) {
                memcpy(o, s, 4);
                continue;
            }
            const float in[3] = {px_unit(s[0]), px_unit(s[1]), px_unit(s[2])};
            float mapped[3];
            px_lut_sample(lut, in, mapped);
            for (int c = 0; c < 3; ++c) o[c] = px_byte(in[c] + (mapped[c] - in[c]) * w);
            o[3] = s[3];
        }
    }
    px_raster_release(l->pixels);
    l->pixels = out;
    return true;
}
