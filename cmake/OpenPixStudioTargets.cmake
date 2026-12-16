# Funções comuns aos alvos do OpenPix Studio.

# Avisos rígidos só no código do projeto. Bibliotecas de terceiros entram como
# SYSTEM (third_party/CMakeLists.txt), então os avisos delas não aparecem.
function(openpixstudio_target target)
    target_compile_features(${target} PUBLIC c_std_11)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /D_CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wshadow -Wpointer-arith -Wstrict-prototypes -Wmissing-prototypes
            -Wno-unused-parameter)
        if(OPENPIXSTUDIO_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# Fonte de terceiros compilada dentro de um alvo nosso (ex.: implementação do stb).
function(openpixstudio_quiet_source source)
    if(MSVC)
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "/w")
    else()
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "-w")
    endif()
endfunction()

# Executável autossuficiente no MinGW (sem DLLs do compilador ao lado).
function(openpixstudio_static_runtime target)
    if(MINGW)
        target_link_options(${target} PRIVATE -static)
    endif()
endfunction()

# OpenMP nos laços de pixels.
function(openpixstudio_openmp target)
    if(NOT OPENPIXSTUDIO_OPENMP)
        return()
    endif()
    if(MINGW)
        # Ligação pelo nome: com -static o GCC escolhe libgomp.a (o FindOpenMP fixaria
        # a biblioteca de importação da DLL). A libgomp estática precisa de libdl.
        target_compile_options(${target} PUBLIC -fopenmp)
        target_link_libraries(${target} PUBLIC gomp dl pthread)
    else()
        # AppleClang não traz OpenMP: a libomp do Homebrew, quando instalada, é
        # encontrada pela dica abaixo. Sem ela o motor roda numa thread só.
        if(APPLE AND NOT DEFINED OpenMP_ROOT)
            execute_process(COMMAND brew --prefix libomp
                OUTPUT_VARIABLE openpixstudio_libomp OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
            if(openpixstudio_libomp AND EXISTS "${openpixstudio_libomp}")
                set(OpenMP_ROOT "${openpixstudio_libomp}")
            endif()
        endif()
        find_package(OpenMP)
        if(OpenMP_C_FOUND)
            target_link_libraries(${target} PUBLIC OpenMP::OpenMP_C)
        else()
            message(STATUS "OpenMP não encontrado: processamento em uma thread")
        endif()
    endif()
endfunction()
