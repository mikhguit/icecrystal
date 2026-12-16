# A host of NeuralAmpModelerCore that runs A2 models on this repository's
# engine, and a check that it does.
#
#   cmake -S adapters/nam-core/example -B build -DCORE=/path/to/NeuralAmpModelerCore
#   cmake --build build
#   build/a2_host capture.nam
#
# CORE is a checkout of NeuralAmpModelerCore 0.7.0 or later, with its
# submodules. capture.nam is an A2 capture as TONE3000 distributes it.
cmake_minimum_required(VERSION 3.15)
project(a2_host LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT EXISTS "${CORE}/NAM/standard/a2/model.h")
	message(FATAL_ERROR "Set CORE to a NeuralAmpModelerCore checkout that has NAM/standard/a2/model.h")
endif()

# This repository: the engine and its NeuralAmpModelerCore adapter.
add_subdirectory(../../.. nam-a2-engine)

# NeuralAmpModelerCore, built into the host the way a plugin builds it.
file(GLOB CORE_SOURCES "${CORE}/NAM/*.cpp" "${CORE}/NAM/*/*.cpp" "${CORE}/NAM/*/*/*.cpp")
add_executable(a2_host a2_host.cpp ${CORE_SOURCES})
target_include_directories(a2_host PRIVATE "${CORE}" "${CORE}/Dependencies/eigen" "${CORE}/Dependencies/nlohmann")
target_compile_definitions(a2_host PRIVATE NAM_ENABLE_A2_FAST)
target_link_libraries(a2_host PRIVATE nam_a2::nam_core)
