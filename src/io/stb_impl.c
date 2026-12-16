/* Unidade de compilação que contém a implementação das bibliotecas stb. */
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WINDOWS_UTF8  /* stbi_load aceita caminhos UTF-8 no Windows */
#define STBIW_WINDOWS_UTF8 /* idem para stbi_write_* */
/* Mesmo limite de lado do motor: um formato cujo cabeçalho stbi_info não lê é
 * recusado pela própria decodificação, antes de alocar. */
#include "core/px_base.h"
#define STBI_MAX_DIMENSIONS PX_MAX_DIM
#include "stb_image.h"
#include "stb_image_write.h"
