cmake_minimum_required(VERSION 3.20)
project(OS15 VERSION 1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build configuration" FORCE)
endif()

option(ENABLE_SANITIZERS "Instrument all targets with ASan and UBSan" OFF)
add_compile_definitions(_DEFAULT_SOURCE _DARWIN_C_SOURCE)
add_compile_options(-Wall -Wextra -Wpedantic)
add_compile_options($<$<CONFIG:Release>:-O2>)
if(ENABLE_SANITIZERS)
    add_compile_options(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

set(allocator_sources src/allocator.c src/first_fit.c src/buddy.c)
add_library(allocator STATIC ${allocator_sources})
target_include_directories(allocator PUBLIC include)

add_executable(benchmark src/benchmark.c)
target_link_libraries(benchmark PRIVATE allocator)
add_executable(demo tests/demo.c)
target_link_libraries(demo PRIVATE allocator)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_allocator tests/test.c)
    target_link_libraries(test_allocator PRIVATE allocator)
    add_test(NAME allocator_checks COMMAND test_allocator)
    add_test(NAME demo_checks COMMAND demo)
endif()

if(NOT ENABLE_SANITIZERS)
    add_custom_target(experiment
        COMMAND python3 scripts/experiment.py "$<TARGET_FILE:benchmark>"
        DEPENDS benchmark
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        VERBATIM)
endif()

add_custom_target(analyze
    COMMAND clang --analyze -Xanalyzer -analyzer-output=text -std=c11
            -Iinclude -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -Wall -Wextra -Wpedantic
            ${allocator_sources} src/benchmark.c tests/demo.c tests/test.c
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)
