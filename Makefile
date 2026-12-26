CROSS ?= arm-none-eabi-
CC := $(CROSS)gcc
AS := $(CROSS)as
CFLAGS := -mcpu=arm7tdmi -mthumb -Os -ffreestanding -fno-strict-aliasing \
          -Wall -Wextra -Werror -Isrc -MMD -MP

C_OBJECTS := $(patsubst src/%.c,build/%.o,$(wildcard src/*.c))
ASM_OBJECTS := $(patsubst src/%.s,build/%.o,$(wildcard src/*.s))

.PHONY: all clean
all: $(C_OBJECTS) $(ASM_OBJECTS)

build/%.o: src/%.c Makefile | build
	$(CC) $(CFLAGS) -c $< -o $@

build/%.o: src/%.s Makefile | build
	$(AS) $< -o $@

build:
	mkdir -p $@

clean:
	rm -rf build

-include $(C_OBJECTS:.o=.d)

REFERENCE ?= ../reference/legacy-of-goku.gba
.PHONY: rom
rom: build/reset.bin build/irq.bin build/entry.bin build/mixer.bin build/indirect.bin build/heap.bin
	python3 tools/rebuild.py "$(REFERENCE)"

build/%.bin: build/%.o
	$(CROSS)objcopy -O binary -j .text $< $@

build/mixer.bin: build/mixer.o
	$(CROSS)ld -Ttext=0x080089ec -e mix_side --defsym=mix_frame=0x0800ae0d $< -o build/mixer.elf
	$(CROSS)objcopy -O binary -j .text build/mixer.elf $@
