/*
 * px_pxr.c — Pixar (PXR): leitura de 8/16 bits em tiles com despejo ou RLE por
 * pacotes; gravação em 8 bits RGB (um tile, sem compressão).
 *
 * Implementado a partir da especificação pública "The Format of Stored
 * Pictures" (Pixar Image Computer, 1986) [P] e da ficha filtrada 05 [E].
 * Nenhum trecho vem de material de engenharia reversa.
 */
#include "io/px_pxr.h"
#include "io/px_file.h"
#include "io/px_legacy.h"

#include <stdlib.h>
#include <string.h>

#define PXR_HEADER 512u      /* cabeçalho do arquivo */
#define PXR_TABLE 0x200u     /* tabela de ponteiros de tile */
#define PXR_DATA 0x400u      /* início dos dados e fim da tabela */
#define PXR_TABLE_MAX 64u    /* 512 bytes de tabela / 8 bytes por entrada */
#define PXR_DEFAULT_BLOCK 0x400u

/* Deslocamentos do cabeçalho de 512 bytes (todos little-endian [P]). */
enum {
    PXR_OFF_MAGIC = 0,
    PXR_OFF_VERSION = 4,
    PXR_OFF_DESC = 6,
    PXR_OFF_HEIGHT = 416,
    PXR_OFF_WIDTH = 418,
    PXR_OFF_TILE_HEIGHT = 420,
    PXR_OFF_TILE_WIDTH = 422,
    PXR_OFF_MASK = 424,
    PXR_OFF_MODE = 426,
    PXR_OFF_BLOCK = 428,
    PXR_OFF_ALPHA_MODE = 430,
    PXR_OFF_XOFFSET = 432,
    PXR_OFF_YOFFSET = 434,
};

bool px_pxr_is_path(const char *path) { return path && px_path_has_ext(path, ".pxr"); }

/*
 * Mágica 0xE880: o padrão público grava 80 E8 00 00 (valor 0x0000E880 em
 * little-endian, como os arquivos conhecidos e o leitor Pillow). [A] A leitura
 * aceita também E8 80 00 00 (0xE880 big-endian) e 00 00 E8 80 (0x0000E880 em
 * big-endian); a gravação usa 80 E8 00 00.
 */
static bool pxr_magic_ok(const uint8_t *p) {
    static const uint8_t LE[4] = {0x80, 0xE8, 0x00, 0x00};
    static const uint8_t BE16[4] = {0xE8, 0x80, 0x00, 0x00};
    static const uint8_t BE32[4] = {0x00, 0x00, 0xE8, 0x80};
    return memcmp(p, LE, 4) == 0 || memcmp(p, BE16, 4) == 0 || memcmp(p, BE32, 4) == 0;
}

typedef struct PxrDec {
    const uint8_t *data; /* arquivo inteiro (para o alinhamento por bloco absoluto) */
    size_t pos, end;     /* início e fim do tile */
    bool sixteen;        /* raster de 16 bits (bit 0 do modo) */
    bool has_r, has_g, has_b, has_a;
} PxrDec;

/* Amostra de 8 bits ou de 16 bits little-endian; 16 bits: deslocamento de 3 e saturação [E]. */
static bool pxr_sample(PxrDec *d, uint8_t *out) {
    if (d->sixteen) {
        if (d->pos + 2u > d->end) return false;
        const unsigned v = px_rd_u16le(d->data + d->pos) >> 3;
        d->pos += 2u;
        *out = (uint8_t)(v > 255u ? 255u : v);
    } else {
        if (d->pos >= d->end) return false;
        *out = d->data[d->pos++];
    }
    return true;
}

/* Pixel nos canais presentes, em ordem R, G, B, A. */
static bool pxr_read_pixel(PxrDec *d, bool read_alpha, uint8_t fixed_alpha, uint8_t rgba[4]) {
    uint8_t c[4] = {0, 0, 0, 255};
    if (d->has_r && !pxr_sample(d, &c[0])) return false;
    if (d->has_g && !pxr_sample(d, &c[1])) return false;
    if (d->has_b && !pxr_sample(d, &c[2])) return false;
    if (read_alpha) {
        if (d->has_a && !pxr_sample(d, &c[3])) return false;
    } else {
        c[3] = fixed_alpha;
    }
    if (d->has_r && !d->has_g && !d->has_b) c[1] = c[2] = c[0]; /* R sozinho = imagem cinza [P]/[A] */
    memcpy(rgba, c, 4u);
    return true;
}

typedef struct PxrSink {
    PxRaster *raster;
    int tile_x, tile_y, tile_w, tile_h;
    int col, row;
    size_t filled, total;
} PxrSink;

/* Pixels do tile além da borda da imagem são decodificados e descartados (recorte) [P]. */
static void pxr_sink_pixel(PxrSink *s, const uint8_t rgba[4]) {
    const int x = s->tile_x + s->col, y = s->tile_y + s->row;
    if (x < s->raster->width && y < s->raster->height) {
        uint8_t *dst = s->raster->data + ((size_t)y * (size_t)s->raster->width + (size_t)x) * 4u;
        memcpy(dst, rgba, 4u);
    }
    s->filled++;
    s->col++;
    if (s->col == s->tile_w) {
        s->col = 0;
        s->row++;
    }
}

/* Tile despejado: amostras intercaladas dos canais presentes, na ordem do tile. */
static bool pxr_tile_dumped(PxrDec *d, PxrSink *sink, char *err, size_t err_size) {
    while (sink->filled < sink->total) {
        uint8_t rgba[4];
        if (!pxr_read_pixel(d, true, 255u, rgba)) {
            px_set_error(err, err_size, "Tile Pixar truncado: faltam pixels.");
            return false;
        }
        pxr_sink_pixel(sink, rgba);
    }
    return true;
}

/*
 * Tile codificado: pacotes de palavra de controle little-endian com opcode no
 * nibble alto e contagem de 12 bits + 1.
 *   0 salto de alinhamento até o próximo bloco   [E]/[P]
 *   1 literal: n pixels completos                 [P]
 *   2 repetição: n sequências (comprimento-1 + pixel) [P]
 *   3 preenchimento: 1 alfa + n pixels de cor     [P]
 *   4 repetição de padrão: 1 alfa + n sequências  [P]
 * Opcodes acima de 4 são inválidos [E].
 */
static bool pxr_tile_encoded(PxrDec *d, PxrSink *sink, uint32_t block, char *err, size_t err_size) {
    while (sink->filled < sink->total) {
        const size_t block_end = (d->pos / block + 1u) * (size_t)block;
        if (block_end - d->pos < 2u) d->pos = block_end; /* sobrou < 1 palavra no bloco: pula */
        if (d->pos + 2u > d->end) {
            px_set_error(err, err_size, "Tile Pixar truncado no RLE: faltam pixels.");
            return false;
        }
        const uint16_t word = px_rd_u16le(d->data + d->pos);
        d->pos += 2u;
        const unsigned op = (unsigned)(word >> 12);
        const unsigned count = (unsigned)(word & 0x0FFFu) + 1u;
        if (op == 0u) { /* salto de alinhamento */
            const size_t next = ((d->pos + block - 1u) / block) * (size_t)block;
            if (next > d->end || next < d->pos) {
                px_set_error(err, err_size, "Salto de alinhamento Pixar além do fim do tile.");
                return false;
            }
            d->pos = next;
            continue;
        }
        if (op == 3u || op == 4u) {
            if (!d->has_a) {
                px_set_error(err, err_size, "Opcode RLE Pixar %u exige o canal alfa na máscara.", op);
                return false;
            }
        } else if (op != 1u && op != 2u) {
            px_set_error(err, err_size, "Opcode RLE Pixar %u inválido (aceitos 0 a 4).", op);
            return false;
        }
        if (count > sink->total - sink->filled) {
            px_set_error(err, err_size, "Pacote RLE Pixar excede o tamanho do tile.");
            return false;
        }
        if (op == 1u) { /* literal */
            for (unsigned i = 0; i < count; ++i) {
                uint8_t rgba[4];
                if (!pxr_read_pixel(d, true, 255u, rgba)) {
                    px_set_error(err, err_size, "Tile Pixar truncado no RLE (pacote literal).");
                    return false;
                }
                pxr_sink_pixel(sink, rgba);
            }
        } else if (op == 2u) { /* repetição */
            for (unsigned i = 0; i < count; ++i) {
                if (d->pos >= d->end) {
                    px_set_error(err, err_size, "Tile Pixar truncado no RLE (comprimento da repetição).");
                    return false;
                }
                const unsigned run = (unsigned)d->data[d->pos++] + 1u;
                if (run > sink->total - sink->filled) {
                    px_set_error(err, err_size, "Repetição RLE Pixar excede o tamanho do tile.");
                    return false;
                }
                uint8_t rgba[4];
                if (!pxr_read_pixel(d, true, 255u, rgba)) {
                    px_set_error(err, err_size, "Tile Pixar truncado no RLE (pixel repetido).");
                    return false;
                }
                for (unsigned k = 0; k < run; ++k) pxr_sink_pixel(sink, rgba);
            }
        } else { /* 3: alfa fixo + literais de cor; 4: alfa fixo + repetições de cor */
            uint8_t alpha = 255u;
            if (!pxr_sample(d, &alpha)) {
                px_set_error(err, err_size, "Tile Pixar truncado no RLE (alfa do pacote).");
                return false;
            }
            if (op == 3u) {
                for (unsigned i = 0; i < count; ++i) {
                    uint8_t rgba[4];
                    if (!pxr_read_pixel(d, false, alpha, rgba)) {
                        px_set_error(err, err_size, "Tile Pixar truncado no RLE (pacote de alfa).");
                        return false;
                    }
                    pxr_sink_pixel(sink, rgba);
                }
            } else {
                for (unsigned i = 0; i < count; ++i) {
                    if (d->pos >= d->end) {
                        px_set_error(err, err_size, "Tile Pixar truncado no RLE (comprimento da repetição).");
                        return false;
                    }
                    const unsigned run = (unsigned)d->data[d->pos++] + 1u;
                    if (run > sink->total - sink->filled) {
                        px_set_error(err, err_size, "Repetição RLE Pixar excede o tamanho do tile.");
                        return false;
                    }
                    uint8_t rgba[4];
                    if (!pxr_read_pixel(d, false, alpha, rgba)) {
                        px_set_error(err, err_size, "Tile Pixar truncado no RLE (pixel de cor repetido).");
                        return false;
                    }
                    for (unsigned k = 0; k < run; ++k) pxr_sink_pixel(sink, rgba);
                }
            }
        }
    }
    return true;
}

PxDocument *px_pxr_load(const char *path, PxColorReport *color, char *err, size_t err_size) {
#define PXR_FAIL(...)                             \
    do {                                          \
        px_set_error(err, err_size, __VA_ARGS__); \
        goto done;                                \
    } while (0)

    if (!path || !path[0]) {
        px_set_error(err, err_size, "Caminho inválido.");
        return NULL;
    }
    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    if (!file) {
        px_set_error(err, err_size, "Não foi possível abrir o arquivo.");
        return NULL;
    }
    PxDocument *doc = NULL;
    PxRaster *raster = NULL;
    bool reduced = false;

    if (size < 4u) PXR_FAIL("Arquivo Pixar truncado: cabeçalho incompleto.");
    if (!pxr_magic_ok(file)) PXR_FAIL("Arquivo Pixar inválido: mágica 0xE880 ausente.");
    if (size < PXR_DATA) PXR_FAIL("Arquivo Pixar truncado: cabeçalho de 1024 bytes incompleto.");
    const unsigned version = px_rd_u16le(file + PXR_OFF_VERSION);
    if (version > 2u) PXR_FAIL("Versão Pixar %u não suportada (aceitas 0, 1 e 2).", version);

    const unsigned height = px_rd_u16le(file + PXR_OFF_HEIGHT);
    const unsigned width = px_rd_u16le(file + PXR_OFF_WIDTH);
    const unsigned tile_height = px_rd_u16le(file + PXR_OFF_TILE_HEIGHT);
    const unsigned tile_width = px_rd_u16le(file + PXR_OFF_TILE_WIDTH);
    const unsigned mask16 = px_rd_u16le(file + PXR_OFF_MASK);
    const unsigned mode = px_rd_u16le(file + PXR_OFF_MODE);
    const unsigned block16 = px_rd_u16le(file + PXR_OFF_BLOCK);
    (void)px_rd_u16le(file + PXR_OFF_ALPHA_MODE); /* campo de modo de alfa: ignorado [A] */
    (void)px_rd_u16le(file + PXR_OFF_XOFFSET);
    (void)px_rd_u16le(file + PXR_OFF_YOFFSET);
    if (width == 0u || height == 0u) PXR_FAIL("Dimensões Pixar inválidas (largura ou altura zero).");
    if (width > PX_MAX_DIM || height > PX_MAX_DIM)
        PXR_FAIL("Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
    if (tile_width == 0u || tile_height == 0u || tile_width > width || tile_height > height)
        PXR_FAIL("Dimensões de tile Pixar inválidas (%u × %u para imagem %u × %u).", tile_width, tile_height, width,
                 height);
    if ((mask16 & ~0x000Fu) != 0u || (mask16 & 0x000Fu) == 0u)
        PXR_FAIL("Máscara de canais Pixar inválida (0x%04X; esperado nibble baixo não zero).", mask16);
    if (mode > 3u) PXR_FAIL("Modo Pixar %u não suportado (aceitos 0 a 3).", mode);
    const bool sixteen = (mode & 1u) != 0u; /* bit 0: raster de 16 bits [E] */
    const bool encoded = (mode & 2u) == 0u; /* bit 1 invertido: 1 = despejado, 0 = comprimido [E] */
    if (block16 == 1u) PXR_FAIL("Tamanho de bloco Pixar inválido (1).");
    const uint32_t block = block16 ? (uint32_t)block16 : PXR_DEFAULT_BLOCK;

    const uint64_t tiles_x = ((uint64_t)width + tile_width - 1u) / tile_width;
    const uint64_t tiles_y = ((uint64_t)height + tile_height - 1u) / tile_height;
    const uint64_t tile_count = tiles_x * tiles_y;
    if (tile_count == 0u || tile_count > PXR_TABLE_MAX)
        PXR_FAIL("Tiles Pixar demais (%llu; a tabela de 0x200 a 0x400 cabe %u).", (unsigned long long)tile_count,
                 (unsigned)PXR_TABLE_MAX);

    /* Tabela de tiles: (deslocamento, tamanho) little-endian, validados contra o arquivo [E]. */
    size_t tile_off[PXR_TABLE_MAX], tile_len[PXR_TABLE_MAX];
    for (uint64_t t = 0; t < tile_count; ++t) {
        const size_t at = PXR_TABLE + 8u * (size_t)t;
        const uint32_t off = px_rd_u32le(file + at), len = px_rd_u32le(file + at + 4u);
        if (off == 0u && len == 0u) { /* tile vazio: fica zero [P] */
            tile_off[t] = 0u;
            tile_len[t] = 0u;
            continue;
        }
        if (off < PXR_DATA || len == 0u || (size_t)off > size || (size_t)len > size - (size_t)off)
            PXR_FAIL("Tabela de tiles Pixar inválida no tile %llu (fora do arquivo).", (unsigned long long)t);
        tile_off[t] = (size_t)off;
        tile_len[t] = (size_t)len;
    }

    if (!px_budget_allows(size + (size_t)width * (size_t)height * 4u + 1024u))
        PXR_FAIL("Imagem grande demais para a memória disponível.");
    raster = px_raster_new((int)width, (int)height);

    const bool has_r = (mask16 & 0x8u) != 0u, has_g = (mask16 & 0x4u) != 0u;
    const bool has_b = (mask16 & 0x2u) != 0u, has_a = (mask16 & 0x1u) != 0u;
    for (uint64_t t = 0; t < tile_count; ++t) {
        const int tx = (int)(t % tiles_x), ty = (int)(t / tiles_x);
        PxrSink sink = {raster, tx * (int)tile_width, ty * (int)tile_height, (int)tile_width, (int)tile_height, 0, 0,
                        0u, (size_t)tile_width * (size_t)tile_height};
        if (tile_len[t] == 0u) { /* tile vazio: preenche com zeros (alfa 0 se houver alfa) */
            while (sink.filled < sink.total) {
                uint8_t rgba[4] = {0, 0, 0, has_a ? 0u : 255u};
                pxr_sink_pixel(&sink, rgba);
            }
            continue;
        }
        PxrDec d = {file, tile_off[t], tile_off[t] + tile_len[t], sixteen, has_r, has_g, has_b, has_a};
        if (encoded) {
            if (!pxr_tile_encoded(&d, &sink, block, err, err_size)) goto done;
        } else {
            if (!pxr_tile_dumped(&d, &sink, err, err_size)) goto done;
        }
    }

    doc = px_doc_from_raster(raster, "Fundo");
    raster = NULL;
    reduced = sixteen;
    if (doc && color) color->depth_reduced = reduced;

done:
    px_raster_release(raster);
    free(file);
    return doc;
#undef PXR_FAIL
}

bool px_pxr_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size) {
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!out || !out_size) return false;
    if (!flat || flat->width <= 0 || flat->height <= 0 || flat->width > PX_MAX_DIM || flat->height > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem inválida para gravar Pixar.");
        return false;
    }
    const size_t width = (size_t)flat->width, height = (size_t)flat->height;
    /* 8 bits RGB, um tile do tamanho da imagem, sem compressão; arquivo múltiplo de 0x400 [E]/[A]. */
    const size_t data_len = width * height * 3u;
    const size_t padded = (data_len + PXR_DEFAULT_BLOCK - 1u) / PXR_DEFAULT_BLOCK * PXR_DEFAULT_BLOCK;
    if (padded > (size_t)0xFFFFFFFFu - PXR_DATA) {
        px_set_error(err, err_size, "Imagem grande demais para o formato Pixar.");
        return false;
    }
    const size_t total = PXR_DATA + padded;
    if (!px_budget_allows(width * height * 4u + total + 1024u)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        return false;
    }
    uint8_t *file = px_calloc(1u, total);
    /* Mágica 0xE880 little-endian e versão 1 [E]/[A]; demais campos little-endian [P]. */
    file[0] = 0x80u;
    file[1] = 0xE8u;
    px_wr_u16le(file + PXR_OFF_VERSION, 1u);
    memcpy(file + PXR_OFF_DESC, "OpenPix Studio", 9u);
    px_wr_u16le(file + PXR_OFF_HEIGHT, (uint16_t)flat->height);
    px_wr_u16le(file + PXR_OFF_WIDTH, (uint16_t)flat->width);
    px_wr_u16le(file + PXR_OFF_TILE_HEIGHT, (uint16_t)flat->height);
    px_wr_u16le(file + PXR_OFF_TILE_WIDTH, (uint16_t)flat->width);
    px_wr_u16le(file + PXR_OFF_MASK, 14u); /* R=bit 3, G=bit 2, B=bit 1: RGB = 14 [P]/[A] */
    px_wr_u16le(file + PXR_OFF_MODE, 2u);  /* 8 bits despejado (sem compressão) [E] */
    px_wr_u16le(file + PXR_OFF_BLOCK, PXR_DEFAULT_BLOCK);
    px_wr_u16le(file + PXR_OFF_ALPHA_MODE, 1u); /* não associado */
    /* Tabela de tiles: um tile em 0x400, com `data_len` bytes de pixels. */
    px_wr_u32le(file + PXR_TABLE, (uint32_t)PXR_DATA);
    px_wr_u32le(file + PXR_TABLE + 4u, (uint32_t)data_len);

    uint8_t *dst = file + PXR_DATA;
    for (int y = 0; y < flat->height; ++y) {
        for (int x = 0; x < flat->width; ++x) {
            uint8_t rgb[3];
            px_legacy_rgb_on_white(px_raster_at(flat, x, y), rgb);
            *dst++ = rgb[0];
            *dst++ = rgb[1];
            *dst++ = rgb[2];
        }
    }
    *out = file;
    *out_size = total;
    return true;
}
