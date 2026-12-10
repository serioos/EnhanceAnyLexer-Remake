cmake_minimum_required(VERSION 3.16)
cmake_policy(SET CMP0091 NEW)

project(EnhanceAnyLexer VERSION 2.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link MSVC CRT statically (/MT) so the DLL needs no VC++ Redistributable
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_library(eal_core STATIC
    src/config.cpp
    src/fast_scanner.cpp
    src/plugin_engine.cpp
    src/scintilla_bridge.cpp
)
target_include_directories(eal_core PUBLIC include)

if(MSVC)
    target_compile_definitions(eal_core PUBLIC UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_compile_options(eal_core PRIVATE
        /W4 /permissive-
        $<$<NOT:$<CONFIG:Debug>>:/O2 /GL>
    )
    target_link_options(eal_core INTERFACE
        $<$<NOT:$<CONFIG:Debug>>:/LTCG>
    )
else()
    target_compile_options(eal_core PRIVATE
        -Wall -Wextra -Wpedantic
        $<$<NOT:$<CONFIG:Debug>>:-O3>
    )
endif()

if(WIN32)
    add_library(EnhanceAnyLexer SHARED
        src/notepadpp_bridge.cpp
        src/dll_main.cpp
        src/enhance_any_lexer.rc
    )
    target_link_libraries(EnhanceAnyLexer PRIVATE eal_core user32 kernel32)
    set_target_properties(EnhanceAnyLexer PROPERTIES
        PREFIX ""
        OUTPUT_NAME "EnhanceAnyLexer"
    )
    if(MSVC)
        target_compile_options(EnhanceAnyLexer PRIVATE
            /W4 /permissive-
            $<$<NOT:$<CONFIG:Debug>>:/O2 /GL>
        )
        target_link_options(EnhanceAnyLexer PRIVATE
            $<$<NOT:$<CONFIG:Debug>>:/LTCG /OPT:REF /OPT:ICF>
        )
    elseif(MINGW)
        target_compile_definitions(EnhanceAnyLexer PRIVATE UNICODE _UNICODE)
        target_link_options(EnhanceAnyLexer PRIVATE
            -static-libgcc -static-libstdc++ -Wl,--gc-sections -s)
    endif()
endif()

option(EAL_BUILD_TESTS "Build unit tests and benchmarks" ON)
if(EAL_BUILD_TESTS)
    add_executable(eal_tests tests/test_suite.cpp)
    target_link_libraries(eal_tests PRIVATE eal_core)

    add_executable(eal_bench tests/benchmark.cpp)
    target_link_libraries(eal_bench PRIVATE eal_core)
endif()
