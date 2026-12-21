cmake_minimum_required(VERSION 3.16)
project(TORS VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(TORS_BUILD_TESTS "Build TORS unit tests" ON)

find_package(CURL REQUIRED)
find_package(ZLIB REQUIRED)
find_path(ZSTD_INCLUDE_DIR zstd.h)
find_library(ZSTD_LIBRARY NAMES zstd)
if(NOT ZSTD_INCLUDE_DIR OR NOT ZSTD_LIBRARY)
    message(FATAL_ERROR "Zstandard development files are required")
endif()

add_library(tors_core STATIC
    src/tors_core.c
    src/tors_r12.c
    src/tors_r12a.c
    src/tors_jp.c
    src/tors_jp_jpeg.c
)
target_include_directories(tors_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_options(tors_core PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

add_executable(tors-lab
    tools/tors_lab.c
)

add_executable(tors-r12a-trial tools/tors_r12a_trial.c)
target_link_libraries(tors-r12a-trial PRIVATE tors_core)
target_compile_options(tors-r12a-trial PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

add_executable(tors-r12a-raw-trial tools/tors_r12a_raw_trial.c)
target_include_directories(tors-r12a-raw-trial PRIVATE ${ZSTD_INCLUDE_DIR})
target_link_libraries(tors-r12a-raw-trial PRIVATE tors_core ZLIB::ZLIB ${ZSTD_LIBRARY})
target_compile_options(tors-r12a-raw-trial PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

target_link_libraries(tors-lab PRIVATE tors_core)

add_executable(tors-image-trial
    tools/tors_image_trial.c
)
target_link_libraries(tors-image-trial PRIVATE CURL::libcurl ZLIB::ZLIB)
target_compile_options(tors-image-trial PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
target_compile_options(tors-lab PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

add_executable(tors-jpeg-trial tools/tors_jpeg_trial.c)

add_executable(tors-jp-jpeg-file-trial tools/tors_jp_jpeg_file_trial.c)
target_link_libraries(tors-jp-jpeg-file-trial PRIVATE tors_core)
target_compile_options(tors-jp-jpeg-file-trial PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
target_link_libraries(tors-jpeg-trial PRIVATE CURL::libcurl)
target_compile_options(tors-jpeg-trial PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

if(TORS_BUILD_TESTS)
    enable_testing()
    add_executable(tors-core-tests tests/test_core.c)
    target_link_libraries(tors-core-tests PRIVATE tors_core)
    target_compile_options(tors-core-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    add_test(NAME tors-core-tests COMMAND tors-core-tests)

    add_executable(tors-r12-tests tests/test_r12.c)
    target_link_libraries(tors-r12-tests PRIVATE tors_core)
    target_compile_options(tors-r12-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    add_test(NAME tors-r12-tests COMMAND tors-r12-tests)

    add_executable(tors-r12a-tests tests/test_r12a.c)
    target_link_libraries(tors-r12a-tests PRIVATE tors_core)
    target_compile_options(tors-r12a-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    add_test(NAME tors-r12a-tests COMMAND tors-r12a-tests)

    add_executable(tors-jp-tests tests/test_jp.c)
    target_link_libraries(tors-jp-tests PRIVATE tors_core)
    target_compile_options(tors-jp-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    add_test(NAME tors-jp-tests COMMAND tors-jp-tests)

    add_executable(tors-jp-jpeg-tests tests/test_jp_jpeg.c)
    target_link_libraries(tors-jp-jpeg-tests PRIVATE tors_core)
    target_compile_options(tors-jp-jpeg-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    add_test(NAME tors-jp-jpeg-tests COMMAND tors-jp-jpeg-tests)
endif()
