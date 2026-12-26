# Editable ALGP project

Run `make compile` here to build `build/boot.gba` from these files. You need
GNU Make, arm-none-eabi GCC and binutils, Python 3 and Pillow. No cartridge
is needed after extraction. Keep a backup of this folder before editing.

| Edit | Location |
| --- | --- |
| Dialogue | `assets/text/dialogues.csv` |
| Menu text, credits and quest titles | `assets/text/*.csv` |
| Quest logic | `data/quests/quests.s` and `records.inc` |
| Conversation flow | `data/conversations/conversations.s` |
| Maps and collisions | `data/maps/map_*.s` and `assets/maps/` |
| Sprites, icons and portraits | `assets/sprites/`, `assets/icons/`, `assets/portraits/` |
| Cutscenes | `data/scenes/scenes.s` and `data/videos/*.flc` |
| Songs, instruments and sound effects | `data/music/songs/` and `assets/music/` |
| Game logic | `src/` |

For a first edit, change the English text of the first guard in
`assets/text/dialogues.csv`. Keep the CSV row order, identifiers, language
columns, quoting and control codes intact. Save as UTF-8. Recompile and test
in a GBA emulator. English comments in assembly files describe the original
dialogue and do not override the CSV. GIFs are previews of the FLC files.

Keep image dimensions and palette constraints intact. If rebuilt resources
outgrow the original layout, try `make FLEXIBLE=1 compile`. Back up your work
outside this directory. The parent repository ignores the generated project.
