# openpixstudio_core — domínio puro: pixels, documento, composição, histórico, pintura,
# seleção, ajustes e filtros. Sem arquivos, janela ou OpenGL.
add_library(openpixstudio_core STATIC
    px_base.c
    px_raster.c
    px_transform.c
    px_smart.c
    px_mask.c
    px_mask_ops.c
    px_path.c
    px_layer_mask.c
    px_blend.c
    px_document.c
    px_composite.c
    px_style.c
    px_content.c
    px_refine.c
    px_liquify.c
    px_history.c
    px_paint.c
    px_clone.c
    px_heal.c
    px_livewire.c
    px_redeye.c
    px_fill.c
    px_select.c
    px_effect.c
    px_gpu.c
    px_param.c
    px_curve.c
    px_lut.c
    px_icc.c
    px_blur.c
    px_histogram.c
    fx/fx_common.c
    fx/fx_tone.c
    fx/fx_color.c
    fx/fx_blur.c
    fx/fx_sharpen.c
    fx/fx_noise.c
    fx/fx_stylize.c
    fx/fx_distort.c
    fx/fx_render.c
    fx/fx_morph.c
    fx/fx_mixer.c
    fx/fx_local_tone.c
    fx/fx_bilateral.c
    fx/fx_pixelate.c
    fx/fx_blocks.c
    fx/fx_other.c
)
target_include_directories(openpixstudio_core PUBLIC ${PROJECT_SOURCE_DIR}/src)
openpixstudio_target(openpixstudio_core)
openpixstudio_openmp(openpixstudio_core)
if(NOT MSVC)
    target_link_libraries(openpixstudio_core PUBLIC m)
endif()
