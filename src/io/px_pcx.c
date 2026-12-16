/*
 * px_pcx.c — PCX (ZSoft): leitura de 1/2/4/8 bits indexados, planar 2–4
 * planos de 1 bit e 24 bits RGB; gravação em 24 bits, versão 5, RLE.
 *
 * Implementado a partir da especificação pública PCX [P] (cabeçalho de 128
 * bytes, RLE de varredura e paletas) e da ficha filtrada 05 [E]. Nenhum trecho
 * vem de material de engenharia reversa.
 */
#include "io/px_pcx.h"
#include "io/px_file.h"
#include "io/px_image.h"
#include "io/px_legacy.h"

#include <stdlib.h>
#include <string.h>

#define PCX_HEADER_SIZE 128u
#define PCX_TAIL_PALETTE 769u /* 0x0C + 768 bytes de paleta */

/* Paleta EGA fixa (16 cores), usada em PCX versão 3 sem paleta no cabeçalho. */
static const uint8_t EGA_PALETTE[16][3] = {
    {0x00, 0x00, 0x00}, {0x00, 0x00, 0xA8}, {0x00, 0xA8, 0x00}, {0x00, 0xA8, 0xA8},
    {0xA8, 0x00, 0x00}, {0xA8, 0x00, 0xA8}, {0xA8, 0x54, 0x00}, {0xA8, 0xA8, 0xA8},
    {0x54, 0x54, 0x54}, {0x54, 0x54, 0xFC}, {0x54, 0xFC, 0x54}, {0x54, 0xFC, 0xFC},
    {0xFC, 0x54, 0x54}, {0xFC, 0x54, 0xFC}, {0xFC, 0xFC, 0x54}, {0xFC, 0xFC, 0xFC},
};

bool px_pcx_is_path(const char *path) { return path && px_path_has_ext(path, ".pcx"); }

/* Descodifica uma linha RLE (bytesPerLine bytes) em `row`. */
static bool pcx_decode_row(const uint8_t *data, size_t data_end, size_t *pos, uint8_t *row, size_t bytes) {
    size_t at = 0;
    while (at < bytes) {
        if (*pos >= data_end) return false;
        const uint8_t code = data[(*pos)++];
        if ((code & 0xC0u) == 0xC0u) {
            const size_t count = code & 0x3Fu; /* 1..63; 0xC0 não é uma repetição válida */
            if (count == 0 || *pos >= data_end || count > bytes - at) return false;
            memset(row + at, data[(*pos)++], count);
            at += count;
        } else {
            row[at++] = code;
        }
    }
    return true;
}

static void palette_gray(uint8_t palette[256][3], unsigned max_index) {
    for (unsigned i = 0; i <= max_index; ++i) {
        const uint8_t v = (uint8_t)((i * 255u + max_index / 2u) / max_index);
        palette[i][0] = palette[i][1] = palette[i][2] = v;
    }
}

PxDocument *px_pcx_load(const char *path, char *err, size_t err_size) {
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
    uint8_t *row = NULL;
    uint8_t palette[256][3];
    memset(palette, 0, sizeof palette);

    if (size <= PCX_HEADER_SIZE) {
        px_set_error(err, err_size, "Arquivo PCX truncado: cabeçalho incompleto.");
        goto done;
    }
    if (file[0] != 0x0Au) {
        px_set_error(err, err_size, "Arquivo PCX inválido: marca 0x%02X (esperado 0x0A).", file[0]);
        goto done;
    }
    const unsigned version = file[1];
    if (version != 0u && (version < 2u || version > 5u)) {
        px_set_error(err, err_size, "Versão PCX %u não suportada (aceitas 0 e 2 a 5).", version);
        goto done;
    }
    if (file[2] != 1u) {
        px_set_error(err, err_size, "Codificação PCX %u não suportada (só RLE = 1).", file[2]);
        goto done;
    }
    const unsigned bits = file[3];
    if (bits != 1u && bits != 2u && bits != 4u && bits != 8u) {
        px_set_error(err, err_size, "Profundidade PCX de %u bits por pixel não suportada (aceitas 1, 2, 4 e 8).", bits);
        goto done;
    }
    const uint32_t xmin = px_rd_u16le(file + 4), ymin = px_rd_u16le(file + 6);
    const uint32_t xmax = px_rd_u16le(file + 8), ymax = px_rd_u16le(file + 10);
    if (xmax < xmin || ymax < ymin) {
        px_set_error(err, err_size, "Retângulo PCX inválido (xmax/ymax menores que xmin/ymin).");
        goto done;
    }
    const uint64_t width64 = (uint64_t)xmax - xmin + 1u, height64 = (uint64_t)ymax - ymin + 1u;
    if (width64 == 0 || height64 == 0 || width64 > PX_MAX_DIM || height64 > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        goto done;
    }
    const int width = (int)width64, height = (int)height64;
    const unsigned hres = px_rd_u16le(file + 12);
    const unsigned planes = file[65];
    const unsigned bytes_per_line = px_rd_u16le(file + 66);
    const unsigned palette_raw = px_rd_u16le(file + 68);
    if (palette_raw > 2u) {
        px_set_error(err, err_size, "Tipo de paleta PCX %u não suportado (aceitos 0, 1 e 2).", palette_raw);
        goto done;
    }
    const unsigned palette_type = palette_raw == 0u ? 1u : palette_raw;

    enum { PCX_INDEXED, PCX_PLANAR, PCX_RGB } mode;
    unsigned index_bits = bits;
    if (bits == 8u) {
        if (planes == 1u) {
            mode = PCX_INDEXED;
            index_bits = 8u;
        } else if (planes == 3u) {
            mode = PCX_RGB;
        } else {
            px_set_error(err, err_size, "Combinação PCX de 8 bits e %u planos não suportada.", planes);
            goto done;
        }
    } else if (planes == 1u) {
        mode = PCX_INDEXED;
        index_bits = bits;
    } else if (bits == 1u && planes >= 2u && planes <= 4u) {
        mode = PCX_PLANAR;
        index_bits = planes;
    } else {
        px_set_error(err, err_size, "Combinação PCX de %u bits e %u planos não suportada.", bits, planes);
        goto done;
    }

    const uint64_t plane_bytes = ((uint64_t)width * bits + 7u) / 8u;
    const uint64_t min_bpl = (uint64_t)planes * plane_bytes;
    if (bytes_per_line == 0u || (bytes_per_line & 1u) != 0u || bytes_per_line < min_bpl ||
        (uint64_t)bytes_per_line > min_bpl + 1u) {
        px_set_error(err, err_size, "Bytes por linha do PCX inválidos (%u; mínimo par %llu).", bytes_per_line,
                     (unsigned long long)min_bpl);
        goto done;
    }

    uint8_t header_palette[16][3];
    memcpy(header_palette, file + 16, sizeof header_palette);
    bool header_palette_zero = true;
    for (size_t i = 0; i < sizeof header_palette; ++i)
        if (((const uint8_t *)header_palette)[i] != 0) header_palette_zero = false;

    size_t data_end = size;
    if (mode == PCX_INDEXED && index_bits == 8u) {
        const bool has_tail = size >= PCX_TAIL_PALETTE && file[size - PCX_TAIL_PALETTE] == 0x0Cu;
        if (palette_type == 2u) {
            for (unsigned i = 0; i < 256u; ++i) palette[i][0] = palette[i][1] = palette[i][2] = (uint8_t)i;
            if (has_tail) data_end = size - PCX_TAIL_PALETTE;
        } else if (has_tail) {
            memcpy(palette, file + size - 768u, 768u);
            data_end = size - PCX_TAIL_PALETTE;
        } else {
            px_set_error(err, err_size,
                         "PCX de 8 bits sem paleta de 256 cores (marcador 0x0C ausente a 769 bytes do fim).");
            goto done;
        }
    } else if (mode == PCX_INDEXED || mode == PCX_PLANAR) {
        const unsigned max_index = (1u << index_bits) - 1u;
        if (palette_type == 2u) {
            palette_gray(palette, max_index);
        } else if (header_palette_zero && version == 3u) {
            memcpy(palette, EGA_PALETTE, sizeof EGA_PALETTE);
        } else if (header_palette_zero) {
            /* [A] sem paleta no cabeçalho e fora da versão 3: rampa de cinza determinística */
            palette_gray(palette, max_index);
        } else {
            memcpy(palette, header_palette, sizeof header_palette);
        }
    }

    if (!px_budget_allows(size + (size_t)width * (size_t)height * 4u + (size_t)bytes_per_line)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        goto done;
    }
    raster = px_raster_new(width, height);
    row = px_malloc(bytes_per_line);

    size_t pos = PCX_HEADER_SIZE;
    for (int y = 0; y < height; ++y) {
        if (!pcx_decode_row(file, data_end, &pos, row, bytes_per_line)) {
            px_set_error(err, err_size, "Arquivo PCX truncado ou RLE inválido na linha %d.", y);
            goto done;
        }
        uint8_t *dst = raster->data + (size_t)y * (size_t)width * 4u;
        for (int x = 0; x < width; ++x) {
            uint8_t *p = dst + (size_t)x * 4u;
            if (mode == PCX_RGB) {
                p[0] = row[(size_t)x];
                p[1] = row[(size_t)width + (size_t)x];
                p[2] = row[2u * (size_t)width + (size_t)x];
                p[3] = 255u;
            } else {
                unsigned index;
                if (mode == PCX_PLANAR) {
                    index = 0;
                    for (unsigned plane = 0; plane < planes; ++plane) {
                        const uint8_t byte = row[(size_t)plane * (size_t)plane_bytes + (size_t)(x >> 3)];
                        index |= (unsigned)((byte >> (7 - (x & 7))) & 1u) << plane;
                    }
                } else if (bits == 8u) {
                    index = row[x];
                } else if (bits == 1u) {
                    index = (unsigned)((row[x >> 3] >> (7 - (x & 7))) & 1u);
                } else if (bits == 2u) {
                    index = (unsigned)((row[x >> 2] >> (6 - 2 * (x & 3))) & 3u);
                } else { /* 4 bits: dois pixels por byte, nibble alto primeiro */
                    index = (unsigned)((row[x >> 1] >> ((x & 1) ? 0 : 4)) & 0x0Fu);
                }
                if (index > 255u) index = 0; /* inalcançável: index_bits <= 8 */
                p[0] = palette[index][0];
                p[1] = palette[index][1];
                p[2] = palette[index][2];
                p[3] = 255u;
            }
        }
    }

    doc = px_doc_from_raster(raster, "Fundo");
    raster = NULL;
    if (doc && hres >= 1u && hres <= 10000u) doc->ppi = (float)hres;

done:
    free(row);
    px_raster_release(raster);
    free(file);
    return doc;
}

bool px_pcx_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size) {
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!out || !out_size) return false;
    if (!flat || flat->width <= 0 || flat->height <= 0 || flat->width > PX_MAX_DIM || flat->height > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem inválida para gravar PCX.");
        return false;
    }
    const int width = flat->width, height = flat->height;
    /* 3 planos de 8 bits: 3·largura bytes por linha, arredondado para par */
    const size_t bytes_per_line = ((size_t)width * 3u + 1u) & ~(size_t)1u;
    if (bytes_per_line > 0xFFFFu) {
        px_set_error(err, err_size, "Largura grande demais para o cabeçalho PCX.");
        return false;
    }
    /* pior caso do RLE: dois bytes por byte de varredura, mais o cabeçalho */
    if (!px_budget_allows((size_t)width * (size_t)height * 4u + bytes_per_line * (size_t)height * 2u +
                          PCX_HEADER_SIZE)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        return false;
    }

    uint8_t header[PCX_HEADER_SIZE];
    memset(header, 0, sizeof header);
    header[0] = 0x0Au; /* fabricante */
    header[1] = 5u;    /* versão 5 */
    header[2] = 1u;    /* RLE */
    header[3] = 8u;    /* bits por pixel por plano */
    px_wr_u16le(header + 4, 0u);
    px_wr_u16le(header + 6, 0u);
    px_wr_u16le(header + 8, (uint16_t)(width - 1));
    px_wr_u16le(header + 10, (uint16_t)(height - 1));
    px_wr_u16le(header + 12, 72u);
    px_wr_u16le(header + 14, 72u);
    /* [A] 16 cores do cabeçalho: rampa de cinza (o 24 bits não usa a paleta) */
    for (unsigned i = 0; i < 16u; ++i) {
        header[16u + i * 3u] = header[17u + i * 3u] = header[18u + i * 3u] = (uint8_t)(i * 17u);
    }
    header[65] = 3u; /* três planos: R, G e B */
    px_wr_u16le(header + 66, (uint16_t)bytes_per_line);
    px_wr_u16le(header + 68, 1u); /* paleta de cor */

    PxBytes buffer = {0};
    px_bytes_put(&buffer, header, sizeof header);
    uint8_t *row = px_malloc(bytes_per_line);
    for (int y = 0; y < height; ++y) {
        memset(row, 0, bytes_per_line);
        for (int x = 0; x < width; ++x) {
            uint8_t rgb[3];
            px_legacy_rgb_on_white(px_raster_at(flat, x, y), rgb);
            row[x] = rgb[0];
            row[(size_t)width + (size_t)x] = rgb[1];
            row[2u * (size_t)width + (size_t)x] = rgb[2];
        }
        for (size_t at = 0; at < bytes_per_line;) {
            const uint8_t value = row[at];
            size_t run = 1;
            while (at + run < bytes_per_line && run < 63u && row[at + run] == value) run++;
            if (run > 1u || value >= 0xC0u) {
                px_bytes_u8(&buffer, (uint8_t)(0xC0u | run));
                px_bytes_u8(&buffer, value);
            } else {
                px_bytes_u8(&buffer, value);
            }
            at += run;
        }
    }
    free(row);
    *out = buffer.data;
    *out_size = buffer.size;
    return true;
}
