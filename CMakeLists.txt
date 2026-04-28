cmake_minimum_required(VERSION 3.20)
project(Console_CGOL C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(Console_CGOL_Console)
target_sources(Console_CGOL_Console PRIVATE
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

add_executable(Console_CGOL)
target_sources(Console_CGOL PRIVATE
    graphics_main.c
    world.c
    console_controls.c
    simulation.c
    app_config.h
    app_types.h
    world.h
    console_controls.h
    simulation.h
)
target_link_libraries(Console_CGOL PRIVATE d3d11 dxgi d3dcompiler uuid user32 gdi32)
