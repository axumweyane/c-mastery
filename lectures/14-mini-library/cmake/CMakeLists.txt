cmake_minimum_required(VERSION 3.16)
project(numtools VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_compile_options(
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
    -Wnull-dereference -Wstrict-prototypes
)

# Library — STATIC + SHARED with the same source files.
add_library(numtools_static STATIC ../src/numtools.c)
set_target_properties(numtools_static PROPERTIES OUTPUT_NAME numtools)
target_include_directories(numtools_static PUBLIC ../include)

add_library(numtools_shared SHARED ../src/numtools.c)
set_target_properties(numtools_shared PROPERTIES
    OUTPUT_NAME numtools
    VERSION   ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
)
target_include_directories(numtools_shared PUBLIC ../include)

# Test
add_executable(test_numtools ../tests/test_numtools.c)
target_link_libraries(test_numtools PRIVATE numtools_static)

enable_testing()
add_test(NAME test_numtools COMMAND test_numtools)

# Example linking the shared one
add_executable(example ../examples/example.c)
target_link_libraries(example PRIVATE numtools_shared)
