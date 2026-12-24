# Dragon Ball Z: The Legacy of Goku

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

## Reading the code

Start with `src/game.c` for the scene loop and `src/scene_methods.s` for the
dispatch tables. Follow `src/script.c` and `src/triggers.c` for events, or
`src/movement.c`, `src/path.c` and `src/combat.c` for gameplay.

Eight-digit addresses in comments are hexadecimal addresses in the original
GBA memory map. `src/rom.h` declares data symbols and `src/rom.ld` records
their original addresses. The build does not verify a byte-for-byte ROM match.

## Acknowledgments

AI tools provided substantial help with code review, formatting and documentation.
