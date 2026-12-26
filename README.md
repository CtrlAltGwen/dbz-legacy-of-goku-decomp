# Dragon Ball Z: The Legacy of Goku

![GBA · ALGP](.github/badges/cart.svg)
![C + ARM/Thumb](.github/badges/code.svg)
![Source only](.github/badges/chip.svg)
[![Noncommercial](.github/badges/heart.svg)](LICENSE)

Build an editable Game Boy Advance project from your own European cartridge
dump. This repository contains the engine in C and ARM/Thumb assembly, Python
extraction tools and build rules. You supply the game data once. After
extraction, you can edit and rebuild the game offline.

## Quick start

Use an unmodified **European ALGP revision 0** dump (8 MiB). The extractor
checks its SHA-256 before writing any files.

```text
269fe6686faa216567c7f1ce4c173a515d9b67450473daaa0d59fce26d8597e7
```

You need Python 3.10 or later, Pillow, GNU Make, Arm GCC and binutils.
On Debian or Ubuntu, run the following from the repository root.
Replace the example path with the path to your dump.

```sh
sudo apt install python3 python3-pil make gcc-arm-none-eabi binutils-arm-none-eabi
python3 tools/extract_project.py /path/to/eu.gba
```

Open **`editable/build/boot.gba`** in a GBA emulator. The extractor copies
the engine into `editable/src/`, extracts the resources and removes its
temporary copy of the dump before compiling. The original file stays untouched.
No other repository is required.

## Make your first edit

1. Open `editable/assets/text/dialogues.csv` in a UTF-8 CSV editor.
2. Change the first guard's line in the `english` column. Keep the row order,
   identifiers and control codes intact.
3. Save the CSV and run the following command from the repository root.

```sh
make -C editable compile
```

Reopen `editable/build/boot.gba` to test the change. The project uses English
names and documentation. The game retains its English, French, German,
Italian and Spanish text.

| What to edit | Where to start |
| --- | --- |
| Dialogue and menus | `editable/assets/text/` |
| Quest logic and conversations | `editable/data/quests/`, `editable/data/conversations/` |
| Maps and sprites | `editable/assets/maps/`, `editable/assets/sprites/` |
| Sound and music | `editable/assets/music/`, `editable/data/music/` |
| Gameplay | `editable/src/` |

See the [editing guide](tools/project/README.md) for asset formats and build
options. Changes to the repository's top-level `src/` apply to future
extractions. To change an existing project, edit its own copy of `src/`.

**Back up your edits.** Git ignores `editable/` and `editable-backup/`.
The extractor refuses to overwrite an existing folder. To start over safely,
pass `--out /path/to/new-project` and use that path with `make -C`. Keep custom
output folders outside the repository or add them to your local Git excludes.

## Build status

The editable build links the recompiled engine with extracted resources.
Its 16 MiB image has a different layout from the 8 MiB cartridge. Image size
and successful compilation do not measure decompilation coverage.

In a local mGBA comparison of 1,200 frames, 1,186 video frames and 272
per-frame audio buffers matched the original exactly. Audio timing differed.
This short test does not establish full gameplay or audio equivalence.

## Other tools

Run these commands from the repository root for specific tasks.

| Command | Result |
| --- | --- |
| `make` | Compile engine objects into `build/`. |
| `make clean` | Remove the top-level `build/` folder. |
| `python3 tools/extract_graphics.py /path/to/eu.gba` | Export graphics and map layers into a separate `assets/` directory. |
| `make rom REFERENCE=/path/to/eu.gba` | Reassemble selected routines, fill the remaining ranges from the dump and verify an exact match in `build/legacy-of-goku.gba`. |

Only `make -C editable compile` incorporates edits made in `editable/`.

## Reading the code

Start with `src/game.c` for the scene loop and `src/scene_methods.s` for the
dispatch tables. Follow `src/script.c` and `src/triggers.c` for events, or
`src/movement.c`, `src/path.c` and `src/combat.c` for gameplay.

Eight-digit addresses in comments are hexadecimal addresses in the original
GBA memory map. `src/rom.h` declares data symbols and `src/rom.ld` records
their original addresses. The build does not verify a byte-for-byte ROM match.

## License

You can use, modify and share CtrlAltGwen’s original contributions for
noncommercial purposes under the [PolyForm Noncommercial License 1.0.0](LICENSE).
When sharing a copy, include the license or its URL and retain any required notices.

This license grants no rights to the original game code, ROMs, graphics,
audio, dialogue or trademarks.

## Acknowledgments

AI tools provided substantial assistance with implementation, translation,
testing and documentation.
