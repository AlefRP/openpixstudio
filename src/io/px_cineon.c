/*
 * px_cineon.c — Cineon (.cin) e DPX (.dpx): leitura de 10 e 16 bits nas duas
 * ordens de bytes, 1/3/4 canais e orientação 0 a 7; gravação em 16 bits RGB.
 *
 * Implementado a partir das especificações públicas Kodak Cineon e SMPTE
 * ST 268 (DPX) [P] e da ficha filtrada 05 [E]. Nenhum trecho vem de material
 * de engenharia reversa.
 */
#include "io/px_cineon.h"
#include "io/px_file.h"
#include "io/px_legacy.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CINEON_MAGIC_BE 0x802A5FD7u
#define CIN_HEADER_SIZE 0x800u /* cabeçalho total gravado (0x400 genérico + 0x400 indústria) */

bool px_cineon_is_path(const char *path) {
    return path && (px_path_has_ext(path, ".cin") || px_path_has_ext(path, ".dpx"));
}

int px_cineon_variant_for_path(const char *path) {
    if (!path) return -1;
    if (px_path_has_ext(path, ".cin")) return PX_CINEON_CIN;
    if (px_path_has_ext(path, ".dpx")) return PX_CINEON_DPX;
    return -1;
}

typedef struct CinFile {
    const uint8_t *data;
    size_t size;
    bool big, cineon;
} CinFile;

static uint16_t cin_u16(const CinFile *f, size_t at) { return f->big ? px_rd_u16be(f->data + at) : px_rd_u16le(f->data + at); }
static uint32_t cin_u32(const CinFile *f, size_t at) { return f->big ? px_rd_u32be(f->data + at) : px_rd_u32le(f->data + at); }

typedef struct CinImage {
    int width, height; /* dimensões armazenadas no arquivo */
    unsigned bits;     /* 10 ou 16 */
    int channels;      /* 1, 3 ou 4 */
    bool method_b;     /* 10 bits: padding no topo (método B); false = método A (padding embaixo) */
    size_t data_offset;
    uint32_t eol_padding;
    unsigned orientation; /* 0 a 7 */
} CinImage;

/* Cineon: cabeçalho genérico de 0x400 bytes (campos em 192..712); dados em image_offset. */
static bool cin_parse_cineon(const CinFile *f, CinImage *img, char *err, size_t err_size) {
    if (f->size < 0x400u) {
        px_set_error(err, err_size, "Arquivo Cineon truncado: cabeçalho de 0x400 bytes incompleto.");
        return false;
    }
    const uint32_t off = cin_u32(f, 4);
    if (off < 0x400u || (size_t)off > f->size) {
        px_set_error(err, err_size, "Offset dos dados Cineon inválido (%u).", (unsigned)off);
        return false;
    }
    unsigned orientation = f->data[192];
    if (orientation == 0xFFu) orientation = 0u;
    if (orientation > 7u) {
        px_set_error(err, err_size, "Orientação Cineon %u não suportada (aceitas 0 a 7).", orientation);
        return false;
    }
    const unsigned channels = f->data[193];
    if (channels != 1u && channels != 3u && channels != 4u) {
        px_set_error(err, err_size, "Número de canais Cineon %u não suportado (aceitos 1, 3 e 4).", channels);
        return false;
    }
    const unsigned bits = f->data[198];
    if (bits != 10u && bits != 16u) {
        px_set_error(err, err_size, "Profundidade Cineon %u não suportada (aceitas 10 e 16).", bits);
        return false;
    }
    const uint32_t w = cin_u32(f, 200), h = cin_u32(f, 204);
    if (w == 0u || h == 0u) {
        px_set_error(err, err_size, "Dimensões Cineon inválidas (largura ou altura zero).");
        return false;
    }
    if (w > PX_MAX_DIM || h > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        return false;
    }
    const unsigned interleave = f->data[680], packing = f->data[681], sign = f->data[682];
    (void)f->data[683]; /* sense: não altera os valores de amostra */
    if (interleave != 0u && interleave != 0xFFu) {
        px_set_error(err, err_size, "Entrelaçamento Cineon %u não suportado (só pixel a pixel).", interleave);
        return false;
    }
    if (sign == 1u) {
        px_set_error(err, err_size, "Dados Cineon com sinal não suportados.");
        return false;
    }
    if (sign != 0u && sign != 0xFFu) {
        px_set_error(err, err_size, "Sinal de dados Cineon %u não suportado.", sign);
        return false;
    }
    bool method_b = false;
    if (bits == 10u) {
        if (packing == 5u || packing == 0u) {
            method_b = false; /* método A: 3 amostras por palavra, padding embaixo [P]/[A] */
        } else if (packing == 6u) {
            method_b = true;
        } else {
            px_set_error(err, err_size,
                         "Empacotamento Cineon %u não suportado para 10 bits (aceitos 5 e 6; 0 tratado como 5).",
                         packing);
            return false;
        }
    }
    img->width = (int)w;
    img->height = (int)h;
    img->bits = bits;
    img->channels = (int)channels;
    img->method_b = method_b;
    img->data_offset = off;
    img->eol_padding = 0u; /* line_pad do Cineon é ignorado [A] */
    img->orientation = orientation;
    return true;
}

/* DPX (SMPTE ST 268): cabeçalho genérico+indústria de 0x800 bytes; elemento 0 em 780. */
static bool cin_parse_dpx(const CinFile *f, CinImage *img, char *err, size_t err_size) {
    if (f->size < 0x800u) {
        px_set_error(err, err_size, "Arquivo DPX truncado: cabeçalho de 0x800 bytes incompleto.");
        return false;
    }
    const uint32_t file_off = cin_u32(f, 4);
    unsigned orientation = cin_u16(f, 768);
    if (orientation == 0xFFFFu) orientation = 0u;
    if (orientation > 7u) {
        px_set_error(err, err_size, "Orientação DPX %u não suportada (aceitas 0 a 7).", orientation);
        return false;
    }
    const unsigned elements = cin_u16(f, 770);
    if (elements < 1u || elements > 8u) {
        px_set_error(err, err_size, "Número de elementos DPX inválido (%u; aceitos 1 a 8).", elements);
        return false;
    }
    const uint32_t w = cin_u32(f, 772), h = cin_u32(f, 776);
    if (w == 0u || h == 0u) {
        px_set_error(err, err_size, "Dimensões DPX inválidas (largura ou altura zero).");
        return false;
    }
    if (w > PX_MAX_DIM || h > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        return false;
    }
    const size_t e = 780u;
    const uint32_t sign = cin_u32(f, e + 0u);
    const uint32_t descriptor = f->data[e + 20u];
    const unsigned bits = f->data[e + 23u];
    const unsigned packing = cin_u16(f, e + 24u);
    const unsigned encoding = cin_u16(f, e + 26u);
    const uint32_t item_off = cin_u32(f, e + 28u);
    const uint32_t eol = cin_u32(f, e + 32u);
    if (sign == 1u) {
        px_set_error(err, err_size, "Dados DPX com sinal não suportados.");
        return false;
    }
    if (sign != 0u && sign != 0xFFFFFFFFu) {
        px_set_error(err, err_size, "Data sign DPX %u não suportado.", (unsigned)sign);
        return false;
    }
    int channels;
    switch (descriptor) {
    case 6: channels = 1; break;  /* cinza */
    case 50: channels = 3; break; /* RGB */
    case 51: channels = 4; break; /* RGBA */
    default:
        px_set_error(err, err_size, "Descritor DPX %u não suportado (aceitos 6 cinza, 50 RGB e 51 RGBA).",
                     (unsigned)descriptor);
        return false;
    }
    if (bits != 10u && bits != 16u) {
        px_set_error(err, err_size, "Profundidade DPX %u não suportada (aceitas 10 e 16).", bits);
        return false;
    }
    if (encoding != 0u) {
        px_set_error(err, err_size, "Codificação DPX %u não suportada (só sem compressão).", encoding);
        return false;
    }
    bool method_b = false;
    if (bits == 10u) {
        if (packing == 0u || packing == 1u) {
            method_b = false; /* método A; packing 0 tratado como A, como em leitores conhecidos [A] */
        } else if (packing == 2u) {
            method_b = true;
        } else {
            px_set_error(err, err_size,
                         "Empacotamento DPX %u não suportado para 10 bits (aceitos 0, 1 e 2).", packing);
            return false;
        }
    } else if (packing != 0u) {
        px_set_error(err, err_size, "Empacotamento DPX %u não suportado para 16 bits (esperado 0).", packing);
        return false;
    }
    const size_t off = (item_off != 0u && item_off != 0xFFFFFFFFu) ? (size_t)item_off : (size_t)file_off;
    if (off < 0x800u || off > f->size) {
        px_set_error(err, err_size, "Offset dos dados DPX inválido (%llu).", (unsigned long long)off);
        return false;
    }
    img->width = (int)w;
    img->height = (int)h;
    img->bits = bits;
    img->channels = channels;
    img->method_b = method_b;
    img->data_offset = off;
    img->eol_padding = eol == 0xFFFFFFFFu ? 0u : eol;
    img->orientation = orientation;
    return true;
}

/* Código de 10 ou 16 bits → 8 bits, faixa cheia arredondada [A]. */
static unsigned cin_code8(unsigned v, unsigned bits) {
    return bits == 10u ? (v * 255u + 511u) / 1023u : (v * 255u + 32767u) / 65535u;
}

/* Orientação DPX/Cineon 0..7: (linha, coluna) armazenados → (x, y) na imagem endireitada. */
static void cin_orient(unsigned o, int w, int h, int r, int c, int *x, int *y) {
    switch (o) {
    case 0: *x = c; *y = r; break;
    case 1: *x = w - 1 - c; *y = r; break;
    case 2: *x = c; *y = h - 1 - r; break;
    case 3: *x = w - 1 - c; *y = h - 1 - r; break;
    case 4: *x = r; *y = c; break;
    case 5: *x = h - 1 - r; *y = c; break;
    case 6: *x = r; *y = w - 1 - c; break;
    default: *x = h - 1 - r; *y = w - 1 - c; break; /* 7 */
    }
}

/* Decodifica as amostras (linha a linha, sem a imagem inteira em buffer) para RGBA8. */
static bool cin_decode(const CinFile *f, const CinImage *img, PxRaster *raster, char *err, size_t err_size) {
    const char *name = f->cineon ? "Cineon" : "DPX";
    const size_t W = (size_t)img->width, H = (size_t)img->height, C = (size_t)img->channels;
    const size_t samples = W * C;
    const size_t available = f->size - img->data_offset;
    const uint32_t eol = (img->eol_padding % 4u == 0u) ? img->eol_padding : 0u; /* [P] múltiplo de 4 bytes */
    size_t line_bytes = 0, stride = 0;
    bool found = false;
    if (img->bits == 10u) {
        line_bytes = ((samples + 2u) / 3u) * 4u; /* 3 amostras por palavra de 32 bits, linhas alinhadas [P] */
        for (int i = 0; i < 2 && !found; ++i) {
            const uint64_t s = (uint64_t)line_bytes + (i == 0 ? eol : 0u);
            if ((uint64_t)(H - 1u) * s + line_bytes <= (uint64_t)available) {
                stride = (size_t)s;
                found = true;
            }
        }
    } else {
        const size_t raw = samples * 2u;
        const size_t aligned = (raw + 3u) & ~(size_t)3u;
        for (int i = 0; i < 2 && !found; ++i) {
            const uint64_t s = (uint64_t)aligned + (i == 0 ? eol : 0u);
            if ((uint64_t)(H - 1u) * s + aligned <= (uint64_t)available) {
                line_bytes = aligned;
                stride = (size_t)s;
                found = true;
            }
        }
        /* [A] algumas gravações não alinham a linha a 32 bits: aceita o passo justo como alternativa */
        if (!found && (uint64_t)raw * H <= (uint64_t)available) {
            line_bytes = raw;
            stride = raw;
            found = true;
        }
    }
    if (!found) {
        px_set_error(err, err_size, "Dados de imagem %s truncados (faltam %llu bytes).", name,
                     (unsigned long long)((uint64_t)line_bytes * H));
        return false;
    }

    const int out_w = img->orientation >= 4u ? img->height : img->width;
    for (size_t r = 0; r < H; ++r) {
        const uint8_t *line = f->data + img->data_offset + r * stride;
        for (size_t c = 0; c < W; ++c) {
            uint8_t rgba[4] = {0, 0, 0, 255};
            for (size_t ch = 0; ch < C; ++ch) {
                const size_t idx = c * C + ch;
                unsigned v;
                if (img->bits == 16u) {
                    const uint8_t *p = line + idx * 2u;
                    v = f->big ? px_rd_u16be(p) : px_rd_u16le(p);
                } else {
                    const uint8_t *p = line + (idx / 3u) * 4u;
                    const uint32_t word = f->big ? px_rd_u32be(p) : px_rd_u32le(p);
                    const unsigned shift = (img->method_b ? 20u : 22u) - 10u * (unsigned)(idx % 3u);
                    v = (word >> shift) & 0x3FFu;
                }
                rgba[ch] = (uint8_t)cin_code8(v, img->bits);
            }
            if (C == 1u) {
                rgba[1] = rgba[2] = rgba[0];
                rgba[3] = 255u;
            }
            int x, y;
            cin_orient(img->orientation, img->width, img->height, (int)r, (int)c, &x, &y);
            memcpy(raster->data + ((size_t)y * (size_t)out_w + (size_t)x) * 4u, rgba, 4u);
        }
    }
    return true;
}

PxDocument *px_cineon_load(const char *path, PxColorReport *color, char *err, size_t err_size) {
#define CIN_FAIL(...)                             \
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
    CinFile f = {file, size, true, true};
    if (size < 4u) CIN_FAIL("Arquivo Cineon/DPX truncado: mágica ausente.");
    if (memcmp(file, "\x80\x2A\x5F\xD7", 4u) == 0) {
        f.big = true;
        f.cineon = true;
    } else if (memcmp(file, "\xD7\x5F\x2A\x80", 4u) == 0) {
        f.big = false;
        f.cineon = true;
    } else if (memcmp(file, "SDPX", 4u) == 0) {
        f.big = true;
        f.cineon = false;
    } else if (memcmp(file, "XPDS", 4u) == 0) {
        f.big = false;
        f.cineon = false;
    } else {
        CIN_FAIL("Arquivo não reconhecido como Cineon ou DPX (mágica 0x802A5FD7, 0xD75F2A80, SDPX ou XPDS).");
    }

    CinImage img;
    memset(&img, 0, sizeof img);
    if (f.cineon) {
        if (!cin_parse_cineon(&f, &img, err, err_size)) goto done;
    } else {
        if (!cin_parse_dpx(&f, &img, err, err_size)) goto done;
    }
    const int out_w = img.orientation >= 4u ? img.height : img.width;
    const int out_h = img.orientation >= 4u ? img.width : img.height;
    if (!px_budget_allows(size + (size_t)out_w * (size_t)out_h * 4u + 1024u))
        CIN_FAIL("Imagem grande demais para a memória disponível.");
    raster = px_raster_new(out_w, out_h);
    if (!cin_decode(&f, &img, raster, err, err_size)) goto done;

    doc = px_doc_from_raster(raster, "Fundo");
    raster = NULL;
    if (doc && color) color->depth_reduced = img.bits == 16u;

done:
    px_raster_release(raster);
    free(file);
    return doc;
#undef CIN_FAIL
}

/* ---- gravação ---- */

static void cin_wr_f32be(uint8_t *p, float v) { px_wr_u32be(p, px_f32_bits(v)); }

/* `n` dígitos decimais (com zeros à esquerda) em `p`. */
static void cin_digits(char *p, unsigned v, unsigned n) {
    for (unsigned i = n; i > 0; --i) {
        p[i - 1u] = (char)('0' + v % 10u);
        v /= 10u;
    }
}

/* Data/hora em UTC, só ASCII: DPX "yyyy:mm:dd:hh:mm:ssZ"; Cineon data e hora separadas. */
static void cin_timestamps(char dpx[24], char cdate[12], char ctime[12]) {
    memset(dpx, 0, 24u);
    memset(cdate, 0, 12u);
    memset(ctime, 0, 12u);
    const time_t now = time(NULL);
    const struct tm *tm = gmtime(&now);
    unsigned year = 1970u, mon = 1u, day = 1u, hour = 0u, min = 0u, sec = 0u;
    if (tm) {
        year = (unsigned)(tm->tm_year + 1900);
        mon = (unsigned)(tm->tm_mon + 1);
        day = (unsigned)tm->tm_mday;
        hour = (unsigned)tm->tm_hour;
        min = (unsigned)tm->tm_min;
        sec = (unsigned)tm->tm_sec;
    }
    if (year > 9999u) year = 9999u;
    if (mon < 1u || mon > 12u) mon = 1u;
    if (day < 1u || day > 31u) day = 1u;
    if (hour > 23u) hour = 23u;
    if (min > 59u) min = 59u;
    if (sec > 59u) sec = 59u;
    /* DPX: "yyyy:mm:dd:hh:mm:ssZ" (20 caracteres, campo de 24 bytes). */
    cin_digits(dpx + 0, year, 4u);
    dpx[4] = ':';
    cin_digits(dpx + 5, mon, 2u);
    dpx[7] = ':';
    cin_digits(dpx + 8, day, 2u);
    dpx[10] = ':';
    cin_digits(dpx + 11, hour, 2u);
    dpx[13] = ':';
    cin_digits(dpx + 14, min, 2u);
    dpx[16] = ':';
    cin_digits(dpx + 17, sec, 2u);
    dpx[19] = 'Z';
    /* Cineon: data "yyyy:mm:dd:" (12 bytes, 11 caracteres) e hora "hh:mm:ss" (12 bytes). */
    cin_digits(cdate + 0, year, 4u);
    cdate[4] = ':';
    cin_digits(cdate + 5, mon, 2u);
    cdate[7] = ':';
    cin_digits(cdate + 8, day, 2u);
    cdate[10] = ':';
    cin_digits(ctime + 0, hour, 2u);
    ctime[2] = ':';
    cin_digits(ctime + 3, min, 2u);
    ctime[5] = ':';
    cin_digits(ctime + 6, sec, 2u);
}

bool px_cineon_encode(const PxRaster *flat, PxCineonVariant variant, uint8_t **out, size_t *out_size, char *err,
                      size_t err_size) {
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!out || !out_size) return false;
    if (variant != PX_CINEON_CIN && variant != PX_CINEON_DPX) {
        px_set_error(err, err_size, "Variante Cineon/DPX inválida.");
        return false;
    }
    if (!flat || flat->width <= 0 || flat->height <= 0 || flat->width > PX_MAX_DIM || flat->height > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem inválida para gravar Cineon/DPX.");
        return false;
    }
    const size_t width = (size_t)flat->width, height = (size_t)flat->height;
    /* 3 canais de 16 bits, linhas alinhadas a 32 bits (32-bit boundary) [P]. */
    const size_t raw = width * 6u;
    const size_t line_bytes = (raw + 3u) & ~(size_t)3u;
    if (height > ((size_t)0xFFFFFFFFu - CIN_HEADER_SIZE) / line_bytes) {
        px_set_error(err, err_size, "Imagem grande demais para o cabeçalho Cineon/DPX (limite de 4 GiB).");
        return false;
    }
    const size_t data_len = line_bytes * height;
    const size_t total = CIN_HEADER_SIZE + data_len;
    if (!px_budget_allows((size_t)width * (size_t)height * 4u + total + 1024u)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        return false;
    }
    uint8_t *file = px_calloc(1u, total);
    char dpx_time[24], cdate[12], ctime[12];
    cin_timestamps(dpx_time, cdate, ctime);

    if (variant == PX_CINEON_DPX) {
        /* DPX 2.0 big-endian: file header (768) + image header (640) + image source (256) + industry (384). */
        memcpy(file + 0, "SDPX", 4u);
        px_wr_u32be(file + 4, CIN_HEADER_SIZE);
        memcpy(file + 8, "V2.0", 4u);
        px_wr_u32be(file + 16, (uint32_t)total);
        px_wr_u32be(file + 20, 1u); /* ditto key: novo */
        px_wr_u32be(file + 24, 1664u);
        px_wr_u32be(file + 28, 384u);
        px_wr_u32be(file + 32, 0u); /* sem cabeçalho de usuário */
        memcpy(file + 136, dpx_time, 20u);
        memcpy(file + 160, "OpenPix Studio", 9u);
        memcpy(file + 260, "OpenPix Studio", 9u);
        px_wr_u32be(file + 660, 0xFFFFFFFFu); /* sem criptografia */
        px_wr_u16be(file + 768, 0u);          /* orientação: esquerda→direita, cima→baixo */
        px_wr_u16be(file + 770, 1u);          /* um elemento de imagem */
        px_wr_u32be(file + 772, (uint32_t)flat->width);
        px_wr_u32be(file + 776, (uint32_t)flat->height);
        const size_t e = 780u;
        px_wr_u32be(file + e + 0u, 0u); /* data sign: sem sinal */
        px_wr_u32be(file + e + 4u, 0u); /* referência baixa: 0 */
        cin_wr_f32be(file + e + 8u, 0.0f);
        px_wr_u32be(file + e + 12u, 65535u);
        cin_wr_f32be(file + e + 16u, 1.0f);
        file[e + 20u] = 50u;   /* descritor: RGB */
        file[e + 21u] = 0xFFu; /* característica de transferência: indefinida */
        file[e + 22u] = 0xFFu; /* colorimetria: indefinida */
        file[e + 23u] = 16u;   /* 16 bits por amostra */
        px_wr_u16be(file + e + 24u, 0u); /* packing: nenhum */
        px_wr_u16be(file + e + 26u, 0u); /* encoding: sem RLE */
        px_wr_u32be(file + e + 28u, CIN_HEADER_SIZE);
        px_wr_u32be(file + e + 32u, 0u); /* end-of-line padding */
        px_wr_u32be(file + e + 36u, 0u); /* end-of-image padding */
        memcpy(file + e + 40u, "OpenPix Studio", 9u);
        memset(file + e + 72u, 0xFF, 7u * 72u); /* elementos 2 a 8: indefinidos */
        px_wr_u32be(file + 1628u, 1u);          /* proporção de pixel 1:1 */
        px_wr_u32be(file + 1632u, 1u);
    } else {
        /* Cineon big-endian: cabeçalho genérico de 0x400 bytes + indústria de 0x400 bytes; dados em 0x800. */
        px_wr_u32be(file + 0, CINEON_MAGIC_BE);
        px_wr_u32be(file + 4, CIN_HEADER_SIZE);
        px_wr_u32be(file + 8, 0x400u);
        px_wr_u32be(file + 12, 0x400u);
        px_wr_u32be(file + 16, 0u);
        px_wr_u32be(file + 20, (uint32_t)total);
        memcpy(file + 24, "V4.5", 4u);
        memcpy(file + 132, cdate, 11u);
        memcpy(file + 144, ctime, 8u);
        file[192] = 0u; /* orientação: esquerda→direita, cima→baixo */
        file[193] = 3u; /* três canais */
        for (unsigned i = 0; i < 3u; ++i) {
            const size_t base = 196u + 28u * (size_t)i;
            file[base + 0u] = 0u;             /* designador: métrica universal */
            file[base + 1u] = (uint8_t)(i + 1u); /* cor do canal: 1, 2, 3 */
            file[base + 2u] = 16u;            /* bits por amostra */
            file[base + 3u] = 0u;
            px_wr_u32be(file + base + 4u, (uint32_t)flat->width);
            px_wr_u32be(file + base + 8u, (uint32_t)flat->height);
            cin_wr_f32be(file + base + 12u, 0.0f);
            cin_wr_f32be(file + base + 16u, 0.0f);
            cin_wr_f32be(file + base + 20u, 65535.0f);
            cin_wr_f32be(file + base + 24u, 1.0f);
        }
        /* Primárias sRGB/D65 e ponto branco [A]. */
        cin_wr_f32be(file + 420u, 0.3127f);
        cin_wr_f32be(file + 424u, 0.3290f);
        cin_wr_f32be(file + 428u, 0.64f);
        cin_wr_f32be(file + 432u, 0.33f);
        cin_wr_f32be(file + 436u, 0.30f);
        cin_wr_f32be(file + 440u, 0.60f);
        cin_wr_f32be(file + 444u, 0.15f);
        cin_wr_f32be(file + 448u, 0.06f);
        memcpy(file + 452u, "OpenPix Studio", 9u); /* rótulo/título neutro */
        file[680] = 0u;                     /* interleave: pixel a pixel (RGBRGB...) */
        file[681] = 0u;                     /* packing: 0 para 16 bits [A] */
        file[682] = 0u;                     /* sign: sem sinal */
        file[683] = 0u;                     /* sense: positivo */
        px_wr_u32be(file + 684u, 0u);       /* line_pad */
        px_wr_u32be(file + 688u, 0u);       /* channel_pad */
        memcpy(file + 820u, cdate, 11u);
        memcpy(file + 832u, ctime, 8u);
        memcpy(file + 844u, "OpenPix Studio", 9u); /* origem: dispositivo */
        cin_wr_f32be(file + 980u, 1.0f);      /* gama */
    }

    for (size_t y = 0; y < height; ++y) {
        uint8_t *dst = file + CIN_HEADER_SIZE + y * line_bytes;
        for (size_t x = 0; x < width; ++x) {
            uint8_t rgb[3];
            px_legacy_rgb_on_white(px_raster_at(flat, (int)x, (int)y), rgb);
            for (unsigned c = 0; c < 3u; ++c)
                px_wr_u16be(dst + x * 6u + (size_t)c * 2u, (uint16_t)((unsigned)rgb[c] * 257u));
        }
    }
    *out = file;
    *out_size = total;
    return true;
}
