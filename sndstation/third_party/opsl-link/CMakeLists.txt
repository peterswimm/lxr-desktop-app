# opsl-link: LXR's end of the control-surface service (VENDORED.txt). No device
# code.
find_package(Threads REQUIRED)
add_library(opsl_link STATIC opsl_link.cpp)
target_include_directories(opsl_link PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(opsl_link PUBLIC cxx_std_17)
target_link_libraries(opsl_link PUBLIC Threads::Threads)
