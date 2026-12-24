#include "save.h"
#include "maps.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(run_scene);
LINKED_ROUTINE(start_sound_timer);
LINKED_ROUTINE(stop_sound_timer);
LINKED_ROUTINE(wait_frame);
// EEPROM access and save management.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))
#define CALL(addr, type) ((type)((addr) | 1u))
#define IME 0x04000208
#define IE 0x04000200
#define EEPROM ((volatile u16 *)0x0d000000)

// 087e4a08  Configuration records for 4 and 64 kbit EEPROM.
typedef struct {
    u32 size;
    u16 blocks, waitstate;
    u8 address_bits;
} EepromType;
#define EEPROM_4K ((const EepromType *)ROM_ADDR(rom_087e4a08))
#define EEPROM_64K ((const EepromType *)ROM_ADDR(rom_087e4a14))
#define TYPE (*(const EepromType *volatile *)0x03004cdc)
// Write timeout timer.
#define TIMER_INDEX (*(volatile u8 *)0x03004b10)
#define COUNTDOWN (*(volatile u16 *)0x03004b12)
#define TIMED_OUT (*(volatile u8 *)0x03004b14)
#define TIMER (*(volatile u16 *volatile *)0x03004b18)
#define SAVED_IME (*(volatile u16 *)0x03004b1c)
// Ten timer interrupts per timeout.
#define WRITE_TIMEOUT ((const u16 *)ROM_ADDR(rom_087e4a20))

// 0800e4c8  Select EEPROM by capacity in kbit.
int select_eeprom(unsigned kbits) {
    kbits = (u16)kbits;
    if (kbits == 4) {
        TYPE = EEPROM_4K;
        return 0;
    }
    if (kbits == 64) {
        TYPE = EEPROM_64K;
        return 0;
    }
    TYPE = EEPROM_4K;
    return 1;
}
// 0800e50c  Set TIMED_OUT on the final interrupt.
void eeprom_timer_interrupt(void) {
    if (COUNTDOWN) {
        COUNTDOWN--;
        if (!COUNTDOWN)
            TIMED_OUT = 1;
    }
}
// 0800e530  Select timer 0 through 3 and its interrupt vector.
int set_eeprom_timer(unsigned timer, void (**slot)(void)) {
    timer = (u8)timer;
    if (timer > 3)
        return 1;
    TIMER_INDEX = timer;
    TIMER = (volatile u16 *)(0x04000100 + 4 * TIMER_INDEX);
    *slot = (void (*)(void))((u32)eeprom_timer_interrupt & ~1u);
    return 0;
}
// 0800e568  Parameters are count, reload and control.
void start_eeprom_timer(const u16 *params) {
    SAVED_IME = REG16(IME);
    REG16(IME) = 0;
    volatile u16 *timer = TIMER;
    timer[1] = 0;
    REG16(0x04000202) = 8 << TIMER_INDEX;
    REG16(IE) |= 8 << TIMER_INDEX;
    TIMED_OUT = 0;
    COUNTDOWN = params[0];
    *timer = params[1];
    TIMER = timer + 1;
    timer[1] = params[2];
    TIMER = timer;
    REG16(IME) = 1;
}
// 0800e5f0.
void stop_eeprom_timer(void) {
    REG16(IME) = 0;
    volatile u16 *timer = TIMER;
    *timer = 0;
    TIMER = timer + 1;
    timer[1] = 0;
    TIMER = timer;
    REG16(IE) &= ~(8 << TIMER_INDEX);
    REG16(IME) = SAVED_IME;
}
// 0800e634  Transfer halfwords via DMA3 with interrupts masked.
void eeprom_dma(const volatile void *src, volatile void *dst, unsigned count) {
    u16 ime = REG16(IME);
    REG16(IME) = 0;
    REG16(0x04000204) = (REG16(0x04000204) & 0xf8ff) | TYPE->waitstate;
    REG32(0x040000d4) = (u32)src;
    REG32(0x040000d8) = (u32)dst;
    REG32(0x040000dc) = 0x80000000 | (u16)count;
    if (REG16(0x040000de) & 0x8000)
        while (REG16(0x040000de) & 0x8000) {
        }
    REG16(IME) = ime;
}
// 0800e6b4  Read an eight-byte block.
int read_eeprom(unsigned block, u16 *dst) {
    u16 bits[68];
    block = (u16)block;
    if (block >= TYPE->blocks)
        return 0x80ff;
    volatile u16 *p = &bits[TYPE->address_bits + 1];
    for (u8 i = 0; i < TYPE->address_bits; i++) {
        *p-- = block;
        block >>= 1;
    }
    *p-- = 1;
    *p = 1;
    eeprom_dma(bits, EEPROM, TYPE->address_bits + 3);
    eeprom_dma(EEPROM, bits, 68);
    // Skip four bits, then read 64 bits starting with the high halfword.
    p = &bits[4];
    dst += 3;
    for (u8 w = 0; w < 4; w++) {
        u16 value = 0;
        for (u8 b = 0; b < 16; b++)
            value = value << 1 | (*p++ & 1);
        *dst-- = value;
    }
    return 0;
}
// 0800e764  Wait for the EEPROM to become ready after writing.
int write_eeprom(unsigned block, const u16 *src) {
    u16 bits[82];
    block = (u16)block;
    if (block >= TYPE->blocks)
        return 0x80ff;
    volatile u16 *p = &bits[TYPE->address_bits + 66];
    *p-- = 0;
    for (u8 w = 0; w < 4; w++) {
        u16 value = *src++;
        for (u8 b = 0; b < 16; b++) {
            *p-- = value;
            value >>= 1;
        }
    }
    for (u8 i = 0; i < TYPE->address_bits; i++) {
        *p-- = block;
        block >>= 1;
    }
    *p-- = 0;
    *p = 1;
    eeprom_dma(bits, EEPROM, TYPE->address_bits + 67);
    start_eeprom_timer(WRITE_TIMEOUT);
    int result = 0;
    while (!(*EEPROM & 1)) {
        if (TIMED_OUT) {
            if (!(*EEPROM & 1))
                result = 0xc001;
            break;
        }
    }
    stop_eeprom_timer();
    return result;
}
// 0800e840  A mismatch returns 0x8000.
int verify_eeprom(unsigned block, const u16 *src) {
    u16 data[4];
    block = (u16)block;
    if (block >= TYPE->blocks)
        return 0x80ff;
    read_eeprom(block, data);
    for (u8 i = 0; i < 4; i++)
        if (src[i] != data[i])
            return 0x8000;
    return 0;
}
// 0800e898  Try a verified write up to three times.
int write_eeprom_checked(unsigned block, const u16 *src) {
    u16 result;
    block = (u16)block;
    for (u8 tries = 0; tries <= 2; tries++) {
        result = write_eeprom(block, src);
        if (result)
            continue;
        result = verify_eeprom(block, src);
        if (!result)
            break;
    }
    return result;
}

// The 512-byte save occupies 64 blocks.
#define SAVE ((u8 *)0x02029b94)
#define SAVE_SIZE 512
#define SAVE_PRESENT (*(volatile u32 *)0x03004818)
#define PALETTE 0x05000000
#define SAVED_PALETTE ((const u16 *)0x0202c224)
#define FADED_PALETTE ((u16 *)0x02035824)
static void dma3_words(const volatile void *src, volatile void *dst, u16 count) {
    REG32(0x040000d4) = (u32)src;
    REG32(0x040000d8) = (u32)dst;
    REG16(0x040000dc) = count;
    REG16(0x040000de) = 0x8400;
}
// Save scene method table at 0800f49c.
typedef struct {
    const int *table;
    int frame;
} FadeScene;

// 0800b548  Darken all 1024 saved colors by four levels.
void fade_save_screen(FadeScene *scene) {
    for (int i = 0; i < 1024; i++) {
        u16 color = SAVED_PALETTE[i];
        int r = (color & 31) - scene->frame * 4;
        int g = (color >> 5 & 31) - scene->frame * 4;
        int b = (color >> 10 & 31) - scene->frame * 4;
        if (r < 0)
            r = 0;
        if (g < 0)
            g = 0;
        if (b < 0)
            b = 0;
        FADED_PALETTE[i] = r | g << 5 | b << 10;
    }
    dma3_words(FADED_PALETTE, (void *)PALETTE, 512);
}
// 0800b5b4  End the scene after 64 frames.
int fade_finished(FadeScene *scene) { return ++scene->frame > 64; }
// 0800b5c6  Read the entire save at startup.
void load_save(void) {
    if (select_eeprom(4)) {
        SAVE_PRESENT = 0;
        return;
    }
    set_eeprom_timer(6, (void (**)(void))0x03003b9c);
    for (int i = 0; i < 64; i++)
        read_eeprom(i, (u16 *)(SAVE + 8 * i));
    SAVE_PRESENT = 1;
}
// 0800b5fe  Write the blocks covering [start, end).
int write_save(u8 *start, u8 *end) {
    if (start < SAVE || end > SAVE + SAVE_SIZE)
        return 0;
    int first = (int)(start - SAVE) >> 3, last = (int)(end - SAVE + 7) >> 3;
    LINK(stop_sound_timer, void (*)(void))();
    LINK(wait_frame, void (*)(unsigned))(1);
    u16 ie = REG16(IE);
    REG16(IE) = 0x40;
    for (; first < last; first++)
        write_eeprom_checked(first, (u16 *)(SAVE + 8 * first));
    REG16(IE) = ie;
    LINK(start_sound_timer, void (*)(void))();
    return 1;
}
// 0800b650  Restore the palette after saving.
int save_game(u8 *start, u8 *end) {
    FadeScene scene = {(const int *)ROM_ADDR(rom_0800f49c), 0};
    dma3_words((void *)PALETTE, (void *)SAVED_PALETTE, 512);
    LINK(run_scene, void (*)(FadeScene *))(&scene);
    int result = write_save(start, end);
    dma3_words(SAVED_PALETTE, (void *)PALETTE, 512);
    return result;
}
// 0800f84c  Scene resume callback.
void reenter_scene(FadeScene *scene) {
    ((void (*)(FadeScene *))scene_method(scene->table, 0))(scene);
}

// Options occupy the first eight EEPROM bytes.
typedef struct {
    u32 check;
    u8 data[168];
} SaveSlot;
_Static_assert(sizeof(SaveSlot) == 172, "save slot");
#define SLOTS ((SaveSlot *)(SAVE + 8))
#define FRAME_COUNT REG32(0x03003b68)
extern u32 mix_byte(const u8 *);
extern void restore_player(void);

// 0800082c  The original mixing loop repeatedly reads the first byte.
int valid_save_slot(unsigned index) {
    const SaveSlot *slot = &SLOTS[index];
    return slot->check == mix_byte(slot->data);
}

// 080007e2
int has_saved_game(void) { return SAVE_PRESENT && (valid_save_slot(0) || valid_save_slot(1)); }

// 080008fe  Measure time relative to the current session.
unsigned elapsed_frames(const u8 *state) { return *(const u32 *)(state + 28) + FRAME_COUNT; }

// 08000864  Copy into global state before adjusting the counter.
void load_save_slot(u8 *state, unsigned index) {
    const SaveSlot *slot = &SLOTS[index];
    for (unsigned i = 0; i < sizeof(slot->data); i++)
        GAME_STATE[i] = slot->data[i];
    *(u32 *)(state + 28) -= FRAME_COUNT;
    restore_player();
    load_map(GAME_STATE[36], GAME_STATE + 32);
}

// 08000896  Leave the last byte of the slot untouched.
int write_save_slot(u8 *state, unsigned index) {
    SaveSlot *slot = &SLOTS[index];
    state[165] = *(u8 *)0x030007ac;
    state[166] = *(u16 *)0x030007ae;
    state[164] = *(u32 *)0x030007dc;
    *(u32 *)(state + 160) = *(u32 *)0x030007d4;
    for (unsigned i = 0; i < sizeof(slot->data) - 1; i++)
        slot->data[i] = GAME_STATE[i];
    *(u32 *)(slot->data + 28) = elapsed_frames(GAME_STATE);
    slot->check = mix_byte(GAME_STATE);
    return save_game((u8 *)slot, (u8 *)(slot + 1));
}

// 08000908  Three herb types share a limit of six.
int bag_full(const u8 *state, unsigned item) {
    const u8 *counts = state + 38;
    if (item >= 11 && item <= 13)
        return counts[11] + counts[12] + counts[13] >= 6;
    return item == 19 && counts[19] >= 3;
}
