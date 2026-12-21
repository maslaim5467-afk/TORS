add_library(tors-format-png-research STATIC src/png_inspect.c)
target_include_directories(tors-format-png-research PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tors-format-png-research PUBLIC ZLIB::ZLIB)
target_compile_options(tors-format-png-research PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

add_library(tors-format-png-decoder STATIC src/png_decode.c)
target_include_directories(tors-format-png-decoder PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tors-format-png-decoder PUBLIC tors-format-png-research ZLIB::ZLIB)
target_compile_options(tors-format-png-decoder PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

add_library(tors-format-png-container STATIC src/png_container.c)
target_include_directories(tors-format-png-container PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tors-format-png-container PUBLIC tors-format-png-research ZLIB::ZLIB)
target_compile_options(tors-format-png-container PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

add_executable(tors-format-png-container-file tools/png_container_file.c)
target_link_libraries(tors-format-png-container-file PRIVATE tors-format-png-container)
target_compile_options(tors-format-png-container-file PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
set_target_properties(tors-format-png-container-file PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")

add_executable(tors-format-png-inspect tools/png_inspect.c)
target_link_libraries(tors-format-png-inspect PRIVATE tors-format-png-research)
target_compile_options(tors-format-png-inspect PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
set_target_properties(tors-format-png-inspect PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")

add_executable(tors-format-png-decode-file tools/png_decode_file.c)
target_link_libraries(tors-format-png-decode-file PRIVATE tors-format-png-decoder)
target_compile_options(tors-format-png-decode-file PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
set_target_properties(tors-format-png-decode-file PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")

add_executable(tors-format-png-decode-rgba8-file tools/png_decode_rgba8_file.c)
target_link_libraries(tors-format-png-decode-rgba8-file PRIVATE tors-format-png-decoder)
target_compile_options(tors-format-png-decode-rgba8-file PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
set_target_properties(tors-format-png-decode-rgba8-file PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")

add_executable(tors-format-png-decode-rgba16-file tools/png_decode_rgba16_file.c)
target_link_libraries(tors-format-png-decode-rgba16-file PRIVATE tors-format-png-decoder)
target_compile_options(tors-format-png-decode-rgba16-file PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
set_target_properties(tors-format-png-decode-rgba16-file PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")

if(TORS_BUILD_TESTS)
    add_executable(tors-format-png-tests tests/test_png_inspect.c)
    target_link_libraries(tors-format-png-tests PRIVATE tors-format-png-research)
    target_compile_options(tors-format-png-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    set_target_properties(tors-format-png-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
    add_test(NAME tors-format-png-tests COMMAND tors-format-png-tests)

    add_executable(tors-format-png-decoder-tests tests/test_png_decode.c)
    target_link_libraries(tors-format-png-decoder-tests PRIVATE tors-format-png-decoder)
    target_compile_options(tors-format-png-decoder-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    set_target_properties(tors-format-png-decoder-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
    add_test(NAME tors-format-png-decoder-tests COMMAND tors-format-png-decoder-tests)

    add_executable(tors-format-png-container-tests tests/test_png_container.c)
    target_link_libraries(tors-format-png-container-tests PRIVATE tors-format-png-container)
    target_compile_options(tors-format-png-container-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    set_target_properties(tors-format-png-container-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
    add_test(NAME tors-format-png-container-tests COMMAND tors-format-png-container-tests)

    add_test(NAME tors-format-png-reference-sample
        COMMAND tors-format-png-inspect "${PROJECT_SOURCE_DIR}/experiments/formats/png/corpus/archive-cc0.png")
endif()
