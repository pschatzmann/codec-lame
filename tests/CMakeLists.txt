cmake_minimum_required(VERSION 3.16)

project(codec-lame-tests C CXX)

option(SANITIZE "Build with address and undefined behaviour sanitizer" OFF)
if (SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(.. liblame)

add_executable(test_encoder test_encoder.cpp)
target_compile_options(test_encoder PRIVATE -DUSE_DEFAULT_STDLIB)
target_link_libraries(test_encoder arduino_liblame m)

# the same sources built like for the ESP32, with a simulated allocator
file(GLOB_RECURSE LIB_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../src/*.c ${CMAKE_CURRENT_SOURCE_DIR}/../src/*.cpp)
add_executable(test_psram test_psram.cpp ${LIB_SRC})
target_include_directories(test_psram PRIVATE mocks ../src)
target_compile_options(test_psram PRIVATE -DESP_PLATFORM -DUSE_DEFAULT_STDLIB)
target_link_libraries(test_psram m)

enable_testing()
add_test(NAME encoder COMMAND test_encoder ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME psram COMMAND test_psram)
