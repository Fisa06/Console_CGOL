cmake_minimum_required(VERSION 3.20)
project(Console_CGOL C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(Console_CGOL)
target_sources(Console_CGOL PRIVATE
    main.c
    world.c
    console_controls.c
    simulation.c
    render.c
    app_config.h
    app_types.h
    world.h
    console_controls.h
    simulation.h
    render.h
)

add_executable(Console_CGOL_tests)
target_sources(Console_CGOL_tests PRIVATE
    tests/test_world.c
    world.c
    app_config.h
    app_types.h
    world.h
)

if(MSVC)
    target_compile_options(Console_CGOL PRIVATE /W4)
    target_compile_options(Console_CGOL_tests PRIVATE /W4)
else()
    target_compile_options(Console_CGOL PRIVATE -Wall -Wextra -pedantic)
    target_compile_options(Console_CGOL_tests PRIVATE -Wall -Wextra -pedantic)
endif()

enable_testing()
add_test(NAME world_tests COMMAND Console_CGOL_tests)
