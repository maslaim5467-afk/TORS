add_library(tors-format-raw12-r12a STATIC
    src/r12a.c
)
target_include_directories(tors-format-raw12-r12a
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_options(tors-format-raw12-r12a PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

# This comparison trial also invokes the earlier R12 prototype as a baseline.
add_executable(tors-format-raw12-r12a-synthetic-trial
    tools/synthetic_trial.c
)
target_link_libraries(tors-format-raw12-r12a-synthetic-trial
    PRIVATE tors_core tors-format-raw12-r12a
)
target_compile_options(tors-format-raw12-r12a-synthetic-trial PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
set_target_properties(tors-format-raw12-r12a-synthetic-trial PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin"
)

add_executable(tors-format-raw12-r12a-real-trial
    tools/real_raw_trial.c
)
target_include_directories(tors-format-raw12-r12a-real-trial
    PRIVATE ${ZSTD_INCLUDE_DIR}
)
target_link_libraries(tors-format-raw12-r12a-real-trial
    PRIVATE tors_core tors-format-raw12-r12a ZLIB::ZLIB ${ZSTD_LIBRARY}
)
target_compile_options(tors-format-raw12-r12a-real-trial PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
set_target_properties(tors-format-raw12-r12a-real-trial PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin"
)

if(TORS_BUILD_TESTS)
    add_executable(tors-format-raw12-r12a-tests
        tests/test_r12a.c
    )
    target_link_libraries(tors-format-raw12-r12a-tests
        PRIVATE tors_core tors-format-raw12-r12a
    )
    target_compile_options(tors-format-raw12-r12a-tests PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
    set_target_properties(tors-format-raw12-r12a-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin"
    )
    add_test(NAME tors-format-raw12-r12a-tests
        COMMAND tors-format-raw12-r12a-tests
    )
endif()
