# Host tests for the Reticulum transport core (firmware/src/core/rns). Separate from the main sim build.
#   cmake -S firmware/sim/rns_test -B build-rns -DSODIUM_ROOT=/path/to/libsodium/prefix
#   cmake --build build-rns && build-rns/rns-test
# Without SODIUM_ROOT it looks for libsodium with pkg-config.
cmake_minimum_required(VERSION 3.16)
project(RnsTest LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(FW ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)

set(SODIUM_ROOT "" CACHE PATH "libsodium install prefix")
add_library(sodium_dep INTERFACE)
if(SODIUM_ROOT)
    target_include_directories(sodium_dep INTERFACE ${SODIUM_ROOT}/include)
    target_link_libraries(sodium_dep INTERFACE ${SODIUM_ROOT}/lib/libsodium.a)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
    target_link_libraries(sodium_dep INTERFACE PkgConfig::SODIUM)
endif()

file(GLOB RNS_SRCS CONFIGURE_DEPENDS ${FW}/src/core/rns/*.cpp)
add_library(rns_core STATIC ${RNS_SRCS})
target_include_directories(rns_core PUBLIC ${FW}/src/core)
target_link_libraries(rns_core PUBLIC sodium_dep)
target_compile_options(rns_core PRIVATE -O2 -Wall -Wextra)

add_executable(rns-test rns_test.cpp)
target_link_libraries(rns-test PRIVATE rns_core)
target_compile_options(rns-test PRIVATE -O1 -Wall)

# Bridge for the interop test: our Transport between two UDP "radio cells".
add_executable(rns-bridge rns_bridge.cpp)
target_link_libraries(rns-bridge PRIVATE rns_core)
target_compile_options(rns-bridge PRIVATE -O2 -Wall)

# The office's LXMF address: unit tests, and the bridge for the interop test against Python LXMF.
add_executable(lxmf-test lxmf_test.cpp)
target_link_libraries(lxmf-test PRIVATE rns_core)
target_compile_options(lxmf-test PRIVATE -O1 -Wall)
add_executable(lxmf-bridge lxmf_bridge.cpp)
target_link_libraries(lxmf-bridge PRIVATE rns_core)
target_compile_options(lxmf-bridge PRIVATE -O2 -Wall)
