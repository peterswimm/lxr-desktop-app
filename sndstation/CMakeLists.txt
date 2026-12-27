# LXR as a sndstation app: the handheld build of the LXR port in native/.
#
#   cmake -S sndstation -B sndstation/build -DSNDSTATION_DIR=/path/to/sndstation
#   cmake --build sndstation/build -j4
#   ./sndstation/build/lxr
#
# The sndstation platform is built from its source tree alongside, as every sndstation
# app is (its examples/hello). On a handheld, or for one, see README.md.
cmake_minimum_required(VERSION 3.16)
project(lxr VERSION 0.2.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(SNDSTATION_DIR "" CACHE PATH "the sndstation source tree")
if (NOT TARGET sndstation::sndstation)
    if (NOT SNDSTATION_DIR OR NOT EXISTS "${SNDSTATION_DIR}/include/sndstation/sndstation.h")
        message(FATAL_ERROR "Point -DSNDSTATION_DIR= at a sndstation checkout (with its submodules)")
    endif()
    add_subdirectory(${SNDSTATION_DIR} ${CMAKE_CURRENT_BINARY_DIR}/sndstation EXCLUDE_FROM_ALL)
endif()

# The LXR engine, sequencer and instrument, from native/: the same code as the plugins.
# It emulates the firmware's float32 arithmetic with doubles, so no fused multiply-adds
# and no fast math (aarch64 GCC contracts into FMAs by default).
set(LXR_NATIVE ${CMAKE_CURRENT_SOURCE_DIR}/../native)
add_library(lxr-core STATIC ${LXR_NATIVE}/core/LxrInstrument.cpp)
target_include_directories(lxr-core PUBLIC ${LXR_NATIVE}/core ${LXR_NATIVE}/generated)
target_compile_options(lxr-core PUBLIC -ffp-contract=off -fno-fast-math)

# The typeface: Fux Capacity's faces, Atkinson Hyperlegible Next Regular and ExtraBold and
# Atkinson Hyperlegible Mono, unmodified static TrueType files with their licenses (SIL OFL
# 1.1), as toilville-design's Brand/UDG/fonts carries them and oplsdt ships them. The app
# draws in nothing else; see src/Fonts.hpp. Checked here, so a changed file is a failed
# configure, not a new look.
set(LXR_FONT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/fonts)
set(LXR_FONT_FILES AtkinsonHyperlegibleNext-Regular.ttf AtkinsonHyperlegibleNext-ExtraBold.ttf
    AtkinsonHyperlegibleMono-Regular.ttf OFL-AtkinsonHyperlegibleNext.txt OFL-AtkinsonHyperlegibleMono.txt)
set(LXR_FONT_SHA256_AtkinsonHyperlegibleNext-Regular.ttf 88ed5c31a71584c7772963b02d04bef1eb7e3d2e9c8b9cb204339b1f82cf432c)
set(LXR_FONT_SHA256_AtkinsonHyperlegibleNext-ExtraBold.ttf 445281bbc922d68229fe17d6b57f94d9b6ef66cf65017d0b1e14c3cfe5db4794)
set(LXR_FONT_SHA256_AtkinsonHyperlegibleMono-Regular.ttf 2c9a7b9fabebd5c746a808d8a1ef2f52e618850caad6ec4fd9f5c48f56e1c1af)
set(LXR_FONT_SHA256_OFL-AtkinsonHyperlegibleNext.txt aca6a428580965d2297d1b718042dd427c2a9443ece3b0d02d758e161e0c4030)
set(LXR_FONT_SHA256_OFL-AtkinsonHyperlegibleMono.txt 1ebb31cf7393164f20d10c1d48406cddb5314feff8465531cf1e4ba37e9dd740)
foreach (f ${LXR_FONT_FILES})
    file(SHA256 ${LXR_FONT_DIR}/${f} sum)
    if (NOT sum STREQUAL LXR_FONT_SHA256_${f})
        message(FATAL_ERROR "fonts/${f} is not the Fux Capacity file it should be (SHA-256 ${sum})")
    endif()
endforeach()

# The faces and the Font list: fux-capacity/fux-fonts, copied at the version its
# VERSION names
add_subdirectory(third_party/fux-fonts EXCLUDE_FROM_ALL)

# The address of the manual: LXR's page on the Fux Capacity site, which is built from
# the handheld section of native/README.md at each release. The ABOUT
# screen's QR and the address it prints (src/AboutQr.hpp) are made from it by
# tools/about-qr.py, and the lxr-about-qr test stops when they differ. The version
# ABOUT shows is the package's when make-deb.sh builds, else the project's.
set(LXR_MANUAL_URL "https://fuxcapacity.com/lxr/")
set(LXR_PACKAGE_VERSION "${PROJECT_VERSION}" CACHE STRING "the version the ABOUT screen shows")

# The control surfaces, through the OPSL service (third_party/opsl-link, a copy
# from Toilville/opsl at the commit its VENDORED.txt names).
add_subdirectory(third_party/opsl-link EXCLUDE_FROM_ALL)

add_library(lxr-app STATIC src/Engine.cpp src/Pages.cpp src/Session.cpp src/Starter.cpp src/Projects.cpp
            src/Saver.cpp src/App.cpp src/Fonts.cpp
            src/Surfaces.cpp)
target_include_directories(lxr-app PUBLIC src)
target_link_libraries(lxr-app PUBLIC lxr-core sndstation::sndstation fux::fonts opsl_link)
target_compile_options(lxr-app PRIVATE -Wall -Wextra)
target_compile_definitions(lxr-app PRIVATE LXR_SOURCE_FONT_DIR="${LXR_FONT_DIR}"
                           LXR_VERSION="${LXR_PACKAGE_VERSION}")

add_executable(lxr src/main.cpp)
target_link_libraries(lxr PRIVATE lxr-app nlohmann_json::nlohmann_json)
target_compile_options(lxr PRIVATE -Wall -Wextra)

option(LXR_SNDSTATION_TESTS "Build the tests" ON)
if (LXR_SNDSTATION_TESTS)
    enable_testing()
    add_executable(test_lxr_sndstation tests/test_lxr_sndstation.cpp)
    target_link_libraries(test_lxr_sndstation PRIVATE lxr-app)
    add_test(NAME lxr-engine COMMAND test_lxr_sndstation)
    add_executable(test_lxr_controls tests/test_lxr_controls.cpp)
    target_link_libraries(test_lxr_controls PRIVATE lxr-app)
    add_test(NAME lxr-controls COMMAND test_lxr_controls)
    add_executable(test_lxr_projects tests/test_lxr_projects.cpp)
    target_link_libraries(test_lxr_projects PRIVATE lxr-app)
    add_test(NAME lxr-projects COMMAND test_lxr_projects)
    add_executable(test_lxr_surfaces tests/test_lxr_surfaces.cpp)
    target_link_libraries(test_lxr_surfaces PRIVATE lxr-app)
    add_test(NAME lxr-surfaces COMMAND test_lxr_surfaces)
    # No surface driver or device name: the OPSL service owns the surfaces
    # (tests/no_devices.cmake), and its control, a source that names one.
    add_test(NAME lxr-no-devices COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR}
             -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/no_devices.cmake)
    string(CONCAT device "Launch" "key")   # in halves: this file is scanned too
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/control/device_named/src/panel.cpp "// opens a ${device}\n")
    add_test(NAME lxr-control-device-named
             COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_BINARY_DIR}/control/device_named
             -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/no_devices.cmake)
    set_tests_properties(lxr-control-device-named PROPERTIES WILL_FAIL TRUE)
    add_test(NAME lxr-shots
            COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:lxr> -DDIR=${CMAKE_CURRENT_BINARY_DIR}/shots
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/shots.cmake)
    # a family picked in the Font list, from the shared user folder, is drawn in
    add_test(NAME lxr-font-chosen
            COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:lxr> -DDIR=${CMAKE_CURRENT_BINARY_DIR}/font-chosen
                    -DPICK=${SNDSTATION_DIR}/fonts/PressStart2P-Regular.ttf
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/shots.cmake)
    # the ABOUT screen's QR is the manual's address, and a QR's shape
    find_package(Python3 COMPONENTS Interpreter)
    if (Python3_FOUND)
        add_test(NAME lxr-about-qr COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/about-qr.py --check)
        # The app and the control-surface service's protocol, the service a
        # stand-in: what it says of itself, and what it does with what it is told.
        add_test(NAME lxr-link COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/surfaces.py
                 $<TARGET_FILE:lxr>)
    endif()
    # The same with the real service and fake surfaces, where an opsl checkout is
    # given.
    set(LXR_OPSL_DIR "" CACHE PATH "an opsl checkout, for the test against opsld")
    if (LXR_OPSL_DIR)
        add_subdirectory(${LXR_OPSL_DIR}/drivers/opsld ${CMAKE_CURRENT_BINARY_DIR}/opsld EXCLUDE_FROM_ALL)
        add_executable(test_opsld_e2e tests/test_opsld_e2e.cpp)
        target_include_directories(test_opsld_e2e PRIVATE ${LXR_OPSL_DIR}/drivers/opsld/tests)
        target_compile_definitions(test_opsld_e2e PRIVATE OPSL_ROOT="${LXR_OPSL_DIR}")
        target_link_libraries(test_opsld_e2e PRIVATE opsld_core lxr-app)
        add_test(NAME lxr-opsld-e2e COMMAND test_opsld_e2e $<TARGET_FILE:lxr>)
    endif()
    # every screen the app draws has its picture in docs/shots/ and its section in the
    # manual, native/README.md
    add_test(NAME lxr-docs
            COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/docs.cmake)
    # without its faces the app refuses to start, rather than draw in another face
    add_test(NAME lxr-no-fonts
            COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:lxr> -DDIR=${CMAKE_CURRENT_BINARY_DIR}/no-fonts
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/no-fonts.cmake)
    # quitting ends the app with 0 and its session saved, not in std::terminate: on
    # Linux, where the platform's MIDI runs a thread of its own (GNU timeout sends the quit)
    find_program(LXR_TIMEOUT timeout)
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND LXR_TIMEOUT)
        add_test(NAME lxr-quit
                COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:lxr> -DDIR=${CMAKE_CURRENT_BINARY_DIR}/quit
                        -DTIMEOUT=${LXR_TIMEOUT} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/quit.cmake)
    endif()
endif()

include(GNUInstallDirs)
install(TARGETS lxr RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES lxr.json DESTINATION share/sndstation/apps)
# beside bin/, where src/Fonts.cpp looks: <bin>/../share/lxr/fonts
list(TRANSFORM LXR_FONT_FILES PREPEND ${LXR_FONT_DIR}/ OUTPUT_VARIABLE LXR_FONT_PATHS)
install(FILES ${LXR_FONT_PATHS} DESTINATION share/lxr/fonts)
