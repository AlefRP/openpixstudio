#include "io/px_image.h"
#include "core/px_composite.h"
#include "io/px_cineon.h"
#include "io/px_file.h"
#include "io/px_hdr.h"
#include "io/px_pcx.h"
#include "io/px_pnm.h"
#include "io/px_psd.h"
#include "io/px_pxr.h"
#include "io/px_tiff.h"
#include "io/px_wbmp.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "stb_image.h"
#include "stb_image_write.h"

/* Do stb_image_write (implementação em stb_impl.c), sem protótipo no cabeçalho público. */
unsigned char *stbi_zlib_compress(unsigned char *data, int data_len, int *out_len, int quality);

#define ICC_INFLATE_MAX ((size_t)4 << 20) /* perfil comprimido no iCCP: acima disso é recusado */

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static uint8_t *png_icc(const uint8_t *file, size_t size, size_t *icc_size) {
    size_t at = 8;
    while (at + 12 <= size) {
        const uint32_t length = be32(file + at);
        if (length > size - at - 12) return NULL;
        const uint8_t *type = file + at + 4, *body = file + at + 8;
        if (memcmp(type, "IDAT", 4) == 0 || memcmp(type, "IEND", 4) == 0) return NULL; /* iCCP vem antes */
        if (memcmp(type, "iCCP", 4) == 0) {
            const uint8_t *nul = memchr(body, 0, length < 80 ? length : 80);
            if (!nul || (size_t)(nul - body) + 2 > length || nul[1] != 0) return NULL; /* método 0: zlib */
            const size_t skip = (size_t)(nul - body) + 2;
            return px_zlib_inflate(body + skip, length - skip, ICC_INFLATE_MAX, icc_size);
        }
        at += 12u + length;
    }
    return NULL;
}

static uint8_t *jpeg_icc(const uint8_t *file, size_t size, size_t *icc_size) {
    enum { MAX_PARTS = 255 };
    const uint8_t *part[MAX_PARTS + 1] = {0};
    size_t part_size[MAX_PARTS + 1] = {0};
    int total = 0;
    size_t at = 2;
    while (at + 4 <= size && file[at] == 0xFF) {
        const uint8_t marker = file[at + 1];
        if (marker == 0xFF) { /* preenchimento */
            at++;
            continue;
        }
        if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7) || marker == 0x01) {
            at += 2;
            continue;
        }
        if (marker == 0xDA || marker == 0xD9) break; /* início dos dados ou fim: os APP2 vêm antes */
        const size_t length = (size_t)file[at + 2] << 8 | file[at + 3];
        if (length < 2 || length > size - at - 2) return NULL;
        const uint8_t *body = file + at + 4;
        const size_t body_size = length - 2;
        if (marker == 0xE2 && body_size > 14 && memcmp(body, "ICC_PROFILE\0", 12) == 0) {
            const int seq = body[12], count = body[13];
            if (seq < 1 || count < 1 || seq > count || (total && total != count) || part[seq]) return NULL;
            total = count;
            part[seq] = body + 14;
            part_size[seq] = body_size - 14;
        }
        at += 2u + length;
    }
    if (!total) return NULL;
    size_t bytes = 0;
    for (int i = 1; i <= total; ++i) {
        if (!part[i]) return NULL; /* faltou um pedaço */
        bytes += part_size[i];
    }
    if (bytes == 0 || bytes > PX_ICC_MAX_BYTES) return NULL;
    uint8_t *out = px_malloc(bytes);
    size_t o = 0;
    for (int i = 1; i <= total; ++i) {
        memcpy(out + o, part[i], part_size[i]);
        o += part_size[i];
    }
    *icc_size = bytes;
    return out;
}

uint8_t *px_image_embedded_icc(const uint8_t *file, size_t size, size_t *icc_size) {
    if (!file || !icc_size) return NULL;
    *icc_size = 0;
    if (size >= 8 && memcmp(file, "\x89PNG\r\n\x1a\n", 8) == 0) return png_icc(file, size, icc_size);
    if (size >= 4 && file[0] == 0xFF && file[1] == 0xD8) return jpeg_icc(file, size, icc_size);
    return NULL;
}

PxDocument *px_image_load(const char *path, char *err, size_t err_size) {
    return px_image_load_color(path, NULL, err, err_size);
}

PxDocument *px_image_load_color(const char *path, PxColorReport *color, char *err, size_t err_size) {
    if (color) memset(color, 0, sizeof *color);
    if (px_hdr_is_path(path)) return px_hdr_load(path, err, err_size);
    if (px_pxr_is_path(path)) return px_pxr_load(path, color, err, err_size);
    if (px_cineon_is_path(path)) return px_cineon_load(path, color, err, err_size);
    if (px_pcx_is_path(path)) return px_pcx_load(path, err, err_size);
    if (px_wbmp_is_path(path)) return px_wbmp_load(path, err, err_size);
    if (px_pnm_is_path(path)) return px_pnm_load(path, color, err, err_size);
    if (px_tiff_is_path(path)) return px_tiff_load_color(path, color, err, err_size);
    size_t size = 0;
    uint8_t *file = px_read_file(path, &size);
    if (!file) {
        px_set_error(err, err_size, "Não foi possível abrir o arquivo.");
        return NULL;
    }
    PxDocument *d = NULL;
    uint8_t *pixels = NULL;
    int w = 0, h = 0, comp = 0;
    bool wide = false; /* 16 bits por canal (PNG, PNM): reduzidos a 8 com arredondamento */
    if (size > (size_t)0x7fffffff) {
        px_set_error(err, err_size, "Arquivo grande demais.");
        goto done;
    }
    /* o cabeçalho basta para recusar: decodificar primeiro alocaria a imagem inteira */
    if (stbi_info_from_memory(file, (int)size, &w, &h, &comp) && (w > PX_MAX_DIM || h > PX_MAX_DIM)) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        goto done;
    }
    wide = stbi_is_16_bit_from_memory(file, (int)size) != 0;
    /* orçamento de memória conferido antes de stbi_load alocar os pixels (o arquivo já está lido);
     * em 16 bits a decodificação ocupa o dobro */
    if (!px_budget_allows(size + (size_t)w * (size_t)h * (wide ? 8u : 4u))) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        goto done;
    }
    if (wide) {
        stbi_us *samples = stbi_load_16_from_memory(file, (int)size, &w, &h, &comp, 4);
        if (samples) {
            /* redução no próprio buffer: o byte i só cobre amostras de índice ≤ i, já lidas */
            pixels = (uint8_t *)samples;
            const size_t n = (size_t)w * (size_t)h * 4u;
            for (size_t i = 0; i < n; ++i) pixels[i] = (uint8_t)(((unsigned)samples[i] * 255u + 32767u) / 65535u);
        }
    } else {
        pixels = stbi_load_from_memory(file, (int)size, &w, &h, &comp, 4);
    }
    if (!pixels) {
        px_set_error(err, err_size, "Formato não suportado ou arquivo danificado (%s).", stbi_failure_reason());
        goto done;
    }
    /* formato sem cabeçalho legível por stbi_info: w=h=0 passou pela conferência acima;
     * STBI_MAX_DIMENSIONS limitou a decodificação e os dois limites valem de novo aqui,
     * antes de o raster duplicar os pixels */
    if (w > PX_MAX_DIM || h > PX_MAX_DIM) {
        px_set_error(err, err_size, "Imagem grande demais (máximo %d px por lado).", PX_MAX_DIM);
        goto done;
    }
    if (!px_budget_allows((size_t)w * (size_t)h * 4u)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        goto done;
    }
    PxRaster *r = px_raster_from_rgba(w, h, pixels);
    stbi_image_free(pixels);
    pixels = NULL;
    d = px_doc_from_raster(r, "Fundo");
    if (d) {
        size_t icc_size = 0;
        uint8_t *icc = px_image_embedded_icc(file, size, &icc_size);
        px_icc_apply_embedded(d, icc, icc_size, color);
        free(icc);
        if (color) color->depth_reduced = wide;
    }
done:
    stbi_image_free(pixels);
    free(file);
    return d;
}

int px_image_format_for_path(const char *path) {
    if (!path) return -1;
    if (px_path_has_ext(path, ".png")) return PX_FORMAT_PNG;
    if (px_path_has_ext(path, ".jpg") || px_path_has_ext(path, ".jpeg")) return PX_FORMAT_JPEG;
    if (px_tiff_is_path(path)) return PX_FORMAT_TIFF;
    if (px_path_has_ext(path, ".bmp")) return PX_FORMAT_BMP;
    if (px_path_has_ext(path, ".tga")) return PX_FORMAT_TGA;
    if (px_path_has_ext(path, ".psd")) return PX_FORMAT_PSD;
    if (px_pcx_is_path(path)) return PX_FORMAT_PCX;
    if (px_wbmp_is_path(path)) return PX_FORMAT_WBMP;
    if (px_pnm_is_path(path)) return PX_FORMAT_PNM;
    if (px_hdr_is_path(path)) return PX_FORMAT_HDR;
    if (px_pxr_is_path(path)) return PX_FORMAT_PIXAR;
    if (px_cineon_is_path(path))
        return px_cineon_variant_for_path(path) == PX_CINEON_DPX ? PX_FORMAT_DPX : PX_FORMAT_CINEON;
    return -1;
}

bool px_image_is_export_path(const char *path) { return px_image_format_for_path(path) >= 0; }

PxExportOptions px_export_defaults(PxImageFormat format) {
    return (PxExportOptions){format, 90, 0, 0, PX_RESAMPLE_BICUBIC, true, 8};
}

bool px_export_depth_allowed(PxImageFormat format, int depth) {
    return depth == 8 || (depth == 16 && (format == PX_FORMAT_PNG || format == PX_FORMAT_TIFF || format == PX_FORMAT_PSD));
}

bool px_export_options_valid(const PxExportOptions *o) {
    return o && (unsigned)o->format < PX_FORMAT_COUNT && o->quality >= 1 && o->quality <= 100 && o->width >= 0 &&
           o->width <= PX_MAX_DIM && o->height >= 0 && o->height <= PX_MAX_DIM && (o->width == 0) == (o->height == 0) &&
           (unsigned)o->resample < PX_RESAMPLE_COUNT && px_export_depth_allowed(o->format, o->depth);
}

bool px_image_export(const PxDocument *d, const char *path, int jpeg_quality, char *err, size_t err_size) {
    int format = px_image_format_for_path(path);
    if (format < 0) {
        px_set_error(err, err_size,
                     "Use .png, .jpg, .bmp, .tga, .tif, .psd, .pcx, .wbmp, .pnm/.pbm/.pgm/.ppm/.pam/.pfm, .hdr/.pic, "
                     ".pxr, .cin ou .dpx para exportar.");
        return false;
    }
    PxExportOptions o = px_export_defaults((PxImageFormat)format);
    o.quality = px_clampi(jpeg_quality, 1, 100);
    return px_image_export_options(d, path, &o, err, err_size);
}

typedef struct MemSink {
    uint8_t *data;
    size_t size, cap;
} MemSink;

static void mem_sink(void *ctx, void *data, int size) {
    MemSink *s = ctx;
    if (s->size + (size_t)size > s->cap) {
        size_t cap = s->cap ? s->cap * 2 : 65536;
        while (cap < s->size + (size_t)size) cap *= 2;
        s->data = px_realloc(s->data, cap);
        s->cap = cap;
    }
    memcpy(s->data + s->size, data, (size_t)size);
    s->size += (size_t)size;
}

bool px_png_encode(const uint8_t *pixels, int w, int h, int comp, uint8_t **out, size_t *out_size) {
    MemSink sink = {0};
    if (!stbi_write_png_to_func(mem_sink, &sink, w, h, comp, pixels, w * comp)) {
        free(sink.data);
        return false;
    }
    *out = sink.data;
    *out_size = sink.size;
    return true;
}

/* ---- PNG de 16 bits por canal (o stb grava só 8) ---- */

static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* CRC-32 do PNG (polinômio refletido 0xEDB88320), continuado a partir de `c`. */
static uint32_t crc_update(uint32_t c, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}

/* Bloco PNG: comprimento, tipo, dados e CRC (do tipo e dos dados). */
static void png_chunk(MemSink *sink, const char *type, const uint8_t *data, size_t n) {
    uint8_t head[8];
    put_be32(head, (uint32_t)n);
    memcpy(head + 4, type, 4);
    mem_sink(sink, head, 8);
    if (n) mem_sink(sink, (void *)data, (int)n);
    const uint32_t c = crc_update(crc_update(0xFFFFFFFFu, (const uint8_t *)type, 4), data, n);
    uint8_t tail[4];
    put_be32(tail, c ^ 0xFFFFFFFFu);
    mem_sink(sink, tail, 4);
}

static int paeth(int a, int b, int c) {
    const int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

/* Filtro `f` da linha `cur` (anterior `prev`, NULL na primeira) em `out`; `bpp` bytes por pixel. */
static void png_filter_row(int f, const uint8_t *cur, const uint8_t *prev, size_t n, int bpp, uint8_t *out) {
    for (size_t i = 0; i < n; ++i) {
        const int a = i >= (size_t)bpp ? cur[i - (size_t)bpp] : 0, b = prev ? prev[i] : 0;
        const int c = prev && i >= (size_t)bpp ? prev[i - (size_t)bpp] : 0;
        int v = cur[i];
        switch (f) {
        case 1: v -= a; break;
        case 2: v -= b; break;
        case 3: v -= (a + b) >> 1; break;
        case 4: v -= paeth(a, b, c); break;
        default: break;
        }
        out[i] = (uint8_t)v;
    }
}

/*
 * PNG 16 bits: RGBA (cor 6) ou RGB (cor 2), cada valor v de 8 bits gravado como v·257.
 * Filtro por linha escolhido pela menor soma de |diferenças|, como o stb faz em 8 bits.
 */
static bool png16_encode(const uint8_t *pixels, int w, int h, int comp, MemSink *sink) {
    const int bpp = comp * 2;
    const size_t row = (size_t)w * (size_t)bpp, line = row + 1u;
    if ((double)line * (double)h > (double)0x7fffffff) return false; /* o compressor do stb usa int */
    uint8_t *wide = px_malloc(row * 2u);
    uint8_t *trial = px_malloc(row);
    uint8_t *filtered = px_malloc(line * (size_t)h);
    for (int y = 0; y < h; ++y) {
        uint8_t *cur = wide + (size_t)(y & 1) * row, *prev = y ? wide + (size_t)((y - 1) & 1) * row : NULL;
        const uint8_t *src = pixels + (size_t)y * (size_t)w * (size_t)comp;
        for (size_t i = 0; i < (size_t)w * (size_t)comp; ++i) cur[2 * i] = cur[2 * i + 1] = src[i];
        int best = 0;
        long best_score = -1;
        for (int f = 0; f < 5; ++f) {
            png_filter_row(f, cur, prev, row, bpp, trial);
            long score = 0;
            for (size_t i = 0; i < row; ++i) score += abs((int)(int8_t)trial[i]);
            if (best_score < 0 || score < best_score) {
                best_score = score;
                best = f;
            }
        }
        uint8_t *dst = filtered + (size_t)y * line;
        dst[0] = (uint8_t)best;
        png_filter_row(best, cur, prev, row, bpp, dst + 1);
    }
    free(wide);
    free(trial);
    int zlen = 0;
    unsigned char *z = stbi_zlib_compress(filtered, (int)(line * (size_t)h), &zlen, 8);
    free(filtered);
    if (!z || zlen <= 0) {
        free(z);
        return false;
    }
    static const uint8_t SIGNATURE[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    mem_sink(sink, (void *)SIGNATURE, 8);
    uint8_t ihdr[13];
    put_be32(ihdr, (uint32_t)w);
    put_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 16;                     /* bits por amostra */
    ihdr[9] = comp == 4 ? 6u : 2u;    /* RGBA ou RGB */
    ihdr[10] = ihdr[11] = ihdr[12] = 0; /* deflate, filtro adaptativo, sem entrelaçamento */
    png_chunk(sink, "IHDR", ihdr, sizeof ihdr);
    png_chunk(sink, "IDAT", z, (size_t)zlen);
    png_chunk(sink, "IEND", NULL, 0);
    free(z);
    return true;
}

/* Sem transparência: compõe sobre branco, com `comp` canais (3 = RGB, 4 = RGBA opaco). */
static uint8_t *flatten_on_white(const PxRaster *r, int comp) {
    size_t n = (size_t)r->width * (size_t)r->height;
    uint8_t *out = px_malloc(n * (size_t)comp);
    for (size_t i = 0; i < n; ++i) {
        const uint8_t *p = r->data + i * 4u;
        uint8_t *q = out + i * (size_t)comp;
        float a = px_unit(p[3]);
        for (int c = 0; c < 3; ++c) q[c] = px_byte(px_unit(p[c]) * a + (1.0f - a));
        if (comp == 4) q[3] = 255;
    }
    return out;
}

/*
 * Codifica `flat` no formato de `o`; `pnm_variant` só vale para PX_FORMAT_PNM
 * (a exportação o tira da extensão do caminho; a codificação em memória usa PPM).
 */
static bool encode_raster(const PxRaster *flat, const PxExportOptions *o, PxPnmVariant pnm_variant, uint8_t **out,
                          size_t *out_size, char *err, size_t err_size) {
    *out = NULL;
    *out_size = 0;
    if (!flat || flat->width <= 0 || flat->height <= 0 || !px_export_options_valid(o)) {
        px_set_error(err, err_size, "Opções de exportação inválidas.");
        return false;
    }
    const int w = flat->width, h = flat->height;
    /* codecs próprios conferem o próprio orçamento (entrada + saída); os formatos do stb usam o
     * orçamento geral abaixo */
    if (o->format == PX_FORMAT_PCX) return px_pcx_encode(flat, out, out_size, err, err_size);
    if (o->format == PX_FORMAT_WBMP) return px_wbmp_encode(flat, out, out_size, err, err_size);
    if (o->format == PX_FORMAT_PNM) return px_pnm_encode(flat, pnm_variant, out, out_size, err, err_size);
    if (o->format == PX_FORMAT_HDR) return px_hdr_encode(flat, out, out_size, err, err_size);
    if (o->format == PX_FORMAT_PIXAR) return px_pxr_encode(flat, out, out_size, err, err_size);
    if (o->format == PX_FORMAT_CINEON) return px_cineon_encode(flat, PX_CINEON_CIN, out, out_size, err, err_size);
    if (o->format == PX_FORMAT_DPX) return px_cineon_encode(flat, PX_CINEON_DPX, out, out_size, err, err_size);
    if (o->format == PX_FORMAT_PSD) { /* uma camada com a composição */
        PxDocument *single = px_doc_from_raster(px_raster_retain((PxRaster *)flat), "Camada 1");
        bool ok = px_psd_encode_depth(single, o->depth, out, out_size, NULL, err, err_size);
        px_doc_free(single);
        return ok;
    }
    /* entrada RGBA + folga de compressão (o dobro em 16 bits): o orçamento é conferido antes de codificar */
    if (!px_budget_allows((size_t)w * (size_t)h * 4u * (o->depth == 16 ? 4u : 2u) + 65536u)) {
        px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
        return false;
    }
    const bool opaque = !o->transparent || o->format == PX_FORMAT_JPEG;
    if (o->format == PX_FORMAT_TIFF) { /* o TIFF grava sempre RGBA; sem transparência, alfa 255 */
        if (!opaque) return px_tiff_encode_depth(flat, o->depth, out, out_size, err, err_size);
        uint8_t *rgba = flatten_on_white(flat, 4);
        PxRaster *solid = px_raster_from_rgba(w, h, rgba);
        free(rgba);
        bool ok = px_tiff_encode_depth(solid, o->depth, out, out_size, err, err_size);
        px_raster_release(solid);
        return ok;
    }
    const int comp = opaque ? 3 : 4;
    uint8_t *flattened = opaque ? flatten_on_white(flat, 3) : NULL;
    const uint8_t *pixels = flattened ? flattened : flat->data;
    MemSink sink = {0};
    int ok;
    switch (o->format) {
    case PX_FORMAT_PNG:
        ok = o->depth == 16 ? png16_encode(pixels, w, h, comp, &sink)
                            : stbi_write_png_to_func(mem_sink, &sink, w, h, comp, pixels, w * comp);
        break;
    case PX_FORMAT_JPEG: ok = stbi_write_jpg_to_func(mem_sink, &sink, w, h, comp, pixels, o->quality); break;
    case PX_FORMAT_BMP: ok = stbi_write_bmp_to_func(mem_sink, &sink, w, h, comp, pixels); break;
    default: ok = stbi_write_tga_to_func(mem_sink, &sink, w, h, comp, pixels); break;
    }
    free(flattened);
    if (!ok || sink.size == 0) {
        free(sink.data);
        px_set_error(err, err_size, "Não foi possível codificar a imagem.");
        return false;
    }
    *out = sink.data;
    *out_size = sink.size;
    return true;
}

bool px_image_encode(const PxRaster *flat, const PxExportOptions *o, uint8_t **out, size_t *out_size, char *err,
                     size_t err_size) {
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!out || !out_size) return false;
    return encode_raster(flat, o, PX_PNM_PPM, out, out_size, err, err_size);
}

/* Composição já no tamanho final das opções (referência própria). */
static PxRaster *final_raster(const PxDocument *d, const PxExportOptions *o) {
    PxRaster *flat = px_composite(d);
    if (o->width > 0 && (o->width != flat->width || o->height != flat->height)) {
        PxRaster *scaled = px_raster_resampled(flat, o->width, o->height, o->resample);
        px_raster_release(flat);
        flat = scaled;
    }
    return flat;
}

/* Documento no tamanho final das opções: o próprio ou uma cópia redimensionada (camadas inteiras). */
static PxDocument *final_document(const PxDocument *d, const PxExportOptions *o) {
    PxDocument *copy = px_doc_snapshot(d);
    if (o->width > 0 && (o->width != d->width || o->height != d->height))
        px_doc_resize_image(copy, o->width, o->height, o->resample);
    return copy;
}

static bool raster_has_alpha(const PxRaster *r) {
    const size_t count = (size_t)r->width * (size_t)r->height;
    for (size_t i = 0; i < count; ++i)
        if (r->data[i * 4u + 3u] != 255u) return true;
    return false;
}

/* O que o formato não guardou, para a barra de status ("" se nada). */
static void export_note(const PxRaster *flat, const PxExportOptions *o, PxPnmVariant pnm, char *note,
                        size_t note_size) {
    if (!note || !note_size) return;
    const bool alpha = raster_has_alpha(flat);
    if (o->format == PX_FORMAT_PCX) {
        if (alpha) snprintf(note, note_size, "PCX não guarda transparência: alfa composto sobre branco.");
    } else if (o->format == PX_FORMAT_WBMP) {
        snprintf(note, note_size, "WBMP é de 1 bit: tons convertidos para preto e branco.");
    } else if (o->format == PX_FORMAT_PNM) {
        switch (pnm) {
        case PX_PNM_PBM: snprintf(note, note_size, "PBM é de 1 bit: tons convertidos para preto e branco."); break;
        case PX_PNM_PGM:
            snprintf(note, note_size, "PGM é em tons de cinza: cores convertidas por luminância.");
            break;
        case PX_PNM_PPM:
            if (alpha) snprintf(note, note_size, "PNM não guarda transparência: alfa composto sobre branco.");
            break;
        case PX_PNM_PAM:
            if (alpha)
                snprintf(note, note_size, "PAM gravado em RGB (3 canais): transparência composta sobre branco.");
            break;
        case PX_PNM_PFM:
            if (alpha) snprintf(note, note_size, "PFM não guarda transparência: alfa composto sobre branco.");
            break;
        default: break;
        }
    } else if (o->format == PX_FORMAT_HDR) {
        if (alpha)
            snprintf(note, note_size,
                     "HDR não guarda transparência: alfa composto sobre branco; RGBE com 8 bits por componente.");
        else
            snprintf(note, note_size, "HDR gravado em RGBE com 8 bits por componente (faixa linear 0..1).");
    } else if (o->format == PX_FORMAT_PIXAR) {
        if (alpha) snprintf(note, note_size, "Pixar não guarda transparência: alfa composto sobre branco.");
    } else if (o->format == PX_FORMAT_CINEON) {
        if (alpha) snprintf(note, note_size, "Cineon não guarda transparência: alfa composto sobre branco.");
    } else if (o->format == PX_FORMAT_DPX) {
        if (alpha) snprintf(note, note_size, "DPX não guarda transparência: alfa composto sobre branco.");
    }
}

static bool export_impl(const PxDocument *d, const char *path, const PxExportOptions *o, char *note,
                        size_t note_size, char *err, size_t err_size) {
    if (note && note_size) note[0] = '\0';
    if (!d || !path || !px_export_options_valid(o)) {
        px_set_error(err, err_size, "Opções de exportação inválidas.");
        return false;
    }
    if (o->format == PX_FORMAT_PSD) {
        const size_t pixels = (size_t)(o->width ? o->width : d->width) * (size_t)(o->height ? o->height : d->height);
        if (!px_budget_allows(pixels * 4u * (o->depth == 16 ? 5u : 3u))) {
            px_set_error(err, err_size, "Imagem grande demais para a memória disponível.");
            return false;
        }
        PxDocument *sized = final_document(d, o);
        PxPsdReport report;
        bool ok = px_psd_save_depth(sized, o->depth, path, &report, err, err_size);
        px_doc_free(sized);
        if (ok && note && note_size) px_psd_report_text(&report, true, note, note_size);
        return ok;
    }
    PxPnmVariant pnm = PX_PNM_PPM;
    if (o->format == PX_FORMAT_PNM) {
        const int variant = px_pnm_variant_for_path(path);
        if (variant < 0) {
            px_set_error(err, err_size, "A extensão de \"%s\" não corresponde ao formato PNM.", px_path_basename(path));
            return false;
        }
        pnm = (PxPnmVariant)variant;
    }
    /* A extensão precisa corresponder ao formato: cada variante tem seu próprio cabeçalho. */
    const char *mismatch = NULL;
    if (o->format == PX_FORMAT_HDR && !px_hdr_is_path(path)) mismatch = ".hdr/.pic";
    if (o->format == PX_FORMAT_PIXAR && !px_pxr_is_path(path)) mismatch = ".pxr";
    if (o->format == PX_FORMAT_CINEON && !px_path_has_ext(path, ".cin")) mismatch = ".cin";
    if (o->format == PX_FORMAT_DPX && !px_path_has_ext(path, ".dpx")) mismatch = ".dpx";
    if (mismatch) {
        px_set_error(err, err_size, "A extensão de \"%s\" não corresponde ao formato escolhido (%s).",
                     px_path_basename(path), mismatch);
        return false;
    }
    PxRaster *flat = final_raster(d, o);
    uint8_t *data = NULL;
    size_t size = 0;
    bool ok = encode_raster(flat, o, pnm, &data, &size, err, err_size);
    if (ok) export_note(flat, o, pnm, note, note_size);
    px_raster_release(flat);
    if (ok) {
        ok = px_write_file_atomic(path, data, size);
        if (!ok) px_set_error(err, err_size, "Não foi possível gravar o arquivo.");
    }
    free(data);
    return ok;
}

bool px_image_export_noted(const PxDocument *d, const char *path, const PxExportOptions *o, char *note,
                           size_t note_size, char *err, size_t err_size) {
    return export_impl(d, path, o, note, note_size, err, err_size);
}

bool px_image_export_options(const PxDocument *d, const char *path, const PxExportOptions *o, char *err,
                             size_t err_size) {
    return export_impl(d, path, o, NULL, 0, err, err_size);
}

#define ESTIMATE_PIXELS 262144.0 /* área da versão reduzida usada na estimativa */

bool px_image_estimate(const PxDocument *d, const PxExportOptions *o, double *bytes) {
    if (!bytes) return false;
    *bytes = 0.0;
    if (!d || !px_export_options_valid(o)) return false;
    const int w = o->width ? o->width : d->width, h = o->height ? o->height : d->height;
    const double area = (double)w * (double)h;
    const double k = area > ESTIMATE_PIXELS ? sqrt(ESTIMATE_PIXELS / area) : 1.0;
    const int pw = px_maxi(1, (int)lround(w * k)), ph = px_maxi(1, (int)lround(h * k));
    if (o->format == PX_FORMAT_PSD) { /* as camadas pesam: estima com o documento reduzido */
        PxExportOptions reduced = *o;
        reduced.width = pw;
        reduced.height = ph;
        reduced.resample = k < 1.0 ? PX_RESAMPLE_BILINEAR : o->resample;
        PxDocument *proxy = final_document(d, &reduced);
        uint8_t *data = NULL;
        size_t size = 0;
        bool ok = px_psd_encode_depth(proxy, o->depth, &data, &size, NULL, NULL, 0);
        px_doc_free(proxy);
        free(data);
        if (!ok) return false;
        *bytes = (double)size * area / ((double)pw * (double)ph);
        return true;
    }
    PxRaster *flat = px_composite(d);
    PxRaster *proxy = pw == flat->width && ph == flat->height
                          ? px_raster_retain(flat)
                          : px_raster_resampled(flat, pw, ph, k < 1.0 ? PX_RESAMPLE_BILINEAR : o->resample);
    px_raster_release(flat);
    PxExportOptions proxy_options = *o;
    proxy_options.width = proxy_options.height = 0;
    uint8_t *data = NULL;
    size_t size = 0;
    bool ok = px_image_encode(proxy, &proxy_options, &data, &size, NULL, 0);
    px_raster_release(proxy);
    free(data);
    if (!ok) return false;
    *bytes = (double)size * area / ((double)pw * (double)ph);
    return true;
}

uint8_t *px_zlib_inflate(const uint8_t *data, size_t size, size_t expected, size_t *out_size) {
    if (!data || size == 0 || size > (size_t)0x7fffffff || (expected > (size_t)0x7fffffff)) return NULL;
    if (expected > 0) {
        /* tamanho conhecido: buffer fixo, sem crescer; um fluxo que descomprime além
         * dele (bomba de compressão) falha em vez de alocar sem limite */
        if (!px_budget_allows(expected)) return NULL;
        uint8_t *out = px_malloc(expected);
        int length = stbi_zlib_decode_buffer((char *)out, (int)expected, (const char *)data, (int)size);
        if (length <= 0) {
            free(out);
            return NULL;
        }
        *out_size = (size_t)length;
        return out;
    }
    int length = 0;
    char *decoded = stbi_zlib_decode_malloc_guesssize((const char *)data, (int)size, 32768, &length);
    if (!decoded || length <= 0 || !px_budget_allows((size_t)length)) {
        stbi_image_free(decoded);
        return NULL;
    }
    uint8_t *copy = px_malloc((size_t)length);
    memcpy(copy, decoded, (size_t)length);
    stbi_image_free(decoded);
    *out_size = (size_t)length;
    return copy;
}

uint8_t *px_png_decode(const uint8_t *data, size_t size, int comp, int *w, int *h) {
    if (size > (size_t)0x7fffffff) return NULL;
    int c = 0;
    /* dimensões vêm de um arquivo: confere pelo cabeçalho antes de alocar os pixels */
    if (!stbi_info_from_memory(data, (int)size, w, h, &c) || *w > PX_MAX_DIM || *h > PX_MAX_DIM) return NULL;
    /* decodificação + cópia devolvida: as duas coexistem por um instante */
    if (!px_budget_allows((size_t)*w * (size_t)*h * (size_t)comp * 2u)) return NULL;
    uint8_t *pixels = stbi_load_from_memory(data, (int)size, w, h, &c, comp);
    if (!pixels) return NULL;
    /* devolve memória do malloc comum, para o chamador usar free() */
    size_t bytes = (size_t)*w * (size_t)*h * (size_t)comp;
    uint8_t *copy = px_malloc(bytes);
    memcpy(copy, pixels, bytes);
    stbi_image_free(pixels);
    return copy;
}
