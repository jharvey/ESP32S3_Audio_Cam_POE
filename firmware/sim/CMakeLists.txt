cmake_minimum_required(VERSION 3.21)
project(IntercomSim LANGUAGES CXX)

# Classroom intercom desktop simulator. Compiles the real firmware core
# (firmware/src/core, unchanged) and runs it on simulated hardware: PC audio or a
# synthetic talker, simulated room echo, UDP multicast as the network, PoE / Wi-Fi /
# battery switches, and the front panel drawn on screen.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(FW ${CMAKE_CURRENT_SOURCE_DIR}/.. ABSOLUTE)

# libopus for the Opus codec (R1.6), built from source so Windows and Linux use the same version.
include(FetchContent)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(opus GIT_REPOSITORY https://github.com/xiph/opus.git GIT_TAG v1.5.2 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(opus)

file(GLOB CORE_SRCS CONFIGURE_DEPENDS ${FW}/src/core/*.cpp ${FW}/src/core/rns/*.cpp)
add_library(ic_core STATIC ${CORE_SRCS})
target_include_directories(ic_core PUBLIC ${FW}/src/core)
target_link_libraries(ic_core PUBLIC opus)
# libsodium for the Reticulum relay (apt install libsodium-dev). Without it the relay builds but stays off.
find_path(SODIUM_INCLUDE sodium.h)
find_library(SODIUM_LIB sodium)
if(SODIUM_INCLUDE AND SODIUM_LIB)
    target_include_directories(ic_core PUBLIC ${SODIUM_INCLUDE})
    target_link_libraries(ic_core PUBLIC ${SODIUM_LIB})
endif()
find_package(Threads REQUIRED)
target_link_libraries(ic_core PUBLIC Threads::Threads)
target_compile_definitions(ic_core PUBLIC IC_HAVE_OPUS=1)
target_compile_options(ic_core PRIVATE -O2 -Wall -Wextra)

add_library(ic_simcommon STATIC common/RoomEcho.cpp common/TestVoice.cpp)
target_include_directories(ic_simcommon PUBLIC common)
target_compile_options(ic_simcommon PRIVATE -O2 -Wall)

add_executable(ic-selftest selftest/selftest.cpp ${FW}/src/board/Tm1637.cpp)
target_include_directories(ic-selftest PRIVATE ${FW}/src/board)
target_link_libraries(ic-selftest PRIVATE ic_core ic_simcommon)

# Chaos and fuzz tests (build with -fsanitize=address,undefined to get the most from them).
add_executable(ic-stress stress/stress.cpp)
target_link_libraries(ic-stress PRIVATE ic_core ic_simcommon)
target_compile_options(ic-stress PRIVATE -O2 -Wall)

add_executable(ic-netsim netsim/netsim.cpp)
target_link_libraries(ic-netsim PRIVATE ic_core)
target_compile_options(ic-netsim PRIVATE -O2)

find_package(Qt6 QUIET COMPONENTS Core Network Widgets)
if(Qt6_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/app/main.cpp)
    set(CMAKE_AUTOMOC ON)  # only the Qt apps need moc; the tests build without Qt (e.g. on Linux)
    add_executable(intercom-sim WIN32
        app/main.cpp
        app/SimUnit.cpp app/SimUnit.h
        app/SimWindow.cpp app/SimWindow.h
        app/SimWebServer.cpp app/SimWebServer.h
        app/WinAudio.cpp app/WinAudio.h)
    target_link_libraries(intercom-sim PRIVATE ic_core ic_simcommon Qt6::Core Qt6::Network Qt6::Widgets)
    if(WIN32)
        target_link_libraries(intercom-sim PRIVATE winmm)
    endif()

    # Office console: room grid, all-call / talk to a room, signed commands.
    add_executable(intercom-console WIN32
        console/main.cpp
        console/ConsoleWindow.cpp console/ConsoleWindow.h
        app/WinAudio.cpp app/WinAudio.h)
    target_include_directories(intercom-console PRIVATE app)
    target_link_libraries(intercom-console PRIVATE ic_core ic_simcommon Qt6::Core Qt6::Network Qt6::Widgets)
    if(WIN32)
        target_link_libraries(intercom-console PRIVATE winmm)
    endif()
endif()
