cmake_minimum_required(VERSION 3.22)

project(Barline VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BARLINE_BUILD_APP   "Compila o app com JUCE (precisa baixar o JUCE)" ON)
option(BARLINE_BUILD_TESTS "Compila o CLI e os testes do núcleo" ON)

# --- núcleo de áudio: C++ puro, sem JUCE (testável em qualquer plataforma) ---------------
add_library(barline_core STATIC
    Source/Core/Alignment.cpp
    Source/Core/FolderChecks.cpp
    Source/Core/Sha256.cpp
    Source/Core/WavScan.cpp
)
target_include_directories(barline_core PUBLIC Source)
target_compile_features(barline_core PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(barline_core PRIVATE /W4)
else()
    target_compile_options(barline_core PRIVATE -Wall -Wextra)
endif()

if(BARLINE_BUILD_TESTS)
    enable_testing()
    add_executable(barline_check Source/Cli/check_main.cpp)
    target_link_libraries(barline_check PRIVATE barline_core)

    add_executable(barline_core_tests Tests/core_tests.cpp)
    target_link_libraries(barline_core_tests PRIVATE barline_core)
    # precisa de: python tools/make_test_folders.py && python tools/export_expected.py
    add_test(NAME core_vs_gabarito
             COMMAND barline_core_tests ${CMAKE_SOURCE_DIR}/test_data/synthetic)
endif()

# --- app (JUCE) ---------------------------------------------------------------------------
if(BARLINE_BUILD_APP)
    # Versão do JUCE fixada por tag para o build ser reproduzível.
    # Para trocar: cmake -S . -B build -DBARLINE_JUCE_TAG=<tag>
    set(BARLINE_JUCE_TAG "8.0.15" CACHE STRING "Tag do JUCE usada pelo Barline")

    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${BARLINE_JUCE_TAG}
        GIT_SHALLOW    ON
    )
    FetchContent_MakeAvailable(JUCE)

    juce_add_gui_app(Barline
        PRODUCT_NAME "Barline"
        COMPANY_NAME "Barline"
        VERSION      ${PROJECT_VERSION}
    )

    target_sources(Barline PRIVATE
        Source/Main.cpp
    )

    target_compile_definitions(Barline PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Barline,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Barline,JUCE_VERSION>"
    )

    target_link_libraries(Barline
        PRIVATE
            barline_core
            juce::juce_gui_basics
            juce::juce_audio_basics
            juce::juce_audio_formats
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags
    )
endif()
