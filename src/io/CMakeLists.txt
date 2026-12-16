# openpixstudio_io — arquivos: caminhos UTF-8, imagens comuns (stb) e o projeto .opx.
add_library(openpixstudio_io STATIC
    px_file.c
    px_image.c
    px_tiff.c
    px_psd.c
    px_pcx.c
    px_wbmp.c
    px_pnm.c
    px_hdr.c
    px_pxr.c
    px_cineon.c
    px_opx.c
    px_library.c
    px_swatch.c
    px_io.c
    stb_impl.c
)
target_link_libraries(openpixstudio_io PUBLIC openpixstudio_core PRIVATE openpixstudio_stb)
openpixstudio_target(openpixstudio_io)
openpixstudio_quiet_source(stb_impl.c)
