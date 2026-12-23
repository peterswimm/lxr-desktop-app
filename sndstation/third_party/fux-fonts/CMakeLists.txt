cmake_minimum_required(VERSION 3.20)
project(fux_fonts VERSION 0.1.3 LANGUAGES CXX)

# Two ways in. An app copies this folder (third_party/fux-fonts/) and adds it
# after the sndstation SDK: add_subdirectory(third_party/fux-fonts), then links
# fux::fonts. Built on its own, it adds the SDK from SNDSTATION_DIR and builds
# its tests.

set(FUX_FONTS_TOP OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(FUX_FONTS_TOP ON)
    set(CMAKE_CXX_STANDARD 20)  # the SDK's
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(SNDSTATION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../sndstation" CACHE PATH "the sndstation source tree")
    if(NOT EXISTS "${SNDSTATION_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "No sndstation source tree at ${SNDSTATION_DIR}: pass -DSNDSTATION_DIR=...")
    endif()
    add_subdirectory(${SNDSTATION_DIR} ${CMAKE_CURRENT_BINARY_DIR}/sndstation EXCLUDE_FROM_ALL)
endif()

if(NOT TARGET sndstation::sndstation AND NOT TARGET sndstation)
    message(FATAL_ERROR "fux-fonts: add the sndstation SDK before this folder")
endif()

add_library(fux_fonts STATIC src/fonts.cpp src/font_picker.cpp)
add_library(fux::fonts ALIAS fux_fonts)
target_include_directories(fux_fonts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(fux_fonts PUBLIC cxx_std_17)
if(TARGET sndstation::sndstation)
    target_link_libraries(fux_fonts PUBLIC sndstation::sndstation)
else()
    target_link_libraries(fux_fonts PUBLIC sndstation)
endif()
# The json the SDK carries (nlohmann_json::nlohmann_json, which every SDK
# version defines); the SDK links it privately, so it is named here too.
if(NOT TARGET nlohmann_json::nlohmann_json)
    message(FATAL_ERROR "fux-fonts: the SDK did not define nlohmann_json::nlohmann_json")
endif()
target_link_libraries(fux_fonts PRIVATE nlohmann_json::nlohmann_json)

if(FUX_FONTS_TOP)
    enable_testing()
    # The faces the tests read: Atkinson, which the apps carry, kept here only
    # for the tests (tests/fonts/, SIL OFL 1.1), and the SDK's own fonts/,
    # which hold a JetBrains family that must never be listed and another that
    # must.
    foreach(t fonts picker)
        add_executable(test_${t} tests/test_${t}.cpp)
        target_link_libraries(test_${t} PRIVATE fux::fonts)
        target_compile_definitions(test_${t} PRIVATE
            FUX_TEST_ATKINSON="${CMAKE_CURRENT_SOURCE_DIR}/tests/fonts"
            FUX_TEST_SDK_FONTS="${SNDSTATION_DIR}/fonts")
        add_test(NAME ${t} COMMAND test_${t})
        set_tests_properties(${t} PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen")
    endforeach()
    add_executable(fux-fonts-list tools/fux_fonts_list.cpp)
    target_link_libraries(fux-fonts-list PRIVATE fux::fonts)
endif()
