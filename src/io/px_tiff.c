/*
 * px_tiff.c — TIFF baseline de 8 e 16 bits por canal (strips).
 *
 * Implementado a partir da especificação pública TIFF 6.0 [P]: cabeçalho,
 * IFD, tags de imagem, strips e as compressões PackBits, LZW e Deflate.
 * Nenhum trecho vem do material de engenharia reversa em knowledge-base/.
 */
#include "io/px_tiff.h"
#include "io/px_file.h"
#include "io/px_image.h"

#include <stdlib.h>
#include <string.h>

#define TIFF_MAX_CODES 4096
#define TIFF_TILE_WIDTH 322
#define TIFF_TILE_LENGTH 323
#define TIFF_ICC_PROFILE 34675

typedef struct TiffReader {
    const uint8_t *data;
    size_t size;
    bool big_endian;
} TiffReader;

static bool rd_u16(const TiffReader *r, size_t off, uint16_t *out) {
    if (off + 2u > r->size) return false;
    const uint8_t *p = r->data + off;
    *out = r->big_endian ? (uint16_t)(((uint16_t)p[0] << 8) | p[1])
                         : (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
    return true;
}

static bool rd_u32(const TiffReader *r, size_t off, uint32_t *out) {
    if (off + 4u > r->size) return false;
    const uint8_t *p = r->data + off;
    *out = r->big_endian
        ? ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]
        : (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    return true;
}

/*
 * Valor `index` de uma entrada do IFD. Tipos aceitos: SHORT (3) e LONG (4).
 * Até 4 bytes o valor fica embutido na própria entrada; acima disso é um offset.
 */
static bool entry_value(const TiffReader *r, size_t entry, uint16_t type, uint32_t count, uint32_t index,
                        uint32_t *out) {
    const size_t width = type == 3u ? 2u : type == 4u ? 4u : 0u;
    if (width == 0u || index >= count) return false;
    size_t base;
    if ((size_t)count * width <= 4u) {
        base = entry + 8u + (size_t)index * width;
    } else {
        uint32_t offset = 0;
        if (!rd_u32(r, entry + 8u, &offset)) return false;
        base = (size_t)offset + (size_t)index * width;
    }
    if (width == 2u) {
        uint16_t value = 0;
        if (!rd_u16(r, base, &value)) return false;
        *out = value;
        return true;
    }
    return rd_u32(r, base, out);
}

/* ---- decodificadores de strip ---- */

bool px_packbits_decode(const uint8_t *in, size_t in_size, uint8_t *out, size_t out_size) {
    size_t i = 0, o = 0;
    while (i < in_size && o < out_size) {
        const int8_t control = (int8_t)in[i++];
        if (control >= 0) {
            const size_t count = (size_t)control + 1u;
            if (i + count > in_size || o + count > out_size) return false;
            memcpy(out + o, in + i, count);
            i += count;
            o += count;
        } else if (control != -128) {
            const size_t count = (size_t)(1 - control);
            if (i >= in_size || o + count > out_size) return false;
            memset(out + o, in[i++], count);
            o += count;
        }
    }
    return o == out_size;
}

/*
 * LZW do TIFF: códigos MSB-primeiro, largura de 9 a 12 bits. A largura cresce
 * quando o próximo código livre atinge 2^largura — o mesmo ponto que codificadores
 * e decodificadores de referência usam (validado contra o libtiff).
 */
static bool decode_lzw(const uint8_t *in, size_t in_size, uint8_t *out, size_t out_size) {
    typedef struct LzwTable {
        uint16_t prefix[TIFF_MAX_CODES];
        uint8_t suffix[TIFF_MAX_CODES];
    } LzwTable;
    LzwTable *table = px_malloc(sizeof *table);
    if (!table) return false;
    for (int i = 0; i < 256; ++i) {
        table->prefix[i] = 0;
        table->suffix[i] = (uint8_t)i;
    }
    uint8_t *stack = px_malloc(TIFF_MAX_CODES);
    if (!stack) {
        free(table);
        return false;
    }
    size_t written = 0, pos = 0;
    uint32_t bits = 0;
    int bit_count = 0, width = 9, next = 258, previous = -1;
    bool ok = true;

    for (;;) {
        while (bit_count < width) {
            if (pos >= in_size) { ok = false; break; }
            bits = (bits << 8) | in[pos++];
            bit_count += 8;
        }
        if (!ok) break;
        const int code = (int)((bits >> (bit_count - width)) & ((1u << width) - 1u));
        bit_count -= width;
        if (code == 256) { /* ClearCode */
            width = 9;
            next = 258;
            previous = -1;
            continue;
        }
        if (code == 257) break; /* EndOfInformation */

        int sp = 0;
        int current = code;
        uint8_t first;
        if (code < next) {
            while (current >= 256) {
                if (sp >= TIFF_MAX_CODES) { ok = false; break; }
                stack[sp++] = table->suffix[current];
                current = table->prefix[current];
            }
            if (!ok) break;
            stack[sp++] = table->suffix[current];
            first = stack[sp - 1];
            while (sp > 0) {
                if (written >= out_size) { ok = false; break; }
                out[written++] = stack[--sp];
            }
            if (!ok) break;
        } else if (code == next && previous >= 0) {
            /* seqüência ainda não existe: string anterior + seu primeiro byte */
            current = previous;
            while (current >= 256) {
                if (sp >= TIFF_MAX_CODES - 1) { ok = false; break; }
                stack[sp++] = table->suffix[current];
                current = table->prefix[current];
            }
            if (!ok) break;
            stack[sp++] = table->suffix[current];
            first = stack[sp - 1];
            while (sp > 0) {
                if (written >= out_size) { ok = false; break; }
                out[written++] = stack[--sp];
            }
            if (!ok) break;
            if (written >= out_size) { ok = false; break; }
            out[written++] = first;
        } else {
            ok = false;
            break;
        }

        if (previous >= 0 && next < TIFF_MAX_CODES) {
            table->prefix[next] = (uint16_t)previous;
            table->suffix[next] = first;
            next++;
            /*
             * O decodificador fica uma entrada atrás do codificador: só conhece a
             * string nova quando lê o código seguinte. Por isso a largura cresce
             * um código antes (next + 1), e não em next == 2^largura.
             */
            if (width < 12 && next + 1 == (1 << width)) width++;
        }
        previous = code < next ? code : next - 1;
    }
    free(stack);
    free(table);
    return ok && written == out_size;
}

static bool decode_deflate(const uint8_t *in, size_t in_size, uint8_t *out, size_t out_size) {
    size_t got = 0;
    uint8_t *buffer = px_zlib_inflate(in, in_size, out_size, &got);
    if (!buffer) return false;
    const bool ok = got == out_size;
    if (ok) memcpy(out, buffer, out_size);
    free(buffer);
    return ok;
}

/* Preditor horizontal (tag 317 = 2): cada amostra soma a anterior do mesmo canal. */
static void undo_predictor(uint8_t *strip, int rows, int row_bytes, int samples) {
    for (int y = 0; y < rows; ++y) {
        uint8_t *row = strip + (size_t)y * (size_t)row_bytes;
        for (int x = samples; x < row_bytes; ++x) {
            row[x] = (uint8_t)(row[x] + row[x - samples]);
        }
    }
}

/* Idem em 16 bits: a soma é por amostra de 16 bits, na ordem de bytes do arquivo. */
static void undo_predictor16(uint8_t *strip, int rows, int row_bytes, int samples, bool big_endian) {
    const int hi = big_endian ? 0 : 1, lo = 1 - hi;
    for (int y = 0; y < rows; ++y) {
        uint8_t *row = strip + (size_t)y * (size_t)row_bytes;
        for (int x = samples * 2; x + 1 < row_bytes; x += 2) {
            const uint8_t *prev = row + x - samples * 2;
            const unsigned v = ((unsigned)row[x + hi] << 8 | row[x + lo]) + ((unsigned)prev[hi] << 8 | prev[lo]);
            row[x + hi] = (uint8_t)(v >> 8);
            row[x + lo] = (uint8_t)v;
        }
    }
}

/* Amostra `i` da linha em 8 bits; 16 bits arredonda v·255/65535. */
static uint8_t sample8(const uint8_t *src, int i, int bits, bool big_endian, bool invert) {
    if (bits == 8) return invert ? (uint8_t)(255u - src[i]) : src[i];
    const uint8_t *p = src + (size_t)i * 2u;
    unsigned v = big_endian ? ((unsigned)p[0] << 8 | p[1]) : ((unsigned)p[1] << 8 | p[0]);
    if (invert) v = 65535u - v;
    return (uint8_t)((v * 255u + 32767u) / 65535u);
}

/* ---- leitura ---- */

typedef struct TiffLayout {
    uint32_t width, height;
    uint16_t compression, photometric, predictor;
    uint32_t samples, rows_per_strip;
    uint32_t bits; /* por amostra: 8 ou 16 (iguais em todos os canais) */
    size_t offset_entry, count_entry;
    uint32_t strip_count;
    uint32_t icc_offset, icc_size; /* etiqueta 34675 (ICC); 0 = sem perfil */
} TiffLayout;

static bool read_layout(const TiffReader *r, size_t ifd, TiffLayout *out, char *err, size_t err_size) {
    uint16_t count = 0;
    if (!rd_u16(r, ifd, &count) || count == 0) {
        px_set_error(err, err_size, "TIFF com diretório de imagem inválido.");
        return false;
    }
    if ((size_t)ifd + 2u + (size_t)count * 12u + 4u > r->size) {
        px_set_error(err, err_size, "TIFF truncado no diretório de imagem.");
        return false;
    }
    *out = (TiffLayout){0};
    out->compression = 1;
    out->predictor = 1;
    out->samples = 1;
    out->bits = 8; /* ausente equivale a 8 bits em arquivos comuns */
    out->rows_per_strip = 0xffffffffu;
    bool have_width = false, have_height = false, have_photometric = false, have_bits = false;

    for (uint16_t i = 0; i < count; ++i) {
        const size_t entry = ifd + 2u + (size_t)i * 12u;
        uint16_t tag = 0, type = 0;
        uint32_t values = 0;
        if (!rd_u16(r, entry, &tag) || !rd_u16(r, entry + 2u, &type) || !rd_u32(r, entry + 4u, &values)) {
            px_set_error(err, err_size, "TIFF truncado nas entradas do diretório.");
            return false;
        }
        uint32_t first = 0;
        switch (tag) {
            case 256: /* ImageWidth */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                out->width = first;
                have_width = true;
                break;
            case 257: /* ImageLength */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                out->height = first;
                have_height = true;
                break;
            case 258: /* BitsPerSample */
                if (values == 0 || values > 8) goto bad_entry;
                for (uint32_t s = 0; s < values; ++s) {
                    if (!entry_value(r, entry, type, values, s, &first)) goto bad_entry;
                    if ((first != 8 && first != 16) || (s > 0 && first != out->bits)) {
                        px_set_error(err, err_size, "Só TIFF de 8 ou 16 bits por canal é suportado (%u bits).", first);
                        return false;
                    }
                    out->bits = first;
                }
                have_bits = true;
                break;
            case 259: /* Compression */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                out->compression = (uint16_t)first;
                break;
            case 262: /* PhotometricInterpretation */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                out->photometric = (uint16_t)first;
                have_photometric = true;
                break;
            case 273: /* StripOffsets */
                out->offset_entry = entry;
                out->strip_count = out->strip_count ? out->strip_count : values;
                break;
            case 277: /* SamplesPerPixel */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                out->samples = first;
                break;
            case 278: /* RowsPerStrip */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                out->rows_per_strip = first;
                break;
            case 279: /* StripByteCounts */
                out->count_entry = entry;
                out->strip_count = out->strip_count ? out->strip_count : values;
                break;
            case 284: /* PlanarConfiguration */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                if (first != 1) {
                    px_set_error(err, err_size, "TIFF com planos separados não é suportado.");
                    return false;
                }
                break;
            case 274: /* Orientation */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                if (first != 1) {
                    px_set_error(err, err_size, "TIFF com orientação %u não é suportado.", first);
                    return false;
                }
                break;
            case 317: /* Predictor */
                if (!entry_value(r, entry, type, values, 0, &first)) goto bad_entry;
                out->predictor = (uint16_t)first;
                break;
            case 339: /* SampleFormat */
                for (uint32_t s = 0; s < values; ++s) {
                    if (!entry_value(r, entry, type, values, s, &first)) goto bad_entry;
                    if (first != 1) {
                        px_set_error(err, err_size, "TIFF com amostras não inteiras não é suportado.");
                        return false;
                    }
                }
                break;
            case TIFF_TILE_WIDTH:
            case TIFF_TILE_LENGTH:
                px_set_error(err, err_size, "TIFF em tiles não é suportado (use strips).");
                return false;
            case TIFF_ICC_PROFILE: { /* UNDEFINED (7), bytes no deslocamento; perfil inválido é só ignorado */
                uint32_t offset = 0;
                if ((type == 7u || type == 1u) && values > 4u && rd_u32(r, entry + 8u, &offset) &&
                    (size_t)offset <= r->size && (size_t)values <= r->size - (size_t)offset) {
                    out->icc_offset = offset;
                    out->icc_size = values;
                }
                break;
            }
            default:
                break;
        }
        continue;
    bad_entry:
        px_set_error(err, err_size, "TIFF com valor inválido na tag %u.", tag);
        return false;
    }

    if (!have_width || !have_height || !have_photometric) {
        px_set_error(err, err_size, "TIFF sem largura, altura ou modo de cor.");
        return false;
    }
    (void)have_bits;
    if (out->width == 0 || out->height == 0 || out->width > PX_MAX_DIM || out->height > PX_MAX_DIM) {
        px_set_error(err, err_size, "TIFF com dimensões inválidas (máximo %d px por lado).", PX_MAX_DIM);
        return false;
    }
    if (out->samples < 1 || out->samples > 4) {
        px_set_error(err, err_size, "TIFF com %u amostras por pixel não é suportado.", out->samples);
        return false;
    }
    if (out->photometric == 2 && out->samples < 3) {
        px_set_error(err, err_size, "TIFF RGB com %u amostras por pixel.", out->samples);
        return false;
    }
    if (out->photometric != 0 && out->photometric != 1 && out->photometric != 2) {
        px_set_error(err, err_size, "TIFF com modo de cor %u não é suportado (só RGB e cinza).",
                     out->photometric);
        return false;
    }
    if (out->compression != 1 && out->compression != 5 && out->compression != 8 &&
        out->compression != 32773 && out->compression != 32946) {
        px_set_error(err, err_size, "TIFF com compressão %u não é suportada (só raw, PackBits, LZW e Deflate).",
                     out->compression);
        return false;
    }
    if (out->rows_per_strip == 0 || out->rows_per_strip > out->height) out->rows_per_strip = out->height;
    if (out->offset_entry == 0 || out->count_entry == 0) {
        px_set_error(err, err_size, "TIFF sem tabela de strips.");
        return false;
    }
    const uint32_t expected_strips = (out->height + out->rows_per_strip - 1u) / out->rows_per_strip;
    if (out->strip_count < expected_strips) {
        px_set_error(err, err_size, "TIFF com %u strips para %u necessárias.", out->strip_count, expected_strips);
        return false;
    }
    return true;
}

PxDocument *px_tiff_load(const char *path, char *err, size_t err_size) {
    return px_tiff_load_color(path, NULL, err, err_size);
}

PxDocument *px_tiff_load_color(const char *path, PxColorReport *color, char *err, size_t err_size) {
    if (color) memset(color, 0, sizeof *color);
    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    if (!file) {
        px_set_error(err, err_size, "Não foi possível abrir o arquivo.");
        return NULL;
    }
    TiffReader reader = {file, size, false};
    PxDocument *document = NULL;
    uint8_t *strip = NULL;
    uint8_t *rgba = NULL;
    TiffLayout layout = {0};

    if (size < 8u) {
        px_set_error(err, err_size, "Arquivo pequeno demais para ser TIFF.");
        goto done;
    }
    if (file[0] == 'I' && file[1] == 'I') {
        reader.big_endian = false;
    } else if (file[0] == 'M' && file[1] == 'M') {
        reader.big_endian = true;
    } else {
        px_set_error(err, err_size, "Assinatura TIFF inválida.");
        goto done;
    }
    uint16_t magic = 0;
    if (!rd_u16(&reader, 2u, &magic) || (magic != 42u && magic != 43u)) {
        px_set_error(err, err_size, "Cabeçalho TIFF inválido.");
        goto done;
    }
    if (magic == 43u) {
        px_set_error(err, err_size, "BigTIFF não é suportado.");
        goto done;
    }
    uint32_t ifd = 0;
    if (!rd_u32(&reader, 4u, &ifd) || ifd < 8u) {
        px_set_error(err, err_size, "Cabeçalho TIFF sem diretório de imagem.");
        goto done;
    }
    if (!read_layout(&reader, ifd, &layout, err, err_size)) goto done;

    const int width = (int)layout.width, height = (int)layout.height;
    const int samples = (int)layout.samples, bits = (int)layout.bits;
    const int row_bytes = width * samples * (bits / 8);
    if (row_bytes <= 0 || (size_t)height > SIZE_MAX / (size_t)row_bytes) {
        px_set_error(err, err_size, "TIFF com dimensões grandes demais.");
        goto done;
    }
    const size_t strip_bytes = (size_t)layout.rows_per_strip * (size_t)row_bytes;
    const size_t rgba_bytes = (size_t)width * (size_t)height * 4u;
    /* px_malloc aborta: o orçamento é conferido antes, com as dimensões já validadas */
    if (!px_budget_allows(strip_bytes + rgba_bytes)) {
        px_set_error(err, err_size, "TIFF grande demais para a memória disponível.");
        goto done;
    }
    strip = px_malloc(strip_bytes);
    rgba = px_malloc(rgba_bytes);

    const uint32_t strips = (layout.height + layout.rows_per_strip - 1u) / layout.rows_per_strip;
    for (uint32_t s = 0; s < strips; ++s) {
        uint32_t offset = 0, compressed = 0;
        if (!entry_value(&reader, layout.offset_entry, 4u, layout.strip_count, s, &offset) ||
            !entry_value(&reader, layout.count_entry, 4u, layout.strip_count, s, &compressed)) {
            px_set_error(err, err_size, "TIFF com tabela de strips inválida.");
            goto done;
        }
        if ((size_t)offset > size || (size_t)compressed > size - (size_t)offset) {
            px_set_error(err, err_size, "TIFF com strip fora do arquivo.");
            goto done;
        }
        const uint32_t first_row = s * layout.rows_per_strip;
        const int rows = (int)(layout.height - first_row < layout.rows_per_strip ? layout.height - first_row
                                                                                 : layout.rows_per_strip);
        const size_t needed = (size_t)rows * (size_t)row_bytes;
        bool ok;
        switch (layout.compression) {
            case 1:
                ok = compressed >= needed;
                if (ok) memcpy(strip, file + offset, needed);
                break;
            case 32773:
                ok = px_packbits_decode(file + offset, compressed, strip, needed);
                break;
            case 5:
                ok = decode_lzw(file + offset, compressed, strip, needed);
                break;
            default: /* 8 e 32946: Deflate em fluxo zlib */
                ok = decode_deflate(file + offset, compressed, strip, needed);
                break;
        }
        if (!ok) {
            px_set_error(err, err_size, "Strip %u do TIFF não pôde ser decodificada (compressão %u).", s,
                         layout.compression);
            goto done;
        }
        if (layout.predictor == 2) {
            if (bits == 16) undo_predictor16(strip, rows, row_bytes, samples, reader.big_endian);
            else undo_predictor(strip, rows, row_bytes, samples);
        }

        const bool be = reader.big_endian, white_zero = layout.photometric == 0;
        const size_t pixel_step = (size_t)samples * (size_t)(bits / 8);
        for (int y = 0; y < rows; ++y) {
            const uint8_t *src = strip + (size_t)y * (size_t)row_bytes;
            uint8_t *dst = rgba + ((size_t)(first_row + (uint32_t)y) * (size_t)width) * 4u;
            for (int x = 0; x < width; ++x) {
                uint8_t r, g, b, a = 255;
                if (layout.photometric == 2) {
                    r = sample8(src, 0, bits, be, false);
                    g = sample8(src, 1, bits, be, false);
                    b = sample8(src, 2, bits, be, false);
                    if (samples >= 4) a = sample8(src, 3, bits, be, false);
                } else {
                    r = g = b = sample8(src, 0, bits, be, white_zero);
                    if (samples >= 2) a = sample8(src, 1, bits, be, false);
                }
                dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = a;
                src += pixel_step;
                dst += 4;
            }
        }
    }

    PxRaster *raster = px_raster_from_rgba(width, height, rgba);
    if (!raster) {
        px_set_error(err, err_size, "Não foi possível montar a imagem do TIFF.");
        goto done;
    }
    document = px_doc_from_raster(raster, "Fundo");
    if (document && layout.icc_size)
        px_icc_apply_embedded(document, file + layout.icc_offset, layout.icc_size, color);
    if (document && color) color->depth_reduced = bits == 16;

done:
    free(rgba);
    free(strip);
    free(file);
    return document;
}

/* ---- gravação ---- */

static void wr_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)(v >> 8);
}

static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)(v >> 24);
}

static void put_entry(uint8_t *p, uint16_t tag, uint16_t type, uint32_t count, uint32_t value) {
    wr_u16(p + 0, tag);
    wr_u16(p + 2, type);
    wr_u32(p + 4, count);
    wr_u32(p + 8, value);
}

bool px_tiff_is_path(const char *path) {
    return px_path_has_ext(path, ".tif") || px_path_has_ext(path, ".tiff");
}

bool px_tiff_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size) {
    return px_tiff_encode_depth(flat, 8, out, out_size, err, err_size);
}

bool px_tiff_encode_depth(const PxRaster *flat, int depth, uint8_t **out, size_t *out_size, char *err,
                          size_t err_size) {
    if (!out || !out_size) return false;
    *out = NULL;
    *out_size = 0;
    if (!flat || flat->width <= 0 || flat->height <= 0 || (depth != 8 && depth != 16)) {
        px_set_error(err, err_size, "Imagem vazia.");
        return false;
    }
    const uint32_t width = (uint32_t)flat->width, height = (uint32_t)flat->height;
    const size_t pixel_bytes = (size_t)width * (size_t)height * 4u * (size_t)(depth / 8);
    if (pixel_bytes > UINT32_MAX) { /* StripByteCounts é LONG */
        px_set_error(err, err_size, "Imagem grande demais para gravar.");
        return false;
    }
    const size_t tags = 11u;
    const size_t ifd_size = 2u + tags * 12u + 4u;
    const size_t bits_off = 8u + ifd_size;
    const size_t data_off = bits_off + 8u; /* BitsPerSample: 4 SHORT */
    if (pixel_bytes > SIZE_MAX - data_off) {
        px_set_error(err, err_size, "Imagem grande demais para gravar.");
        return false;
    }
    const size_t total = data_off + pixel_bytes;
    uint8_t *buffer = px_malloc(total);
    if (!buffer) {
        px_set_error(err, err_size, "Memória insuficiente para gravar o TIFF.");
        return false;
    }
    memset(buffer, 0, total);
    buffer[0] = 'I';
    buffer[1] = 'I';
    wr_u16(buffer + 2, 42);
    wr_u32(buffer + 4, 8);

    uint8_t *p = buffer + 8;
    wr_u16(p, (uint16_t)tags);
    p += 2;
    put_entry(p, 256, 3, 1, width);           /* ImageWidth */
    p += 12;
    put_entry(p, 257, 3, 1, height);          /* ImageLength */
    p += 12;
    put_entry(p, 258, 3, 4, (uint32_t)bits_off); /* BitsPerSample: 4 × depth */
    p += 12;
    put_entry(p, 259, 3, 1, 1);               /* Compression: sem compressão */
    p += 12;
    put_entry(p, 262, 3, 1, 2);               /* Photometric: RGB */
    p += 12;
    put_entry(p, 273, 4, 1, (uint32_t)data_off); /* StripOffsets */
    p += 12;
    put_entry(p, 277, 3, 1, 4);               /* SamplesPerPixel: RGBA */
    p += 12;
    put_entry(p, 278, 4, 1, height);          /* RowsPerStrip: uma strip */
    p += 12;
    put_entry(p, 279, 4, 1, (uint32_t)pixel_bytes); /* StripByteCounts */
    p += 12;
    put_entry(p, 284, 3, 1, 1);               /* PlanarConfiguration: chunky */
    p += 12;
    put_entry(p, 338, 3, 1, 2);               /* ExtraSamples: alfa não associado */
    p += 12;
    wr_u32(p, 0);                             /* próximo IFD: nenhum */

    uint8_t *bits = buffer + bits_off;
    for (int c = 0; c < 4; ++c) wr_u16(bits + c * 2, (uint16_t)depth);
    if (depth == 8) {
        memcpy(buffer + data_off, flat->data, pixel_bytes);
    } else { /* v·257 em little-endian: os dois bytes valem v */
        const size_t n = (size_t)width * (size_t)height * 4u;
        uint8_t *dst = buffer + data_off;
        for (size_t i = 0; i < n; ++i) dst[2 * i] = dst[2 * i + 1] = flat->data[i];
    }
    *out = buffer;
    *out_size = total;
    return true;
}

bool px_tiff_export(const PxRaster *flat, const char *path, char *err, size_t err_size) {
    uint8_t *buffer = NULL;
    size_t total = 0;
    if (!px_tiff_encode(flat, &buffer, &total, err, err_size)) return false;
    const bool ok = px_write_file_atomic(path, buffer, total);
    if (!ok) px_set_error(err, err_size, "Não foi possível gravar o arquivo TIFF.");
    free(buffer);
    return ok;
}
