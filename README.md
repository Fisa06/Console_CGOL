# Console CGOL

A small Windows console project with **Conway's Game of Life**, written in C.

It started as a simple console simulation, but I gradually added a menu, a map editor, camera movement, known Life patterns, random maps, HUD panels, a minimap, runtime resizing, font zoom handling, reset support, and a small test target.

## Links

- [English documentation](DOKUMENTACE_EN.md)
- [Czech documentation](DOKUMENTACE.md)
- [Defense notes in Czech](POZNAMKY_K_OBHAJOBE.md)
- [GitHub Actions Windows release workflow](.github/workflows/windows-release.yml)
- [Source entry point](main.c)
- [World management module](world.c)
- [Simulation module](simulation.c)
- [Rendering module](render.c)
- [Console controls module](console_controls.c)

## Main Features

- Runs Conway's Game of Life directly inside a Windows console.
- Stores the world in a dynamically allocated character buffer.
- Prepares each ASCII frame in memory before writing it to the console.
- Keeps the simulated world larger than the visible window and lets the user move a camera around it.
- Allows editing the map before starting the simulation.
- Provides known patterns such as glider, blinker, pulsar, acorn, R-pentomino, and Gosper glider gun.
- Handles runtime window resizing and world scaling.
- Builds a Windows binary automatically through GitHub Actions.

## Application Flow

```mermaid
flowchart TD
    A["Program start"] --> B["Initialize console, world buffers, simulation state"]
    B --> C["Main menu"]
    C -->|"Start Game"| D["Editor with demo map"]
    C -->|"Random Map Gen"| E["Editor with random map"]
    C -->|"Maps"| F["Scrollable map chooser"]
    C -->|"Help"| G["Help screen"]
    C -->|"Exit"| H["Cleanup and exit"]
    F -->|"Select map"| D
    G -->|"Esc or Enter"| C
    D -->|"Edit cells and patterns"| D
    D -->|"Enter"| I["Running simulation"]
    D -->|"Esc"| C
    I -->|"Conway step timer"| I
    I -->|"Esc"| D
    I -->|"R reset / N random / F shrink"| I
```

## Project Map

```mermaid
mindmap
  root((Console CGOL))
    Core
      main.c
      app_types.h
      app_config.h
    World
      world.c
      dynamic allocation
      map resizing
      pattern seeding
    Simulation
      simulation.c
      Conway rules
      speed control
      reset state
    Console
      console_controls.c
      Windows API
      keyboard input
      font zoom
    Rendering
      render.c
      frame buffer
      HUD
      minimap
    Tests
      tests/test_world.c
    Docs
      DOKUMENTACE.md
      DOKUMENTACE_EN.md
      POZNAMKY_K_OBHAJOBE.md
```

## Controls Overview

### Menu

- `W/S` or arrow keys: move selection
- `Enter`: confirm
- `Esc`: return from help/map screens where available

### Editor

- `W/A/S/D`: move edit cursor
- Arrow keys: move camera
- `Ctrl + Arrow keys`: fast camera movement
- `Space`: place selected tool or toggle one cell
- `0`: single-cell cursor
- `1-9` or numpad: select a pattern brush
- `C`: clear map
- `H`: toggle HUD
- `M`: toggle minimap
- `F`: shrink world to current target size
- `Enter`: start simulation
- `Esc`: return to main menu

### Running Simulation

- Arrow keys: move camera
- `Ctrl + Arrow keys`: fast camera movement
- `Q/E`: adjust simulation speed
- `P`: pause/resume
- `R`: reset to saved start state
- `N`: generate a new random map
- `H`: toggle HUD
- `M`: toggle minimap
- `F`: shrink world
- `Esc`: pause and return to editor

## Build

The project uses CMake and targets C11.

```powershell
cmake -S . -B build
cmake --build build --config Release
```

The executable will be produced by the selected CMake generator. With Visual Studio on Windows, the release binary is usually here:

```powershell
.\build\Release\Console_CGOL.exe
```

## Tests

```powershell
cmake --build build --config Release
ctest --test-dir build --build-config Release --output-on-failure
```

There is also a small direct test executable:

```powershell
.\build\Release\Console_CGOL_tests.exe
```

The current test focuses on safe world shrinking, because that part touches dynamic allocation, coordinate offsets, border handling, and copying map contents.

## Releases

There is also a GitHub Actions workflow for Windows builds:

- Triggered on push to `master`
- Can also be started manually with `workflow_dispatch`
- Builds on `windows-latest`
- Runs tests
- Uploads the `.exe` and `.zip` as workflow artifacts
- Creates a GitHub Release with the Windows binary attached

## Platform Notes

For now this project is Windows-only. The simulation and world logic are mostly portable C, but console input, font zoom, window size detection, and frame output use Windows API functions from `windows.h`.

Porting it to Linux or macOS would mostly mean replacing the console control layer and adapting the renderer to another terminal API.

## Credits

Some pre-generated patterns are based on the Life Lexicon at `playgameoflife.com/lexicon`, which publishes Stephen A. Silver's Life Lexicon under the CC BY-SA 3.0 license.
