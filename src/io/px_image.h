/*
 * px_image.h — formatos de imagem: leitores e gravadores próprios (PCX, WBMP,
 * PNM/PAM/PFM, Radiance HDR, Pixar, Cineon/DPX, TIFF e PSD), os formatos do
 * stb_image / stb_image_write (PNG, JPEG, BMP, TGA e GIF) e o projeto .opx.
 * É o único módulo do OpenPix Studio que conhece o stb.
 */
#ifndef PX_IMAGE_H
#define PX_IMAGE_H

#include "core/px_document.h"
#include "core/px_icc.h"

/* Abre PNG, JPEG, BMP, TGA, GIF (1º quadro), TIFF, PSD, PCX, WBMP, a família
 * Netpbm (P1–P7, PF/Pf), Radiance HDR (.hdr/.pic), Pixar (.pxr) e Cineon/DPX
 * (.cin/.dpx). Arquivos de 16 bits por canal viram 8 com arredondamento
 * (color->depth_reduced avisa). HDR é lido pelo leitor próprio; o stb continua
 * como alternativa apenas para conteúdo sem extensão reconhecida. */
PxDocument *px_image_load(const char *path, char *err, size_t err_size);
/* Idem, convertendo o perfil ICC embutido (PNG, JPEG, TIFF) para sRGB; color pode ser NULL. */
PxDocument *px_image_load_color(const char *path, PxColorReport *color, char *err, size_t err_size);
/*
 * Perfil ICC embutido num PNG (iCCP) ou JPEG (segmentos APP2 ICC_PROFILE, na ordem) em
 * memória: cópia alocada (free) ou NULL se não houver ou se estiver incompleto.
 */
uint8_t *px_image_embedded_icc(const uint8_t *file, size_t size, size_t *icc_size);

/* Formatos de exportação, na ordem do diálogo Exportar e da ABI (qx_export). */
typedef enum PxImageFormat {
    PX_FORMAT_PNG,
    PX_FORMAT_JPEG,
    PX_FORMAT_TIFF,
    PX_FORMAT_BMP,
    PX_FORMAT_TGA,
    PX_FORMAT_PSD, /* com camadas (px_psd.h); o tamanho final redimensiona o documento inteiro */
    PX_FORMAT_PCX,  /* 24 bits RGB (px_pcx.h) */
    PX_FORMAT_WBMP, /* 1 bit (px_wbmp.h) */
    PX_FORMAT_PNM,  /* P4/P5/P6/P7/PF pela extensão (px_pnm.h) */
    PX_FORMAT_HDR,    /* Radiance RGBE (px_hdr.h): .hdr/.pic */
    PX_FORMAT_PIXAR,  /* Pixar 8 bits RGB (px_pxr.h): .pxr */
    PX_FORMAT_CINEON, /* Cineon 16 bits RGB (px_cineon.h): .cin */
    PX_FORMAT_DPX,    /* DPX 16 bits RGB (px_cineon.h): .dpx */
    PX_FORMAT_COUNT
} PxImageFormat;

/* Como a composição vira arquivo. */
typedef struct PxExportOptions {
    PxImageFormat format;
    int quality;        /* JPEG: 1..100 */
    int width, height;  /* tamanho final em px; 0 = o do documento */
    PxResample resample; /* filtro quando o tamanho final difere do documento */
    bool transparent;   /* false: compõe sobre branco (o JPEG sempre compõe) */
    int depth;          /* bits por canal no arquivo: 8, ou 16 em PNG, TIFF e PSD (v vira v·257) */
} PxExportOptions;

/* Opções padrão para o formato: tamanho do documento, bicúbica, qualidade 90, com transparência, 8 bits. */
PxExportOptions px_export_defaults(PxImageFormat format);
/* O formato grava essa profundidade? 8 sempre; 16 em PNG, TIFF e PSD. */
bool px_export_depth_allowed(PxImageFormat format, int depth);
/* Formato pela extensão (.png .jpg/.jpeg .tif/.tiff .bmp .tga .psd .pcx .wbmp
 * .pbm .pgm .ppm .pnm .pam .pfm .hdr/.pic .pxr .cin .dpx); -1 se não for de
 * exportação/importação conhecida. */
int px_image_format_for_path(const char *path);
/* Opções dentro dos limites (formato, qualidade 1..100, lados 0 ou 1..PX_MAX_DIM, filtro, profundidade)? */
bool px_export_options_valid(const PxExportOptions *o);

/* Codifica `flat` (já no tamanho final) com as opções; libere *out com free(). */
bool px_image_encode(const PxRaster *flat, const PxExportOptions *o, uint8_t **out, size_t *out_size, char *err,
                     size_t err_size);
/* Compõe, reamostra se preciso, codifica e grava de forma atômica. */
bool px_image_export_options(const PxDocument *d, const char *path, const PxExportOptions *o, char *err,
                             size_t err_size);
/* Como px_image_export_options; `note` recebe o que o formato não guardou ("" se nada). */
bool px_image_export_noted(const PxDocument *d, const char *path, const PxExportOptions *o, char *note,
                           size_t note_size, char *err, size_t err_size);
/*
 * Tamanho aproximado do arquivo, em bytes: codifica uma versão reduzida da
 * composição (até ~256 mil pixels) e extrapola pela área. Barato o bastante
 * para acompanhar a mudança de qualidade no diálogo.
 */
bool px_image_estimate(const PxDocument *d, const PxExportOptions *o, double *bytes);

/* Exporta a composição (PSD: as camadas). Formato pela extensão: .png, .jpg/.jpeg, .bmp, .tga, .tif, .psd. */
bool px_image_export(const PxDocument *d, const char *path, int jpeg_quality, char *err, size_t err_size);
bool px_image_is_export_path(const char *path);

/* PNG em memória (usado pelo formato .opx). comp = 1 (cinza) ou 4 (RGBA).
 * A leitura devolve NULL para dados inválidos ou lados maiores que PX_MAX_DIM. */
bool px_png_encode(const uint8_t *pixels, int w, int h, int comp, uint8_t **out, size_t *out_size);
/* Devolve pixels com `comp` canais (libere com free()), ou NULL. */
uint8_t *px_png_decode(const uint8_t *data, size_t size, int comp, int *w, int *h);

/*
 * Descomprime um fluxo zlib. `expected` é uma dica de tamanho (0 = desconhecido).
 * Existe para o TIFF com compressão Deflate: mantém o stb restrito a este módulo.
 * Libere o resultado com free(); NULL em erro.
 */
uint8_t *px_zlib_inflate(const uint8_t *data, size_t size, size_t expected, size_t *out_size);

#endif
