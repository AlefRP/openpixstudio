# Testes das camadas sem interface: core, io e editor.
add_executable(alphapix_tests
    test_main.c
    test_core.c
    test_io.c
    test_editor.c
)
target_link_libraries(alphapix_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_tests)
alphapix_static_runtime(alphapix_tests)
add_test(NAME alphapix_tests COMMAND alphapix_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(alphapix_clone_tests test_clone.c)
target_link_libraries(alphapix_clone_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_clone_tests)
alphapix_static_runtime(alphapix_clone_tests)
add_test(NAME alphapix_clone_tests COMMAND alphapix_clone_tests)

add_executable(alphapix_transform_tests test_transform.c)
target_link_libraries(alphapix_transform_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_transform_tests)
alphapix_static_runtime(alphapix_transform_tests)
add_test(NAME alphapix_transform_tests COMMAND alphapix_transform_tests)

add_executable(alphapix_insert_tests test_insert.c)
target_link_libraries(alphapix_insert_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_insert_tests)
alphapix_static_runtime(alphapix_insert_tests)
add_test(NAME alphapix_insert_tests COMMAND alphapix_insert_tests)

# Núcleo: registro de efeitos, curvas, operações de seleção, máscara de camada.
add_executable(alphapix_core_fx_tests test_core_fx.c)
target_link_libraries(alphapix_core_fx_tests PRIVATE alphapix_core)
alphapix_target(alphapix_core_fx_tests)
alphapix_static_runtime(alphapix_core_fx_tests)
add_test(NAME alphapix_core_fx_tests COMMAND alphapix_core_fx_tests)

# Editor e arquivo: seleção, máscara, mesclar visíveis e projeto .apx versão 2.
add_executable(alphapix_layer_ops_tests test_layer_ops.c)
target_link_libraries(alphapix_layer_ops_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_layer_ops_tests)
alphapix_static_runtime(alphapix_layer_ops_tests)
add_test(NAME alphapix_layer_ops_tests COMMAND alphapix_layer_ops_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(alphapix_basic_editing_tests test_basic_editing.c)
target_link_libraries(alphapix_basic_editing_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_basic_editing_tests)
alphapix_static_runtime(alphapix_basic_editing_tests)
add_test(NAME alphapix_basic_editing_tests COMMAND alphapix_basic_editing_tests)

add_executable(alphapix_structure_tests test_structure.c)
target_link_libraries(alphapix_structure_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_structure_tests)
alphapix_static_runtime(alphapix_structure_tests)
add_test(NAME alphapix_structure_tests COMMAND alphapix_structure_tests)

# Leva 2: recorte, preenchimento, .apx v4, quatro cantos, máscaras, guias e canais.
add_executable(alphapix_composition_tests test_composition.c)
target_link_libraries(alphapix_composition_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_composition_tests)
alphapix_static_runtime(alphapix_composition_tests)
add_test(NAME alphapix_composition_tests COMMAND alphapix_composition_tests)

# Leva 3: ponta, pressão, retoque e recuperação (especificacao/18).
add_executable(alphapix_retouch_tests test_retouch.c)
target_link_libraries(alphapix_retouch_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_retouch_tests)
alphapix_static_runtime(alphapix_retouch_tests)
add_test(NAME alphapix_retouch_tests COMMAND alphapix_retouch_tests)

# Leva 3b: histórico, borrachas, substituição, simetria, pontas, padrões, olhos vermelhos e seleções (especificacao/19).
add_executable(alphapix_brush_select_tests test_brush_select.c)
target_link_libraries(alphapix_brush_select_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_brush_select_tests)
alphapix_static_runtime(alphapix_brush_select_tests)
add_test(NAME alphapix_brush_select_tests COMMAND alphapix_brush_select_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Leva 2b: várias camadas, vínculo, alinhar e distribuir (especificacao/21).
add_executable(alphapix_multi_tests test_multi.c)
target_link_libraries(alphapix_multi_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_multi_tests)
alphapix_static_runtime(alphapix_multi_tests)
add_test(NAME alphapix_multi_tests COMMAND alphapix_multi_tests)

# Cópia na escrita: ferramentas, efeitos e comandos não alteram estados do histórico.
add_executable(alphapix_history_tests test_history_integrity.c)
target_link_libraries(alphapix_history_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_history_tests)
alphapix_static_runtime(alphapix_history_tests)
add_test(NAME alphapix_history_tests COMMAND alphapix_history_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Banco de medição (plano de melhoria, P2-0): não é teste, não entra no ctest.
# Compila a ponte junto para medir o mesmo caminho que a interface usa (qx_pixels, qx_state).
add_executable(alphapix_bench bench_engine.c
    ${PROJECT_SOURCE_DIR}/src/bridge/bridge.c ${PROJECT_SOURCE_DIR}/src/bridge/bridge_state.c
    ${PROJECT_SOURCE_DIR}/src/bridge/bridge_layers.c ${PROJECT_SOURCE_DIR}/src/bridge/bridge_edit.c
    ${PROJECT_SOURCE_DIR}/src/bridge/bridge_document.c ${PROJECT_SOURCE_DIR}/src/bridge/bridge_library.c
    ${PROJECT_SOURCE_DIR}/src/bridge/bridge_gpu.c)
target_include_directories(alphapix_bench PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(alphapix_bench PRIVATE alphapix_editor)
alphapix_target(alphapix_bench)
alphapix_static_runtime(alphapix_bench)

# Acelerador GPU opcional (OpenCL em tempo de execução): paridade com o CPU e fallback.
add_executable(alphapix_gpu_tests test_gpu_compute.c
    ${PROJECT_SOURCE_DIR}/src/bridge/bridge_gpu.c)
target_include_directories(alphapix_gpu_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(alphapix_gpu_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_gpu_tests)
alphapix_static_runtime(alphapix_gpu_tests)
add_test(NAME alphapix_gpu_tests COMMAND alphapix_gpu_tests)

# Leva 4: ajustes e filtros novos, alcance declarado e .apx versão 6 (especificacao/22).
add_executable(alphapix_fx_leva4_tests test_fx_leva4.c)
target_link_libraries(alphapix_fx_leva4_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_fx_leva4_tests)
alphapix_static_runtime(alphapix_fx_leva4_tests)
add_test(NAME alphapix_fx_leva4_tests COMMAND alphapix_fx_leva4_tests)

# Leva 5a: estilos de camada (especificacao/23).
add_executable(alphapix_style_tests test_styles.c)
target_link_libraries(alphapix_style_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_style_tests)
alphapix_static_runtime(alphapix_style_tests)
add_test(NAME alphapix_style_tests COMMAND alphapix_style_tests)

# Leva 5b: preencher e escalar pelo conteúdo (especificacao/24).
add_executable(alphapix_content_tests test_content.c)
target_link_libraries(alphapix_content_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_content_tests)
alphapix_static_runtime(alphapix_content_tests)
add_test(NAME alphapix_content_tests COMMAND alphapix_content_tests)

add_executable(alphapix_liquify_tests test_liquify.c)
target_link_libraries(alphapix_liquify_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_liquify_tests)
alphapix_static_runtime(alphapix_liquify_tests)
add_test(NAME alphapix_liquify_tests COMMAND alphapix_liquify_tests)

add_executable(alphapix_path_tests test_path.c)
target_link_libraries(alphapix_path_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_path_tests)
alphapix_static_runtime(alphapix_path_tests)
add_test(NAME alphapix_path_tests COMMAND alphapix_path_tests)

add_executable(alphapix_psd_tests test_psd.c)
target_link_libraries(alphapix_psd_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_psd_tests)
alphapix_static_runtime(alphapix_psd_tests)
add_test(NAME alphapix_psd_tests COMMAND alphapix_psd_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(alphapix_lut_tests test_lut.c)
target_link_libraries(alphapix_lut_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_lut_tests)
alphapix_static_runtime(alphapix_lut_tests)
add_test(NAME alphapix_lut_tests COMMAND alphapix_lut_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(alphapix_icc_tests test_icc.c)
target_link_libraries(alphapix_icc_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_icc_tests)
alphapix_static_runtime(alphapix_icc_tests)
add_test(NAME alphapix_icc_tests COMMAND alphapix_icc_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(alphapix_smart_tests test_smart.c)
target_link_libraries(alphapix_smart_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_smart_tests)
alphapix_static_runtime(alphapix_smart_tests)
add_test(NAME alphapix_smart_tests COMMAND alphapix_smart_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(alphapix_preview_tests test_preview_tiles.c)
target_link_libraries(alphapix_preview_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_preview_tests)
alphapix_static_runtime(alphapix_preview_tests)
add_test(NAME alphapix_preview_tests COMMAND alphapix_preview_tests)

# Ficha 05: PCX, WBMP e PNM/PAM/PFM (leitura e gravação próprias).
add_executable(alphapix_legacy_formats_tests test_legacy_formats.c)
target_link_libraries(alphapix_legacy_formats_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_legacy_formats_tests)
alphapix_static_runtime(alphapix_legacy_formats_tests)
add_test(NAME alphapix_legacy_formats_tests COMMAND alphapix_legacy_formats_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Ficha 05, segunda leva: Radiance HDR, Pixar e Cineon/DPX (leitura e gravação próprias).
add_executable(alphapix_legacy_formats2_tests test_legacy_formats2.c)
target_link_libraries(alphapix_legacy_formats2_tests PRIVATE alphapix_editor)
alphapix_target(alphapix_legacy_formats2_tests)
alphapix_static_runtime(alphapix_legacy_formats2_tests)
add_test(NAME alphapix_legacy_formats2_tests COMMAND alphapix_legacy_formats2_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
