cmake_minimum_required(VERSION 3.20)

# macOS: o mesmo piso do Info.plist do pacote (tools/openpixstudio.spec). Antes de project(),
# que é quando o CMake fixa o alvo de implantação.
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Versão mínima do macOS")
endif()

project(OpenPixStudio VERSION 0.22.0 DESCRIPTION "Editor de imagens: motor C e interface Qt" LANGUAGES C)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use a separate build directory; tools/openpixstudio.py keeps generated files outside the source tree.")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo de build" FORCE)
endif()

option(OPENPIXSTUDIO_BUILD_BRIDGE "Compila a biblioteca compartilhada usada pela interface Qt" ON)
option(OPENPIXSTUDIO_BUILD_TESTS "Compila os testes" ON)
option(OPENPIXSTUDIO_OPENMP "Paraleliza os laços de pixels com OpenMP" ON)
option(OPENPIXSTUDIO_WERROR "Trata avisos como erros" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(OpenPixStudioTargets)

# The normal desktop path is core -> io -> editor -> bridge -> Qt (ui/).
if(OPENPIXSTUDIO_BUILD_BRIDGE AND NOT WIN32)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()
add_subdirectory(third_party)
add_subdirectory(src/core)
add_subdirectory(src/io)
add_subdirectory(src/editor)
if(OPENPIXSTUDIO_BUILD_BRIDGE)
    add_subdirectory(src/bridge)
endif()

if(OPENPIXSTUDIO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
