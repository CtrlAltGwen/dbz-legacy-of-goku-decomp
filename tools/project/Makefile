.DEFAULT_GOAL := compile
CC = arm-none-eabi-gcc
FLAGS = -mcpu=arm7tdmi -mthumb -Os -ffreestanding -fno-strict-aliasing -Wall -Wextra -Werror -Isrc -Wa,-I.
SOURCES = src/game.c src/constructors.c src/movement.c src/object_behaviors.c src/progression.c src/combat.c src/objects.c src/path.c src/maps.c src/text.c src/system.c src/audio.c src/save.c src/title.c src/menus.c src/video.c src/script.c src/triggers.c src/map_events.c src/player_hud.c src/runtime.c src/data_routines.c src/scene_methods.s
LINK = -nostdlib -Wl,-Ttext=0x08800000,-e,reset $(SOURCES)
OBJS = build/mixer.o build/heap.o build/start.o build/irq.o
SECTIONS = $(shell python3 tools/image.py --sections $(if $(FLEXIBLE),--flexible))
CODE = -j .text -j .rodata
compile:
	mkdir -p build
	arm-none-eabi-as src/indirect.s -o build/indirect.o
	arm-none-eabi-objcopy -O binary build/indirect.o build/indirect.bin
	arm-none-eabi-as src/reset.s -o build/reset.o
	arm-none-eabi-objcopy -O binary build/reset.o build/reset.bin
	arm-none-eabi-as src/entry.s -o build/entry.o
	arm-none-eabi-ld -T entry.ld build/entry.o -o build/entry.elf
	arm-none-eabi-objcopy -O binary build/entry.elf build/entry.bin
	arm-none-eabi-as src/irq.s -o build/irq.o
	arm-none-eabi-objcopy -O binary build/irq.o build/irq.bin
	arm-none-eabi-as src/mixer.s -o build/mixer.o
	arm-none-eabi-ld -e 0 -Ttext=0x080089ec --defsym mix_frame=0x0800ae0d build/mixer.o -o build/mixer.elf
	arm-none-eabi-objcopy -O binary build/mixer.elf build/mixer.bin
	arm-none-eabi-as src/heap.s -o build/heap.o
	arm-none-eabi-objcopy -O binary build/heap.o build/heap.bin
	arm-none-eabi-as --defsym REBUILT=1 src/reset.s -o build/start.o
	python3 tools/image.py --symbols > build/rom.ld
	python3 tools/strings.py
	python3 tools/images.py --build
	python3 tools/sprites_png.py --build
	python3 tools/maps_png.py --build
	python3 tools/portraits.py --build
	python3 tools/icons.py --build
	python3 tools/music.py --build
	$(CC) $(FLAGS) $(LINK) build/rom.ld build/strings.ld build/images.ld build/maps.ld build/portraits.ld data/rom/image.s $(OBJS) $(SECTIONS) -lgcc -o build/game.elf
	arm-none-eabi-objcopy -O binary $(CODE) build/game.elf build/game.bin
	arm-none-eabi-objcopy -O binary --gap-fill 0xff --pad-to 0x09000000 build/game.elf build/boot.gba
	python3 tools/header.py build/boot.gba
.PHONY: compile
