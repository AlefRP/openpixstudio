/*
 * px_hdr.c — Radiance HDR (RGBE/XYZE): leitura de RGBE e XYZE com RLE novo
 * (componentes separados) e RLE antigo (marcador 1,1,1); gravação em RGBE.
 *
 * Implementado a partir da especificação pública Radiance [P] (cabeçalho
 * #?RADIANCE, FORMAT=, linha de resolução, RGBE/XYZE e RLE) e da ficha
 * filtrada 05 [E]. Nenhum trecho vem de material de engenharia reversa.
 */
#include "io/px_hdr.h"
#include "io/px_file.h"
#include "io/px_legacy.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HDR_MIN_RLE 8      /* menor varredura que pode usar o RLE novo */
#define HDR_MAX_RLE 0x7FFFu /* maior varredura do RLE novo; acima, dados crus */
#define HDR_LINE_MAX 8192u /* limite defensivo de uma linha de cabeçalho */

bool px_hdr_is_path(const char *path) {
    return path && (px_path_has_ext(path, ".hdr") || px_path_has_ext(path, ".pic"));
}

/* ---- leitura ---- */

typedef struct HdrReader {
    const uint8_t *data;
    size_t size, pos;
} HdrReader;

/* Próxima linha terminada em '\n'; devolve o trecho sem '\r' e '\n'. */
static bool hdr_line(HdrReader *r, const uint8_t **line, size_t *len) {
    if (r->pos >= r->size) return false;
    const uint8_t *nl = memchr(r->data + r->pos, '\n', r->size - r->pos);
    if (!nl) return false;
    size_t end = (size_t)(nl - r->data);
    if (end - r->pos > HDR_LINE_MAX) return false;
    size_t start = r->pos;
    r->pos = end + 1u;
    if (end > start && r->data[end - 1u] == '\r') end--;
    *line = r->data + start;
    *len = end - start;
    return true;
}

static bool hdr_is_space(uint8_t c) { return c == ' ' || c == '\t'; }

/* Linha de resolução: "{+|-}{X|Y} n {+|-}{X|Y} n" (eixos em qualquer ordem). */
static bool hdr_resolution(const uint8_t *line, size_t len, int *width, int *height, bool *ymajor, bool *xdecr,
                           bool *ydecr) {
    char axis[2] = {0, 0};
    int sign[2] = {0, 0};
    uint64_t dim[2] = {0, 0};
    size_t at = 0;
    for (int t = 0; t < 2; ++t) {
        while (at < len && hdr_is_space(line[at])) at++;
        if (at + 2u > len) return false;
        if (line[at] != '+' && line[at] != '-') return false;
        sign[t] = line[at] == '-' ? -1 : 1;
        const char ax = (char)line[at + 1u];
        if (ax != 'X' && ax != 'Y') return false;
        axis[t] = ax;
        at += 2u;
        if (at >= len || !hdr_is_space(line[at])) return false;
        while (at < len && hdr_is_space(line[at])) at++;
        if (at >= len || line[at] < '0' || line[at] > '9') return false;
        uint64_t value = 0;
        while (at < len && line[at] >= '0' && line[at] <= '9') {
            value = value * 10u + (uint64_t)(line[at] - '0');
            if (value > 1000000000u) return false; /* fora de qualquer limite razoável */
            at++;
        }
        dim[t] = value;
        if (t == 0) {
            if (at >= len || !hdr_is_space(line[at])) return false;
        } else {
            while (at < len && hdr_is_space(line[at])) at++;
            if (at != len) return false;
        }
    }
    if (axis[0] == axis[1]) return false;
    const int x = axis[0] == 'X' ? 0 : 1, y = 1 - x;
    if (dim[x] == 0 || dim[y] == 0) return false;
    *width = (int)dim[x];
    *height = (int)dim[y];
    *ymajor = axis[0] == 'Y';
    *xdecr = sign[x] < 0;
    *ydecr = sign[y] < 0;
    return true;
}

/*
 * RLE antigo: o pixel (1,1,1,n) repete o pixel anterior; o próprio marcador
 * ocupa uma das repetições e marcadores seguidos encadeiam bytes altos (n << 8,
 * n << 16, ...), como na especificação Radiance [P].
 */
static bool hdr_decode_old_rle(HdrReader *r, int len, uint8_t *scan, int *pixels_out, char *err, size_t err_size) {
    int at = 0;
    unsigned rshift = 0;
    while (at < len) {
        if (r->pos + 4u > r->size) {
            px_set_error(err, err_size, "Arquivo HDR truncado nos dados da imagem.");
            return false;
        }
        const uint8_t *p = r->data + r->pos;
        r->pos += 4u;
        if (p[0] == 1u && p[1] == 1u && p[2] == 1u) {
            if (at == 0) {
                px_set_error(err, err_size, "RLE antigo do HDR sem pixel anterior para repetir.");
                return false;
            }
            if (rshift >= 32u) {
                px_set_error(err, err_size, "RLE antigo do HDR com contagem longa demais.");
                return false;
            }
            const uint64_t run = (uint64_t)p[3] << rshift;
            if (run == 0u || run > (uint64_t)(len - at)) {
                px_set_error(err, err_size, "RLE antigo do HDR com repetição inválida (%llu).",
                             (unsigned long long)run);
                return false;
            }
            for (uint64_t k = 0; k < run; ++k) memcpy(scan + 4u * (size_t)(at + (int)k), scan + 4u * (size_t)(at - 1), 4u);
            at += (int)run;
            rshift += 8u;
        } else {
            memcpy(scan + 4u * (size_t)at, p, 4u);
            at++;
            rshift = 0;
        }
    }
    *pixels_out = at;
    return true;
}

/* RLE novo: cabeçalho 2,2 e dois bytes de contagem; cada componente em separado. */
static bool hdr_decode_new_rle(HdrReader *r, int len, uint8_t *planes, char *err, size_t err_size) {
    for (int c = 0; c < 4; ++c) {
        uint8_t *dst = planes + (size_t)c * (size_t)len;
        int at = 0;
        while (at < len) {
            if (r->pos >= r->size) {
                px_set_error(err, err_size, "Arquivo HDR truncado no RLE da linha.");
                return false;
            }
            const uint8_t code = r->data[r->pos++];
            if (code == 0u) {
                px_set_error(err, err_size, "RLE HDR inválido: contador zero no componente %d.", c);
                return false;
            }
            if (code > 128u) { /* repetição de 1 a 127 */
                const unsigned run = (unsigned)(code - 128u);
                if ((int)run > len - at || r->pos >= r->size) {
                    px_set_error(err, err_size, "RLE HDR inválido: repetição maior que a linha.");
                    return false;
                }
                memset(dst + at, r->data[r->pos++], run);
                at += (int)run;
            } else { /* literais: 1 a 128 */
                const unsigned count = (unsigned)code;
                if ((int)count > len - at || (size_t)count > r->size - r->pos) {
                    px_set_error(err, err_size, "RLE HDR inválido: literais além da linha ou do arquivo.");
                    return false;
                }
                memcpy(dst + at, r->data + r->pos, count);
                r->pos += count;
                at += (int)count;
            }
        }
    }
    return true;
}

/* RGBE (ou XYZE) → RGB de 8 bits: (m + 0,5) · 2^(E − 136), limitado a 0..1. */
static void hdr_to_rgb8(const uint8_t rgbe[4], bool xyze, uint8_t rgb[3]) {
    if (rgbe[3] == 0u) {
        rgb[0] = rgb[1] = rgb[2] = 0u;
        return;
    }
    const float f = ldexpf(1.0f, (int)rgbe[3] - 136);
    const float x = ((float)rgbe[0] + 0.5f) * f;
    const float y = ((float)rgbe[1] + 0.5f) * f;
    const float z = ((float)rgbe[2] + 0.5f) * f;
    float r, g, b;
    if (xyze) { /* [P] XYZ → RGB linear sRGB (D65); [A] sem gama, limitado a 0..1 */
        r = 3.2404542f * x - 1.5371385f * y - 0.4985314f * z;
        g = -0.9692660f * x + 1.8760108f * y + 0.0415560f * z;
        b = 0.0556434f * x - 0.2040259f * y + 1.0572252f * z;
    } else {
        r = x;
        g = y;
        b = z;
    }
    rgb[0] = px_byte(r);
    rgb[1] = px_byte(g);
    rgb[2] = px_byte(b);
}

PxDocument *px_hdr_load(const char *path, char *err, size_t err_size) {
#define HDR_FAIL(...)                          \
    do {                                       \
        px_set_error(err, err_size, __VA_ARGS__); \
        goto done;                             \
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
    uint8_t *scan = NULL;
    HdrReader r = {file, size, 0};

    if (size < 4u) HDR_FAIL("Arquivo HDR truncado: cabeçalho vazio.");
    const uint8_t *line = NULL;
    size_t line_len = 0;
    if (!hdr_line(&r, &line, &line_len)) HDR_FAIL("Arquivo HDR truncado: cabeçalho incompleto.");
    const bool radiant = line_len == 10u && memcmp(line, "#?RADIANCE", 10u) == 0;
    const bool rgbe_magic = line_len == 6u && memcmp(line, "#?RGBE", 6u) == 0;
    if (!radiant && !rgbe_magic) HDR_FAIL("Arquivo HDR inválido: esperada a mágica #?RADIANCE.");

    bool have_format = false, xyze = false;
    for (;;) {
        if (!hdr_line(&r, &line, &line_len)) HDR_FAIL("Cabeçalho HDR truncado: falta a linha vazia.");
        if (line_len == 0u) break;
        if (line_len >= 7u && memcmp(line, "FORMAT=", 7u) == 0) {
            size_t at = 7u;
            while (at < line_len && hdr_is_space(line[at])) at++;
            size_t end = line_len;
            while (end > at && hdr_is_space(line[end - 1u])) end--;
            const size_t n = end - at;
            if (n == 15u && memcmp(line + at, "32-bit_rle_rgbe", 15u) == 0) {
                xyze = false;
            } else if (n == 15u && memcmp(line + at, "32-bit_rle_xyze", 15u) == 0) {
                xyze = true;
            } else {
                HDR_FAIL("Formato HDR não suportado: esperado FORMAT=32-bit_rle_rgbe ou FORMAT=32-bit_rle_xyze.");
            }
            have_format = true;
        }
        /* Demais linhas (# comentário, EXPOSURE=, PIXASPECT=, ...) são ignoradas. */
    }
    if (!have_format) HDR_FAIL("Cabeçalho HDR sem a linha FORMAT=.");

    if (!hdr_line(&r, &line, &line_len)) HDR_FAIL("Arquivo HDR truncado: falta a linha de resolução.");
    int width = 0, height = 0;
    bool ymajor = true, xdecr = false, ydecr = false;
    if (!hdr_resolution(line, line_len, &width, &height, &ymajor, &xdecr, &ydecr))
        HDR_FAIL("Linha de resolução HDR inválida (esperado, p. ex., \"-Y altura +X largura\").");
    if (width < 1 || height < 1) HDR_FAIL("Dimensões HDR inválidas (largura ou altura zero).");
    if (width > PX_MAX_DIM || height > PX_MAX_DIM)
        HDR_FAIL("Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
    const int scanlen = ymajor ? width : height;
    const int numscans = ymajor ? height : width;
    if (!px_budget_allows(size + (size_t)width * (size_t)height * 4u + (size_t)scanlen * 4u + 64u))
        HDR_FAIL("Imagem grande demais para a memória disponível.");

    raster = px_raster_new(width, height);
    scan = px_malloc((size_t)scanlen * 4u);
    for (int s = 0; s < numscans; ++s) {
        bool new_rle = false;
        if (scanlen >= HDR_MIN_RLE && scanlen <= (int)HDR_MAX_RLE) {
            if (r.pos + 4u > r.size) HDR_FAIL("Arquivo HDR truncado no início da linha %d.", s);
            const uint8_t *p = r.data + r.pos;
            if (p[0] == 2u && p[1] == 2u && (p[2] & 0x80u) == 0u) {
                const int count = ((int)p[2] << 8) | (int)p[3];
                if (count != scanlen)
                    HDR_FAIL("Cabeçalho RLE HDR inválido na linha %d: contagem %d, largura %d.", s, count, scanlen);
                r.pos += 4u;
                if (!hdr_decode_new_rle(&r, scanlen, scan, err, err_size)) goto done;
                new_rle = true;
            }
        }
        if (!new_rle) {
            int got = 0;
            if (!hdr_decode_old_rle(&r, scanlen, scan, &got, err, err_size)) goto done;
            if (got != scanlen) HDR_FAIL("Arquivo HDR truncado na linha %d.", s);
        }
        for (int p = 0; p < scanlen; ++p) {
            uint8_t rgbe[4];
            if (new_rle) {
                rgbe[0] = scan[p];
                rgbe[1] = scan[(size_t)scanlen + (size_t)p];
                rgbe[2] = scan[2u * (size_t)scanlen + (size_t)p];
                rgbe[3] = scan[3u * (size_t)scanlen + (size_t)p];
            } else {
                memcpy(rgbe, scan + 4u * (size_t)p, 4u);
            }
            uint8_t rgb[3];
            hdr_to_rgb8(rgbe, xyze, rgb);
            int x, y;
            if (ymajor) {
                x = xdecr ? width - 1 - p : p;
                y = ydecr ? s : height - 1 - s;
            } else {
                x = xdecr ? width - 1 - s : s;
                y = ydecr ? p : height - 1 - p;
            }
            uint8_t *dst = raster->data + ((size_t)y * (size_t)width + (size_t)x) * 4u;
            dst[0] = rgb[0];
            dst[1] = rgb[1];
            dst[2] = rgb[2];
            dst[3] = 255u;
        }
    }

    doc = px_doc_from_raster(raster, "Fundo");
    raster = NULL;

done:
    free(scan);
    px_raster_release(raster);
    free(file);
    return doc;
#undef HDR_FAIL
}

/* ---- gravação ---- */

/* RGB 0..255 → RGBE: normaliza pelo canal máximo com 255,9999 e arredonda [E]/[A]. */
static void hdr_from_rgb8(const uint8_t rgb[3], uint8_t rgbe[4]) {
    const float r = px_unit(rgb[0]), g = px_unit(rgb[1]), b = px_unit(rgb[2]);
    float d = r > g ? r : g;
    if (b > d) d = b;
    if (d <= 1e-32f) {
        rgbe[0] = rgbe[1] = rgbe[2] = rgbe[3] = 0u;
        return;
    }
    int e = 0;
    const float m = frexpf(d, &e);
    const float scale = m * 255.9999f / d;
    unsigned mr = (unsigned)floorf(r * scale + 0.5f);
    unsigned mg = (unsigned)floorf(g * scale + 0.5f);
    unsigned mb = (unsigned)floorf(b * scale + 0.5f);
    if (mr > 255u) mr = 255u;
    if (mg > 255u) mg = 255u;
    if (mb > 255u) mb = 255u;
    rgbe[0] = (uint8_t)mr;
    rgbe[1] = (uint8_t)mg;
    rgbe[2] = (uint8_t)mb;
    const int exp = e + 128;
    rgbe[3] = (uint8_t)(exp < 0 ? 0 : (exp > 255 ? 255 : exp));
}

/* RLE novo de uma componente da linha (literais até 128, repetições de 4 a 127). */
static void hdr_encode_component(PxBytes *out, const uint8_t *row, int width, int channel) {
    int i = 0;
    while (i < width) {
        int run = 1;
        while (i + run < width && run < 127 && row[(size_t)(i + run) * 4u + (size_t)channel] ==
                                                    row[(size_t)i * 4u + (size_t)channel])
            run++;
        if (run >= 4) {
            px_bytes_u8(out, (uint8_t)(128 + run));
            px_bytes_u8(out, row[(size_t)i * 4u + (size_t)channel]);
            i += run;
            continue;
        }
        const int start = i;
        int literals = 0;
        while (i < width && literals < 128) {
            int ahead = 1;
            while (i + ahead < width && ahead < 127 &&
                   row[(size_t)(i + ahead) * 4u + (size_t)channel] == row[(size_t)i * 4u + (size_t)channel])
                ahead++;
            if (ahead >= 4) break;
            i++;
            literals++;
        }
        px_bytes_u8(out, (uint8_t)literals);
        for (int k = 0; k < literals; ++k) px_bytes_u8(out, row[(size_t)(start + k) * 4u + (size_t)channel]);
    }
}

bool px_hdr_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size) {
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!out || !out_size) return false;
    if (!flat || flat->width <= 0 || flat->height <= 0 || flat->width > PX_MAX_DIM || flat->height > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem inválida para gravar HDR.");
        return false;
    }
    const int width = flat->width, height = flat->height;
    /* pior caso do RLE novo: 4 bytes de cabeçalho + um contador a cada 128 bytes por componente */
    const size_t row_worst = 4u + 4u * ((size_t)width + ((size_t)width + 127u) / 128u);
    if (!px_budget_allows((size_t)width * (size_t)height * 4u + row_worst * (size_t)height + 512u)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        return false;
    }

    static const char HEAD[] = "#?RADIANCE\n# OpenPix Studio\nFORMAT=32-bit_rle_rgbe\n\n";
    PxBytes buffer = {0};
    px_bytes_put(&buffer, HEAD, sizeof HEAD - 1u);
    char resolution[64];
    const int rlen = snprintf(resolution, sizeof resolution, "-Y %d +X %d\n", height, width);
    if (rlen < 0 || (size_t)rlen >= sizeof resolution) {
        free(buffer.data);
        px_set_error(err, err_size, "Imagem grande demais para o cabeçalho HDR.");
        return false;
    }
    px_bytes_put(&buffer, resolution, (size_t)rlen);

    uint8_t *row = px_malloc((size_t)width * 4u);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint8_t rgb[3];
            px_legacy_rgb_on_white(px_raster_at(flat, x, y), rgb);
            hdr_from_rgb8(rgb, row + (size_t)x * 4u);
        }
        if (width >= HDR_MIN_RLE && width <= (int)HDR_MAX_RLE) {
            px_bytes_u8(&buffer, 2u);
            px_bytes_u8(&buffer, 2u);
            px_bytes_u8(&buffer, (uint8_t)(width >> 8));
            px_bytes_u8(&buffer, (uint8_t)(width & 0xFF));
            for (int c = 0; c < 4; ++c) hdr_encode_component(&buffer, row, width, c);
        } else {
            px_bytes_put(&buffer, row, (size_t)width * 4u);
        }
    }
    free(row);
    *out = buffer.data;
    *out_size = buffer.size;
    return true;
}
