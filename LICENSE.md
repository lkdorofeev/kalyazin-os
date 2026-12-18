# Licensing and attribution

This source release contains several components. There is no single license covering the entire repository.

## Mineclonia ARMv5

This is a modified native port of [Mineclonia 0.124.1](https://codeberg.org/mineclonia/mineclonia), prepared for publication on 18 December 2026. Changes include the C simulation and storage implementation, conversion of gameplay registries, an ARMv5TE software renderer, local media conversion and regression tests. This version is maintained independently of upstream.

The port is distributed under the **GNU General Public License, version 3 or any later version**. It comes without warranty. This covers the port in `src/game/`, `src/engine/`, `data/`, `tools/` and `tests/`, including the shared platform code and build rules required to build the game as part of that work. Separate notices for specific components remain applicable.

- [GNU GPL version 3](LICENSES/GPL-3.0.txt)
- [Upstream legal information](LICENSES/Mineclonia.md)
- [Upstream authors and contributors](LICENSES/Mineclonia-credits.md)

The [terrain particle implementation](src/game/chips.h) adapts code from [ClassiCube](https://github.com/ClassiCube/ClassiCube). Copyright © 2014–2024 UnknownShadow200. See the [original BSD notice, conditions and disclaimer](LICENSES/ClassiCube.txt). No ClassiCube texture pack is included.

## Type

The desktop contains rasterized DejaVu glyphs in [atlas.h](src/ui/atlas.h) and [text-glyphs.inc](src/ui/text-glyphs.inc). The game builder also derives glyphs from that coverage. The [font notices and license](LICENSES/DejaVu.txt) apply to the glyphs.

## Kalyazin OS

For the independent Kalyazin OS desktop, artwork, documentation and other original material without a separate license, the rights holders retain their rights. This publication grants no additional general license to redistribute those parts. The terms above and any notices in the individual files take precedence.

## External inputs

The build uses a separately obtained [Buildroot](https://buildroot.org/) tree. Linux, BusyBox, toolchains, optional applications and the board’s firmware and drivers have their own terms. This repository contains the configuration and integration code for this target.

Game textures, model files, sounds, resource packs and converted media banks are excluded. The local converter reads an unpacked Mineclonia tree. Its assets carry multiple licenses. Consult the [upstream media notices](LICENSES/Mineclonia.md) and the notices in the particular mods before distributing any build that incorporates those assets.
