# Shared executable setup for tests, runnable demos and benchmarks.
# An optional third argument selects a different library target.
function(nanosig_add_test_program name source)
    set(library nanosig::nanosig)
    if(ARGC GREATER 2)
        set(library "${ARGV2}")
    endif()
    add_executable(${name}
        ${source}
    )
    set_target_properties(${name} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
    target_link_libraries(${name} PRIVATE ${library})
    target_include_directories(${name} PRIVATE
        ${PROJECT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/test
    )
    nanosig_apply_private_warnings(${name})
    nanosig_apply_sanitizers(${name})

    add_test(
        NAME ${name}
        COMMAND ${name}
        WORKING_DIRECTORY "${PROJECT_BINARY_DIR}"
    )
endfunction()
