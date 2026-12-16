# Bibliotecas de terceiros (versões e licenças em third_party/README.md).
# Os includes entram como SYSTEM: avisos de compilação delas não poluem o build.

add_library(openpixstudio_stb INTERFACE)
target_include_directories(openpixstudio_stb SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/stb)

