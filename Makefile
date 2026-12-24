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
