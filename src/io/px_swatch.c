/*
 * px_swatch.c — leitura e gravação de .aco e .ase (px_swatch.h). Tudo que vem do
 * arquivo é conferido contra o tamanho do buffer antes de ser lido.
 */
#include "io/px_swatch.h"

#include "io/px_file.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Leitura big-endian com limite
 * ------------------------------------------------------------------------- */

typedef struct Reader {
    const uint8_t *data;
    size_t size, pos;
    bool ok;
} Reader;

static bool has(Reader *r, size_t n) {
    if (!r->ok || n > r->size - r->pos) r->ok = false;
    return r->ok;
}

static uint16_t u16(Reader *r) {
    if (!has(r, 2)) return 0;
    const uint8_t *p = r->data + r->pos;
    r->pos += 2;
    return (uint16_t)(p[0] << 8 | p[1]);
}

static uint32_t u32(Reader *r) {
    if (!has(r, 4)) return 0;
    const uint8_t *p = r->data + r->pos;
    r->pos += 4;
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static float f32(Reader *r) {
    uint32_t bits = u32(r);
    float value;
    memcpy(&value, &bits, sizeof value);
    return isfinite(value) ? value : 0.0f;
}

/* ---------------------------------------------------------------------------
 * Texto: UTF-16 big-endian <-> UTF-8
 * ------------------------------------------------------------------------- */

static size_t put_utf8(char *out, size_t room, uint32_t code) {
    char seq[4];
    size_t n;
    if (code < 0x80) {
        seq[0] = (char)code, n = 1;
    } else if (code < 0x800) {
        seq[0] = (char)(0xC0 | code >> 6), seq[1] = (char)(0x80 | (code & 0x3F)), n = 2;
    } else if (code < 0x10000) {
        seq[0] = (char)(0xE0 | code >> 12), seq[1] = (char)(0x80 | (code >> 6 & 0x3F));
        seq[2] = (char)(0x80 | (code & 0x3F)), n = 3;
    } else {
        seq[0] = (char)(0xF0 | code >> 18), seq[1] = (char)(0x80 | (code >> 12 & 0x3F));
        seq[2] = (char)(0x80 | (code >> 6 & 0x3F)), seq[3] = (char)(0x80 | (code & 0x3F)), n = 4;
    }
    if (n > room) return 0; /* não corta uma sequência no meio */
    memcpy(out, seq, n);
    return n;
}

/* Lê `units` unidades UTF-16 (a última costuma ser o zero final) para name. */
static void read_name(Reader *r, uint32_t units, char name[PX_SWATCH_NAME]) {
    size_t used = 0;
    name[0] = '\0';
    if (!has(r, (size_t)units * 2)) return;
    for (uint32_t i = 0; i < units; ++i) {
        uint32_t code = u16(r);
        if (code >= 0xD800 && code <= 0xDBFF && i + 1 < units) { /* par substituto */
            uint32_t low = (uint32_t)(r->data[r->pos] << 8 | r->data[r->pos + 1]);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                r->pos += 2, ++i;
                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
            } else {
                code = 0xFFFD;
            }
        } else if (code >= 0xD800 && code <= 0xDFFF) {
            code = 0xFFFD;
        }
        if (code == 0) continue; /* zero final (ou no meio): ignorado */
        if (code < 0x20) code = ' ';
        size_t n = put_utf8(name + used, PX_SWATCH_NAME - 1 - used, code);
        used += n;
    }
    name[used] = '\0';
}

/* Próximo ponto de código de s (UTF-8); byte inválido vira U+FFFD e avança 1. */
static uint32_t next_code(const unsigned char **s) {
    const unsigned char *p = *s;
    uint32_t code;
    size_t n;
    if (p[0] < 0x80) code = p[0], n = 1;
    else if ((p[0] & 0xE0) == 0xC0) code = p[0] & 0x1Fu, n = 2;
    else if ((p[0] & 0xF0) == 0xE0) code = p[0] & 0x0Fu, n = 3;
    else if ((p[0] & 0xF8) == 0xF0) code = p[0] & 0x07u, n = 4;
    else {
        *s = p + 1;
        return 0xFFFD;
    }
    for (size_t i = 1; i < n; ++i) {
        if ((p[i] & 0xC0) != 0x80) {
            *s = p + 1;
            return 0xFFFD;
        }
        code = code << 6 | (p[i] & 0x3Fu);
    }
    *s = p + n;
    return code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF) ? 0xFFFD : code;
}

/* UTF-16 do nome com o zero final; devolve o número de unidades (≥ 1). */
static uint32_t utf16_units(const char *name, uint16_t out[PX_SWATCH_NAME * 2 + 1]) {
    uint32_t n = 0;
    const unsigned char *s = (const unsigned char *)name;
    while (*s && n < PX_SWATCH_NAME * 2 - 1) {
        uint32_t code = next_code(&s);
        if (code >= 0x10000) {
            code -= 0x10000;
            out[n++] = (uint16_t)(0xD800 + (code >> 10));
            out[n++] = (uint16_t)(0xDC00 + (code & 0x3FF));
        } else {
            out[n++] = (uint16_t)code;
        }
    }
    out[n++] = 0;
    return n;
}

/* ---------------------------------------------------------------------------
 * Conversões para sRGB 8 bits (aproximadas, sem perfil)
 * ------------------------------------------------------------------------- */

static uint8_t byte01(float v) { return (uint8_t)lrintf(px_clampf(v, 0.0f, 1.0f) * 255.0f); }

static void set_rgb(PxSwatch *s, float r, float g, float b) {
    s->rgb[0] = byte01(r), s->rgb[1] = byte01(g), s->rgb[2] = byte01(b);
}

static void from_hsb(PxSwatch *s, float h, float sat, float v) {
    h = fmodf(h, 360.0f) / 60.0f;
    if (h < 0) h += 6.0f;
    int sector = (int)h % 6;
    float f = h - floorf(h), p = v * (1 - sat), q = v * (1 - sat * f), t = v * (1 - sat * (1 - f));
    const float rgb[6][3] = {{v, t, p}, {q, v, p}, {p, v, t}, {p, q, v}, {t, p, v}, {v, p, q}};
    set_rgb(s, rgb[sector][0], rgb[sector][1], rgb[sector][2]);
}

/* c, m, y, k = fração de tinta 0..1 */
static void from_cmyk(PxSwatch *s, float c, float m, float y, float k) {
    set_rgb(s, (1 - c) * (1 - k), (1 - m) * (1 - k), (1 - y) * (1 - k));
}

static float lab_inverse(float t) {
    const float d = 6.0f / 29.0f;
    return t > d ? t * t * t : 3 * d * d * (t - 4.0f / 29.0f);
}

static float srgb_encode(float c) {
    c = px_clampf(c, 0.0f, 1.0f);
    return c <= 0.0031308f ? 12.92f * c : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
}

/* CIE L*a*b* (D50, como no Photoshop) → sRGB com a matriz adaptada por Bradford. */
static void from_lab(PxSwatch *s, float l, float a, float b) {
    float fy = (l + 16.0f) / 116.0f, fx = fy + a / 500.0f, fz = fy - b / 200.0f;
    float x = 0.96422f * lab_inverse(fx), y = lab_inverse(fy), z = 0.82521f * lab_inverse(fz);
    float r = 3.1338561f * x - 1.6168667f * y - 0.4906146f * z;
    float g = -0.9787684f * x + 1.9161415f * y + 0.0334540f * z;
    float bl = 0.0719453f * x - 0.2289914f * y + 1.4052427f * z;
    set_rgb(s, srgb_encode(r), srgb_encode(g), srgb_encode(bl));
}

/* ---------------------------------------------------------------------------
 * Leitura
 * ------------------------------------------------------------------------- */

typedef struct List {
    PxSwatch *items;
    int count, capacity;
} List;

static PxSwatch *push(List *l) {
    if (l->count >= PX_SWATCH_MAX) return NULL;
    if (l->count == l->capacity) {
        l->capacity = l->capacity ? l->capacity * 2 : 32;
        l->items = px_realloc(l->items, (size_t)l->capacity * sizeof *l->items);
    }
    PxSwatch *s = &l->items[l->count++];
    memset(s, 0, sizeof *s);
    return s;
}

/* Cor de 10 bytes do .aco; false se o espaço não for convertido. */
static bool aco_color(Reader *r, PxSwatch *s) {
    uint16_t space = u16(r), w = u16(r), x = u16(r), y = u16(r), z = u16(r);
    const float k = 1.0f / 65535.0f;
    switch (space) {
    case 0: set_rgb(s, w * k, x * k, y * k); return true;
    case 1: from_hsb(s, w * k * 360.0f, x * k, y * k); return true;
    case 2: from_cmyk(s, 1 - w * k, 1 - x * k, 1 - y * k, 1 - z * k); return true; /* 0 = 100% de tinta */
    case 7: from_lab(s, px_minf(w, 10000) / 100.0f, (int16_t)x / 100.0f, (int16_t)y / 100.0f); return true;
    case 8: { /* 0..10000 como porcentagem de preto, como o modo Tons de cinza */
        float gray = 1.0f - px_minf(w, 10000) / 10000.0f;
        set_rgb(s, gray, gray, gray);
        return true;
    }
    default: return false;
    }
}

static bool decode_aco(Reader *r, List *out, char *err, size_t err_size) {
    uint16_t version = u16(r), count = u16(r);
    if (version == 1) {
        size_t v1_end = r->pos + (size_t)count * 10;
        if (!has(r, (size_t)count * 10)) {
            px_set_error(err, err_size, "Arquivo .aco incompleto.");
            return false;
        }
        Reader v2 = {r->data, r->size, v1_end, true};
        if (v1_end + 4 <= r->size && u16(&v2) == 2) { /* a seção 2 repete as cores com nome */
            r->pos = v1_end;
            version = u16(r), count = u16(r);
        } else {
            for (int i = 0; i < count; ++i) {
                PxSwatch s;
                memset(&s, 0, sizeof s);
                if (aco_color(r, &s)) {
                    PxSwatch *slot = push(out);
                    if (slot) *slot = s;
                }
            }
            return r->ok;
        }
    }
    if (version != 2) {
        px_set_error(err, err_size, "Versão de .aco desconhecida (%u).", version);
        return false;
    }
    for (int i = 0; i < count && r->ok; ++i) {
        PxSwatch s;
        memset(&s, 0, sizeof s);
        bool known = aco_color(r, &s);
        uint32_t units = u32(r);
        if (!r->ok || units > (r->size - r->pos) / 2) {
            r->ok = false;
            break;
        }
        read_name(r, units, s.name);
        PxSwatch *slot = known ? push(out) : NULL;
        if (slot) *slot = s;
    }
    if (!r->ok) px_set_error(err, err_size, "Arquivo .aco incompleto.");
    return r->ok;
}

static bool decode_ase(Reader *r, List *out, char *err, size_t err_size) {
    r->pos = 4; /* "ASEF" */
    uint16_t major = u16(r);
    u16(r); /* versão menor */
    uint32_t blocks = u32(r);
    if (!r->ok || major != 1) {
        px_set_error(err, err_size, "Versão de .ase desconhecida.");
        return false;
    }
    for (uint32_t i = 0; i < blocks && r->ok; ++i) {
        uint16_t type = u16(r);
        uint32_t length = u32(r);
        if (!r->ok || length > r->size - r->pos) {
            r->ok = false;
            break;
        }
        Reader block = {r->data, r->pos + length, r->pos, true};
        r->pos += length;
        if (type != 0x0001) continue; /* início e fim de grupo: só nomes */
        PxSwatch s;
        memset(&s, 0, sizeof s);
        uint16_t units = u16(&block);
        read_name(&block, units, s.name);
        if (!has(&block, 4)) continue;
        char model[5] = {0};
        memcpy(model, block.data + block.pos, 4);
        block.pos += 4;
        bool known = true;
        if (!strcmp(model, "RGB ")) {
            float red = f32(&block), green = f32(&block), blue = f32(&block);
            set_rgb(&s, red, green, blue);
        } else if (!strcmp(model, "CMYK")) {
            float c = f32(&block), m = f32(&block), y = f32(&block), k = f32(&block);
            from_cmyk(&s, px_clamp01(c), px_clamp01(m), px_clamp01(y), px_clamp01(k));
        } else if (!strcmp(model, "LAB ")) {
            float l = f32(&block), a = f32(&block), b = f32(&block);
            from_lab(&s, px_clampf(l, 0.0f, 1.0f) * 100.0f, a, b);
        } else if (!strcmp(model, "Gray")) {
            float gray = 1.0f - px_clamp01(f32(&block)); /* como no .aco: quantidade de preto */
            set_rgb(&s, gray, gray, gray);
        } else {
            known = false;
        }
        if (!block.ok || !known) continue;
        PxSwatch *slot = push(out);
        if (slot) *slot = s;
    }
    if (!r->ok) px_set_error(err, err_size, "Arquivo .ase incompleto.");
    return r->ok;
}

PxSwatch *px_swatches_decode(const uint8_t *data, size_t size, int *count, char *err, size_t err_size) {
    if (count) *count = 0;
    if (!data || !count || size < 4) {
        px_set_error(err, err_size, "Arquivo de amostras vazio ou curto demais.");
        return NULL;
    }
    Reader r = {data, size, 0, true};
    List list = {0};
    bool ok = memcmp(data, "ASEF", 4) == 0 ? decode_ase(&r, &list, err, err_size)
                                           : decode_aco(&r, &list, err, err_size);
    if (!ok) {
        free(list.items);
        return NULL;
    }
    if (!list.items) list.items = px_realloc(NULL, sizeof *list.items); /* lista vazia, mas não NULL */
    *count = list.count;
    return list.items;
}

PxSwatch *px_swatches_load(const char *path, int *count, char *err, size_t err_size) {
    size_t size = 0;
    uint8_t *data = px_read_file(path, &size);
    if (!data) {
        px_set_error(err, err_size, "Não foi possível ler \"%s\".", px_path_basename(path));
        if (count) *count = 0;
        return NULL;
    }
    PxSwatch *list = px_swatches_decode(data, size, count, err, err_size);
    free(data);
    return list;
}

/* ---------------------------------------------------------------------------
 * Gravação
 * ------------------------------------------------------------------------- */

typedef struct Writer {
    uint8_t *data;
    size_t size, capacity;
} Writer;

static void put(Writer *w, const void *bytes, size_t n) {
    if (w->size + n > w->capacity) {
        size_t cap = w->capacity ? w->capacity : 1024;
        while (cap < w->size + n) cap *= 2;
        w->data = px_realloc(w->data, cap);
        w->capacity = cap;
    }
    memcpy(w->data + w->size, bytes, n);
    w->size += n;
}

static void put16(Writer *w, uint32_t v) { put(w, (uint8_t[]){(uint8_t)(v >> 8), (uint8_t)v}, 2); }

static void put32(Writer *w, uint32_t v) {
    put(w, (uint8_t[]){(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v}, 4);
}

static void put_f32(Writer *w, float v) {
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    put32(w, bits);
}

static void put_aco_rgb(Writer *w, const PxSwatch *s) {
    put16(w, 0);
    for (int c = 0; c < 3; ++c) put16(w, s->rgb[c] * 257u);
    put16(w, 0);
}

bool px_swatches_encode(const PxSwatch *swatches, int count, PxSwatchFormat format, uint8_t **data, size_t *size) {
    if (!data || !size || count < 0 || count > PX_SWATCH_MAX || (count && !swatches) ||
        (unsigned)format >= PX_SWATCH_FORMAT_COUNT)
        return false;
    Writer w = {0};
    uint16_t name[PX_SWATCH_NAME * 2 + 1];
    if (format == PX_SWATCH_ACO) { /* versão 1 para leitores antigos, versão 2 com os nomes */
        put16(&w, 1);
        put16(&w, (uint32_t)count);
        for (int i = 0; i < count; ++i) put_aco_rgb(&w, &swatches[i]);
        put16(&w, 2);
        put16(&w, (uint32_t)count);
        for (int i = 0; i < count; ++i) {
            put_aco_rgb(&w, &swatches[i]);
            uint32_t units = utf16_units(swatches[i].name, name);
            put32(&w, units);
            for (uint32_t u = 0; u < units; ++u) put16(&w, name[u]);
        }
    } else {
        put(&w, "ASEF", 4);
        put16(&w, 1);
        put16(&w, 0);
        put32(&w, (uint32_t)count);
        for (int i = 0; i < count; ++i) {
            uint32_t units = utf16_units(swatches[i].name, name);
            put16(&w, 0x0001);
            put32(&w, 2 + units * 2 + 4 + 3 * 4 + 2);
            put16(&w, units);
            for (uint32_t u = 0; u < units; ++u) put16(&w, name[u]);
            put(&w, "RGB ", 4);
            for (int c = 0; c < 3; ++c) put_f32(&w, swatches[i].rgb[c] / 255.0f);
            put16(&w, 2); /* cor comum (nem global nem especial) */
        }
    }
    *data = w.data;
    *size = w.size;
    return true;
}

bool px_swatches_save(const char *path, const PxSwatch *swatches, int count, PxSwatchFormat format, char *err,
                      size_t err_size) {
    uint8_t *data = NULL;
    size_t size = 0;
    if (!path || !px_swatches_encode(swatches, count, format, &data, &size)) {
        px_set_error(err, err_size, "Amostras inválidas para gravar.");
        return false;
    }
    bool ok = px_write_file_atomic(path, data, size);
    free(data);
    if (!ok) px_set_error(err, err_size, "Não foi possível gravar \"%s\".", px_path_basename(path));
    return ok;
}
