# opsl_drumpad: the Maschine Mikro MK2, the Stream Deck + and the Launchkey Mini MK4 25 as a drum
# machine's panel (drumpad.h).
# An app adds this directory and links opsl_drumpad.
cmake_minimum_required(VERSION 3.16)
project(opsl_drumpad LANGUAGES CXX)

add_library(opsl_drumpad STATIC drumpad.cpp deck.cpp drumpad_c.cpp layout.cpp launchkey.cpp launchkey_unit.cpp)
target_include_directories(opsl_drumpad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(opsl_drumpad PUBLIC cxx_std_17)

find_package(Threads REQUIRED)
target_link_libraries(opsl_drumpad PUBLIC Threads::Threads)
if(APPLE)
    target_sources(opsl_drumpad PRIVATE hid_mac.cpp midi_mac.cpp)
    target_link_libraries(opsl_drumpad PUBLIC "-framework IOKit" "-framework CoreFoundation"
                                              "-framework CoreMIDI")
else()
    target_sources(opsl_drumpad PRIVATE hid_linux.cpp midi_linux.cpp)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_executable(drumpad_example example.cpp)
    target_link_libraries(drumpad_example PRIVATE opsl_drumpad)
    add_executable(test_drumpad tests/test_drumpad.cpp)
    target_link_libraries(test_drumpad PRIVATE opsl_drumpad)
    add_test(NAME test_drumpad COMMAND test_drumpad)
    add_executable(test_launchkey tests/test_launchkey.cpp)
    target_link_libraries(test_launchkey PRIVATE opsl_drumpad)
    add_test(NAME test_launchkey COMMAND test_launchkey)
endif()
