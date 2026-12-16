/*
 * px_wbmp.c — WBMP (WAP Forum), tipo 0 sem compressão.
 *
 * Cabeçalho: tipo 0, campo fixo 0, largura e altura em base 128 (7 bits por
 * byte, bit 0x80 = continua, no máximo 5 bytes, mais significativo primeiro);
 * raster de 1 bit por pixel, linhas em (largura + 7) / 8 bytes. A polaridade é
 * invertida: os bytes são complementados na leitura e de novo na gravação
 * [E], conforme a ficha filtrada 05. Implementação própria a partir da
 * especificação pública WBMP [P]; nenhum trecho vem de material de terceiros.
 */
#include "io/px_wbmp.h"
#include "io/px_file.h"
#include "io/px_image.h"
#include "io/px_legacy.h"

#include <stdlib.h>
#include <string.h>

#define WBMP_MAX_MB_BYTES 5

typedef enum WbmpMbResult {
    WBMP_MB_OK,
    WBMP_MB_TRUNCATED,
    WBMP_MB_TOO_LONG,
    WBMP_MB_OVERFLOW,
} WbmpMbResult;

/* Inteiro base 128: primeiro grupo é o mais significativo, 0x80 continua. */
static WbmpMbResult wbmp_read_mb(const uint8_t *data, size_t size, size_t *pos, uint32_t *out) {
    uint32_t value = 0;
    for (int i = 0; i < WBMP_MAX_MB_BYTES; ++i) {
        if (*pos >= size) return WBMP_MB_TRUNCATED;
        const uint8_t byte = data[(*pos)++];
        if (value > (UINT32_MAX >> 7)) return WBMP_MB_OVERFLOW;
        value = (value << 7) | (uint32_t)(byte & 0x7Fu);
        if ((byte & 0x80u) == 0u) {
            *out = value;
            return WBMP_MB_OK;
        }
    }
    return WBMP_MB_TOO_LONG;
}

static size_t wbmp_mb_len(uint32_t value) {
    size_t length = 1;
    while (value >= 128u) {
        value >>= 7;
        length++;
    }
    return length;
}

static size_t wbmp_put_mb(uint8_t *dst, uint32_t value) {
    uint8_t groups[WBMP_MAX_MB_BYTES];
    size_t count = 0;
    do {
        groups[count++] = (uint8_t)(value & 0x7Fu);
        value >>= 7;
    } while (value != 0u);
    for (size_t i = 0; i < count; ++i) {
        const uint8_t more = i + 1u < count ? 0x80u : 0u;
        dst[i] = (uint8_t)(more | groups[count - 1u - i]);
    }
    return count;
}

static bool wbmp_mb_error(WbmpMbResult result, const char *what, char *err, size_t err_size) {
    if (result == WBMP_MB_OK) return false;
    if (result == WBMP_MB_TRUNCATED)
        px_set_error(err, err_size, "Arquivo WBMP truncado no cabeçalho (%s).", what);
    else if (result == WBMP_MB_TOO_LONG)
        px_set_error(err, err_size, "Cabeçalho WBMP inválido: %s com mais de %d bytes.", what, WBMP_MAX_MB_BYTES);
    else
        px_set_error(err, err_size, "Cabeçalho WBMP inválido: %s não cabe em 32 bits.", what);
    return true;
}

bool px_wbmp_is_path(const char *path) { return path && px_path_has_ext(path, ".wbmp"); }

PxDocument *px_wbmp_load(const char *path, char *err, size_t err_size) {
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

    if (size < 2u) {
        px_set_error(err, err_size, "Arquivo WBMP truncado: cabeçalho incompleto.");
        goto done;
    }
    if (file[0] != 0u) {
        px_set_error(err, err_size, "Tipo WBMP %u não suportado (só 0, sem compressão).", file[0]);
        goto done;
    }
    size_t pos = 1u;
    uint32_t fixed = 0, width = 0, height = 0;
    WbmpMbResult result = wbmp_read_mb(file, size, &pos, &fixed);
    if (wbmp_mb_error(result, "campo fixo", err, err_size)) goto done;
    if (fixed != 0u) {
        px_set_error(err, err_size, "Campo fixo WBMP %u não suportado (esperado 0).", fixed);
        goto done;
    }
    result = wbmp_read_mb(file, size, &pos, &width);
    if (wbmp_mb_error(result, "largura", err, err_size)) goto done;
    result = wbmp_read_mb(file, size, &pos, &height);
    if (wbmp_mb_error(result, "altura", err, err_size)) goto done;
    if (width == 0u || height == 0u) {
        px_set_error(err, err_size, "Dimensões WBMP inválidas (%u × %u).", width, height);
        goto done;
    }
    if (width > PX_MAX_DIM || height > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        goto done;
    }

    const size_t row_bytes = ((size_t)width + 7u) / 8u;
    const uint64_t total = (uint64_t)row_bytes * (uint64_t)height;
    if (total > (uint64_t)(size - pos)) {
        px_set_error(err, err_size, "Arquivo WBMP truncado: faltam dados da imagem.");
        goto done;
    }
    if (!px_budget_allows(size + (size_t)width * (size_t)height * 4u)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        goto done;
    }
    raster = px_raster_new((int)width, (int)height);
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t *src = file + pos + (size_t)y * row_bytes;
        uint8_t *dst = raster->data + (size_t)y * (size_t)width * 4u;
        for (uint32_t x = 0; x < width; ++x) {
            /*
             * [E] Polaridade invertida: cada byte é complementado. Depois do
             * complemento, bit 1 = branco e bit 0 = preto [A]; no arquivo,
             * portanto, 0 = branco e 1 = preto (a convenção do WBMP).
             */
            const uint8_t byte = (uint8_t)~src[x >> 3];
            const uint8_t bit = (uint8_t)((byte >> (7 - (x & 7u))) & 1u);
            const uint8_t value = bit ? 255u : 0u;
            uint8_t *p = dst + (size_t)x * 4u;
            p[0] = p[1] = p[2] = value;
            p[3] = 255u;
        }
    }
    doc = px_doc_from_raster(raster, "Fundo");
    raster = NULL;
    if (doc) doc->ppi = 72.0f; /* [E] resolução informada de 72 DPI; o WBMP não guarda o campo */

done:
    px_raster_release(raster);
    free(file);
    return doc;
}

bool px_wbmp_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size) {
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!out || !out_size) return false;
    if (!flat || flat->width <= 0 || flat->height <= 0 || flat->width > PX_MAX_DIM || flat->height > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem inválida para gravar WBMP.");
        return false;
    }
    const uint32_t width = (uint32_t)flat->width, height = (uint32_t)flat->height;
    const size_t row_bytes = ((size_t)width + 7u) / 8u;
    const size_t header_bytes = 2u + wbmp_mb_len(width) + wbmp_mb_len(height);
    const size_t total = header_bytes + row_bytes * (size_t)height;
    if (!px_budget_allows((size_t)width * (size_t)height * 4u + total + 4096u)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        return false;
    }

    uint8_t *data = px_malloc(total);
    size_t pos = 0;
    data[pos++] = 0u; /* tipo 0: sem compressão */
    data[pos++] = 0u; /* campo fixo */
    pos += wbmp_put_mb(data + pos, width);
    pos += wbmp_put_mb(data + pos, height);
    for (uint32_t y = 0; y < height; ++y) {
        uint8_t *dst = data + pos + (size_t)y * row_bytes;
        /*
         * Bits internos: 1 = branco, 0 = preto; os bits de preenchimento da
         * última coluna também ficam 1 (branco). O complemento os leva a 0 no
         * arquivo, como manda a polaridade invertida.
         */
        memset(dst, 0xFF, row_bytes);
        for (uint32_t x = 0; x < width; ++x) {
            /* [A] limiar: luminância Rec. 601 arredondada; < 128 vira preto */
            if (px_legacy_luma_rgba(px_raster_at(flat, (int)x, (int)y)) < 128u)
                dst[x >> 3] &= (uint8_t)~(0x80u >> (x & 7u));
        }
        for (size_t i = 0; i < row_bytes; ++i) dst[i] = (uint8_t)~dst[i];
    }
    *out = data;
    *out_size = total;
    return true;
}
