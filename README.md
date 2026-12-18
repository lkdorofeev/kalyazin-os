# Kalyazin OS

A Linux desktop for the **Sylvania Smartbook** and **[Mineclonia ARMv5](docs/mineclonia-armv5.md)**, a native port of the Minecraft-style survival game. Both run on a WonderMedia WM8505 with an ARM926EJ-S, 128 MiB of memory and an 800 × 480 display.

![Kalyazin OS desktop with the RT-64 radio telescope above a snowy forest and the application dock along the bottom](docs/images/desktop.png)

The desktop draws directly to a 16-bit framebuffer. Its window controls, text, pointer, keyboard navigation and animations live in a single C program called **SmartShell**. The winter landscape is also code. A [small C program](art/kalyazin.c) draws the trees, snow and radio telescope at the panel’s native resolution.

<table>
  <tr>
    <td width="50%"><img src="docs/images/notes.png" alt="Notes with a file list and a lined page displaying Latin and Cyrillic text"></td>
    <td width="50%"><img src="docs/images/display.png" alt="Display settings with a wallpaper preview, brightness control and dock preferences"></td>
  </tr>
  <tr>
    <td>Notes and keyboard editing</td>
    <td>Display and dock preferences</td>
  </tr>
</table>

These images come from SmartShell’s Linux test mode. It uses a guest profile and simulated status readings.

## Mineclonia ARMv5

A native C controller handles world generation, player movement, mobs, crafting, inventory and saves. It shares a buffer with a separate ARMv5TE software renderer. The renderer draws a 400 × 240 RGB565 frame and scales it 2× for the panel. The game runs without a Lua interpreter or an OpenGL stack on the Smartbook.

**The stripped renderer is 14,328 bytes.** The build fails above 14,336 bytes. This limit applies to the drawing process alone. The game controller, world data and converted media have their own memory budgets.

[Inside the port](docs/mineclonia-armv5.md) · [Renderer source](src/engine/) · [Build and test](docs/build.md)

## Try the desktop

On a Linux development machine with GCC and GNU Make, run the following from the repository root.

```sh
make -j3 check
```

The test draws the desktop into `out/frames/` and exercises input, settings, files, Notes and other built-in tools. It runs without access to a physical Smartbook. See the [build guide](docs/build.md) for ARM cross-compilation and game tests.

## Source guide

| Directory | Contents |
| --- | --- |
| [buildroot](buildroot/) | ARM926 configuration, BusyBox settings, startup scripts and install hook |
| [src/ui](src/ui/) | SmartShell, desktop controls, built-in apps and input handling |
| [src/platform](src/platform/) and [src/power](src/power/) | Display and input interfaces, session startup and battery gauge |
| [art](art/) | Two versions of the RT-64 wallpaper and the icon drawing code |
| [src/game](src/game/) and [src/engine](src/engine/) | Mineclonia simulation, menus, persistence and software rendering |
| [data](data/) and [tools](tools/) | Gameplay registry and local media conversion |
| [tests](tests/) | Renderer budget checks and ARM emulation runner |

## Release scope

This is a **source release**. A working installation on a particular board still needs its matching Linux kernel, modules, firmware, boot configuration and local provisioning. Launcher entries for external applications are integration points. Those applications are distributed separately by their respective projects where available.

The repository excludes machine backups, personal profiles, network credentials, saves, prebuilt images and third-party game media. The game build takes an unpacked [Mineclonia](https://codeberg.org/mineclonia/mineclonia) 0.124.1 directory as an input.

See [licensing and attribution](LICENSE.md) for the terms that apply to each component. This is an independent port with no affiliation with Mojang, Microsoft or the upstream developers.
