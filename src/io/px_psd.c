/*
 * px_psd.c — leitura e gravação de Photoshop com camadas (ver px_psd.h).
 *
 * Estrutura do arquivo (todos os inteiros em big-endian):
 *   cabeçalho (26 bytes) · dados do modo de cor · recursos de imagem ·
 *   camadas e máscaras (registros das camadas, de baixo para cima, e depois os
 *   canais de cada uma) · imagem composta (canais planares).
 * No PSB (versão 2) alguns comprimentos têm 8 bytes e as contagens de linha do RLE, 4.
 */
#include "io/px_psd.h"
#include "core/px_composite.h"
#include "core/px_fill.h"
#include "core/px_path.h"
#include "core/px_style.h"
#include "io/px_file.h"
#include "io/px_image.h"
#include "io/px_tiff.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PSD_MAX_CHANNELS 56   /* limite da especificação por camada e no cabeçalho */
#define PSD_MAX_RECORDS 10000 /* mesmo teto do .apx */
#define PSD_MODE_GRAY 1
#define PSD_MODE_RGB 3
#define PSD_DIVIDER_NAME "</Layer group>"

/* Chaves de modo na ordem de PxBlendMode; "pass" (atravessar) vira Normal. */
static const char BLEND_KEYS[PX_BLEND_COUNT][5] = {
    "norm", "diss", "dark", "mul ", "idiv", "lbrn", "dkCl", "lite", "scrn", "div ", "lddg", "lgCl", "over", "sLit",
    "hLit", "vLit", "lLit", "pLit", "hMix", "diff", "smud", "fsub", "fdiv", "hue ", "sat ", "colr", "lum ",
};

static PxBlendMode blend_from_key(const char key[4]) {
    for (int i = 0; i < PX_BLEND_COUNT; ++i)
        if (memcmp(key, BLEND_KEYS[i], 4) == 0) return (PxBlendMode)i;
    return PX_BLEND_NORMAL;
}

/* Chaves de blocos que fazem da camada um ajuste (sem pixels próprios). */
static const char ADJUSTMENT_KEYS[][5] = {
    "brit", "levl", "curv", "expA", "vibA", "hue ", "hue2", "blnc", "blwh", "phfl",
    "mixr", "clrL", "nvrt", "post", "thrs", "grdm", "selc", "CgEd",
};

/* ================================ leitura ================================ */

typedef struct Reader {
    const uint8_t *data;
    size_t size, pos;
    bool ok;
} Reader;

static const uint8_t *take(Reader *r, uint64_t n) {
    if (!r->ok || n > (uint64_t)(r->size - r->pos)) {
        r->ok = false;
        return NULL;
    }
    const uint8_t *p = r->data + r->pos;
    r->pos += (size_t)n;
    return p;
}

static uint8_t get_u8(Reader *r) {
    const uint8_t *p = take(r, 1);
    return p ? p[0] : 0;
}

static uint16_t get_u16(Reader *r) {
    const uint8_t *p = take(r, 2);
    return p ? (uint16_t)(p[0] << 8 | p[1]) : 0;
}

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
}

static uint32_t get_u32(Reader *r) {
    const uint8_t *p = take(r, 4);
    return p ? be32(p) : 0;
}

static int32_t get_s32(Reader *r) { return (int32_t)get_u32(r); }

static uint64_t get_u64(Reader *r) {
    const uint64_t high = get_u32(r);
    return high << 32 | get_u32(r);
}

static uint64_t get_len(Reader *r, bool wide) { return wide ? get_u64(r) : get_u32(r); }

/* Os próximos n bytes como leitor próprio; r avança. */
static Reader sub(Reader *r, uint64_t n) {
    const uint8_t *p = take(r, n);
    return (Reader){p, p ? (size_t)n : 0u, 0, p != NULL};
}

/* Pula até n bytes sem falhar no fim (preenchimentos que alguns gravadores omitem). */
static void skip_up_to(Reader *r, size_t n) {
    const size_t left = r->size - r->pos;
    r->pos += n < left ? n : left;
}

static double be_double(const uint8_t *p) {
    uint64_t bits = 0;
    for (int i = 0; i < 8; ++i) bits = bits << 8 | p[i];
    double value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

typedef struct Header {
    bool psb;
    int channels, width, height, depth, mode;
} Header;

/* ---- texto ---- */

/* Metade alta do MacRoman (0x80..0xFF), a codificação histórica dos nomes Pascal do PSD. */
static const uint16_t MAC_ROMAN[128] = {
    0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1,
    0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7, 0x00E9, 0x00E8,
    0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3,
    0x00F2, 0x00F4, 0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC,
    0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF,
    0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8,
    0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211,
    0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8,
    0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB,
    0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153,
    0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA,
    0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,
    0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1,
    0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,
    0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC,
    0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,
};


static size_t put_utf8(char *out, size_t at, size_t cap, uint32_t c) {
    char tmp[4];
    size_t n;
    if (c < 0x80) {
        tmp[0] = (char)c;
        n = 1;
    } else if (c < 0x800) {
        tmp[0] = (char)(0xC0 | c >> 6);
        tmp[1] = (char)(0x80 | (c & 0x3F));
        n = 2;
    } else if (c < 0x10000) {
        tmp[0] = (char)(0xE0 | c >> 12);
        tmp[1] = (char)(0x80 | (c >> 6 & 0x3F));
        tmp[2] = (char)(0x80 | (c & 0x3F));
        n = 3;
    } else {
        tmp[0] = (char)(0xF0 | c >> 18);
        tmp[1] = (char)(0x80 | (c >> 12 & 0x3F));
        tmp[2] = (char)(0x80 | (c >> 6 & 0x3F));
        tmp[3] = (char)(0x80 | (c & 0x3F));
        n = 4;
    }
    if (at + n >= cap) return at; /* não cabe: para sem partir o caractere */
    memcpy(out + at, tmp, n);
    return at + n;
}

static uint32_t printable(uint32_t c) { return c < 0x20 || (c >= 0x7F && c < 0xA0) ? ' ' : c; }

/* Nome Pascal (MacRoman) para UTF-8. O nome completo, quando há, vem do bloco luni. */
static void pascal_name(const uint8_t *p, size_t n, char *out, size_t size) {
    size_t at = 0;
    for (size_t i = 0; i < n && p; ++i) at = put_utf8(out, at, size, printable(p[i] < 0x80 ? p[i] : MAC_ROMAN[p[i] - 0x80]));
    out[at] = '\0';
}

/* UTF-16 big-endian para UTF-8; para no primeiro zero. */
static void utf16_name(const uint8_t *p, uint32_t count, char *out, size_t size) {
    size_t at = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t c = (uint32_t)p[2 * i] << 8 | p[2 * i + 1];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < count) {
            const uint32_t low = (uint32_t)p[2 * i + 2] << 8 | p[2 * i + 3];
            if (low >= 0xDC00 && low < 0xE000) {
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                ++i;
            } else {
                c = 0xFFFD;
            }
        } else if (c >= 0xD800 && c < 0xE000) {
            c = 0xFFFD;
        }
        if (c == 0) break;
        at = put_utf8(out, at, size, printable(c));
    }
    out[at] = '\0';
}

/* ---- registros de camada ---- */

typedef struct PsdChannel {
    int16_t id;
    uint64_t length;     /* inclui os 2 bytes do código de compressão */
    const uint8_t *data; /* no arquivo, a partir do código de compressão */
} PsdChannel;

typedef struct PsdMask {
    bool present;
    int32_t top, left, bottom, right;
    uint8_t color, flags;
} PsdMask;

typedef struct PsdRecord {
    int32_t top, left, bottom, right;
    int channel_count;
    PsdChannel channels[PSD_MAX_CHANNELS];
    char blend[4];
    uint8_t opacity, clipping, flags;
    PsdMask mask, real_mask;
    char name[PX_LAYER_NAME_MAX];
    uint32_t section; /* lsct: 0 camada, 1 e 2 grupo (aberto/fechado), 3 fim de grupo */
    char section_blend[4];
    bool has_section_blend;
    uint32_t protect;
    bool adjustment; /* ajuste ou preenchimento sem cor lida: não tem pixels a importar */
    bool other_fill; /* degradê ou padrão: só os pixels gravados, se houver */
    bool solid;
    float solid_rgb[3];
    PxPath *vector; /* máscara vetorial em coordenadas do documento */
    bool vector_invert, vector_disabled;
} PsdRecord;

static void read_mask_info(Reader *m, PsdRecord *rec) {
    PsdMask *k = &rec->mask;
    k->top = get_s32(m);
    k->left = get_s32(m);
    k->bottom = get_s32(m);
    k->right = get_s32(m);
    k->color = get_u8(m);
    k->flags = get_u8(m);
    if (k->flags & 0x10) { /* parâmetros de densidade e suavização: lidos e ignorados */
        const uint8_t params = get_u8(m);
        if (params & 1) get_u8(m);
        if (params & 2) take(m, 8);
        if (params & 4) get_u8(m);
        if (params & 8) take(m, 8);
    }
    k->present = m->ok;
    if (m->ok && m->size - m->pos >= 18) { /* máscara "real" quando há também uma vetorial */
        PsdMask *real = &rec->real_mask;
        real->flags = get_u8(m);
        real->color = get_u8(m);
        real->top = get_s32(m);
        real->left = get_s32(m);
        real->bottom = get_s32(m);
        real->right = get_s32(m);
        real->present = m->ok;
    }
}

/* Cor de um descritor SoCo: procura as chaves "Rd  ", "Grn " e "Bl  " do tipo doub. */
static bool find_double(const uint8_t *p, size_t n, const char *key, double *out) {
    for (size_t i = 0; i + 16 <= n; ++i) {
        if (memcmp(p + i, key, 4) == 0 && memcmp(p + i + 4, "doub", 4) == 0) {
            *out = be_double(p + i + 8);
            return isfinite(*out);
        }
    }
    return false;
}

static void read_solid(const Reader *body, PsdRecord *rec) {
    double rgb[3];
    if (find_double(body->data, body->size, "Rd  ", &rgb[0]) && find_double(body->data, body->size, "Grn ", &rgb[1]) &&
        find_double(body->data, body->size, "Bl  ", &rgb[2])) {
        for (int c = 0; c < 3; ++c) rec->solid_rgb[c] = (float)(rgb[c] < 0.0 ? 0.0 : rgb[c] > 255.0 ? 1.0 : rgb[c] / 255.0);
        rec->solid = true;
    } else {
        rec->adjustment = true; /* outro modelo de cor: sem equivalente */
    }
}

/* Coordenada 8.24 com sinal, relativa ao lado do documento. */
static float path_coord(const uint8_t *p, int extent) {
    return (float)((double)(int32_t)be32(p) / 16777216.0 * (double)extent);
}

/*
 * Máscara vetorial (vmsk/vsms): versão, opções e registros de 26 bytes. Os nós têm
 * a alça de entrada, a âncora e a alça de saída, cada uma como (vertical, horizontal).
 */
static void read_vector(const Reader *body, const Header *h, PsdRecord *rec) {
    Reader r = *body;
    get_u32(&r); /* versão */
    const uint32_t flags = get_u32(&r);
    if (!r.ok) return;
    rec->vector_invert = (flags & 1) != 0;
    rec->vector_disabled = (flags & 4) != 0;
    const size_t records = (r.size - r.pos) / 26;
    if (records == 0) return;
    /* serialização de px_path_decode: regra, subcaminhos, (fechado, n, n × 6 valores)… */
    float *values = px_malloc((2 + records * 8) * sizeof *values);
    size_t at = 2;
    int subpaths = 0, expected = 0, got = 0;
    bool ok = true;
    for (size_t i = 0; i < records && ok; ++i) {
        const uint8_t *rec26 = r.data + r.pos + i * 26;
        const int selector = rec26[0] << 8 | rec26[1];
        if (selector == 0 || selector == 3) {
            if (got != expected) ok = false;
            expected = rec26[2] << 8 | rec26[3];
            got = 0;
            if (expected == 0) continue;
            values[at++] = selector == 0 ? 1.0f : 0.0f;
            values[at++] = (float)expected;
            ++subpaths;
        } else if (selector >= 1 && selector <= 5 && selector != 3) {
            if (got >= expected || subpaths == 0) {
                ok = false;
                break;
            }
            const float in_x = path_coord(rec26 + 6, h->width), in_y = path_coord(rec26 + 2, h->height);
            const float x = path_coord(rec26 + 14, h->width), y = path_coord(rec26 + 10, h->height);
            const float out_x = path_coord(rec26 + 22, h->width), out_y = path_coord(rec26 + 18, h->height);
            values[at++] = x;
            values[at++] = y;
            values[at++] = in_x;
            values[at++] = in_y;
            values[at++] = out_x;
            values[at++] = out_y;
            ++got;
        }
    }
    if (ok && subpaths > 0 && got == expected) {
        values[0] = 1.0f; /* par-ímpar: as formas subtraídas viram furos */
        values[1] = (float)subpaths;
        rec->vector = px_path_decode(values, at);
    }
    free(values);
}

static bool is_wide_key(const char key[4]) {
    static const char WIDE[][5] = {"LMsk", "Lr16", "Lr32", "Layr", "Mt16", "Mt32", "Mtrn",
                                   "Alph", "FMsk", "lnk2", "FEid", "FXid", "PxSD"};
    for (size_t i = 0; i < sizeof WIDE / sizeof WIDE[0]; ++i)
        if (memcmp(key, WIDE[i], 4) == 0) return true;
    return false;
}

typedef struct Block {
    char key[4];
    Reader body;
} Block;

/* Próximo bloco "8BIM"/"8B64"; tolera até 3 bytes de preenchimento antes dele. */
static bool next_block(Reader *r, bool psb, Block *b) {
    for (int pad = 0;; ++pad) {
        if (!r->ok || r->size - r->pos < 12) return false;
        const uint8_t *s = r->data + r->pos;
        if (memcmp(s, "8BIM", 4) == 0 || memcmp(s, "8B64", 4) == 0) break;
        if (s[0] != 0 || pad == 3) return false;
        r->pos++;
    }
    r->pos += 4;
    memcpy(b->key, r->data + r->pos, 4);
    r->pos += 4;
    const uint64_t len = get_len(r, psb && is_wide_key(b->key));
    if (!r->ok || len > (uint64_t)(r->size - r->pos)) return false;
    b->body = sub(r, len);
    return true;
}

static void read_block(PsdRecord *rec, const Block *b, const Header *h) {
    Reader body = b->body;
    if (memcmp(b->key, "luni", 4) == 0) {
        const uint32_t count = get_u32(&body);
        if (body.ok && count <= (body.size - body.pos) / 2) utf16_name(body.data + body.pos, count, rec->name, sizeof rec->name);
    } else if (memcmp(b->key, "lsct", 4) == 0 || memcmp(b->key, "lsdk", 4) == 0) {
        rec->section = get_u32(&body);
        if (body.size >= 12) {
            const uint8_t *sig = take(&body, 4), *key = take(&body, 4);
            if (sig && key) {
                memcpy(rec->section_blend, key, 4);
                rec->has_section_blend = true;
            }
        }
    } else if (memcmp(b->key, "lspf", 4) == 0) {
        rec->protect = get_u32(&body);
    } else if (memcmp(b->key, "SoCo", 4) == 0) {
        read_solid(&body, rec);
    } else if (memcmp(b->key, "GdFl", 4) == 0 || memcmp(b->key, "PtFl", 4) == 0) {
        rec->other_fill = true;
    } else if (memcmp(b->key, "vmsk", 4) == 0 || memcmp(b->key, "vsms", 4) == 0) {
        if (!rec->vector) read_vector(&body, h, rec);
    } else {
        for (size_t i = 0; i < sizeof ADJUSTMENT_KEYS / sizeof ADJUSTMENT_KEYS[0]; ++i)
            if (memcmp(b->key, ADJUSTMENT_KEYS[i], 4) == 0) rec->adjustment = true;
    }
}

static bool read_record(Reader *r, const Header *h, PsdRecord *rec) {
    rec->top = get_s32(r);
    rec->left = get_s32(r);
    rec->bottom = get_s32(r);
    rec->right = get_s32(r);
    const int channels = get_u16(r);
    if (!r->ok || channels > PSD_MAX_CHANNELS) return false;
    rec->channel_count = channels;
    for (int i = 0; i < channels; ++i) {
        rec->channels[i].id = (int16_t)get_u16(r);
        rec->channels[i].length = get_len(r, h->psb);
    }
    const uint8_t *sig = take(r, 4), *key = take(r, 4);
    if (!sig || !key || memcmp(sig, "8BIM", 4) != 0) return false;
    memcpy(rec->blend, key, 4);
    rec->opacity = get_u8(r);
    rec->clipping = get_u8(r);
    rec->flags = get_u8(r);
    get_u8(r); /* preenchimento */
    Reader extra = sub(r, get_u32(r));
    if (!r->ok) return false;
    Reader mask = sub(&extra, get_u32(&extra));
    if (mask.ok && mask.size >= 18) read_mask_info(&mask, rec);
    take(&extra, get_u32(&extra)); /* faixas de mesclagem */
    if (!extra.ok) return false;
    const size_t name_at = extra.pos;
    const uint8_t length = get_u8(&extra);
    const uint8_t *name = take(&extra, length);
    if (!extra.ok) return false;
    pascal_name(name, length, rec->name, sizeof rec->name);
    skip_up_to(&extra, (4 - (extra.pos - name_at) % 4) % 4); /* nome alinhado a 4 bytes */
    Block b;
    while (next_block(&extra, h->psb, &b)) read_block(rec, &b, h);
    return true;
}

typedef struct LayerSet {
    PsdRecord *records;
    int count;
    bool merged_alpha; /* contagem negativa: a imagem composta tem transparência */
} LayerSet;

static void free_layer_set(LayerSet *set) {
    for (int i = 0; i < set->count; ++i) px_path_release(set->records[i].vector);
    free(set->records);
    set->records = NULL;
    set->count = 0;
}

/* Registros e, em seguida, os canais de cada um, na mesma ordem. */
static bool read_layer_info(Reader li, const Header *h, LayerSet *set) {
    const int16_t count = (int16_t)get_u16(&li);
    if (!li.ok || count == INT16_MIN) return false;
    const int n = count < 0 ? -count : count;
    set->merged_alpha = count < 0;
    if (n > PSD_MAX_RECORDS) return false;
    set->records = px_calloc((size_t)(n ? n : 1), sizeof *set->records);
    set->count = n;
    for (int i = 0; i < n; ++i)
        if (!read_record(&li, h, &set->records[i])) return false;
    for (int i = 0; i < n; ++i) {
        PsdRecord *rec = &set->records[i];
        for (int c = 0; c < rec->channel_count; ++c) {
            PsdChannel *ch = &rec->channels[c];
            ch->data = take(&li, ch->length);
            if (!ch->data) return false;
        }
    }
    return true;
}

/* ---- canais ---- */

static uint8_t to8(const uint8_t *p, int bytes) {
    if (bytes == 1) return p[0];
    const unsigned v = (unsigned)p[0] << 8 | p[1];
    return (uint8_t)((v * 255u + 32767u) / 65535u);
}

/*
 * Decodifica um canal (w × h amostras de 8 ou 16 bits) para `plane`, em 8 bits.
 * `p` começa no código de compressão; `len` o inclui.
 */
static bool decode_channel(const uint8_t *p, uint64_t len, int w, int h, const Header *hd, uint8_t *plane) {
    if (len < 2) return false;
    const int compression = p[0] << 8 | p[1];
    p += 2;
    len -= 2;
    const int bytes = hd->depth / 8;
    const size_t row = (size_t)w * (size_t)bytes, total = row * (size_t)h;
    uint8_t *raw = bytes == 1 ? plane : px_malloc(total ? total : 1);
    bool ok = true;
    switch (compression) {
    case 0:
        ok = len >= total;
        if (ok) memcpy(raw, p, total);
        break;
    case 1: {
        const size_t count_bytes = hd->psb ? 4u : 2u, table = count_bytes * (size_t)h;
        ok = len >= table;
        const uint8_t *q = p + table;
        uint64_t left = ok ? len - table : 0;
        for (int y = 0; y < h && ok; ++y) {
            const uint8_t *c = p + (size_t)y * count_bytes;
            const uint64_t n = hd->psb ? be32(c) : (uint64_t)(c[0] << 8 | c[1]);
            ok = n <= left && px_packbits_decode(q, (size_t)n, raw + (size_t)y * row, row);
            q += n;
            left -= n;
        }
        break;
    }
    case 2:
    case 3: {
        size_t got = 0;
        uint8_t *inflated = total ? px_zlib_inflate(p, (size_t)len, total, &got) : NULL;
        ok = inflated && got == total;
        if (ok) memcpy(raw, inflated, total);
        free(inflated);
        if (ok && compression == 3) { /* predição horizontal: cada amostra guarda a diferença */
            for (int y = 0; y < h; ++y) {
                uint8_t *line = raw + (size_t)y * row;
                if (bytes == 1) {
                    for (int x = 1; x < w; ++x) line[x] = (uint8_t)(line[x] + line[x - 1]);
                } else {
                    for (int x = 1; x < w; ++x) {
                        const unsigned prev = (unsigned)line[2 * x - 2] << 8 | line[2 * x - 1];
                        const unsigned v = ((unsigned)line[2 * x] << 8 | line[2 * x + 1]) + prev;
                        line[2 * x] = (uint8_t)(v >> 8);
                        line[2 * x + 1] = (uint8_t)v;
                    }
                }
            }
        }
        break;
    }
    default:
        ok = false;
    }
    if (bytes != 1) {
        if (ok)
            for (size_t i = 0; i < (size_t)w * (size_t)h; ++i) plane[i] = to8(raw + i * 2, 2);
        free(raw);
    }
    return ok;
}

static const PsdChannel *find_channel(const PsdRecord *rec, int id) {
    for (int i = 0; i < rec->channel_count; ++i)
        if (rec->channels[i].id == id) return &rec->channels[i];
    return NULL;
}

/* ---- montagem do documento ---- */

typedef struct Builder {
    PxDocument *doc;
    const Header *h;
    PxPsdReport *report;
    size_t total; /* bytes de rasters e máscaras já alocados */
    uint8_t *plane;
    size_t plane_cap;
    uint32_t stack[PX_GROUP_MAX_DEPTH];
    int depth, ignored; /* grupos abertos; aberturas além do limite de profundidade */
    const char *error;
} Builder;

static uint8_t *plane_for(Builder *b, size_t bytes) {
    if (bytes > b->plane_cap) {
        free(b->plane);
        b->plane = px_malloc(bytes);
        b->plane_cap = bytes;
    }
    return b->plane;
}

static bool rect_of(int32_t top, int32_t left, int32_t bottom, int32_t right, PxRect *out) {
    const int64_t w = (int64_t)right - left, h = (int64_t)bottom - top;
    /* dentro da faixa de posições: a união de dois retângulos assim também cabe */
    if (w < 0 || h < 0 || w > PX_MAX_DIM || h > PX_MAX_DIM || left < -(int64_t)PX_LAYER_OFFSET_LIMIT ||
        top < -(int64_t)PX_LAYER_OFFSET_LIMIT || (int64_t)left + w > PX_LAYER_OFFSET_LIMIT ||
        (int64_t)top + h > PX_LAYER_OFFSET_LIMIT)
        return false;
    *out = px_rect(left, top, (int)w, (int)h);
    return true;
}

static uint32_t current_parent(const Builder *b) { return b->depth > 0 ? b->stack[b->depth - 1] : 0u; }

/* Lê o canal `id` (w × h) para o plano de trabalho; NULL se faltar ou estiver danificado. */
static const uint8_t *channel_plane(Builder *b, const PsdRecord *rec, int id, PxRect r, bool *damaged) {
    const PsdChannel *ch = find_channel(rec, id);
    if (!ch || px_rect_is_empty(r)) return NULL;
    uint8_t *plane = plane_for(b, (size_t)r.w * (size_t)r.h);
    if (!decode_channel(ch->data, ch->length, r.w, r.h, b->h, plane)) {
        *damaged = true;
        return NULL;
    }
    return plane;
}

static void apply_common(PxLayer *l, const PsdRecord *rec, uint32_t parent) {
    l->parent_id = parent;
    l->opacity = (float)rec->opacity / 255.0f;
    l->visible = (rec->flags & 0x02) == 0;
    l->blend = blend_from_key(rec->blend);
    l->clipped = rec->clipping != 0;
    l->locked = (rec->protect & (0x02u | 0x04u | 0x80000000u)) != 0;
}

static bool add_group(Builder *b, const PsdRecord *rec) {
    if (b->ignored > 0) { /* fecha um grupo que não coube na profundidade máxima */
        b->ignored--;
        return true;
    }
    const uint32_t id = b->depth > 0 ? b->stack[--b->depth] : b->doc->next_id++;
    const int index = px_doc_push_layer(b->doc, px_raster_new(1, 1), 0, 0, rec->name[0] ? rec->name : "Grupo");
    PxLayer *g = &b->doc->layers[index];
    apply_common(g, rec, current_parent(b));
    g->id = id;
    g->kind = PX_LAYER_GROUP;
    g->clipped = false;
    if (rec->has_section_blend) g->blend = blend_from_key(rec->section_blend);
    if (find_channel(rec, -2) || find_channel(rec, -3)) b->report->masks_dropped++;
    return true;
}

static bool add_layer(Builder *b, const PsdRecord *rec) {
    PxRect layer_rect, mask_rect = px_rect(0, 0, 0, 0);
    if (!rect_of(rec->top, rec->left, rec->bottom, rec->right, &layer_rect)) {
        b->error = "Uma camada do PSD é grande demais.";
        return false;
    }
    const bool has_color = find_channel(rec, 0) && !px_rect_is_empty(layer_rect);
    const bool shape = rec->solid && rec->vector && !rec->vector_invert && !rec->vector_disabled;
    if (rec->adjustment || (rec->other_fill && !has_color)) {
        b->report->skipped++;
        return true;
    }
    /* máscara de camada: a "real" (-3) quando existe também uma vetorial */
    const PsdMask *mi = find_channel(rec, -3) && rec->real_mask.present ? &rec->real_mask : &rec->mask;
    const int mask_id = find_channel(rec, -3) && rec->real_mask.present ? -3 : -2;
    bool has_mask = mi->present && find_channel(rec, mask_id);
    if (has_mask) {
        int32_t top = mi->top, left = mi->left, bottom = mi->bottom, right = mi->right;
        if (mi->flags & 0x01) { /* posição relativa à camada */
            top += rec->top;
            bottom += rec->top;
            left += rec->left;
            right += rec->left;
        }
        if (!rect_of(top, left, bottom, right, &mask_rect)) has_mask = false;
    }
    /* o raster cobre a camada e a máscara; preenchimentos cobrem também a tela */
    PxRect area = layer_rect;
    if (has_mask && !px_rect_is_empty(mask_rect)) area = px_rect_is_empty(area) ? mask_rect : px_rect_union(area, mask_rect);
    if (rec->solid) area = px_rect_is_empty(area) ? px_doc_rect(b->doc) : px_rect_union(area, px_doc_rect(b->doc));
    if (px_rect_is_empty(area)) area = px_rect(px_clampi(rec->left, -PX_MAX_DIM, PX_MAX_DIM), px_clampi(rec->top, -PX_MAX_DIM, PX_MAX_DIM), 1, 1);
    if (area.w > PX_MAX_DIM || area.h > PX_MAX_DIM) {
        b->error = "Uma camada do PSD é grande demais.";
        return false;
    }
    const size_t pixels = (size_t)area.w * (size_t)area.h;
    /* raster, máscara e o plano de trabalho (o dobro em 16 bits, para a linha bruta) */
    const size_t bytes = pixels * 4u + (has_mask || rec->vector ? pixels : 0u) + pixels;
    if (!px_budget_allows(b->total + bytes + (b->h->depth == 16 ? pixels * 2u : 0u))) {
        b->error = "O PSD é grande demais para a memória disponível.";
        return false;
    }
    b->total += bytes - pixels;
    PxRaster *raster = px_raster_new(area.w, area.h);
    bool damaged = false;
    const int dx = layer_rect.x - area.x, dy = layer_rect.y - area.y;
    if (has_color && !rec->solid) {
        const bool gray = b->h->mode == PSD_MODE_GRAY;
        for (int c = 0; c < (gray ? 1 : 3) && !damaged; ++c) {
            const uint8_t *plane = channel_plane(b, rec, c, layer_rect, &damaged);
            if (!plane) continue;
            for (int y = 0; y < layer_rect.h; ++y) {
                uint8_t *dst = raster->data + (((size_t)(y + dy) * (size_t)area.w) + (size_t)dx) * 4u;
                const uint8_t *src = plane + (size_t)y * (size_t)layer_rect.w;
                for (int x = 0; x < layer_rect.w; ++x)
                    for (int k = gray ? 0 : c; k <= (gray ? 2 : c); ++k) dst[(size_t)x * 4u + (size_t)k] = src[x];
            }
        }
        const uint8_t *alpha = damaged ? NULL : channel_plane(b, rec, -1, layer_rect, &damaged);
        for (int y = 0; y < layer_rect.h && !damaged; ++y) {
            uint8_t *dst = raster->data + (((size_t)(y + dy) * (size_t)area.w) + (size_t)dx) * 4u;
            for (int x = 0; x < layer_rect.w; ++x) dst[(size_t)x * 4u + 3u] = alpha ? alpha[(size_t)y * (size_t)layer_rect.w + (size_t)x] : 255;
        }
    }
    PxMask *mask = NULL;
    if (has_mask && !damaged) {
        mask = px_mask_new_filled(area.w, area.h, mi->color >= 128 ? 255 : 0);
        const uint8_t *plane = channel_plane(b, rec, mask_id, mask_rect, &damaged);
        if (plane) {
            const int mx = mask_rect.x - area.x, my = mask_rect.y - area.y;
            for (int y = 0; y < mask_rect.h; ++y)
                memcpy(mask->data + (size_t)(y + my) * (size_t)area.w + (size_t)mx, plane + (size_t)y * (size_t)mask_rect.w,
                       (size_t)mask_rect.w);
        }
        if (mi->flags & 0x04) px_mask_invert(mask); /* "inverter ao mesclar" (obsoleto, ainda lido) */
    }
    /* máscara vetorial fora de uma forma: vira cobertura na máscara de camada */
    if (rec->vector && !rec->vector_disabled && !shape && !damaged) {
        PxMask *cover = px_mask_new(area.w, area.h);
        px_path_fill_mask(rec->vector, cover, (float)-area.x, (float)-area.y);
        if (rec->vector_invert) px_mask_invert(cover);
        if (mask) {
            for (size_t i = 0; i < pixels; ++i) mask->data[i] = (uint8_t)((mask->data[i] * cover->data[i] + 127) / 255);
            px_mask_release(cover);
        } else {
            mask = cover;
        }
    }
    if (damaged) {
        px_raster_release(raster);
        px_mask_release(mask);
        b->error = "Os pixels de uma camada do PSD estão danificados.";
        return false;
    }
    const int index = px_doc_push_layer(b->doc, raster, area.x, area.y, rec->name[0] ? rec->name : NULL);
    PxLayer *l = &b->doc->layers[index];
    apply_common(l, rec, current_parent(b));
    l->mask = mask;
    if (mask) {
        l->mask_enabled = (mi->flags & 0x02) == 0;
        l->mask_default = mi->color >= 128 ? 255 : 0;
    }
    if (rec->solid) {
        PxFillSpec spec;
        memset(&spec, 0, sizeof spec);
        spec.kind = PX_FILL_SOLID;
        for (int c = 0; c < 3; ++c) spec.color[c] = spec.color2[c] = rec->solid_rgb[c];
        spec.color[3] = spec.color2[3] = 1.0f;
        spec.angle = 90.0f;
        spec.scale = 1.0f;
        l->kind = PX_LAYER_FILL;
        l->fill = px_malloc(sizeof *l->fill);
        *l->fill = spec;
        if (shape) l->path = px_path_translated(rec->vector, -area.x, -area.y);
    }
    return true;
}

static bool add_record(Builder *b, const PsdRecord *rec) {
    if (rec->section == 3) { /* fim de grupo: abre o grupo (os registros vêm de baixo para cima) */
        if (b->depth >= PX_GROUP_MAX_DEPTH) b->ignored++;
        else b->stack[b->depth++] = b->doc->next_id++;
        return true;
    }
    if (rec->section == 1 || rec->section == 2) return add_group(b, rec);
    return add_layer(b, rec);
}

/* ---- imagem composta ---- */

/*
 * Os primeiros `want` canais da imagem composta, em planos de 8 bits seguidos.
 * NULL se a compressão não for RAW ou RLE ou se os dados estiverem incompletos.
 */
static uint8_t *read_merged(Reader image, const Header *h, int want) {
    const int compression = get_u16(&image);
    const size_t plane = (size_t)h->width * (size_t)h->height;
    const int bytes = h->depth / 8;
    if (!image.ok || want < 1 || want > h->channels || (compression != 0 && compression != 1)) return NULL;
    /* planos lidos e o raster que o documento vai montar com eles */
    if (!px_budget_allows(plane * ((size_t)want + 4u))) return NULL;
    uint8_t *out = px_malloc(plane * (size_t)want);
    uint8_t *row = px_malloc((size_t)h->width * (size_t)bytes);
    bool ok = true;
    if (compression == 0) {
        const size_t channel_bytes = plane * (size_t)bytes;
        for (int c = 0; c < want && ok; ++c) {
            const uint8_t *src = take(&image, channel_bytes);
            ok = src != NULL;
            for (size_t i = 0; ok && i < plane; ++i) out[(size_t)c * plane + i] = to8(src + i * (size_t)bytes, bytes);
        }
    } else {
        const size_t count_bytes = h->psb ? 4u : 2u, rows = (size_t)h->channels * (size_t)h->height;
        const uint8_t *table = take(&image, rows * count_bytes);
        const size_t row_bytes = (size_t)h->width * (size_t)bytes;
        ok = table != NULL;
        for (int c = 0; c < want && ok; ++c) {
            for (int y = 0; y < h->height && ok; ++y) {
                const uint8_t *cell = table + ((size_t)c * (size_t)h->height + (size_t)y) * count_bytes;
                const uint32_t n = h->psb ? be32(cell) : (uint32_t)(cell[0] << 8 | cell[1]);
                const uint8_t *src = take(&image, n);
                ok = src && px_packbits_decode(src, n, row, row_bytes);
                uint8_t *dst = out + (size_t)c * plane + (size_t)y * (size_t)h->width;
                for (int x = 0; ok && x < h->width; ++x) dst[x] = to8(row + (size_t)x * (size_t)bytes, bytes);
            }
        }
    }
    free(row);
    if (!ok) {
        free(out);
        return NULL;
    }
    return out;
}

/* Documento de uma camada a partir da composta; a cor gravada sobre branco é desfeita. */
static PxDocument *merged_document(const uint8_t *planes, const Header *h, bool transparent) {
    const size_t plane = (size_t)h->width * (size_t)h->height;
    const bool gray = h->mode == PSD_MODE_GRAY;
    const int color = gray ? 1 : 3;
    PxRaster *r = px_raster_new(h->width, h->height);
    for (size_t i = 0; i < plane; ++i) {
        uint8_t *p = r->data + i * 4u;
        const int a = transparent ? planes[(size_t)color * plane + i] : 255;
        for (int c = 0; c < 3; ++c) {
            int v = planes[(size_t)(gray ? 0 : c) * plane + i];
            if (a > 0 && a < 255) v = (int)lround(((double)v - 255.0 + 255.0 * a / 255.0) * 255.0 / a);
            p[c] = (uint8_t)px_clampi(v, 0, 255);
        }
        p[3] = (uint8_t)a;
    }
    PxDocument *d = px_doc_new_empty(h->width, h->height);
    px_doc_push_layer(d, r, 0, 0, "Fundo");
    return d;
}

/* ---- recursos ---- */

typedef struct Resources {
    float ppi;
    char alpha_names[PX_CHANNELS_MAX][PX_CHANNEL_NAME_MAX];
    int alpha_name_count;
    const uint8_t *icc; /* recurso 1039, dentro dos bytes do arquivo */
    size_t icc_size;
} Resources;

static void read_resources(Reader res, Resources *out) {
    while (res.ok && res.size - res.pos >= 12) {
        const uint8_t *sig = take(&res, 4);
        const int id = get_u16(&res);
        const size_t name_at = res.pos;
        take(&res, get_u8(&res));
        if ((res.pos - name_at) % 2) take(&res, 1); /* nome Pascal alinhado a 2 bytes */
        const uint32_t size = get_u32(&res);
        Reader body = sub(&res, size);
        if (size % 2) take(&res, 1);
        if (!res.ok || !sig) return;
        if (id == 1005 && size >= 16) { /* ResolutionInfo: Fixed 16.16 em pixels por polegada */
            const double ppi = get_u32(&body) / 65536.0;
            if (isfinite(ppi) && ppi >= 1.0 && ppi <= 10000.0) out->ppi = (float)ppi;
        } else if (id == 1039 && size > 0) { /* perfil ICC */
            out->icc = body.data + body.pos;
            out->icc_size = size;
        } else if (id == 1045) { /* nomes Unicode dos canais alfa */
            while (body.ok && body.size - body.pos >= 4 && out->alpha_name_count < PX_CHANNELS_MAX) {
                const uint32_t count = get_u32(&body);
                if (count > (body.size - body.pos) / 2) break;
                utf16_name(body.data + body.pos, count, out->alpha_names[out->alpha_name_count++], PX_CHANNEL_NAME_MAX);
                take(&body, (uint64_t)count * 2u);
            }
        }
    }
}

static bool read_header(Reader *r, Header *h, char *err, size_t err_size) {
    const uint8_t *sig = take(r, 4);
    const int version = get_u16(r);
    take(r, 6);
    h->channels = get_u16(r);
    const uint32_t height = get_u32(r), width = get_u32(r);
    h->depth = get_u16(r);
    h->mode = get_u16(r);
    if (!r->ok || !sig || memcmp(sig, "8BPS", 4) != 0 || (version != 1 && version != 2) || h->channels < 1 ||
        h->channels > PSD_MAX_CHANNELS || width < 1 || height < 1) {
        px_set_error(err, err_size, "O arquivo não é um PSD válido.");
        return false;
    }
    h->psb = version == 2;
    if (width > PX_MAX_DIM || height > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        return false;
    }
    h->width = (int)width;
    h->height = (int)height;
    if (h->mode != PSD_MODE_RGB && h->mode != PSD_MODE_GRAY) {
        px_set_error(err, err_size, "Modo de cor do PSD não suportado: converta para RGB ou tons de cinza.");
        return false;
    }
    if (h->depth != 8 && h->depth != 16) {
        px_set_error(err, err_size, "Profundidade de %d bits não suportada no PSD (use 8 ou 16).", h->depth);
        return false;
    }
    if (h->channels < (h->mode == PSD_MODE_RGB ? 3 : 1)) {
        px_set_error(err, err_size, "O PSD não tem os canais de cor esperados.");
        return false;
    }
    return true;
}

/* Canais alfa extras da composta viram canais do documento (seleções guardadas). */
static void add_alpha_channels(PxDocument *d, const uint8_t *planes, int first, int count, const Resources *res) {
    const size_t plane = (size_t)d->width * (size_t)d->height;
    for (int i = 0; i < count && d->channel_count < PX_CHANNELS_MAX; ++i) {
        if (!px_budget_allows(plane)) return;
        PxMask *m = px_mask_new(d->width, d->height);
        memcpy(m->data, planes + (size_t)(first + i) * plane, plane);
        char name[PX_CHANNEL_NAME_MAX];
        if (i < res->alpha_name_count && res->alpha_names[i][0]) px_strlcpy(name, res->alpha_names[i], sizeof name);
        else snprintf(name, sizeof name, "Alfa %d", i + 1);
        if (px_doc_add_channel(d, name, m) < 0) px_mask_release(m);
    }
}

static bool decode_layers(LayerSet *set, const Header *h, PxPsdReport *report, PxDocument **out, char *err,
                          size_t err_size) {
    Builder b;
    memset(&b, 0, sizeof b);
    b.doc = px_doc_new_empty(h->width, h->height);
    b.h = h;
    b.report = report;
    bool ok = true;
    for (int i = 0; i < set->count && ok; ++i) ok = add_record(&b, &set->records[i]);
    while (ok && b.depth > 0) { /* grupos sem o registro de fechamento */
        PsdRecord closing;
        memset(&closing, 0, sizeof closing);
        memcpy(closing.blend, "norm", 4);
        closing.opacity = 255;
        ok = add_group(&b, &closing);
    }
    free(b.plane);
    if (ok && !px_doc_validate_structure(b.doc)) {
        ok = false;
        b.error = "A estrutura de grupos do PSD é inválida.";
    }
    if (!ok) {
        px_doc_free(b.doc);
        px_set_error(err, err_size, "%s", b.error ? b.error : "PSD danificado ou incompleto.");
        return false;
    }
    *out = b.doc;
    return true;
}

PxDocument *px_psd_decode(const uint8_t *data, size_t size, PxPsdReport *report, char *err, size_t err_size) {
    PxPsdReport local;
    if (!report) report = &local;
    memset(report, 0, sizeof *report);
    if (!data) {
        px_set_error(err, err_size, "O arquivo não é um PSD válido.");
        return NULL;
    }
    Reader r = {data, size, 0, true};
    Header h;
    if (!read_header(&r, &h, err, err_size)) return NULL;
    take(&r, get_u32(&r)); /* dados do modo de cor (paleta, duotone) */
    Resources res;
    memset(&res, 0, sizeof res);
    res.ppi = 72.0f;
    read_resources(sub(&r, get_u32(&r)), &res);
    Reader lm = sub(&r, get_len(&r, h.psb));
    if (!r.ok) {
        px_set_error(err, err_size, "PSD danificado ou incompleto.");
        return NULL;
    }
    Reader image = {data + r.pos, size - r.pos, 0, true};

    /* camadas: na seção principal (8 bits) ou no bloco Lr16 (16 bits) */
    Reader li = {NULL, 0, 0, false};
    if (lm.size > 0) {
        Reader main = sub(&lm, get_len(&lm, h.psb));
        if (main.ok && main.size > 0) li = main;
        take(&lm, get_u32(&lm)); /* máscara global */
        Block blk;
        while (!li.ok && lm.ok && next_block(&lm, h.psb, &blk))
            if (memcmp(blk.key, "Lr16", 4) == 0 || memcmp(blk.key, "Layr", 4) == 0) li = blk.body;
    }
    LayerSet set;
    memset(&set, 0, sizeof set);
    bool layered = false;
    if (li.ok && li.size > 0) {
        layered = read_layer_info(li, &h, &set);
        if (!layered && li.size >= 4) { /* alguns gravadores repetem o comprimento dentro do bloco */
            free_layer_set(&set);
            Reader again = li;
            const uint32_t inner = get_u32(&again);
            if (inner <= again.size - again.pos) layered = read_layer_info(sub(&again, inner), &h, &set);
        }
        if (!layered) {
            free_layer_set(&set);
            px_set_error(err, err_size, "As camadas do PSD estão danificadas ou incompletas.");
            return NULL;
        }
    }
    PxDocument *d = NULL;
    if (layered && set.count > 0) {
        bool ok = decode_layers(&set, &h, report, &d, err, err_size);
        if (!ok) {
            free_layer_set(&set);
            return NULL;
        }
        if (d->layer_count == 0) { /* só ajustes: sobra a composta */
            px_doc_free(d);
            d = NULL;
        }
    }
    const int color = h.mode == PSD_MODE_GRAY ? 1 : 3;
    const int transparency = set.merged_alpha && h.channels > color ? 1 : 0;
    const int extras = px_clampi(h.channels - color - transparency, 0, PX_CHANNELS_MAX);
    free_layer_set(&set);
    if (!d) {
        uint8_t *planes = read_merged(image, &h, px_mini(h.channels, color + transparency + extras));
        if (!planes) {
            px_set_error(err, err_size, "A imagem composta do PSD está danificada ou usa compressão não suportada.");
            return NULL;
        }
        d = merged_document(planes, &h, transparency != 0);
        report->merged_only = true;
        add_alpha_channels(d, planes, color + transparency, extras, &res);
        free(planes);
    } else if (extras > 0) {
        uint8_t *planes = read_merged(image, &h, color + transparency + extras);
        if (planes) add_alpha_channels(d, planes, color + transparency, extras, &res);
        free(planes);
    }
    px_doc_refresh_fills(d);
    px_icc_apply_embedded(d, res.icc, res.icc_size, &report->color);
    d->ppi = res.ppi;
    d->active = d->layer_count - 1;
    report->depth_reduced = h.depth == 16;
    return d;
}

PxDocument *px_psd_load(const char *path, PxPsdReport *report, char *err, size_t err_size) {
    size_t size = 0;
    uint8_t *data = px_read_file(path, &size);
    if (!data) {
        if (report) memset(report, 0, sizeof *report);
        px_set_error(err, err_size, "Não foi possível ler o arquivo.");
        return NULL;
    }
    PxDocument *d = px_psd_decode(data, size, report, err, err_size);
    free(data);
    return d;
}

bool px_psd_is_path(const char *path) { return path && (px_path_has_ext(path, ".psd") || px_path_has_ext(path, ".psb")); }

/* ================================ gravação ================================ */

typedef struct Writer {
    uint8_t *data;
    size_t size, cap;
    bool ok;
    int bytes; /* bytes por amostra dos canais: 1 (8 bits) ou 2 (16 bits) */
} Writer;

static uint8_t *grow(Writer *w, size_t n) {
    if (!w->ok) return NULL;
    if (w->size + n > w->cap) {
        size_t cap = w->cap ? w->cap : 65536u;
        while (cap < w->size + n) cap *= 2u;
        if (!px_budget_allows(cap)) {
            w->ok = false;
            return NULL;
        }
        w->data = px_realloc(w->data, cap);
        w->cap = cap;
    }
    uint8_t *p = w->data + w->size;
    w->size += n;
    return p;
}

static void put_bytes(Writer *w, const void *src, size_t n) {
    uint8_t *p = grow(w, n);
    if (p && n) memcpy(p, src, n);
}

static void put_zeros(Writer *w, size_t n) {
    uint8_t *p = grow(w, n);
    if (p && n) memset(p, 0, n);
}

static void put_u8(Writer *w, unsigned v) {
    const uint8_t b = (uint8_t)v;
    put_bytes(w, &b, 1);
}

static void put_u16(Writer *w, unsigned v) {
    const uint8_t b[2] = {(uint8_t)(v >> 8), (uint8_t)v};
    put_bytes(w, b, 2);
}

static void set_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void put_u32(Writer *w, uint32_t v) {
    uint8_t b[4];
    set_u32(b, v);
    put_bytes(w, b, 4);
}

/* Comprimento a preencher depois: devolve a posição. */
static size_t mark(Writer *w) {
    const size_t at = w->size;
    put_u32(w, 0);
    return at;
}

/* Grava em `at` o tamanho do que veio depois do campo (até o fim atual). */
static void close_mark(Writer *w, size_t at) {
    if (!w->ok) return;
    const uint64_t n = (uint64_t)(w->size - at - 4u);
    if (n > UINT32_MAX) {
        w->ok = false;
        return;
    }
    set_u32(w->data + at, (uint32_t)n);
}

static void pad_to(Writer *w, size_t from, size_t align) {
    const size_t used = w->size - from;
    put_zeros(w, (align - used % align) % align);
}

/* PackBits: corridas de 3 ou mais bytes iguais viram repetição; o resto, literais. */
static size_t packbits_encode(const uint8_t *src, size_t n, uint8_t *dst) {
    size_t i = 0, o = 0;
    while (i < n) {
        size_t run = 1;
        while (i + run < n && run < 128 && src[i + run] == src[i]) run++;
        if (run >= 3) {
            dst[o++] = (uint8_t)(257u - run);
            dst[o++] = src[i];
            i += run;
            continue;
        }
        const size_t start = i;
        size_t len = 0;
        while (i < n && len < 128) {
            if (i + 2 < n && src[i] == src[i + 1] && src[i] == src[i + 2]) break;
            i++;
            len++;
        }
        dst[o++] = (uint8_t)(len - 1u);
        memcpy(dst + o, src + start, len);
        o += len;
    }
    return o;
}

/* Fonte de um canal: amostra k de cada pixel, com `step` bytes entre pixels. */
typedef struct Plane {
    const uint8_t *data;
    int width, height, step;
    size_t stride;
} Plane;

/* Linha do canal com `bytes` por amostra; em 16 bits, v·257 em big-endian (bytes v, v). */
static void plane_row(const Plane *p, int y, uint8_t *row, int bytes) {
    const uint8_t *src = p->data + (size_t)y * p->stride;
    if (bytes == 1) {
        for (int x = 0; x < p->width; ++x) row[x] = src[(size_t)x * (size_t)p->step];
        return;
    }
    for (int x = 0; x < p->width; ++x) row[2 * x] = row[2 * x + 1] = src[(size_t)x * (size_t)p->step];
}

/* Canal de camada em RLE: código 1, contagens de linha e as linhas. */
static void put_rle_channel(Writer *w, const Plane *p, uint8_t *row, uint8_t *packed) {
    put_u16(w, 1);
    const size_t table = w->size;
    put_zeros(w, (size_t)p->height * 2u);
    for (int y = 0; y < p->height && w->ok; ++y) {
        plane_row(p, y, row, w->bytes);
        const size_t n = packbits_encode(row, (size_t)p->width * (size_t)w->bytes, packed);
        put_bytes(w, packed, n);
        if (w->ok) {
            w->data[table + (size_t)y * 2u] = (uint8_t)(n >> 8);
            w->data[table + (size_t)y * 2u + 1u] = (uint8_t)n;
        }
    }
}

/* Texto UTF-8 para UTF-16 (code units); inválidos viram U+FFFD. Devolve quantos. */
static size_t to_utf16(const char *s, uint16_t *out, size_t cap) {
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p && n + 2 <= cap) {
        uint32_t c = 0xFFFD;
        int extra = 0;
        if (*p < 0x80) c = *p;
        else if ((*p & 0xE0) == 0xC0) c = *p & 0x1Fu, extra = 1;
        else if ((*p & 0xF0) == 0xE0) c = *p & 0x0Fu, extra = 2;
        else if ((*p & 0xF8) == 0xF0) c = *p & 0x07u, extra = 3;
        ++p;
        for (int i = 0; i < extra; ++i) {
            if ((*p & 0xC0) != 0x80) {
                c = 0xFFFD;
                break;
            }
            c = c << 6 | (*p++ & 0x3Fu);
        }
        if (c >= 0x10000 && c <= 0x10FFFF) {
            c -= 0x10000;
            out[n++] = (uint16_t)(0xD800 + (c >> 10));
            out[n++] = (uint16_t)(0xDC00 + (c & 0x3FF));
        } else {
            out[n++] = (uint16_t)(c > 0xFFFF || (c >= 0xD800 && c < 0xE000) ? 0xFFFD : c);
        }
    }
    return n;
}

static void put_block_header(Writer *w, const char *key) {
    put_bytes(w, "8BIM", 4);
    put_bytes(w, key, 4);
}

/* Nome Pascal em MacRoman (o que não existe nele vira "_"), alinhado a 4 bytes. */
static void put_names(Writer *w, const char *name) {
    const size_t from = w->size;
    uint16_t units[PX_LAYER_NAME_MAX * 2];
    const size_t count = to_utf16(name, units, sizeof units / sizeof units[0]);
    uint8_t mac[256];
    size_t n = 0;
    for (size_t i = 0; i < count && n < 255; ++i) {
        uint8_t b = '_';
        if (units[i] < 0x80) b = (uint8_t)units[i];
        else
            for (int k = 0; k < 128; ++k)
                if (MAC_ROMAN[k] == units[i]) b = (uint8_t)(0x80 + k);
        if (units[i] >= 0xDC00 && units[i] < 0xE000) continue; /* segunda metade de um par já trocado */
        mac[n++] = b;
    }
    put_u8(w, (unsigned)n);
    put_bytes(w, mac, n);
    pad_to(w, from, 4);
}

static void put_unicode_block(Writer *w, const char *name) {
    uint16_t units[PX_LAYER_NAME_MAX * 2];
    const size_t n = to_utf16(name, units, sizeof units / sizeof units[0]);
    put_block_header(w, "luni");
    const size_t at = mark(w);
    const size_t from = w->size;
    put_u32(w, (uint32_t)n);
    for (size_t i = 0; i < n; ++i) put_u16(w, units[i]);
    pad_to(w, from, 4);
    close_mark(w, at);
}

typedef enum EntryKind { ENTRY_LAYER, ENTRY_DIVIDER, ENTRY_FOLDER } EntryKind;
typedef struct Entry {
    int index;
    EntryKind kind;
    size_t lengths[5]; /* posições dos comprimentos dos canais no registro */
} Entry;

/* Ordem do arquivo (de baixo para cima): fim de grupo, filhos, grupo. */
static void collect(const PxDocument *d, uint32_t parent, int depth, Entry *out, int *n, PxPsdReport *report) {
    for (int i = 0; i < d->layer_count; ++i) {
        const PxLayer *l = &d->layers[i];
        if (l->parent_id != parent) continue;
        if (l->kind == PX_LAYER_ADJUSTMENT) {
            report->skipped++;
        } else if (l->kind == PX_LAYER_GROUP) {
            if (px_style_active(l->style)) report->styles_dropped++;
            out[(*n)++] = (Entry){i, ENTRY_DIVIDER, {0}};
            if (depth < PX_GROUP_MAX_DEPTH) collect(d, l->id, depth + 1, out, n, report);
            out[(*n)++] = (Entry){i, ENTRY_FOLDER, {0}};
        } else {
            out[(*n)++] = (Entry){i, ENTRY_LAYER, {0}};
        }
    }
}

static unsigned opacity_byte(float opacity) { return (unsigned)px_clampi((int)lroundf(opacity * 255.0f), 0, 255); }

static void put_record(Writer *w, const PxDocument *d, Entry *e) {
    const PxLayer *l = &d->layers[e->index];
    const bool pixels = e->kind == ENTRY_LAYER;
    const int top = pixels ? l->y : 0, left = pixels ? l->x : 0;
    const int bottom = pixels ? l->y + l->pixels->height : 0, right = pixels ? l->x + l->pixels->width : 0;
    put_u32(w, (uint32_t)top);
    put_u32(w, (uint32_t)left);
    put_u32(w, (uint32_t)bottom);
    put_u32(w, (uint32_t)right);
    static const int16_t IDS[5] = {-1, 0, 1, 2, -2};
    const int channels = pixels && l->mask ? 5 : 4;
    put_u16(w, (unsigned)channels);
    for (int c = 0; c < channels; ++c) {
        put_u16(w, (uint16_t)IDS[c]);
        e->lengths[c] = mark(w);
    }
    put_bytes(w, "8BIM", 4);
    const bool divider = e->kind == ENTRY_DIVIDER;
    put_bytes(w, divider ? "norm" : BLEND_KEYS[l->blend < PX_BLEND_COUNT ? l->blend : 0], 4);
    put_u8(w, divider ? 255u : opacity_byte(l->opacity));
    put_u8(w, !divider && l->clipped ? 1u : 0u);
    /* bit 1: oculta; bit 3: o bit 4 é significativo; bit 4: pixels irrelevantes (grupos) */
    put_u8(w, (!divider && !l->visible ? 0x02u : 0u) | 0x08u | (pixels ? 0u : 0x10u));
    put_u8(w, 0);
    const size_t extra = mark(w);
    if (pixels && l->mask) {
        put_u32(w, 20);
        put_u32(w, (uint32_t)top);
        put_u32(w, (uint32_t)left);
        put_u32(w, (uint32_t)bottom);
        put_u32(w, (uint32_t)right);
        put_u8(w, l->mask_default >= 128 ? 255u : 0u);
        put_u8(w, l->mask_enabled ? 0u : 0x02u);
        put_zeros(w, 2);
    } else {
        put_u32(w, 0);
    }
    put_u32(w, 40); /* faixas de mesclagem: cinza composto e 4 canais, todas abertas */
    for (int i = 0; i < 10; ++i) put_u32(w, 0x0000FFFFu);
    const char *name = divider ? PSD_DIVIDER_NAME : l->name;
    put_names(w, name);
    put_unicode_block(w, name);
    if (!pixels) {
        put_block_header(w, "lsct");
        put_u32(w, 12);
        put_u32(w, divider ? 3u : 1u);
        put_bytes(w, "8BIM", 4);
        /* grupos do Alpha Pix são isolados: Normal, não "atravessar" */
        put_bytes(w, divider ? "norm" : BLEND_KEYS[l->blend < PX_BLEND_COUNT ? l->blend : 0], 4);
    }
    if (!divider && l->locked) {
        put_block_header(w, "lspf");
        put_u32(w, 4);
        put_u32(w, 0x80000000u); /* bloquear tudo */
    }
    pad_to(w, extra + 4u, 2);
    close_mark(w, extra);
}

static void put_entry_channels(Writer *w, const PxDocument *d, Entry *e, uint8_t *row, uint8_t *packed) {
    const PxLayer *l = &d->layers[e->index];
    if (e->kind != ENTRY_LAYER) {
        for (int c = 0; c < 4; ++c) {
            const size_t from = w->size;
            put_u16(w, 0); /* RAW, sem linhas */
            if (w->ok) set_u32(w->data + e->lengths[c], (uint32_t)(w->size - from));
        }
        return;
    }
    const PxRaster *r = l->pixels;
    static const int SAMPLE[4] = {3, 0, 1, 2}; /* alfa, R, G, B */
    for (int c = 0; c < 4; ++c) {
        const size_t from = w->size;
        Plane p = {r->data + SAMPLE[c], r->width, r->height, 4, (size_t)r->width * 4u};
        put_rle_channel(w, &p, row, packed);
        if (w->ok && w->size - from > UINT32_MAX) w->ok = false;
        if (w->ok) set_u32(w->data + e->lengths[c], (uint32_t)(w->size - from));
    }
    if (l->mask) {
        const size_t from = w->size;
        Plane p = {l->mask->data, l->mask->width, l->mask->height, 1, (size_t)l->mask->width};
        put_rle_channel(w, &p, row, packed);
        if (w->ok && w->size - from > UINT32_MAX) w->ok = false;
        if (w->ok) set_u32(w->data + e->lengths[4], (uint32_t)(w->size - from));
    }
}

/* Composta em RLE: todas as contagens de linha primeiro, depois os canais R, G, B e A. */
static void put_merged(Writer *w, const PxRaster *flat, uint8_t *row, uint8_t *packed) {
    put_u16(w, 1);
    const size_t table = w->size;
    put_zeros(w, (size_t)flat->height * 4u * 2u);
    const size_t n = (size_t)flat->width * (size_t)flat->height;
    uint8_t *matted = w->ok && px_budget_allows(n * 4u) ? px_malloc(n * 4u) : NULL;
    if (!matted) {
        w->ok = false;
        return;
    }
    for (size_t i = 0; i < n; ++i) { /* a cor da composta fica sobre branco, como o Photoshop grava */
        const uint8_t *p = flat->data + i * 4u;
        const float a = px_unit(p[3]);
        for (int c = 0; c < 3; ++c) matted[i * 4u + (size_t)c] = px_byte(px_unit(p[c]) * a + (1.0f - a));
        matted[i * 4u + 3u] = p[3];
    }
    for (int c = 0; c < 4 && w->ok; ++c) {
        Plane p = {matted + c, flat->width, flat->height, 4, (size_t)flat->width * 4u};
        for (int y = 0; y < flat->height && w->ok; ++y) {
            plane_row(&p, y, row, w->bytes);
            const size_t len = packbits_encode(row, (size_t)flat->width * (size_t)w->bytes, packed);
            put_bytes(w, packed, len);
            if (w->ok) {
                const size_t cell = table + ((size_t)c * (size_t)flat->height + (size_t)y) * 2u;
                w->data[cell] = (uint8_t)(len >> 8);
                w->data[cell + 1] = (uint8_t)len;
            }
        }
    }
    free(matted);
}

bool px_psd_encode(const PxDocument *source, uint8_t **out, size_t *out_size, PxPsdReport *report, char *err,
                   size_t err_size) {
    return px_psd_encode_depth(source, 8, out, out_size, report, err, err_size);
}

bool px_psd_encode_depth(const PxDocument *source, int depth, uint8_t **out, size_t *out_size, PxPsdReport *report,
                         char *err, size_t err_size) {
    PxPsdReport local;
    if (!report) report = &local;
    memset(report, 0, sizeof *report);
    if (!out || !out_size || !source || source->width < 1 || source->height < 1 || (depth != 8 && depth != 16)) {
        px_set_error(err, err_size, "Documento inválido para gravar em PSD.");
        return false;
    }
    *out = NULL;
    *out_size = 0;
    /* estilos entram nos pixels numa cópia; o documento original não muda */
    PxDocument *d = px_doc_snapshot(source);
    for (int i = 0; i < d->layer_count; ++i) {
        const PxLayer *l = &d->layers[i];
        if (l->kind == PX_LAYER_FILL || (l->kind == PX_LAYER_RASTER && (l->source || l->smart))) report->rasterized++;
        if (l->kind != PX_LAYER_GROUP && l->kind != PX_LAYER_ADJUSTMENT && px_style_active(l->style) &&
            px_doc_bake_style(d, i))
            report->styles_baked++;
    }
    Entry *entries = px_calloc((size_t)d->layer_count * 2u + 1u, sizeof *entries);
    int count = 0;
    collect(d, 0, 0, entries, &count, report);

    int widest = d->width;
    for (int i = 0; i < d->layer_count; ++i) widest = px_maxi(widest, d->layers[i].pixels->width);
    if (widest > 30000 || count > 32767) { /* limites do PSD: lado de 30000 px e contagem de 16 bits */
        free(entries);
        px_doc_free(d);
        px_set_error(err, err_size, "O documento excede os limites do PSD (30000 px por lado, 32767 camadas).");
        return false;
    }
    const size_t row_bytes = (size_t)widest * (size_t)(depth / 8);
    uint8_t *row = px_malloc(row_bytes);
    uint8_t *packed = px_malloc(row_bytes + row_bytes / 128u + 2u);

    Writer w = {NULL, 0, 0, true, depth / 8};
    put_bytes(&w, "8BPS", 4);
    put_u16(&w, 1);
    put_zeros(&w, 6);
    put_u16(&w, 4); /* RGB + transparência da composta */
    put_u32(&w, (uint32_t)d->height);
    put_u32(&w, (uint32_t)d->width);
    put_u16(&w, (unsigned)depth);
    put_u16(&w, PSD_MODE_RGB);
    put_u32(&w, 0); /* sem dados de modo de cor */

    const size_t resources = mark(&w);
    put_bytes(&w, "8BIM", 4);
    put_u16(&w, 1005); /* ResolutionInfo */
    put_zeros(&w, 2);  /* nome vazio, alinhado */
    put_u32(&w, 16);
    const uint32_t fixed = (uint32_t)lround((double)d->ppi * 65536.0);
    put_u32(&w, fixed);
    put_u16(&w, 1); /* pixels por polegada */
    put_u16(&w, 1); /* largura em polegadas */
    put_u32(&w, fixed);
    put_u16(&w, 1);
    put_u16(&w, 1);
    close_mark(&w, resources);

    /* 8 bits: camadas na seção principal. 16 bits: a seção principal fica vazia e as
     * camadas vão no bloco Lr16, depois da máscara global, como o Photoshop grava */
    const size_t layer_mask = mark(&w);
    const size_t layer_info = mark(&w);
    size_t lr16 = 0;
    if (depth == 16 && count > 0) {
        close_mark(&w, layer_info);
        put_u32(&w, 0); /* máscara global */
        put_block_header(&w, "Lr16");
        lr16 = mark(&w);
    }
    const size_t info_from = w.size;
    if (count > 0) {
        put_u16(&w, (uint16_t)(int16_t)(-count)); /* negativa: a composta tem transparência */
        for (int i = 0; i < count; ++i) put_record(&w, d, &entries[i]);
        for (int i = 0; i < count; ++i) put_entry_channels(&w, d, &entries[i], row, packed);
        pad_to(&w, info_from, 4);
    }
    if (lr16) {
        close_mark(&w, lr16);
    } else {
        close_mark(&w, layer_info);
        put_u32(&w, 0); /* máscara global */
    }
    close_mark(&w, layer_mask);

    PxRaster *flat = w.ok ? px_composite(source) : NULL;
    if (flat) put_merged(&w, flat, row, packed);
    px_raster_release(flat);
    free(row);
    free(packed);
    free(entries);
    px_doc_free(d);
    if (!w.ok) {
        free(w.data);
        px_set_error(err, err_size, "O documento é grande demais para um PSD (ou falta memória).");
        return false;
    }
    *out = w.data;
    *out_size = w.size;
    return true;
}

bool px_psd_save(const PxDocument *d, const char *path, PxPsdReport *report, char *err, size_t err_size) {
    return px_psd_save_depth(d, 8, path, report, err, err_size);
}

bool px_psd_save_depth(const PxDocument *d, int depth, const char *path, PxPsdReport *report, char *err,
                       size_t err_size) {
    uint8_t *data = NULL;
    size_t size = 0;
    if (!px_psd_encode_depth(d, depth, &data, &size, report, err, err_size)) return false;
    const bool ok = px_write_file_atomic(path, data, size);
    free(data);
    if (!ok) px_set_error(err, err_size, "Não foi possível gravar o arquivo (sem permissão ou disco cheio?).");
    return ok;
}

/* ================================ relatório ================================ */

static void append(char *out, size_t size, const char *text) {
    const size_t used = strlen(out);
    if (used + 1 < size) snprintf(out + used, size - used, "%s%s", used ? " " : "", text);
}

void px_psd_report_text(const PxPsdReport *r, bool saving, char *out, size_t size) {
    if (!out || size == 0) return;
    out[0] = '\0';
    if (!r) return;
    char line[160];
    if (r->merged_only) append(out, size, "Sem camadas utilizáveis: aberta a imagem composta.");
    if (r->depth_reduced) append(out, size, "16 bits por canal convertidos para 8.");
    if (r->skipped) {
        const bool one = r->skipped == 1;
        if (saving)
            snprintf(line, sizeof line, "%d camada%s de ajuste %s de fora (a imagem composta do arquivo inclui o efeito).",
                     r->skipped, one ? "" : "s", one ? "ficou" : "ficaram");
        else
            snprintf(line, sizeof line, "%d camada%s de ajuste ou sem equivalente %s de fora.", r->skipped,
                     one ? "" : "s", one ? "ficou" : "ficaram");
        append(out, size, line);
    }
    if (r->rasterized) {
        snprintf(line, sizeof line, "%d camada%s de texto, preenchimento, forma ou objeto inteligente gravada%s como pixels.", r->rasterized,
                 r->rasterized == 1 ? "" : "s", r->rasterized == 1 ? "" : "s");
        append(out, size, line);
    }
    if (r->styles_baked) {
        snprintf(line, sizeof line, "%d estilo%s de camada incorporado%s aos pixels.", r->styles_baked,
                 r->styles_baked == 1 ? "" : "s", r->styles_baked == 1 ? "" : "s");
        append(out, size, line);
    }
    if (r->styles_dropped) {
        snprintf(line, sizeof line, "%d estilo%s de grupo não gravado%s.", r->styles_dropped,
                 r->styles_dropped == 1 ? "" : "s", r->styles_dropped == 1 ? "" : "s");
        append(out, size, line);
    }
    if (r->masks_dropped) {
        snprintf(line, sizeof line, "%d máscara%s de grupo descartada%s.", r->masks_dropped,
                 r->masks_dropped == 1 ? "" : "s", r->masks_dropped == 1 ? "" : "s");
        append(out, size, line);
    }
    if (!saving) {
        char color[200];
        px_color_report_text(&r->color, color, sizeof color);
        if (color[0]) append(out, size, color);
    }
}
