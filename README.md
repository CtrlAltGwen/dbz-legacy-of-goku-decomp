# Dragon Ball Z: The Legacy of Goku

![GBA · ALGP](.github/badges/cart.svg)
![C + ARM/Thumb](.github/badges/code.svg)
![Source only](.github/badges/chip.svg)
[![Noncommercial](.github/badges/heart.svg)](LICENSE)

A source-only decompilation of the European Game Boy Advance release
(`ALGP`, revision 0). The engine is written in C and ARM/Thumb assembly.
Function and field names reflect observed behavior and may change.

## Build

Install GNU Make and the GNU Arm bare-metal toolchain. On Debian or Ubuntu:

```sh
sudo apt install make gcc-arm-none-eabi binutils-arm-none-eabi
make
```

This compiles each source file into an object in `build/`. Run `make clean`
to remove the output. The repository excludes game data, graphics, dialogue,
music and video, so the build stops before linking a playable ROM.

## Extract graphics

Use Python 3 and Pillow with your own unmodified European ROM (ALGP revision 0).
On Debian or Ubuntu, run these commands from the repository root:

```sh
sudo apt install python3-pil
python3 tools/extract_graphics.py /path/to/eu.gba
```

The script verifies the ROM before writing anything. The expected SHA-256 is
`269fe6686faa216567c7f1ce4c173a515d9b67450473daaa0d59fce26d8597e7`.

The output in `assets/` includes 1,252 PNGs covering screens, fonts, portraits,
sprite sheets, icons, map tiles and collision masks. Map folders also contain
BGR555 palettes and CSV layers. Shared graphics are saved once. Hexadecimal
filenames refer to GBA addresses.

Git ignores `assets/`. Move this folder before running the script again to
preserve local edits. Extraction is optional and does not change the build.

## Reading the code

Start with `src/game.c` for the scene loop and `src/scene_methods.s` for the
dispatch tables. Follow `src/script.c` and `src/triggers.c` for events, or
`src/movement.c`, `src/path.c` and `src/combat.c` for gameplay.

Eight-digit addresses in comments are hexadecimal addresses in the original
GBA memory map. `src/rom.h` declares data symbols and `src/rom.ld` records
their original addresses. The build does not verify a byte-for-byte ROM match.

## Acknowledgments

AI tools provided substantial help with code review, formatting and documentation.

## License

You can use, modify and share CtrlAltGwen’s original contributions for
noncommercial purposes under the [PolyForm Noncommercial License 1.0.0](LICENSE).
When sharing a copy, include the license or its URL and retain any required notices.

This license grants no rights to the original game code, ROMs, graphics,
audio, dialogue or trademarks.
