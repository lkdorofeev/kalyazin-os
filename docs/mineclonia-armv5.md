# Mineclonia ARMv5

[Mineclonia](https://codeberg.org/mineclonia/mineclonia) normally runs on Luanti. This port targets a Smartbook with an ARM926EJ-S and a 16-bit display. It translates a snapshot of the game’s data at build time and implements the runtime in C and ARM assembly.

## From a block edit to the panel

1. The [controller](../src/game/main.c) handles input, simulation and saves. [World streaming](../src/game/stream.c) and [terrain generation](../src/game/biome.c) provide blocks around the player.
2. The [mesher](../src/game/mesh.c) turns visible surfaces into drawing work. The controller and renderer use a [shared memory layout](../src/engine/engine.h) for geometry, material tables and frame buffers.
3. The [drawing worker](../src/engine/core.c) projects geometry and fills spans with [ARM routines](../src/engine/arm.S). The shared buffers include a 50 × 30 coarse depth grid and thirteen 32-bit coverage words for each 400-pixel row.
4. The [output path](../src/engine/output.S) expands the internal 400 × 240 RGB565 image to 800 × 480. Each input pixel occupies four physical pixels.

The controller uses integer simulation and fixed-point coordinates. The renderer links without libc. Build tools such as Python, Pillow and Luanti run on the host.

## What fits in 14 KiB

| Reference build measurement | Bytes |
| --- | ---: |
| Stripped renderer executable | 14,328 |
| Code and read-only data | 13,948 |
| Static writable storage | 11,780 |
| Shared 400 × 240 RGB565 surface | 192,000 |

These are different measurements. The stripped file includes code and ELF overhead. Writable storage and the shared surface occupy memory at runtime. The file-size limit alone cannot establish cache residency or frame rate. The controller and its compiled media are a separate executable.

## Controls

| Input | Action |
| --- | --- |
| W A S D and mouse | Move and look |
| Space | Jump |
| Shift and Ctrl | Sneak and sprint, respectively |
| Left click or J | Mine or attack |
| Right click or K | Use or place |
| E | Inventory or creative catalog |
| F | Swap hands |
| Q | Drop an item |
| F3 | Toggle diagnostics |

See [input.c](../src/game/input.c) for the full bindings.

## What the tests establish

[The scripted survival run](../src/game/generated_journey.h) uses seed `418307093`. It exercises generated resources, crafting, portals, travel between realms, saves and return to the starting region. Motion is scripted and combat is simulated. All 17 goals passed on the ARM926 emulator.

The wider [regression suite](../src/game/check.c) also exercises seven locally generated map fixtures. The reference run printed 133 passing checks in that suite alone. The [build guide](build.md) explains how to repeat both runs.

The port implements a subset of the upstream game. These tests make no claim of full compatibility with Luanti mods, Minecraft clients, servers or saves. Use a separate profile for this build and keep a backup of any existing worlds.
