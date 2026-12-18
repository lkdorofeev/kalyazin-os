# Mineclonia registry

This snapshot uses [Mineclonia](https://codeberg.org/mineclonia/mineclonia) 0.124.1. The native port was modified on 2026-12-18. The registry and game rules are covered by [GPL-3.0-or-later](../LICENSES/GPL-3.0.txt). See the [upstream credits](../LICENSES/Mineclonia-credits.md).

- `items.jsonl` holds one record per registration, including the empty hand. Image names and tile expressions identify inputs for the local converter.
- `entities.jsonl` gives the converter entity and model metadata.
- [catalog.h](../src/game/catalog.h) and [catalog.inc](../src/game/catalog.inc) define the native IDs and tables used in gameplay. The compiled registry has 3,606 item slots and 1,394 recipes. Those counts describe the data, not a measure of gameplay parity.

The checked-in C tables are the source for this port. They can be edited directly. Historical generator names in source comments describe the origin of a table. No local mod database or private generator is required to compile it.

The fixture exporter puts air at index zero, orders the remaining nonempty names and checks the registry ID before writing map data. Changing IDs also affects maps and saves. Update the catalog and its readers together and use disposable test worlds when changing this format.

`make media` reads the registry and the supplied upstream directory. It writes converted artwork and structure templates under `out/local-media/`. Keep this directory outside version control.
