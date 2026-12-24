cmake_minimum_required(VERSION 3.21)

project(Ruby VERSION 1.0.0 DESCRIPTION "UCI chess engine" LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

set(RUBY_ARCH "native" CACHE STRING "Instruction set: native, avx2, sse42 or generic")
set_property(CACHE RUBY_ARCH PROPERTY STRINGS native avx2 sse42 generic)
option(RUBY_LTO "Link-time optimisation in Release builds" ON)
option(RUBY_STATIC "Link the runtime libraries statically" ON)
option(RUBY_BUILD_TESTS "Build the test suite" ${PROJECT_IS_TOP_LEVEL})
option(RUBY_BUILD_TOOLS "Build the match runner and tuning tools" ${PROJECT_IS_TOP_LEVEL})

find_package(Threads REQUIRED)
include(CheckCXXCompilerFlag)
include(CheckCXXSourceRuns)

add_library(ruby_options INTERFACE)
target_compile_features(ruby_options INTERFACE cxx_std_20)
target_link_libraries(ruby_options INTERFACE Threads::Threads)

if(MSVC)
  target_compile_options(ruby_options INTERFACE /W4 /permissive- /utf-8 /EHsc /wd4324)
  target_compile_definitions(ruby_options INTERFACE NOMINMAX _CRT_SECURE_NO_WARNINGS)
  if(RUBY_ARCH STREQUAL "native" OR RUBY_ARCH STREQUAL "avx2")
    target_compile_options(ruby_options INTERFACE /arch:AVX2)
    target_compile_definitions(ruby_options INTERFACE RUBY_USE_PEXT)
  endif()
  target_link_options(ruby_options INTERFACE /STACK:16777216)
else()
  target_compile_options(ruby_options INTERFACE -Wall -Wextra -Wshadow)
  if(RUBY_ARCH STREQUAL "native")
    target_compile_options(ruby_options INTERFACE -march=native)
    set(CMAKE_REQUIRED_FLAGS "-march=native -O2")
    check_cxx_source_runs("
      #include <immintrin.h>
      int main() { return __builtin_cpu_is(\"znver1\") || __builtin_cpu_is(\"znver2\") ||
                          _pext_u64(0xF0, 0xFF) != 0xF0; }" RUBY_FAST_PEXT)
    unset(CMAKE_REQUIRED_FLAGS)
    if(RUBY_FAST_PEXT)
      target_compile_definitions(ruby_options INTERFACE RUBY_USE_PEXT)
    endif()
  elseif(RUBY_ARCH STREQUAL "avx2")
    target_compile_options(ruby_options INTERFACE -march=x86-64-v3)
    target_compile_definitions(ruby_options INTERFACE RUBY_USE_PEXT)
  elseif(RUBY_ARCH STREQUAL "sse42")
    target_compile_options(ruby_options INTERFACE -march=x86-64-v2)
  endif()
  target_compile_options(ruby_options INTERFACE $<$<CONFIG:Release>:-O3>)
  if(MINGW)
    # GCC does not keep 32-byte stack alignment on Win64, so aligned AVX spills must be avoided.
    check_cxx_compiler_flag(-Wa,-muse-unaligned-vector-move RUBY_UNALIGNED_MOVES)
    if(RUBY_UNALIGNED_MOVES)
      target_compile_options(ruby_options INTERFACE -Wa,-muse-unaligned-vector-move)
    endif()
    target_link_options(ruby_options INTERFACE -Wl,--stack,16777216)
  endif()
  if(RUBY_STATIC AND (MINGW OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    target_link_options(ruby_options INTERFACE -static)
  endif()
endif()

if(RUBY_LTO)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT RUBY_IPO_AVAILABLE OUTPUT RUBY_IPO_MESSAGE LANGUAGES CXX)
  if(RUBY_IPO_AVAILABLE)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  endif()
endif()

file(GLOB RUBY_SOURCES CONFIGURE_DEPENDS
  src/chess/*.cpp src/engine/*.cpp src/protocols/*.cpp
  src/opening/*.cpp src/endgame/*.cpp src/neural/*.cpp)

set(RUBY_NETWORK "${PROJECT_SOURCE_DIR}/networks/ruby.nnue" CACHE FILEPATH
    "Network built into the executable; leave empty for none")
set(RUBY_NETWORK_SOURCE ${PROJECT_BINARY_DIR}/generated/embedded_network.cpp)
set(RUBY_NETWORK_SIZE 0)
set(RUBY_NETWORK_BYTES "0")
if(RUBY_NETWORK AND EXISTS "${RUBY_NETWORK}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${RUBY_NETWORK}")
  file(SIZE "${RUBY_NETWORK}" RUBY_NETWORK_SIZE)
  file(READ "${RUBY_NETWORK}" RUBY_NETWORK_BYTES HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," RUBY_NETWORK_BYTES "${RUBY_NETWORK_BYTES}")
  string(REGEX REPLACE "(0x[^x]*x[^x]*x[^x]*x[^x]*x[^x]*x[^x]*x[^x]*x..,)" "\\1\n"
         RUBY_NETWORK_BYTES "${RUBY_NETWORK_BYTES}")
endif()
file(CONFIGURE OUTPUT ${RUBY_NETWORK_SOURCE} @ONLY CONTENT
"#include <cstddef>
namespace ruby {
extern const unsigned char EmbeddedNetwork[];
extern const std::size_t EmbeddedNetworkSize;
const unsigned char EmbeddedNetwork[] = {
@RUBY_NETWORK_BYTES@
};
const std::size_t EmbeddedNetworkSize = @RUBY_NETWORK_SIZE@;
}
")

add_library(ruby_core STATIC ${RUBY_SOURCES} ${RUBY_NETWORK_SOURCE})
target_include_directories(ruby_core PUBLIC src)
target_link_libraries(ruby_core PUBLIC ruby_options)

add_executable(ruby src/main.cpp)
target_link_libraries(ruby PRIVATE ruby_core)
add_custom_command(TARGET ruby POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
                   ${PROJECT_SOURCE_DIR}/books/ruby.bin $<TARGET_FILE_DIR:ruby>)

if(RUBY_BUILD_TOOLS)
  add_executable(ruby_bench benchmarks/main.cpp)
  target_link_libraries(ruby_bench PRIVATE ruby_core)
  foreach(tool suite datagen tune train book)
    add_executable(ruby_${tool} tools/${tool}.cpp)
    target_link_libraries(ruby_${tool} PRIVATE ruby_core)
  endforeach()
  add_executable(ruby_match tools/match.cpp tools/uci_client.cpp)
  target_link_libraries(ruby_match PRIVATE ruby_core)
endif()

if(RUBY_BUILD_TESTS)
  enable_testing()
  file(GLOB RUBY_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
  add_executable(ruby_tests ${RUBY_TEST_SOURCES})
  target_link_libraries(ruby_tests PRIVATE ruby_core)
  foreach(source ${RUBY_TEST_SOURCES})
    get_filename_component(group ${source} NAME)
    if(group MATCHES "_tests")
      add_test(NAME ${group} COMMAND ruby_tests ${group})
    endif()
  endforeach()
endif()
