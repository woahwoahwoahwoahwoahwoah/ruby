cmake_minimum_required(VERSION 3.26)
project(maia LANGUAGES CXX)

# Plays with the published Maia-3 models. A program of its own, spoken to over UCI.

set(MAIA_RUNTIME_DIR "" CACHE PATH "The unpacked package Microsoft.ML.OnnxRuntime.DirectML")
set(MAIA_DIRECTML_DIR "" CACHE PATH "The unpacked package Microsoft.AI.DirectML")
set(MAIA_MODELS_DIR "" CACHE PATH "The folder with the published models")
option(MAIA_TESTS "Build the checks" OFF)

add_library(maia_core STATIC
    src/board.cpp
    src/checkpoint.cpp
    src/network.cpp
    src/player.cpp
    src/uci.cpp
)
target_compile_features(maia_core PUBLIC cxx_std_20)
target_include_directories(maia_core PUBLIC src)
target_include_directories(maia_core SYSTEM PUBLIC
    "${MAIA_RUNTIME_DIR}/build/native/include"
    "${MAIA_DIRECTML_DIR}/include"
)
target_compile_definitions(maia_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_compile_options(maia_core PUBLIC /W4 /utf-8 /permissive-)
target_link_libraries(maia_core PUBLIC "${MAIA_RUNTIME_DIR}/runtimes/win-x64/native/onnxruntime.lib" dxgi)

add_executable(maia src/main.cpp)
target_link_libraries(maia PRIVATE maia_core)
set(targets maia_core maia)

# What the program needs beside it, and an archive of its source code to pass on with it, as its license asks.
set(beside "$<TARGET_FILE_DIR:maia>")
add_custom_command(TARGET maia POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${beside}/models"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${MAIA_RUNTIME_DIR}/runtimes/win-x64/native/onnxruntime.dll" "${MAIA_DIRECTML_DIR}/bin/x64-win/DirectML.dll"
        "${beside}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${MAIA_MODELS_DIR}/maia3-5m.pt" "${MAIA_MODELS_DIR}/maia3-23m.pt" "${MAIA_MODELS_DIR}/maia3-79m.pt" "${beside}/models"
    COMMAND ${CMAKE_COMMAND} -E tar cf "${CMAKE_CURRENT_BINARY_DIR}/maia-3-source.zip" --format=zip --
        CMakeLists.txt LICENSE.txt README.md src tests
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM
)

if(MAIA_TESTS)
    add_executable(maia_check tests/check.cpp)
    target_link_libraries(maia_check PRIVATE maia_core)
    list(APPEND targets maia_check)
endif()

set_target_properties(${targets} PROPERTIES
    CXX_EXTENSIONS OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
