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
