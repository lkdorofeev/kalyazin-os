# Building Kalyazin OS

Start at the root of a clean checkout. Use separate output directories for native and ARM builds. All steps here operate on the development machine.

## Desktop check on Linux

Install GNU Make, GCC and Linux userspace headers. The repository includes the desktop icon and glyph tables. You do not need a game, a device, a graphical session or administrator privileges for this check.

```sh
make -j3 check
```

SmartShell’s self-test creates 800 × 480 little-endian RGB565 frames in `out/frames/`. It exercises the real drawing code with synthetic input and status data. For example, to inspect the desktop frame with [Pillow](https://pillow.readthedocs.io/), run the following.

```sh
python3 - <<'PY'
from pathlib import Path
from PIL import Image
frame = Path("out/frames/MDesk.raw")
im = Image.frombytes("RGB", (800, 480), frame.read_bytes(), "raw", "BGR;16")
im.save(frame.with_suffix(".png"))
PY
```

`make wallpaper` compiles [the scene generator](../art/kalyazin.c) with the host compiler. It produces both wallpaper revisions. The optional [icon generator](../art/desktop_icons.py) uses Pillow and `resvg_py` and rewrites the checked-in icon table.

## ARM toolchain

The reference build used [Buildroot](https://buildroot.org/) 2026.11 with musl, GCC 15.3.0 and GNU Binutils 2.46.1. Use a Linux host with the [Buildroot prerequisites](https://buildroot.org/downloads/manual/manual.html#requirement). Choose a checkout and output path without spaces.

```sh
repo=$PWD
br=/path/to/buildroot-2026.11
build="$repo/out/buildroot"
make -C "$br" O="$build" BR2_EXTERNAL="$repo/buildroot" kalyazin_defconfig
make -C "$br" O="$build" toolchain
cross="$build/host/bin/arm-linux-"
```

If you already have a matching toolchain, set `cross` to its absolute prefix, including the trailing hyphen. Run these commands from the project root.

```sh
make -j3 CROSS="$cross" OUT=out/arm desktop services renderer
```

This compiles the desktop, session launcher, gauge and freestanding renderer. The renderer build invokes [tests/check-engine](../tests/check-engine). Compiler and linker versions matter at this size. Check the link map and size report if a different toolchain exceeds the budget.

## Build Mineclonia ARMv5

Obtain a clean copy of **Mineclonia 0.124.1** from the [upstream project](https://codeberg.org/mineclonia/mineclonia) or its [Luanti package](https://content.luanti.org/packages/ryvnf/mineclonia/). Set `mcl` to the unpacked game directory containing `game.conf`, `README.md` and `mods/`. The version is checked against the upstream README.

The host conversion needs Python 3, Pillow and the `zstd` command. The reference conversion used Pillow 11.2.1. No third-party resource pack is required.

```sh
mcl=/path/to/mineclonia
make -j3 CROSS="$cross" OUT=out/arm MCL="$mcl" game generated-journey
```

The first build converts media into `out/local-media/`. The images, models and structure data stay local. If you replace your source tree, force a new conversion with `make -B OUT=out/arm MCL="$mcl" media` before rebuilding the game. The controller and renderer share a layout, so keep them from the same build.

## Run the ARM tests

Install QEMU user-mode emulation with `qemu-arm` on the path. The runner creates a disposable home and starts the ARM controller and renderer using the ARM926 CPU model. The first test uses a generated world with an empty map directory.

```sh
sysroot=$("${cross}gcc" -print-sysroot)
sh tests/run-arm out/arm "$sysroot"
```

For the full suite, install Luanti Server on the host. Use the trusted, unmodified game tree because this optional step actually executes its mods. Allow about 2 GiB of host memory. The exporter starts a temporary unlisted Luanti process on loopback port 31982, exports the map and shuts it down. It creates new worlds under a temporary home and keeps any already completed fixture files.

```sh
python3 tools/fixtures.py "$mcl"
sh tests/run-arm out/arm "$sysroot" out/fixtures
```

Pass `--luanti /path/to/luantiserver` if needed. The reference run used Luanti 5.10.0 and QEMU 10.0.13. Terrain decoration can vary. The tests check behavior, and do not compare map files byte for byte.

## Optional root filesystem

The [external tree](../buildroot/) supplies the base profile and a post-build install hook. From the same shell used to configure Buildroot, run the following for a base root filesystem.

```sh
make -C "$br" O="$build"
```

To include the two game executables, build the game first. Set `KALYAZIN_GAME_DIR` before the root filesystem build.

```sh
KALYAZIN_GAME_DIR="$repo/out/arm" make -C "$br" O="$build"
```

The hook stages the two executables together. Optional legacy worlds go under `/usr/share/mineclonia/` on a prepared target. The game also accepts `MCL_DATA` as an override. Sampled sound and music are omitted.

**Board integration is still required.** The profile starts a local guest desktop. It contains no Wi-Fi secrets or provisioned remote login. Supply the board-specific kernel, device tree if required, matching module tree, firmware, boot configuration, device permissions and network setup separately. Check [the module list](../buildroot/overlay/etc/modules.boot) against your kernel. The build does not write a bootloader, flash storage or an SD card.

The published source was checked with native desktop tests, cross-compilation, ARM emulation, Buildroot configuration and an isolated install-hook run. A complete image build and hardware boot of this public edition were not tested.
