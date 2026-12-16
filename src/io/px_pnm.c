/*
 * px_pnm.c — família Netpbm: P1–P6 (PBM/PGM/PPM), P7 PAM e PFM (PF/Pf).
 *
 * Leitura: P1–P7 e PF/Pf identificados pela mágica; textos com comentários "#";
 * binário com amostras de 1, 8 ou 16 bits (big-endian) reescaladas pelo MAXVAL;
 * PFM com floats de 32 bits, sinal da escala escolhendo a ordem de bytes e
 * linhas de baixo para cima. Gravação: P4/P5/P6/P7 (até 3 canais) e PF
 * (float 32 bits, escala -1.0000). Implementado a partir das especificações
 * públicas Netpbm [P] e da ficha filtrada 05 [E]; nenhum trecho vem de material
 * de engenharia reversa.
 */
#include "io/px_pnm.h"
#include "io/px_file.h"
#include "io/px_image.h"
#include "io/px_legacy.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct PnmReader {
    const uint8_t *data;
    size_t size, pos;
} PnmReader;

static bool pnm_space(uint8_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

/* Pula espaços e comentários iniciados por "#" (até o fim da linha). */
static void pnm_skip(PnmReader *r) {
    while (r->pos < r->size) {
        if (pnm_space(r->data[r->pos])) {
            r->pos++;
        } else if (r->data[r->pos] == '#') {
            while (r->pos < r->size && r->data[r->pos] != '\n' && r->data[r->pos] != '\r') r->pos++;
        } else {
            break;
        }
    }
}

static bool pnm_token(PnmReader *r, const uint8_t **start, size_t *length) {
    pnm_skip(r);
    if (r->pos >= r->size) return false;
    const size_t begin = r->pos;
    while (r->pos < r->size && !pnm_space(r->data[r->pos]) && r->data[r->pos] != '#') r->pos++;
    if (r->pos == begin) return false;
    *start = r->data + begin;
    *length = r->pos - begin;
    return true;
}

static bool pnm_u64(const uint8_t *text, size_t length, uint64_t *out) {
    if (length == 0 || length > 20u) return false;
    uint64_t value = 0;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
        const uint64_t digit = (uint64_t)(text[i] - '0');
        if (value > (UINT64_MAX - digit) / 10u) return false;
        value = value * 10u + digit;
    }
    *out = value;
    return true;
}

static bool pnm_read_u64(PnmReader *r, uint64_t *out) {
    const uint8_t *text = NULL;
    size_t length = 0;
    return pnm_token(r, &text, &length) && pnm_u64(text, length, out);
}

/* Consome exatamente um separador branco depois do último token binário. */
static bool pnm_separator(PnmReader *r) {
    if (r->pos >= r->size || !pnm_space(r->data[r->pos])) return false;
    const uint8_t c = r->data[r->pos++];
    if (c == '\r' && r->pos < r->size && r->data[r->pos] == '\n') r->pos++;
    return true;
}

static bool pnm_have(const PnmReader *r, uint64_t bytes) {
    return r->pos <= r->size && bytes <= (uint64_t)(r->size - r->pos);
}

/* Reescala uma amostra 0..maxval para 0..255, arredondando ao mais próximo. */
static uint8_t pnm_scale(uint32_t sample, unsigned maxval) {
    return (uint8_t)(((uint64_t)sample * 255u + maxval / 2u) / maxval);
}

static bool pnm_magic(PnmReader *r, char *magic, char *err, size_t err_size) {
    if (r->size < 2u || r->data[0] != 'P') {
        px_set_error(err, err_size, "Arquivo não é PNM (mágica ausente).");
        return false;
    }
    const uint8_t second = r->data[1];
    if (second >= '1' && second <= '7') {
        *magic = (char)second;
    } else if (second == 'F' || second == 'f') {
        *magic = (char)second;
    } else if (second >= '0' && second <= '9') {
        px_set_error(err, err_size, "Mágica PNM P%c não suportada (aceitas P1 a P7, PF e Pf).", second);
        return false;
    } else {
        px_set_error(err, err_size, "Mágica PNM inválida.");
        return false;
    }
    r->pos = 2u;
    if (r->pos < r->size && !pnm_space(r->data[r->pos]) && r->data[r->pos] != '#') {
        px_set_error(err, err_size, "Mágica PNM inválida (esperado espaço depois de P%c).", *magic);
        return false;
    }
    return true;
}

/* Cabeçalho P7: linhas "CHAVE valor" até ENDHDR; comentários "#" são aceitos. */
static bool pnm_pam_header(PnmReader *r, int *width, int *height, int *depth, unsigned *maxval, char *err,
                           size_t err_size) {
    /* resto da linha da mágica: só espaços ou comentário */
    while (r->pos < r->size && r->data[r->pos] != '\n' && r->data[r->pos] != '\r') {
        if (r->data[r->pos] == '#') {
            while (r->pos < r->size && r->data[r->pos] != '\n' && r->data[r->pos] != '\r') r->pos++;
            break;
        }
        if (!pnm_space(r->data[r->pos])) {
            px_set_error(err, err_size, "PAM: texto inesperado depois de P7.");
            return false;
        }
        r->pos++;
    }
    if (r->pos < r->size && r->data[r->pos] == '\r') r->pos++;
    if (r->pos < r->size && r->data[r->pos] == '\n') r->pos++;

    bool have_width = false, have_height = false, have_depth = false, have_maxval = false, have_end = false;
    uint64_t w = 0, h = 0, d = 0, m = 0;
    char tuple[128] = "";
    while (r->pos < r->size && !have_end) {
        size_t start = r->pos;
        while (r->pos < r->size && r->data[r->pos] != '\n' && r->data[r->pos] != '\r') r->pos++;
        size_t end = r->pos;
        if (r->pos < r->size && r->data[r->pos] == '\r') r->pos++;
        if (r->pos < r->size && r->data[r->pos] == '\n') r->pos++;
        for (size_t i = start; i < end; ++i)
            if (r->data[i] == '#') {
                end = i;
                break;
            }
        while (start < end && pnm_space(r->data[start])) start++;
        while (end > start && pnm_space(r->data[end - 1])) end--;
        if (start == end) continue;
        size_t key_end = start;
        while (key_end < end && !pnm_space(r->data[key_end])) key_end++;
        size_t val = key_end;
        while (val < end && pnm_space(r->data[val])) val++;
        const uint8_t *key = r->data + start;
        const size_t key_len = key_end - start;
        if (key_len == 5u && memcmp(key, "WIDTH", 5u) == 0) {
            if (have_width || !pnm_u64(r->data + val, end - val, &w)) {
                px_set_error(err, err_size, "PAM: WIDTH ausente, repetido ou inválido.");
                return false;
            }
            have_width = true;
        } else if (key_len == 6u && memcmp(key, "HEIGHT", 6u) == 0) {
            if (have_height || !pnm_u64(r->data + val, end - val, &h)) {
                px_set_error(err, err_size, "PAM: HEIGHT ausente, repetido ou inválido.");
                return false;
            }
            have_height = true;
        } else if (key_len == 5u && memcmp(key, "DEPTH", 5u) == 0) {
            if (have_depth || !pnm_u64(r->data + val, end - val, &d)) {
                px_set_error(err, err_size, "PAM: DEPTH ausente, repetido ou inválido.");
                return false;
            }
            have_depth = true;
        } else if (key_len == 6u && memcmp(key, "MAXVAL", 6u) == 0) {
            if (have_maxval || !pnm_u64(r->data + val, end - val, &m)) {
                px_set_error(err, err_size, "PAM: MAXVAL ausente, repetido ou inválido.");
                return false;
            }
            have_maxval = true;
        } else if (key_len == 8u && memcmp(key, "TUPLTYPE", 8u) == 0) {
            if (val >= end) {
                px_set_error(err, err_size, "PAM: TUPLTYPE vazio.");
                return false;
            }
            const size_t extra = end - val;
            size_t used = strlen(tuple);
            if (used + (used ? 1u : 0u) + extra >= sizeof tuple) {
                px_set_error(err, err_size, "PAM: TUPLTYPE longo demais.");
                return false;
            }
            if (used) tuple[used++] = ' ';
            memcpy(tuple + used, r->data + val, extra);
            tuple[used + extra] = '\0';
        } else if (key_len == 6u && memcmp(key, "ENDHDR", 6u) == 0) {
            if (val < end) {
                px_set_error(err, err_size, "PAM: texto depois de ENDHDR.");
                return false;
            }
            have_end = true;
        } else {
            char shown[32];
            const size_t copy = key_len < sizeof shown - 1u ? key_len : sizeof shown - 1u;
            memcpy(shown, key, copy);
            shown[copy] = '\0';
            px_set_error(err, err_size, "PAM: token desconhecido \"%s\".", shown);
            return false;
        }
    }
    if (!have_end) {
        px_set_error(err, err_size, "PAM: cabeçalho sem ENDHDR.");
        return false;
    }
    if (!have_width || !have_height || !have_depth || !have_maxval) {
        px_set_error(err, err_size, "PAM: cabeçalho incompleto (faltam WIDTH, HEIGHT, DEPTH ou MAXVAL).");
        return false;
    }
    if (w == 0 || h == 0 || w > PX_MAX_DIM || h > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        return false;
    }
    if (d < 1u || d > 4u) {
        px_set_error(err, err_size, "PAM: profundidade %llu não suportada (aceitas 1 a 4).", (unsigned long long)d);
        return false;
    }
    if (m < 1u || m > 65535u) {
        px_set_error(err, err_size, "PAM: MAXVAL %llu fora da faixa aceita (1 a 65535).", (unsigned long long)m);
        return false;
    }
    if (tuple[0]) {
        unsigned tuple_depth = 0;
        if (strcmp(tuple, "BLACKANDWHITE") == 0 || strcmp(tuple, "GRAYSCALE") == 0) {
            tuple_depth = 1;
        } else if (strcmp(tuple, "BLACKANDWHITE_ALPHA") == 0 || strcmp(tuple, "GRAYSCALE_ALPHA") == 0) {
            tuple_depth = 2;
        } else if (strcmp(tuple, "RGB") == 0) {
            tuple_depth = 3;
        } else if (strcmp(tuple, "RGB_ALPHA") == 0) {
            tuple_depth = 4;
        } else {
            px_set_error(err, err_size, "PAM: TUPLTYPE \"%s\" não suportado.", tuple);
            return false;
        }
        if (tuple_depth != d) {
            px_set_error(err, err_size, "PAM: TUPLTYPE \"%s\" não corresponde a DEPTH %llu.", tuple,
                         (unsigned long long)d);
            return false;
        }
    }
    *width = (int)w;
    *height = (int)h;
    *depth = (int)d;
    *maxval = (unsigned)m;
    return true;
}

/* Cabeçalho PFM: largura, altura e escala; o sinal da escala escolhe a ordem. */
static bool pnm_pfm_header(PnmReader *r, int *width, int *height, bool *little, char *err, size_t err_size) {
    uint64_t w = 0, h = 0;
    if (!pnm_read_u64(r, &w) || !pnm_read_u64(r, &h)) {
        px_set_error(err, err_size, "Cabeçalho PFM truncado (largura/altura).");
        return false;
    }
    if (w == 0 || h == 0 || w > PX_MAX_DIM || h > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        return false;
    }
    const uint8_t *token = NULL;
    size_t length = 0;
    if (!pnm_token(r, &token, &length) || length == 0 || length >= 64u) {
        px_set_error(err, err_size, "PFM: escala ausente ou inválida.");
        return false;
    }
    char text[64];
    memcpy(text, token, length);
    text[length] = '\0';
    errno = 0;
    char *end = NULL;
    const double scale = strtod(text, &end);
    if (errno != 0 || !end || *end != '\0' || !isfinite(scale) || scale == 0.0) {
        px_set_error(err, err_size, "PFM: escala \"%s\" inválida.", text);
        return false;
    }
    if (!pnm_separator(r)) {
        px_set_error(err, err_size, "Cabeçalho PFM truncado depois da escala.");
        return false;
    }
    *width = (int)w;
    *height = (int)h;
    *little = scale < 0.0;
    return true;
}

PxDocument *px_pnm_load(const char *path, PxColorReport *color, char *err, size_t err_size) {
#define PNM_FAIL(...)                                                                  \
    do {                                                                               \
        px_set_error(err, err_size, __VA_ARGS__);                                      \
        goto done;                                                                     \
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
    PnmReader r = {file, size, 0};
    char magic = 0;
    if (!pnm_magic(&r, &magic, err, err_size)) goto done;

    if (magic == '7') {
        int w = 0, h = 0, depth = 0;
        unsigned maxval = 0;
        if (!pnm_pam_header(&r, &w, &h, &depth, &maxval, err, err_size)) goto done;
        if (!px_budget_allows(size + (size_t)w * (size_t)h * 4u))
            PNM_FAIL("Imagem grande demais para a memória disponível.");
        raster = px_raster_new(w, h);
        const size_t sample_bytes = maxval > 255u ? 2u : 1u;
        const size_t row_bytes = (size_t)w * (size_t)depth * sample_bytes;
        if (!pnm_have(&r, (uint64_t)row_bytes * (uint64_t)h))
            PNM_FAIL("Arquivo PAM truncado: faltam dados da imagem.");
        const uint8_t *src = file + r.pos;
        for (int y = 0; y < h; ++y) {
            uint8_t *dst = raster->data + (size_t)y * (size_t)w * 4u;
            for (int x = 0; x < w; ++x) {
                uint8_t v[4] = {0, 0, 0, 0};
                for (int c = 0; c < depth; ++c) {
                    const uint32_t sample =
                        sample_bytes == 2u ? ((uint32_t)src[0] << 8) | (uint32_t)src[1] : (uint32_t)src[0];
                    src += sample_bytes;
                    if (sample > maxval)
                        PNM_FAIL("Amostra PAM acima do MAXVAL (%u > %u).", sample, maxval);
                    v[c] = pnm_scale(sample, maxval);
                }
                uint8_t *p = dst + (size_t)x * 4u;
                if (depth == 1) {
                    p[0] = p[1] = p[2] = v[0];
                    p[3] = 255u;
                } else if (depth == 2) {
                    p[0] = p[1] = p[2] = v[0];
                    p[3] = v[1];
                } else if (depth == 3) {
                    p[0] = v[0];
                    p[1] = v[1];
                    p[2] = v[2];
                    p[3] = 255u;
                } else {
                    p[0] = v[0];
                    p[1] = v[1];
                    p[2] = v[2];
                    p[3] = v[3];
                }
            }
        }
        reduced = maxval > 255u;
    } else if (magic == 'F' || magic == 'f') {
        int w = 0, h = 0;
        bool little = false;
        if (!pnm_pfm_header(&r, &w, &h, &little, err, err_size)) goto done;
        const size_t channels = magic == 'F' ? 3u : 1u;
        const size_t row_bytes = (size_t)w * channels * 4u;
        if (!pnm_have(&r, (uint64_t)row_bytes * (uint64_t)h))
            PNM_FAIL("Arquivo PFM truncado: faltam dados da imagem.");
        if (!px_budget_allows(size + (size_t)w * (size_t)h * 4u))
            PNM_FAIL("Imagem grande demais para a memória disponível.");
        raster = px_raster_new(w, h);
        for (int fy = 0; fy < h; ++fy) {
            const uint8_t *src = file + r.pos + (size_t)fy * row_bytes;
            /* [P] PFM guarda as linhas de baixo para cima. */
            uint8_t *dst = raster->data + (size_t)(h - 1 - fy) * (size_t)w * 4u;
            for (int x = 0; x < w; ++x) {
                uint8_t *p = dst + (size_t)x * 4u;
                if (channels == 3u) {
                    for (int c = 0; c < 3; ++c) {
                        const uint32_t bits = little ? px_rd_u32le(src) : px_rd_u32be(src);
                        src += 4u;
                        p[c] = px_byte(px_f32_from_bits(bits));
                    }
                    p[3] = 255u;
                } else {
                    const uint32_t bits = little ? px_rd_u32le(src) : px_rd_u32be(src);
                    src += 4u;
                    p[0] = p[1] = p[2] = px_byte(px_f32_from_bits(bits));
                    p[3] = 255u;
                }
            }
        }
    } else {
        const bool pbm = magic == '1' || magic == '4';
        const bool gray = magic == '2' || magic == '5';
        uint64_t w64 = 0, h64 = 0, maxval64 = 0;
        if (!pnm_read_u64(&r, &w64) || !pnm_read_u64(&r, &h64))
            PNM_FAIL("Cabeçalho PNM truncado (largura/altura).");
        if (w64 == 0 || h64 == 0 || w64 > PX_MAX_DIM || h64 > PX_MAX_DIM)
            PNM_FAIL("Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        const int w = (int)w64, h = (int)h64;
        if (!pbm) {
            if (!pnm_read_u64(&r, &maxval64)) PNM_FAIL("Cabeçalho PNM truncado (MAXVAL).");
            if (maxval64 < 1u || maxval64 > 65535u)
                PNM_FAIL("MAXVAL %llu fora da faixa aceita (1 a 65535).", (unsigned long long)maxval64);
        }
        const unsigned maxval = (unsigned)maxval64;
        if (!px_budget_allows(size + (size_t)w * (size_t)h * 4u))
            PNM_FAIL("Imagem grande demais para a memória disponível.");
        raster = px_raster_new(w, h);

        if (magic == '1') {
            const size_t count = (size_t)w * (size_t)h;
            for (size_t i = 0; i < count; ++i) {
                pnm_skip(&r);
                if (r.pos >= r.size) PNM_FAIL("Arquivo PBM (P1) truncado no raster.");
                const uint8_t c = r.data[r.pos++];
                if (c != '0' && c != '1') PNM_FAIL("Raster PBM (P1) inválido: esperado 0 ou 1.");
                const uint8_t value = c == '1' ? 0u : 255u; /* [P] 1 = preto, 0 = branco */
                uint8_t *p = raster->data + i * 4u;
                p[0] = p[1] = p[2] = value;
                p[3] = 255u;
            }
            pnm_skip(&r);
            if (r.pos < r.size) PNM_FAIL("Arquivo PBM (P1) com dados excedentes depois do raster.");
        } else if (magic == '2' || magic == '3') {
            const int channels = magic == '3' ? 3 : 1;
            for (size_t i = 0; i < (size_t)w * (size_t)h; ++i) {
                uint8_t *p = raster->data + i * 4u;
                if (channels == 1) {
                    uint64_t sample = 0;
                    if (!pnm_read_u64(&r, &sample)) PNM_FAIL("Arquivo PGM (P2) truncado no raster.");
                    if (sample > maxval) PNM_FAIL("Amostra PGM acima do MAXVAL (%llu > %u).",
                                                  (unsigned long long)sample, maxval);
                    const uint8_t v = pnm_scale((uint32_t)sample, maxval);
                    p[0] = p[1] = p[2] = v;
                    p[3] = 255u;
                } else {
                    for (int c = 0; c < 3; ++c) {
                        uint64_t sample = 0;
                        if (!pnm_read_u64(&r, &sample)) PNM_FAIL("Arquivo PPM (P3) truncado no raster.");
                        if (sample > maxval)
                            PNM_FAIL("Amostra PPM acima do MAXVAL (%llu > %u).", (unsigned long long)sample, maxval);
                        p[c] = pnm_scale((uint32_t)sample, maxval);
                    }
                    p[3] = 255u;
                }
            }
            pnm_skip(&r);
            if (r.pos < r.size) PNM_FAIL("Arquivo PNM com dados excedentes depois do raster.");
        } else {
            if (!pnm_separator(&r)) PNM_FAIL("Cabeçalho PNM inválido: falta espaço depois do último campo.");
            if (magic == '4') {
                const size_t row_bytes = ((size_t)w + 7u) / 8u;
                if (!pnm_have(&r, (uint64_t)row_bytes * (uint64_t)h))
                    PNM_FAIL("Arquivo PBM (P4) truncado: faltam dados da imagem.");
                for (int y = 0; y < h; ++y) {
                    const uint8_t *src = file + r.pos + (size_t)y * row_bytes;
                    uint8_t *dst = raster->data + (size_t)y * (size_t)w * 4u;
                    for (int x = 0; x < w; ++x) {
                        const uint8_t bit = (uint8_t)((src[x >> 3] >> (7 - (x & 7u))) & 1u);
                        const uint8_t value = bit ? 0u : 255u;
                        uint8_t *p = dst + (size_t)x * 4u;
                        p[0] = p[1] = p[2] = value;
                        p[3] = 255u;
                    }
                }
            } else {
                const size_t sample_bytes = maxval > 255u ? 2u : 1u;
                const int channels = gray ? 1 : 3;
                const size_t row_bytes = (size_t)w * (size_t)channels * sample_bytes;
                if (!pnm_have(&r, (uint64_t)row_bytes * (uint64_t)h))
                    PNM_FAIL("Arquivo PNM truncado: faltam dados da imagem.");
                for (int y = 0; y < h; ++y) {
                    const uint8_t *src = file + r.pos + (size_t)y * row_bytes;
                    uint8_t *dst = raster->data + (size_t)y * (size_t)w * 4u;
                    for (int x = 0; x < w; ++x) {
                        uint8_t *p = dst + (size_t)x * 4u;
                        for (int c = 0; c < channels; ++c) {
                            const uint32_t sample =
                                sample_bytes == 2u ? ((uint32_t)src[0] << 8) | (uint32_t)src[1] : (uint32_t)src[0];
                            src += sample_bytes;
                            if (sample > maxval)
                                PNM_FAIL("Amostra PNM acima do MAXVAL (%u > %u).", sample, maxval);
                            p[c] = pnm_scale(sample, maxval);
                        }
                        if (channels == 1) {
                            p[1] = p[0];
                            p[2] = p[0];
                        }
                        p[3] = 255u;
                    }
                }
                reduced = maxval > 255u;
            }
        }
    }

    doc = px_doc_from_raster(raster, "Fundo");
    raster = NULL;
    if (doc && color) color->depth_reduced = reduced;

done:
    px_raster_release(raster);
    free(file);
    return doc;
#undef PNM_FAIL
}

bool px_pnm_encode(const PxRaster *flat, PxPnmVariant variant, uint8_t **out, size_t *out_size, char *err,
                   size_t err_size) {
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!out || !out_size) return false;
    if (!flat || flat->width <= 0 || flat->height <= 0 || flat->width > PX_MAX_DIM || flat->height > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem inválida para gravar PNM.");
        return false;
    }
    if ((unsigned)variant >= 5u) {
        px_set_error(err, err_size, "Variante PNM inválida.");
        return false;
    }
    const int w = flat->width, h = flat->height;
    char header[160];
    int header_len = 0;
    size_t row_bytes = 0;
    switch (variant) {
    case PX_PNM_PBM:
        header_len = snprintf(header, sizeof header, "P4\n%d %d\n", w, h);
        row_bytes = ((size_t)w + 7u) / 8u;
        break;
    case PX_PNM_PGM:
        header_len = snprintf(header, sizeof header, "P5\n%d %d\n255\n", w, h);
        row_bytes = (size_t)w;
        break;
    case PX_PNM_PPM:
        header_len = snprintf(header, sizeof header, "P6\n%d %d\n255\n", w, h);
        row_bytes = (size_t)w * 3u;
        break;
    case PX_PNM_PAM:
        header_len = snprintf(header, sizeof header,
                              "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 3\nMAXVAL 255\nTUPLTYPE RGB\nENDHDR\n", w, h);
        row_bytes = (size_t)w * 3u;
        break;
    default:
        header_len = snprintf(header, sizeof header, "PF\n%d %d\n-1.0000\n", w, h);
        row_bytes = (size_t)w * 12u;
        break;
    }
    if (header_len <= 0 || (size_t)header_len >= sizeof header) {
        px_set_error(err, err_size, "Cabeçalho PNM inválido.");
        return false;
    }
    const uint64_t body = (uint64_t)row_bytes * (uint64_t)h;
    if (body > (uint64_t)SIZE_MAX - (uint64_t)header_len) {
        px_set_error(err, err_size, "Imagem grande demais para gravar PNM.");
        return false;
    }
    const size_t total = (size_t)header_len + (size_t)body;
    if (!px_budget_allows((size_t)w * (size_t)h * 4u + total + 1024u)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        return false;
    }
    uint8_t *data = px_malloc(total);
    memcpy(data, header, (size_t)header_len);
    uint8_t *dst = data + header_len;
    switch (variant) {
    case PX_PNM_PBM:
        for (int y = 0; y < h; ++y) {
            uint8_t *row = dst + (size_t)y * row_bytes;
            memset(row, 0, row_bytes); /* [P] PBM: 1 = preto, 0 = branco; sobra fica branca */
            for (int x = 0; x < w; ++x)
                if (px_legacy_luma_rgba(px_raster_at(flat, x, y)) < 128u)
                    row[x >> 3] |= (uint8_t)(0x80u >> (x & 7));
        }
        break;
    case PX_PNM_PGM:
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) *dst++ = px_legacy_luma_rgba(px_raster_at(flat, x, y));
        break;
    case PX_PNM_PPM:
    case PX_PNM_PAM:
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint8_t rgb[3];
                px_legacy_rgb_on_white(px_raster_at(flat, x, y), rgb);
                *dst++ = rgb[0];
                *dst++ = rgb[1];
                *dst++ = rgb[2];
            }
        break;
    default: /* PFM: PF (RGB), float de 32 bits little-endian, linhas de baixo para cima */
        for (int fy = 0; fy < h; ++fy) {
            const int y = h - 1 - fy;
            for (int x = 0; x < w; ++x) {
                uint8_t rgb[3];
                px_legacy_rgb_on_white(px_raster_at(flat, x, y), rgb);
                for (int c = 0; c < 3; ++c) {
                    const float value = (float)rgb[c] / 255.0f;
                    px_wr_u32le(dst, px_f32_bits(value));
                    dst += 4;
                }
            }
        }
        break;
    }
    *out = data;
    *out_size = total;
    return true;
}

int px_pnm_variant_for_path(const char *path) {
    if (!path) return -1;
    if (px_path_has_ext(path, ".pbm")) return PX_PNM_PBM;
    if (px_path_has_ext(path, ".pgm")) return PX_PNM_PGM;
    if (px_path_has_ext(path, ".ppm") || px_path_has_ext(path, ".pnm")) return PX_PNM_PPM;
    if (px_path_has_ext(path, ".pam")) return PX_PNM_PAM;
    if (px_path_has_ext(path, ".pfm")) return PX_PNM_PFM;
    return -1;
}

bool px_pnm_is_path(const char *path) { return px_pnm_variant_for_path(path) >= 0; }
