# alphapix_io — arquivos: caminhos UTF-8, imagens comuns (stb) e o projeto .apx.
add_library(alphapix_io STATIC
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
    px_apx.c
    px_library.c
    px_swatch.c
    px_io.c
    stb_impl.c
)
target_link_libraries(alphapix_io PUBLIC alphapix_core PRIVATE alphapix_stb)
alphapix_target(alphapix_io)
alphapix_quiet_source(stb_impl.c)
