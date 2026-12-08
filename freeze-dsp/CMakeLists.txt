cmake_minimum_required(VERSION 3.16)
project(IceCrystalFreezeDSP VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

add_library(freeze_dsp STATIC
  src/FreezeEngine.cpp
)
target_include_directories(freeze_dsp PUBLIC include)
target_compile_options(freeze_dsp PRIVATE
  $<$<CXX_COMPILER_ID:AppleClang,Clang,GNU>:-Wall -Wextra -Wpedantic>
)

add_executable(freeze_tests tests/test_freeze.cpp)
target_link_libraries(freeze_tests PRIVATE freeze_dsp)

add_executable(freeze_render tools/render_freeze.cpp)
add_executable(bench_freeze tools/bench_freeze.cpp)
target_link_libraries(freeze_render PRIVATE freeze_dsp)
target_link_libraries(bench_freeze PRIVATE freeze_dsp)

enable_testing()
add_test(NAME freeze_tests COMMAND freeze_tests)
