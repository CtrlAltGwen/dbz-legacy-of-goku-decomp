#include "runtime.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(write_save);
LINKED_ROUTINE(soft_reset);
// European revision 0. Names are provisional and addresses are absolute.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef struct {
    union {
        u32 word;
        u8 field[4];
    };
    u32 check;
} Options;
typedef struct {
    u32 source, target;
    u16 count, control;
} Dma;
#define DMA3 ((volatile Dma *)0x040000d4)
#define ACTIVE ((Options *)0x03000020)
#define BUFFER ((Options *)0x02029b94)
void *init_game(void *storage);
extern void mix_frame(void);
u8 *queue_effect(unsigned index);
extern void wait_frame(unsigned mask);
extern const u32 scene_methods[];

u32 mix_byte(const u8 *p) {
    u32 acc = 0, state = 0;
    for (unsigned i = 0; i < 168; i++) {
        state = ((state << 3) | (state >> 29)) + *p + 1;
        acc ^= state;
    }
    return acc;
}

void defaults(Options *p) {
    p->field[0] = 255;
    p->field[1] = 0;
    p->field[2] = 4;
    p->field[3] = 8;
    p->check = 0;
}

u32 signature(const Options *p) { return p->word ^ 0x12345678; }

void validate(Options *p) {
    if (signature(p) != p->check)
        defaults(p);
}

void load_options(Options *p) {
    defaults(p);
    if (*(volatile u32 *)0x03004818) {
        validate(BUFFER);
        *ACTIVE = *BUFFER;
    }
}

void sync_options(void) {
    if (BUFFER->word != ACTIVE->word) {
        ACTIVE->check = signature(ACTIVE);
        BUFFER->check = ACTIVE->check;
        BUFFER->word = ACTIVE->word;
        LINK(write_save, int (*)(Options *, Options *))(BUFFER, BUFFER + 1);
    }
}

void init_block(u8 *p) {
    extern void reset_player(void);
    reset_player();
    *(volatile u16 *)0x03004cb4 = 0;
    DMA3->source = 0x03004cb4;
    DMA3->target = (u32)p;
    DMA3->count = 84;
    DMA3->control = 0x8100;
    *(u32 *)(p + 28) = 0u - *(volatile u32 *)0x03003b68;
    p[37] = 1;
}

static inline void propagate(u8 *record, unsigned n, u8 value) {
    for (unsigned i = 0; i < n; i++, record += 64) {
        record[48] = value;
        record[12] |= 16;
    }
}

void group_b(u8 value) {
    *(u8 *)0x03003d29 = value;
    propagate((u8 *)0x0203f400, 16, value);
}

void group_a(u8 value) {
    *(u8 *)0x03003d28 = value;
    propagate((u8 *)0x0203f040, 15, value);
}

// Method offsets are relative to the table.
typedef struct {
    u32 *table;
} Scene;
typedef struct {
    u8 depth;
    Scene *current;
    Scene initial;
    u32 frames;
    Scene *stack[];
} Manager;
#define MANAGER ((volatile Manager *)0x03003b5c)

u32 scene_method(const void *table, unsigned slot) {
    u32 base = (u32)table;
    u32 offset = base - 0x0800f370;
    return offset < 0x45c ? scene_methods[offset / 4 + slot] : base + ((const int *)table)[slot];
}

static u32 dispatch(Scene *scene, unsigned slot) {
    return ((u32(*)(Scene *))scene_method(scene->table, slot))(scene);
}

// 08009914  Call scene method 4 before counting frames.
void scene_frame(void) {
    dispatch(MANAGER->current, 4);
    MANAGER->frames++;
}

void change_scene(Scene *next) {
    dispatch(MANAGER->current, 1);
    dispatch(next, 0);
    MANAGER->current = next;
}

void push_scene(Scene *next) {
    unsigned index = MANAGER->depth++;
    MANAGER->stack[index] = MANAGER->current;
    change_scene(next);
}

void pop_scene(void) {
    dispatch(MANAGER->current, 1);
    unsigned index = --MANAGER->depth;
    Scene *previous = MANAGER->stack[index];
    MANAGER->current = previous;
    dispatch(previous, 5);
}

typedef struct {
    u8 cursor, unused;
    u16 held, pressed, released;
    u32 action;
    u8 history[8];
} Keys;

void poll_keys(void) {
    Keys *k = (Keys *)0x03003d0c;
    u16 now = ~*(volatile u16 *)0x04000130;
    k->pressed = now & ~k->held;
    k->released = k->held & ~now;
    k->held = now;
    if (k->pressed) {
        k->history[k->cursor++] = (u8)k->pressed;
        if (k->cursor >= 8)
            k->cursor = 0;
    }
    if ((now & 0x30b) == 0x30b && k->action)
        LINK(soft_reset, void (*)(u32))(k->action);
}

// 0800a95e  Both callers pass a positive length (4 or 6).
int matches_key_sequence(u32 count, const u16 *sequence) {
    const Keys *k = (const Keys *)0x03003d0c;
    if (!k->pressed)
        return 0;
    unsigned cursor = k->cursor;
    do {
        cursor = cursor ? cursor - 1 : 7;
        if (sequence[--count] != k->history[cursor])
            return 0;
    } while (count);
    return 1;
}

void game_loop(void) {
    do {
        dispatch(MANAGER->current, 2);
        mix_frame();
        wait_frame(1);
        poll_keys();
    } while (!dispatch(MANAGER->current, 3));
}

// 08009a80  A modal scene restores its caller without invoking method 5.
void run_scene(void *object) {
    Scene *next = object;
    if (*(volatile u32 *)0x08000000 != 0xea00002e)
        *(volatile u32 *)0x03000008 = 0x03000104;
    unsigned index = MANAGER->depth++;
    Scene *previous = MANAGER->current;
    MANAGER->stack[index] = previous;
    dispatch(previous, 1);
    dispatch(next, 0);
    MANAGER->current = next;
    game_loop();
    dispatch(MANAGER->current, 1);
    index = --MANAGER->depth;
    MANAGER->current = MANAGER->stack[index];
}

void game_entry(void) {
    u32 local;
    init_game(&local);
    load_options(ACTIVE);
    init_block((u8 *)0x03000028);
    group_a(ACTIVE->field[2]);
    group_b(ACTIVE->field[3]);
    change_scene((Scene *)0x03004b04);
    game_loop();
}

// Both menu branches rejoin at 08003e82.
static void adjust(unsigned field, void (*apply)(u8)) {
    volatile u16 *pressed = (volatile u16 *)0x03003d10;
    u8 *value = &ACTIVE->field[field];
    if ((*pressed & 32) && *value) {
        apply(--*value);
        queue_effect(0);
    }
    if ((*pressed & 16) && *value < 8) {
        apply(++*value);
        queue_effect(0);
    }
}
void adjust_a(void) { adjust(2, group_a); }
void adjust_b(void) { adjust(3, group_b); }

int read_flag(const u8 *record) {
    unsigned index = record[4];
    const u8 *flags = (const u8 *)0x03000028;
    return (flags[index / 8] >> (index % 8)) & 1;
}

u8 *queue_effect(unsigned index) {
    for (unsigned i = 0; i < 16; i++) {
        u8 *slot = (u8 *)(0x0203f400 + i * 64);
        if (slot[12] & 1)
            continue;
        *(u32 *)(slot + 44) = 0x4000;
        *(u32 *)(slot + 36) = ROM_ADDR(rom_085e6f18) + index * 12;
        slot[16] = 64;
        slot[17] = 0;
        slot[12] = 31;
        return slot;
    }
    return 0;
}

void upload_oam(void) {
    DMA3->source = 0x0202be24;
    DMA3->target = 0x07000000;
    DMA3->count = 256;
    DMA3->control = 0x8400;
}
void reset_oam(void) {
    *(volatile u32 *)0x03004cb8 = 0;
    DMA3->source = 0x03004cb8;
    DMA3->target = 0x0202be24;
    DMA3->count = 256;
    DMA3->control = 0x8500;
}
void place_indicator(u32 x, u32 y) {
    u32 *attrs = *(u32 **)0x030000d4;
    *attrs = (*attrs & 0xfe00ff00u) | ((x & 63) << 19) | ((y & 31) << 3);
    upload_oam();
}

extern void run_constructors(void);
extern void clear_video(void);
extern void init_interrupts(void);
extern void load_save(void);
extern void init_audio(unsigned rate);

// 0800992c  Normal startup supplies stack storage.
void *init_game(void *storage) {
    if (!storage) {
        storage = allocate_storage(1);
        if (!storage)
            return 0;
    }
    MANAGER->depth = 0;
    *(volatile u16 *)0x04000204 = 0x4014;
    *(volatile u32 *)0x03004cb8 = 0;
    // A DMA3 count of zero transfers 65536 words.
    for (unsigned i = 0; i < 2; i++) {
        DMA3->source = 0x03004cb8;
        DMA3->target = i ? 0x03000000 : 0x02000000;
        DMA3->count = i ? 0x1f80 : 0;
        DMA3->control = 0x8500;
    }
    clear_video();
    run_constructors();
    volatile u32 *state = (volatile u32 *)0x03000008;
    volatile u8 *probe = (volatile u8 *)0x0e000000;
    *state = 0x030005e4;
    probe[0] = 0x34;
    probe[1] = 0x56;
    init_interrupts();
    load_save();
    if (probe[0] == 0x34 && probe[1] == 0x56)
        *state = 0x03000104;
    init_audio(0x36b0);
    MANAGER->current = (Scene *)&MANAGER->initial;
    // Keep STR because ARM7TDMI ignores the two low address bits.
    __asm__ volatile("str %0, [%1]" ::"l"((u32)scene_frame), "l"(0x03003b87u) : "memory");
    *(volatile u16 *)0x04000200 |= 1;
    return storage;
}

// Default scene methods.
void empty_scene_enter(Scene *scene) { (void)scene; } // 0800f7e0
void empty_scene_exit(Scene *scene) { (void)scene; }  // 0800f804
void empty_scene_frame(Scene *scene) { (void)scene; } // 0800f85c
int scene_not_done(Scene *scene) {
    (void)scene;
    return 0;
}                                                      // 0800f860
void empty_scene_update(Scene *scene) { (void)scene; } // 0800f86c
void empty_scene_f864(Scene *scene) { (void)scene; }   // 0800f864
void empty_scene_f868(Scene *scene) { (void)scene; }   // 0800f868
