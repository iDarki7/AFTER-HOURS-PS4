# AFTER HOURS — PS4 Prototype 0.1

This is a **source-code starter prototype**, not a compiled FPKG and not yet tested on a PS4.

## What this first milestone contains
- SDL2-based first-person raycasting prototype (lightweight pseudo-3D).
- Keyboard and mouse fallback for desktop testing.
- SDL GameController input: left stick movement, right stick turning, Cross/A interaction, Options/Start exit.
- A small station-like floor plan, collision, and a toggleable door.
- No external art or font dependencies.

## Important compatibility notes
- Target toolchain: OpenOrbis PS4 Toolchain + its SDL2 sample/library.
- The official OpenOrbis sample Makefile links `-lSDL2`, `-lScePad`, `-lSceVideoOut`, etc. This source uses SDL2 APIs, but **must be built against a matching SDL2-PS4 library**.
- This source archive does not contain Sony SDK files, OpenOrbis binaries, SDL2-PS4 binaries, or any proprietary files.
- It has not been compiled or tested in this environment. Do not rename an ELF to EBOOT.BIN or a ZIP to PKG.

## Build path
1. Obtain the OpenOrbis toolchain from the official repository:
   https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain
2. Use its `samples/SDL2` project as the build/package template.
3. Put `main.cpp` from this archive into the sample project's source directory, replacing the sample gameplay source.
4. Keep the sample's known-good Makefile, `sce_sys` metadata, modules, and packaging scripts. Set a unique homebrew Title ID and matching Content ID for your own build.
5. Build using the toolchain's documented Linux/macOS/Windows workflow. A cloud Linux runner is possible, but it must actually install the toolchain and SDL2-PS4 dependencies.
6. Inspect the generated package and test on the target console. No claim of successful PS4 launch is made until that test occurs.

## Current prototype limitations
- Rendering is raycast pseudo-3D, not full polygonal 3D.
- The environment is a blockout map, not a finished gas station.
- No customer AI, cash register, soundscape, save system, story nights, or final art yet.
- Controller button mapping depends on SDL's PS4 GameController mapping and needs on-console verification.
