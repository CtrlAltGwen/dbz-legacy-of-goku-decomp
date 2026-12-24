#include "runtime.h"
#include "pointer.h"
#include "map_events.h"
#include "save.h"
#include "maps.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(group_b);
LINKED_ROUTINE(group_a);
LINKED_ROUTINE(acquire_palette);
LINKED_ROUTINE(allocate_object);
LINKED_ROUTINE(begin_message);
LINKED_ROUTINE(change_scene);
LINKED_ROUTINE(clear_tiles);
LINKED_ROUTINE(clear_video);
LINKED_ROUTINE(draw_dialogue_frames);
LINKED_ROUTINE(draw_frame);
LINKED_ROUTINE(draw_menu);
LINKED_ROUTINE(draw_menu_label);
LINKED_ROUTINE(draw_text);
LINKED_ROUTINE(enter_behavior);
LINKED_ROUTINE(enter_message_box);
LINKED_ROUTINE(grow_rect);
LINKED_ROUTINE(init_behavior);
LINKED_ROUTINE(init_block);
LINKED_ROUTINE(interaction_point);
LINKED_ROUTINE(level_up_message);
LINKED_ROUTINE(list_quests);
LINKED_ROUTINE(menu_cursor);
LINKED_ROUTINE(object_bounds);
LINKED_ROUTINE(object_message);
LINKED_ROUTINE(open_window);
LINKED_ROUTINE(place_indicator);
LINKED_ROUTINE(play_effect);
LINKED_ROUTINE(pop_scene);
LINKED_ROUTINE(prepare_sprites);
LINKED_ROUTINE(prepend_zone);
LINKED_ROUTINE(print_text);
LINKED_ROUTINE(push_scene);
LINKED_ROUTINE(queue_effect);
LINKED_ROUTINE(refresh_player);
LINKED_ROUTINE(remove_zone);
LINKED_ROUTINE(reset_affine);
LINKED_ROUTINE(reset_oam);
LINKED_ROUTINE(reset_player);
LINKED_ROUTINE(reset_tiles);
LINKED_ROUTINE(reset_voices);
LINKED_ROUTINE(retire_effect);
LINKED_ROUTINE(run_conversation);
LINKED_ROUTINE(run_scene);
LINKED_ROUTINE(set_passability);
LINKED_ROUTINE(set_xp);
LINKED_ROUTINE(show_image);
LINKED_ROUTINE(show_message);
LINKED_ROUTINE(show_picture);
LINKED_ROUTINE(start_fade);
LINKED_ROUTINE(start_music);
LINKED_ROUTINE(step_message);
LINKED_ROUTINE(stop_music);
LINKED_ROUTINE(submit_tiles);
LINKED_ROUTINE(sync_options);
LINKED_ROUTINE(unpack_graphic);
LINKED_ROUTINE(unregister_object);
LINKED_ROUTINE(update_level);
LINKED_ROUTINE(update_objects);
LINKED_ROUTINE(upload_sprites);
LINKED_ROUTINE(window_printf);
LINKED_ROUTINE(write_lines);
// Menu scenes and item effects.
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned int u32;
#define REG16(a) (*(volatile u16 *)(a))
#define REG8(a) (*(volatile u8 *)(a))
#define CALL(addr, type) ((type)((addr) | 1u))

// Text, background and border layers.
#define WINDOW 0x02029d94
#define BACK 0x0202a5b8
#define FRAME 0x0202addc
#define CURSOR ((volatile short *)0x02029d9e)
#define CLEAR(w) LINK(clear_tiles, void (*)(u32))(w)
#define SUBMIT(w) LINK(submit_tiles, void (*)(u32))(w)
#define HIDE(w) LINK(reset_tiles, void (*)(u32))(w)
#define DRAW_FRAME(w, f) LINK(draw_frame, void (*)(u32, u32))(w, f)
#define DRAW_TEXT(w, s) LINK(draw_text, void (*)(u32, const char *))(w, s)
#define DRAW_LINE(w, s) LINK(write_lines, void (*)(u32, const char *))(w, s)
#define PRINTF LINK(window_printf, void (*)(u32, const char *, ...))
#define MENU_FRAME(m, w) LINK(draw_menu_label, void (*)(u32, u32))(m, w)
#define MENU_ITEMS(m, w) LINK(draw_menu, void (*)(u32, u32))(m, w)
#define MENU_INPUT(m, c) LINK(menu_cursor, int (*)(u32, volatile u8 *))(m, c)
#define POINTER(x, y) LINK(place_indicator, void (*)(unsigned, unsigned))(x, y)
#define STRLEN(s) string_length((const unsigned char *)(s))
#define QUEUE_EFFECT(n) LINK(queue_effect, void (*)(unsigned))(n)
#define LEAVE_SCENE() LINK(pop_scene, void (*)(void))()
#define RUN_SCENE(s) LINK(run_scene, void (*)(void *))(s)
#define CHANGE_SCENE(s) LINK(change_scene, void (*)(void *))(s)
// 240 by 160 bitmap in VRAM with tile indices at 0202b600.
#define SHOW_PICTURE(g) LINK(show_picture, void (*)(u32, u32, u32))(g, 0x0202b600, 0x06000000)
#define SHOW_MESSAGE(m) LINK(prepend_zone, void (*)(u32))(m)

#define LANGUAGE (*(volatile u8 *)0x03000020)
#define TEXT(n) (((const char *const *const *)ROM_ADDR(rom_085ea164))[LANGUAGE][n])
#define CREDITS ((const char *const *const *)ROM_ADDR(rom_0815a908))
#define PRESSED (*(volatile u16 *)0x03003d10)
#define HELD (*(volatile u16 *)0x03003d0e)
#define FRAMES (*(volatile int *)0x03003b68)
// Decrement the scene stack depth before closing.
#define DEPTH (*(volatile u8 *)0x03003b5c)
#define KEY_A 1
#define KEY_B 2
#define KEY_SELECT 4
#define KEY_START 8
#define KEY_RIGHT 0x10
#define KEY_LEFT 0x20
#define KEY_UP 0x40
#define KEY_DOWN 0x80

typedef struct {
    const int *table;
    union {
        u8 cursor;
        s8 first;
        int value;
    };
    int extra;
} Scene;
static void close_menu(void) {
    QUEUE_EFFECT(0);
    LEAVE_SCENE();
}
// Center the empty-list message on row 10.
static void center_line10(const char *text) {
    CURSOR[0] = 15 - ((STRLEN(text) + 1) >> 1);
    CURSOR[1] = 10;
    DRAW_TEXT(WINDOW, text);
}
static void open_frame(u32 frame) {
    CLEAR(BACK);
    SUBMIT(BACK);
    CLEAR(FRAME);
    DRAW_FRAME(FRAME, frame);
    SUBMIT(FRAME);
}

// Completed quests (scene 03000598).
#define QUESTS ((volatile int *)0x03004b84)
// 08001600.
void enter_quests(Scene *scene) {
    HIDE(BACK);
    CLEAR(FRAME);
    DRAW_FRAME(FRAME, ROM_ADDR(rom_08010404));
    SUBMIT(FRAME);
    POINTER(2, 16);
    LINK(list_quests, void (*)(volatile int *))(QUESTS);
    scene->cursor = 0;
}
// 08001632  Show up to nine quests.
void draw_quests(Scene *scene) {
    CLEAR(WINDOW);
    pulse_menu_pointer();
    MENU_ITEMS(ROM_ADDR(rom_08010404) + 8, WINDOW);
    if (QUESTS[0] == 0)
        center_line10(TEXT(11));
    else
        for (int i = 0; i < 9 && QUESTS[0] > scene->first + i; i++) {
            CURSOR[0] = 6;
            CURSOR[1] = i + 6;
            DRAW_TEXT(WINDOW, (const char *)QUESTS[scene->first + i + 1]);
        }
    SUBMIT(WINDOW);
}
// 080016b2  A or B closes the list. Up and Down scroll.
int scroll_quests(Scene *scene) {
    if (PRESSED & KEY_A || PRESSED & KEY_B)
        close_menu();
    u16 keys = PRESSED;
    if (keys & KEY_UP && scene->cursor)
        scene->cursor--;
    if (keys & KEY_DOWN && QUESTS[0] > scene->first + 9)
        scene->first++;
    return 0;
}

// Item callbacks from 085e9dd4.
int no_effect(void) { return 0; }
// 08001728  Quarter and full healing share the combat routines.

// Inventory groups 34 items into 13 categories.
typedef struct {
    int count, category;
} Entry;
#define ENTRIES ((volatile Entry *)0x0202c224)
#define TOTALS ((volatile u8 *)0x0202c28c)
#define OWNED ((volatile u8 *)0x0300004e)
#define CATEGORY ((const u8 *)ROM_ADDR(rom_081f41f4))
typedef struct {
    u8 cursor, unused, count;
} Inventory;
typedef struct {
    const int *table;
    u8 cursor, unused, count;
} InventoryScene;
// Effect at +16 and message at +20. Message 105 means none.
typedef struct {
    u32 data[4];
    int (*use)(void);
    u8 message;
} Item;
#define ITEMS ((const Item *)ROM_ADDR(rom_085e9dd4))
// 08001766.
void count_items(InventoryScene *scene) {
    *(volatile u32 *)0x03004cb8 = 0;
    volatile u32 *dma = (volatile u32 *)0x040000d4;
    dma[0] = 0x03004cb8;
    dma[1] = (u32)TOTALS;
    ((volatile u16 *)dma)[4] = 4;
    ((volatile u16 *)dma)[5] = 0x8500;
    for (int i = 0; i < 34; i++)
        TOTALS[CATEGORY[i]] += OWNED[i];
    scene->unused = 0;
    scene->count = 0;
    for (int i = 0; i < 13; i++)
        if (TOTALS[i]) {
            ENTRIES[scene->count].category = i;
            ENTRIES[scene->count].count = TOTALS[i];
            scene->count++;
        }
}
// 080017d2.
void enter_inventory(InventoryScene *scene) {
    open_frame(ROM_ADDR(rom_08010438));
    scene->cursor = 0;
    count_items(scene);
}
// 08001802  Cursor zero exits.
void draw_inventory(InventoryScene *scene) {
    CLEAR(WINDOW);
    pulse_menu_pointer();
    MENU_ITEMS(ROM_ADDR(rom_08010440), WINDOW);
    if (scene->count == 0)
        center_line10(TEXT(12));
    else
        for (int i = 0; i < scene->count; i++) {
            volatile Entry *entry = &ENTRIES[i];
            CURSOR[0] = 5;
            CURSOR[1] = i + 6;
            const u8 *names = (const u8 *)ROM_ADDR(rom_081f2a90) + 2 * entry->category;
            int count = entry->count;
            PRINTF(WINDOW, (const char *)ROM_ADDR(rom_080019f8), count,
                   TEXT(names[count == 1 ? 0 : 1]));
        }
    if (scene->cursor == 0)
        POINTER(2, 16);
    else
        POINTER(3, scene->cursor + 5);
    SUBMIT(WINDOW);
}
// 080018b6  Use the first owned item in the selected category.
int use_inventory(InventoryScene *scene) {
    u16 keys = PRESSED;
    if (keys & KEY_UP) {
        if (scene->cursor == 0)
            scene->cursor = scene->count;
        else
            scene->cursor--;
    } else if (keys & KEY_DOWN || keys & KEY_SELECT) {
        scene->cursor++;
        if (scene->cursor > scene->count)
            scene->cursor = 0;
    }
    if (keys & KEY_B || (keys & KEY_A && scene->cursor == 0)) {
        close_menu();
        return 0;
    }
    if (!(keys & KEY_A))
        return 0;
    int category = ENTRIES[scene->cursor - 1].category;
    for (int i = 0; i < 34; i++) {
        if (!OWNED[i] || CATEGORY[i] != category)
            continue;
        const Item *item = &ITEMS[i];
        if (item->use()) {
            OWNED[i]--;
            QUEUE_EFFECT(1);
            if (item->message != 105) {
                volatile u8 *message = (volatile u8 *)0x030005a8;
                *(volatile u32 *)message = LINK_ADDRESS(object_message);
                ((volatile u16 *)message)[2] = 0x8000;
                ((volatile u16 *)message)[3] = 0x8000;
                ((volatile u16 *)message)[4] = 0x7fff;
                ((volatile u16 *)message)[5] = 0x7fff;
                message[12] = 3;
                message[13] = item->message;
                DEPTH--;
                LEAVE_SCENE();
                SHOW_MESSAGE(0x030005a8);
            }
        } else
            QUEUE_EFFECT(5);
        break;
    }
    count_items(scene);
    if (scene->cursor > scene->count)
        scene->cursor = 0;
    return 0;
}

// Attacks (scene 030005b8).
#define ATTACKS (*(volatile u8 *)0x0300004d)
// 08001a1c.
void enter_attacks(void) {
    open_frame(ROM_ADDR(rom_08010470));
    POINTER(2, 16);
}
// 08001a48  Learned attacks occupy alternate rows.
void draw_attacks(void) {
    CLEAR(WINDOW);
    pulse_menu_pointer();
    MENU_ITEMS(ROM_ADDR(rom_08010478), WINDOW);
    for (int i = 0; i < 3; i++)
        if (ATTACKS & 1 << i) {
            CURSOR[0] = 6;
            CURSOR[1] = 2 * i + 7;
            DRAW_TEXT(WINDOW, TEXT(((const u8 *)ROM_ADDR(rom_0801046c))[i]));
        }
    SUBMIT(WINDOW);
}
// 08001aa0.
int close_attacks(void) {
    if (PRESSED & KEY_A || PRESSED & KEY_B)
        close_menu();
    return 0;
}

// Save menu (scene 030005c0).
#define SAVE_MENU ROM_ADDR(rom_080104a4)
#define CONFIRM ((Scene *)0x030005c8)
// 08001ae4  Reset the cursor before resuming.
void enter_save_menu(Scene *scene) {
    scene->cursor = 0;
    ((void (*)(Scene *))scene_method(scene->table, 5))(scene);
}
// 08001af6.
void draw_save_menu(void) {
    CLEAR(WINDOW);
    pulse_menu_pointer();
    MENU_FRAME(SAVE_MENU, WINDOW);
    MENU_ITEMS(SAVE_MENU + 20, WINDOW);
    SUBMIT(WINDOW);
}
static void point_save_slot(Scene *scene) {
    int choice = scene->first;
    POINTER(5, (choice >= 2 ? 4 : choice) + 13);
}
// 08001b1c  Occupied slots require confirmation.
int choose_save_slot(Scene *scene) {
    if (MENU_INPUT(SAVE_MENU + 20, &scene->cursor)) {
        point_save_slot(scene);
        QUEUE_EFFECT(0);
    }
    u16 keys = PRESSED;
    if (keys & KEY_B) {
        close_menu();
        return 0;
    }
    if (!(keys & KEY_A))
        return 0;
    int choice = scene->first;
    if (choice == 0 || choice == 1) {
        if (valid_save_slot(choice)) {
            CONFIRM->extra = choice;
            CONFIRM->value = 1;
            RUN_SCENE(CONFIRM);
        } else {
            write_save_slot(GAME_STATE, choice);
            DEPTH--;
            LEAVE_SCENE();
            SHOW_MESSAGE(SAVE_MENU + 64);
        }
    } else if (choice == 2)
        close_menu();
    return 0;
}
// 08001bbc  Resume the menu.
void reenter_save_menu(Scene *scene) {
    CLEAR(BACK);
    SUBMIT(BACK);
    CLEAR(FRAME);
    DRAW_FRAME(FRAME, SAVE_MENU + 4);
    SUBMIT(FRAME);
    POINTER(5, scene->first + 13);
}
// 08001bf2  Overwrite prompt.
void draw_confirm(Scene *scene) {
    CLEAR(BACK);
    DRAW_FRAME(BACK, SAVE_MENU + 12);
    DRAW_FRAME(WINDOW, SAVE_MENU + 12);
    CURSOR[0] = 6;
    CURSOR[1] = 9;
    PRINTF(WINDOW, TEXT(13), scene->extra + 1);
    CURSOR[0] = 10;
    CURSOR[1] = 11;
    PRINTF(WINDOW, TEXT(14));
    CURSOR[0] = 17;
    CURSOR[1] = 11;
    PRINTF(WINDOW, TEXT(15));
    POINTER(scene->value ? 8 : 15, 11);
    SUBMIT(WINDOW);
    SUBMIT(BACK);
}
// 08001c7c  Left and Right toggle the answer. A confirms.
int confirm_save(Scene *scene) {
    u16 keys = PRESSED;
    if (keys & KEY_B || (keys & KEY_A && !scene->value))
        close_menu();
    else if (keys & KEY_A) {
        write_save_slot(GAME_STATE, scene->extra);
        DEPTH -= 2;
        LEAVE_SCENE();
        SHOW_MESSAGE(SAVE_MENU + 64);
    } else if (keys & KEY_LEFT || keys & KEY_RIGHT)
        scene->value = !scene->value;
    return 0;
}

// Credits contain 169 lines per language.
#define CREDIT_LINES 169
#define DISPCNT REG16(0x04000000)
// 08001d0c  Reset layer 0 and configure window 0.
void enter_credits(Scene *scene) {
    scene->value = 0;
    open_frame(ROM_ADDR(rom_080104f4));
    DISPCNT = 0x2f00;
    REG8(0x04000048) = 0x3f;
    REG8(0x0400004a) = 0x3e;
    REG8(0x04000041) = 0x10;
    REG8(0x04000045) = 0x54;
    REG8(0x04000040) = 0xe0;
    REG8(0x04000044) = 0x94;
    REG16(0x04000010) = 0;
    REG16(0x04000012) = 0;
}
// 08001d5e  Wrap eleven lines around the tile map.
void draw_credits(Scene *scene) {
    CLEAR(WINDOW);
    int position = scene->value;
    unsigned first = (unsigned)position % (CREDIT_LINES * 32) >> 5;
    unsigned row = (position >> 5) + 10;
    for (int i = 0; i <= 10; i++) {
        unsigned line = first + i;
        if ((int)line >= CREDIT_LINES)
            break;
        CURSOR[0] = 2;
        CURSOR[1] = (row + i) & 31;
        DRAW_LINE(WINDOW, CREDITS[LANGUAGE][line]);
    }
    SUBMIT(WINDOW);
    REG16(0x04000012) = position >> 2;
}
// Down accelerates scrolling and Up pauses it.
static void scroll_credits(Scene *scene) {
    u16 held = HELD;
    if (held & KEY_DOWN)
        scene->value += 4;
    else if (!(held & KEY_UP))
        scene->value++;
}
// 08001dc0.
int credits_input(Scene *scene) {
    scroll_credits(scene);
    u16 keys = PRESSED;
    if (keys & KEY_A || keys & KEY_B) {
        QUEUE_EFFECT(0);
        DISPCNT = 0x1f00;
        REG16(0x04000010) = 0;
        REG16(0x04000012) = 0;
        LEAVE_SCENE();
    }
    return 0;
}
// 08001e0e  End credits over the starfield.
void enter_ending(Scene *scene) {
    setup_starfield(scene);
    scene->value = 0;
}
// 08001e1c  Start ten rows before the current position.
void draw_ending(Scene *scene) {
    CLEAR(WINDOW);
    int position = scene->value;
    unsigned row = (unsigned)position << 22 >> 27;
    int first = ((int)((unsigned)position % (179 * 32)) >> 5) - 10;
    for (int i = 0; i < 31; i++) {
        int line = first + i;
        if (line >= CREDIT_LINES)
            break;
        if (line < 0)
            continue;
        CURSOR[0] = 1;
        CURSOR[1] = (row + i) & 31;
        DRAW_LINE(WINDOW, CREDITS[LANGUAGE][line]);
    }
    SUBMIT(WINDOW);
}
// 08001e76  Scroll layer 0 vertically.
void scroll_ending(Scene *scene) {
    int offset = scene->value >> 2;
    REG16(0x04000010) = 0;
    REG16(0x04000012) = offset;
    REG16(0x04000014) = 0;
    REG16(0x04000016) = 0;
    REG16(0x04000018) = 0;
    REG16(0x0400001a) = 0;
    REG16(0x0400001c) = 0;
    REG16(0x0400001e) = 0;
}
// 08001e96  A or B returns to the title.
int ending_input(Scene *scene) {
    scroll_credits(scene);
    if (PRESSED & KEY_A || PRESSED & KEY_B)
        LINK(start_fade, void (*)(u32, u32, Scene *))(0x030000ec, 0x0300000c, scene);
    return 0;
}

// Title screen (scene 030005e4).
#define TITLE_TIMEOUT (*(volatile int *)0x030005e8)
// 08001f0c  Return to the demo after 1800 frames.
void enter_title(void) {
    LINK(clear_video, void (*)(void))();
    DISPCNT = 0x900;
    REG16(0x04000008) = 0x1c0f;
    REG16(0x0400000e) = 0x1f83;
    *(volatile u32 *)(0x0202b600 + 16) = 0x0600f800;
    SHOW_PICTURE(ROM_ADDR(rom_081c678c));
    LINK(open_window, void (*)(u32, u32, u32, u32, u32))
    (WINDOW, 0x0600e000, 0x0600c000, 15, ROM_ADDR(rom_08142510));
    SUBMIT(WINDOW);
    REG16(0x04000010) = 0;
    REG16(0x04000012) = 0;
    REG16(0x04000014) = 0;
    REG16(0x04000016) = 0;
    REG16(0x04000018) = 0;
    REG16(0x0400001a) = 0;
    REG16(0x0400001c) = 0;
    REG16(0x0400001e) = 0;
    REG16(0x04000050) = 0;
    TITLE_TIMEOUT = FRAMES + 1800;
}
// 08001f78  The prompt stays visible for 40 of every 64 frames.
void draw_title(void) {
    CLEAR(WINDOW);
    if ((FRAMES & 63) < 40) {
        const char *text = TEXT(2);
        CURSOR[0] = 9 - (STRLEN(text) >> 1);
        CURSOR[1] = 11;
        DRAW_TEXT(WINDOW, text);
    }
    SUBMIT(WINDOW);
}
// 08001fbe  Start opens the main menu.
int title_input(void) {
    if (PRESSED & KEY_START) {
        HIDE(WINDOW);
        QUEUE_EFFECT(0);
        CHANGE_SCENE((void *)0x03000018);
    } else if (TITLE_TIMEOUT < FRAMES)
        CHANGE_SCENE((void *)0x0300000c);
    return 0;
}

// Main menu (scene 03000018).
#define MAIN_MENU ROM_ADDR(rom_08010318)
#define OPEN_WINDOW LINK(open_window, void (*)(u32, u32, u32, u32, u32))
#define MENU_TIMEOUT (*(volatile int *)0x03000014)
#define PUSH_SCENE(s) LINK(push_scene, void (*)(void *))(s)
// 08000438  Select Continue when a save exists.
void enter_main_menu(Scene *scene) {
    scene->cursor = has_saved_game() ? 1 : 0;
    DISPCNT = 0x1f00;
    REG16(0x04000008) = 0x1c0f;
    REG16(0x0400000a) = 0x1d0f;
    REG16(0x0400000c) = 0x1e0f;
    REG16(0x0400000e) = 0x1f83;
    REG16(0x04000050) = 0x844;
    REG8(0x04000052) = 16;
    REG8(0x04000053) = 12;
    *(volatile u32 *)(0x0202b600 + 16) = 0x0600f800;
    SHOW_PICTURE(ROM_ADDR(rom_081de578));
    OPEN_WINDOW(WINDOW, 0x0600e000, 0x0600c000, 15, ROM_ADDR(rom_08142510));
    OPEN_WINDOW(BACK, 0x0600e800, 0x0600c000, 15, ROM_ADDR(rom_08142510));
    OPEN_WINDOW(FRAME, 0x0600f000, 0x0600c000, 15, ROM_ADDR(rom_08142510));
    DRAW_FRAME(FRAME, MAIN_MENU);
    SUBMIT(FRAME);
    init_menu_pointer(0, 1);
    POINTER(3, scene->first + 13);
    MENU_TIMEOUT = FRAMES + 3600;
    volatile u16 colors[16]; // DMA writes are invisible to the compiler
    volatile u32 *dma = (volatile u32 *)0x040000d4;
    dma[0] = 0x050001e0;
    dma[1] = (u32)colors;
    ((volatile u16 *)dma)[4] = 16;
    ((volatile u16 *)dma)[5] = 0x8000;
    for (int i = 0; i < 16; i++) {
        unsigned c = colors[i];
        colors[i] = (c & 31) >> 1 | (c >> 6 & 15) << 5 | (c >> 11 & 15) << 10;
    }
    dma[0] = (u32)colors;
    dma[1] = 0x050001c0;
    ((volatile u16 *)dma)[4] = 16;
    ((volatile u16 *)dma)[5] = 0x8000;
}
// 08000532  Palette 14 marks Continue as unavailable.
void draw_main_menu(void) {
    CLEAR(WINDOW);
    MENU_ITEMS(MAIN_MENU + 8, WINDOW);
    pulse_menu_pointer();
    if (!has_saved_game()) {
        *(volatile u8 *)WINDOW = 14;
        MENU_FRAME(MAIN_MENU - 4, WINDOW);
        *(volatile u8 *)WINDOW = 15;
    }
    SUBMIT(WINDOW);
}
// 0800056c  B returns to the title.
int main_menu_input(Scene *scene) {
    if (MENU_INPUT(MAIN_MENU + 8, &scene->cursor)) {
        POINTER(3, scene->first + 13);
        QUEUE_EFFECT(0);
    }
    u16 keys = PRESSED;
    if (keys & KEY_B) {
        HIDE(WINDOW);
        HIDE(FRAME);
        LINK(reset_affine, void (*)(void))();
        QUEUE_EFFECT(0);
        CHANGE_SCENE((void *)0x030005e4);
    } else if (keys & KEY_A || keys & KEY_START) {
        switch (scene->first) {
        case 0:
            LINK(init_block, void (*)(u32))(0x03000028);
            QUEUE_EFFECT(1);
            LINK(start_fade, void (*)(u32, u32, void *))(0x030000ec, 0x030000fc, 0);
            break;
        case 1:
            if (has_saved_game()) {
                QUEUE_EFFECT(1);
                PUSH_SCENE((void *)0x03004820);
            } else
                QUEUE_EFFECT(19);
            break;
        case 2:
            QUEUE_EFFECT(1);
            PUSH_SCENE((void *)0x03000808);
            break;
        }
    } else if (MENU_TIMEOUT < FRAMES)
        CHANGE_SCENE((void *)0x0300000c);
    return 0;
}
// 0800062e  Resume the menu.
void reenter_main_menu(Scene *scene) {
    HIDE(BACK);
    CLEAR(FRAME);
    DRAW_FRAME(FRAME, MAIN_MENU);
    SUBMIT(FRAME);
    POINTER(3, scene->first + 13);
}

// Options at 03000020.
#define OPTIONS ((volatile u8 *)0x03000020)
#define OPTIONS_MENU ROM_ADDR(rom_08010c40)
#define SAVE_OPTIONS() LINK(sync_options, void (*)(volatile u8 *))(OPTIONS)
// 08003c18.
void enter_options(Scene *scene) {
    scene->cursor = 0;
    open_frame(OPTIONS_MENU);
    POINTER(2, 9);
}
// 08003c48  Show both volumes as two digits.
void draw_options(void) {
    CLEAR(WINDOW);
    pulse_menu_pointer();
    MENU_ITEMS(OPTIONS_MENU + 20, WINDOW);
    const char *language = ((const char *const *)(OPTIONS_MENU + 64))[OPTIONS[0]];
    CURSOR[0] = 6;
    CURSOR[1] = 10;
    DRAW_TEXT(WINDOW, language);
    MENU_FRAME(OPTIONS_MENU + 8 + 3 * OPTIONS[1], WINDOW);
    CURSOR[0] = 6;
    CURSOR[1] = 14;
    PRINTF(WINDOW, (const char *)ROM_ADDR(rom_08003eb8), OPTIONS[2]);
    CURSOR[0] = 6;
    CURSOR[1] = 16;
    PRINTF(WINDOW, (const char *)ROM_ADDR(rom_08003eb8), OPTIONS[3]);
    SUBMIT(WINDOW);
}
static void close_options(void) {
    SAVE_OPTIONS();
    QUEUE_EFFECT(0);
    LEAVE_SCENE();
}
// Apply the new volume immediately.
static void adjust_volume(volatile u8 *volume, u32 apply) {
    if (PRESSED & KEY_LEFT && *volume) {
        *volume = *volume - 1;
        ((void (*)(void))(apply | 1))();
        QUEUE_EFFECT(0);
    }
    if (PRESSED & KEY_RIGHT && *volume < 8) {
        *volume = *volume + 1;
        ((void (*)(void))(apply | 1))();
        QUEUE_EFFECT(0);
    }
}
// 08003cba  B or selecting Exit saves the options.
int options_input(Scene *scene) {
    if (MENU_INPUT(OPTIONS_MENU + 20, &scene->cursor)) {
        POINTER(2, 2 * scene->first + 9);
        QUEUE_EFFECT(0);
    }
    u16 keys;
    switch ((unsigned)scene->first) {
    case 0:
        keys = PRESSED;
        if (keys & KEY_A) {
            OPTIONS[0] = OPTIONS[0] == 4 ? 0 : OPTIONS[0] + 1;
            QUEUE_EFFECT(0);
        } else if (keys & KEY_RIGHT) {
            if (OPTIONS[0] < 4)
                OPTIONS[0]++;
            QUEUE_EFFECT(0);
        } else if (keys & KEY_LEFT) {
            if (OPTIONS[0])
                OPTIONS[0]--;
            QUEUE_EFFECT(0);
        }
        break;
    case 1:
        keys = PRESSED;
        if (keys & KEY_A) {
            OPTIONS[1] = OPTIONS[1] == 2 ? 0 : OPTIONS[1] + 1;
            QUEUE_EFFECT(0);
        } else if (keys & KEY_RIGHT) {
            if (OPTIONS[1] != 2) {
                OPTIONS[1]++;
                QUEUE_EFFECT(0);
            }
        } else if (keys & KEY_LEFT && OPTIONS[1]) {
            OPTIONS[1]--;
            QUEUE_EFFECT(0);
        }
        break;
    case 2:
        adjust_volume(&OPTIONS[2], LINK_ADDRESS(group_a));
        break;
    case 3:
        adjust_volume(&OPTIONS[3], LINK_ADDRESS(group_b));
        break;
    case 4:
        keys = HELD;
        if (keys & 0x200 && keys & 0x100 && keys & KEY_UP && PRESSED & KEY_A)
            CHANGE_SCENE((void *)0x030000d8);
        else if (PRESSED & KEY_A || PRESSED & KEY_START) {
            close_options();
            return 0;
        }
        break;
    }
    if (PRESSED & KEY_B)
        close_options();
    return 0;
}

// Load menu (scene 03004820).
#define LOAD_MENU ROM_ADDR(rom_08011d66)
// 0800c348.
void enter_load_menu(Scene *scene) {
    scene->cursor = 0;
    open_frame(LOAD_MENU);
    POINTER(5, 13);
}
// 0800c378  Palette 14 marks empty slots.
void draw_load_menu(void) {
    CLEAR(WINDOW);
    pulse_menu_pointer();
    MENU_FRAME(LOAD_MENU - 10, WINDOW);
    MENU_ITEMS(LOAD_MENU + 10, WINDOW);
    *(volatile u8 *)WINDOW = 14;
    if (!valid_save_slot(0))
        MENU_FRAME(LOAD_MENU - 7, WINDOW);
    if (!valid_save_slot(1))
        MENU_FRAME(LOAD_MENU - 4, WINDOW);
    *(volatile u8 *)WINDOW = 15;
    SUBMIT(WINDOW);
}
// 0800c3d2  Two save slots and an exit.
int choose_load_slot(Scene *scene) {
    if (MENU_INPUT(LOAD_MENU + 10, &scene->cursor)) {
        point_save_slot(scene);
        QUEUE_EFFECT(0);
    }
    u16 keys = PRESSED;
    if (keys & KEY_B)
        close_menu();
    else if (keys & KEY_A) {
        int choice = scene->first;
        if (choice == 0 || choice == 1) {
            if (valid_save_slot(choice)) {
                QUEUE_EFFECT(1);
                load_save_slot(GAME_STATE, choice);
            } else
                QUEUE_EFFECT(19);
        } else if (choice == 2)
            close_menu();
    }
    return 0;
}

void show_image(void *scene, unsigned n);

// Debug menu (scene 030000d8).
typedef struct {
    const int *table;
    u8 cursor, map, sound, song, picture;
} DebugScene;
#define DEBUG_MENU ROM_ADDR(rom_0801034c)
static void point_debug(DebugScene *scene) { POINTER(2, 3 * (s8)scene->cursor + 4); }
// 08000ae8.
void enter_debug_menu(DebugScene *scene) {
    DISPCNT = 0x1f40;
    REG16(0x04000008) = 0x1c0f;
    REG16(0x0400000a) = 0x1d0f;
    REG16(0x0400000c) = 0x1e0f;
    REG16(0x0400000e) = 0x1f83;
    REG16(0x04000050) = 0x844;
    REG8(0x04000052) = 16;
    REG8(0x04000053) = 12;
    *(volatile u32 *)(0x0202b600 + 16) = 0x0600f800;
    SHOW_PICTURE(ROM_ADDR(rom_081de578));
    OPEN_WINDOW(WINDOW, 0x0600e000, 0x0600c000, 15, ROM_ADDR(rom_08142510));
    OPEN_WINDOW(BACK, 0x0600e800, 0x0600c000, 14, ROM_ADDR(rom_08142510));
    OPEN_WINDOW(FRAME, 0x0600f000, 0x0600c000, 15, ROM_ADDR(rom_08142510));
    DRAW_FRAME(FRAME, DEBUG_MENU);
    SUBMIT(FRAME);
    init_menu_pointer(0, 1);
    point_debug(scene);
}
// 08000b84  Map numbering starts at one.
void draw_debug_menu(DebugScene *scene) {
    CLEAR(WINDOW);
    pulse_menu_pointer();
    MENU_ITEMS(DEBUG_MENU + 8, WINDOW);
    const char *format = (const char *)ROM_ADDR(rom_08000e08);
    CURSOR[0] = 6;
    CURSOR[1] = 5;
    PRINTF(WINDOW, format, scene->map + 1);
    CURSOR[0] = 6;
    CURSOR[1] = 11;
    PRINTF(WINDOW, format, scene->sound);
    CURSOR[0] = 6;
    CURSOR[1] = 14;
    PRINTF(WINDOW, format, scene->song);
    CURSOR[0] = 6;
    CURSOR[1] = 17;
    PRINTF(WINDOW, format, scene->picture);
    SUBMIT(WINDOW);
}
// Adjust a value between zero and max.
static void step_number(volatile u8 *value, u16 keys, unsigned max) {
    if (keys & KEY_LEFT && *value)
        *value = *value - 1;
    if (keys & KEY_RIGHT && *value < max)
        *value = *value + 1;
}
#define MAPS ((const u32 *const *)ROM_ADDR(cartes))
#define KEY_R 0x100
#define KEY_L 0x200
// Sequencer state from audio.c.
#define SEQ_A (*(volatile u8 *)0x03003cf9)
#define SEQ_B (*(volatile u8 *)0x03003cfa)
#define SEQ_C (*(volatile u8 *)0x03003cfb)
#define SEQ_TIME (*(volatile short *)0x03003cfe)
// 08000bec  A runs the selected test and Start exits.
int debug_menu_input(DebugScene *scene) {
    if (MENU_INPUT(DEBUG_MENU + 8, &scene->cursor))
        point_debug(scene);
    u16 keys;
    switch ((unsigned)(s8)scene->cursor) {
    case 0:
        keys = PRESSED;
        step_number(&scene->map, keys, 41);
        if (keys & KEY_A) {
            LINK(reset_player, void (*)(void))();
            unsigned map = scene->map;
            load_map(map, (const void *)(MAPS[map][5] + 40));
        }
        break;
    case 1:
        if (PRESSED & KEY_A)
            PUSH_SCENE((void *)0x030007f0);
        break;
    case 2:
        keys = PRESSED;
        step_number(&scene->sound, keys, 30);
        if (keys & KEY_A)
            LINK(play_effect, void (*)(u32, unsigned, unsigned))
            (ROM_ADDR(rom_085e6f18) + 12 * scene->sound, 64, 0);
        break;
    case 3:
        keys = PRESSED;
        step_number(&scene->song, keys, 17);
        if (keys & KEY_A)
            LINK(start_music, void (*)(u32))(ROM_ADDR(rom_085b8348) + 12 * scene->song);
        if (PRESSED & KEY_B)
            LINK(stop_music, void (*)(void))();
        if (PRESSED & KEY_R) {
            LINK(reset_voices, void (*)(void))();
            SEQ_A = SEQ_B;
            SEQ_C = 1;
        }
        if (PRESSED & KEY_L) {
            LINK(reset_voices, void (*)(void))();
            SEQ_A = 0;
            SEQ_B = 1;
            SEQ_C = 1;
            short time = SEQ_TIME;
            SEQ_TIME = time >= 1 ? time - 2 : -1;
        }
        break;
    case 4:
        keys = PRESSED;
        step_number(&scene->picture, keys, 14);
        if (keys & KEY_A) {
            HIDE(WINDOW);
            HIDE(BACK);
            HIDE(FRAME);
            LINK(reset_affine, void (*)(void))();
            u32 current = *(volatile u32 *)0x03003b60;
            unsigned depth = DEPTH;
            DEPTH = depth + 1;
            ((volatile u32 *)0x03003b6c)[depth] = current;
            show_image((void *)0x030000e8, scene->picture);
            LEAVE_SCENE();
        }
        break;
    }
    if (PRESSED & KEY_START)
        LEAVE_SCENE();
    return 0;
}

// Image display (scenes 030000e4 and 030000e8).
int picture_closed(void) { return PRESSED & KEY_A; }
// 08000e4e  Reset scrolling.
void reset_picture_scroll(void) {
    REG16(0x04000010) = 0;
    REG16(0x04000012) = 0;
    REG16(0x04000014) = 0;
    REG16(0x04000016) = 0;
    REG16(0x04000018) = 0;
    REG16(0x0400001a) = 0;
    REG16(0x0400001c) = 0;
    REG16(0x0400001e) = 0;
}
// 08000e6a  Display a mode 4 image from 085e9d20.
void show_image(void *scene, unsigned n) {
    SHOW_PICTURE(ROM_ADDR(rom_085e9d20) + 12 * n);
    DISPCNT = 0x800;
    REG16(0x04000050) = 0;
    RUN_SCENE(scene);
}

// Fade to white over the scene at +12.
typedef struct {
    const int *table;
    u8 frame;
    Scene *next;
    Scene *under;
} Fade;
static void under_method(Fade *fade, unsigned slot) {
    Scene *under = fade->under;
    if (under)
        ((void (*)(Scene *))scene_method(under->table, slot))(under);
}
// 08000eac  Increment every color component on alternate frames.
void update_fade(Fade *fade) {
    under_method(fade, 2);
    if (fade->frame & 1) {
        volatile u16 colors[512]; // Written by DMA
        volatile u32 *dma = (volatile u32 *)0x040000d4;
        dma[0] = 0x05000000;
        dma[1] = (u32)colors;
        ((volatile u16 *)dma)[4] = 0x100;
        ((volatile u16 *)dma)[5] = 0x8400;
        for (int i = 0; i < 512; i++) {
            unsigned c = colors[i];
            unsigned r = (c & 31) + 1, g = (c >> 5 & 31) + 1, b = (c >> 10 & 31) + 1;
            if ((int)r > 31)
                r = 31;
            if ((int)g > 31)
                g = 31;
            if ((int)b > 31)
                b = 31;
            colors[i] = r | g << 5 | b << 10;
        }
        dma[0] = (u32)colors;
        dma[1] = 0x05000000;
        ((volatile u16 *)dma)[4] = 0x100;
        ((volatile u16 *)dma)[5] = 0x8400;
    }
    fade->frame++;
}
// 08000f48  Forward method 4 to the underlying scene.
void fade_method4(Fade *fade) { under_method(fade, 4); }
// 08000f5c  Clear the screen after 64 frames.
int white_fade_finished(Fade *fade) {
    if (fade->frame > 64) {
        LINK(clear_video, void (*)(void))();
        if (!fade->next)
            return 1;
        CHANGE_SCENE(fade->next);
    }
    return 0;
}
// 08000f7c  Fade over under and transition to next.
void start_fade(Fade *fade, Scene *next, Scene *under) {
    fade->next = next;
    fade->under = under;
    CHANGE_SCENE(fade);
    fade->frame = 0;
}

// Sprite viewer (scene 030007f0).
typedef struct {
    const int *table;
    u8 index, first, animation, unused, mode;
    volatile u8 *actor, *picture, *label;
} Viewer;
#define VIEWER ROM_ADDR(rom_08010500)
// Sprite and frame load flags.
#define VIEWER_LOADED ((volatile int *)0x030007e4)
// Eight bytes of counters per object type.
#define TYPE_USERS ((volatile int *)0x03000990)
#define SPRITES ((const u32 *const *)ROM_ADDR(rom_0815a678))
#define SPRITE_ACTORS ((const s8 *)ROM_ADDR(rom_0815a899))
#define ACTORS ((const u32 *const *)ROM_ADDR(rom_085e8824))
#define SPRITE_NAMES ((const char *const *)(ROM_ADDR(rom_0801068c) + 32))
#define ANIMATION_NAMES ((const char *const *)ROM_ADDR(rom_08010b80))
#define TYPE_OF(object) LINK(acquire_palette, unsigned (*)(u32))(object)
// 080037b0  Mark the selected row.
void point_viewer(Viewer *scene) {
    switch (scene->mode) {
    case 0:
        CURSOR[0] = 1;
        CURSOR[1] = scene->index + 1 - scene->first;
        break;
    case 1:
        CURSOR[0] = 13;
        CURSOR[1] = scene->animation + 1;
        break;
    case 2:
        CURSOR[0] = 25;
        CURSOR[1] = 15;
        break;
    }
    DRAW_LINE(WINDOW, (const char *)ROM_ADDR(rom_08003a24));
}
// 080037f4  Load the sprite and its animation if present.
void load_sprite(Viewer *scene) {
    if (VIEWER_LOADED[1])
        TYPE_USERS[2 * scene->picture[13]]--;
    const u32 *sprite = SPRITES[scene->index];
    if (sprite) {
        scene->picture[13] = TYPE_OF(*sprite);
        *(volatile u32 *)(scene->picture + 8) = LINK(unpack_graphic, u32(*)(const u32 *))(sprite);
        VIEWER_LOADED[1] = 1;
    } else {
        *(volatile u32 *)(scene->picture + 8) = 0;
        VIEWER_LOADED[1] = 0;
    }
    unsigned animation = 0;
    if (scene->mode == 1 || scene->mode == 2)
        animation = scene->animation;
    if (VIEWER_LOADED[0])
        TYPE_USERS[2 * scene->actor[13]]--;
    VIEWER_LOADED[0] = 0;
    const u32 *actor = ACTORS[SPRITE_ACTORS[scene->index]];
    if (actor && *(const u32 *)(actor[10] + 16 * animation) &&
        *(const u32 *)(VIEWER + 36 + 20 * animation)) {
        LINK(init_behavior, void (*)(volatile u8 *, const u32 *, u32, unsigned))
        (scene->actor, actor, VIEWER + 36, animation);
        VIEWER_LOADED[0] = 1;
    }
}
#define NEW_OBJECT() LINK(allocate_object, volatile u8 *(*)(void))()
#define SET_GRAPHIC(o, g) LINK(enter_behavior, void (*)(volatile u8 *, u32))(o, g)
// 0800389a.
void enter_viewer(Viewer *scene) {
    VIEWER_LOADED[1] = 0;
    scene->index = 0;
    scene->first = 0;
    scene->animation = 0;
    scene->mode = 0;
    scene->unused = 0;
    CLEAR(BACK);
    DRAW_FRAME(BACK, VIEWER + 20);
    DRAW_FRAME(BACK, VIEWER + 28);
    SUBMIT(BACK);
    reset_map_objects();
    scene->actor = NEW_OBJECT();
    scene->picture = NEW_OBJECT();
    scene->label = NEW_OBJECT();
    ((volatile u16 *)scene->picture)[0] = 200;
    ((volatile u16 *)scene->picture)[1] = 8;
    SET_GRAPHIC(scene->picture, ROM_ADDR(rom_08011160));
    scene->picture[13] = TYPE_OF(*SPRITES[scene->index]);
    scene->label[13] = TYPE_OF(ROM_ADDR(rom_0801068c));
    SET_GRAPHIC(scene->label, ROM_ADDR(rom_0801068c) - 20);
    load_sprite(scene);
}
// 08003924  Modes 1 and 2 also list animations.
void draw_viewer(Viewer *scene) {
    CLEAR(WINDOW);
    CLEAR(FRAME);
    unsigned mode = scene->mode;
    if (mode == 1 || mode == 2) {
        DRAW_FRAME(FRAME, VIEWER + 12);
        for (int i = 0; i < 17; i++) {
            CURSOR[0] = 14;
            CURSOR[1] = i + 1;
            DRAW_LINE(WINDOW, ANIMATION_NAMES[i]);
        }
    }
    if (mode <= 2) {
        DRAW_FRAME(FRAME, VIEWER + 4);
        for (int i = 0; i < 18; i++) {
            CURSOR[0] = 2;
            CURSOR[1] = i + 1;
            DRAW_LINE(WINDOW, SPRITE_NAMES[scene->first + i]);
        }
    }
    LINK(prepare_sprites, void (*)(unsigned, unsigned))(0, 1);
    LINK(upload_sprites, void (*)(void))();
    if (!VIEWER_LOADED[1]) {
        CURSOR[0] = 26;
        CURSOR[1] = 2;
        DRAW_TEXT(WINDOW, (const char *)ROM_ADDR(rom_08003a50));
        CURSOR[0] = 26;
        CURSOR[1] = 3;
        DRAW_TEXT(WINDOW, (const char *)ROM_ADDR(rom_08003a54));
    }
    if (!VIEWER_LOADED[0]) {
        CURSOR[0] = 25;
        CURSOR[1] = 15;
        DRAW_TEXT(WINDOW, (const char *)ROM_ADDR(rom_08003a58));
    }
    point_viewer(scene);
    SUBMIT(WINDOW);
    SUBMIT(FRAME);
}
// 080039f6  A switches to animation selection.
int viewer_input(Viewer *scene) {
    LINK(update_objects, void (*)(void))();
    u16 keys = PRESSED;
    switch (scene->mode) {
    case 0:
        if (keys & KEY_B) {
            LINK(reset_oam, void (*)(void))();
            HIDE(BACK);
            LEAVE_SCENE();
        } else if (keys & KEY_A) {
            scene->animation = 0;
            scene->mode = 1;
        } else if (keys & KEY_UP || HELD & KEY_LEFT) {
            if (scene->index) {
                scene->index--;
                if (scene->index < scene->first)
                    scene->first = scene->index;
            }
            load_sprite(scene);
        } else if (keys & KEY_DOWN || HELD & KEY_RIGHT) {
            if (scene->index < 108) {
                scene->index++;
                int first = scene->index - 17;
                if (first > scene->first)
                    scene->first = first;
            }
            load_sprite(scene);
        }
        break;
    case 1:
        if (keys & KEY_B)
            scene->mode = 0;
        else if (keys & KEY_A) {
            if (VIEWER_LOADED[0])
                scene->mode = 2;
        } else if (keys & KEY_UP) {
            scene->animation = scene->animation ? scene->animation - 1 : 16;
            load_sprite(scene);
        } else if (keys & KEY_DOWN) {
            scene->animation = scene->animation < 16 ? scene->animation + 1 : 0;
            load_sprite(scene);
        }
        break;
    case 2:
        if (keys & KEY_B)
            scene->mode = 1;
        else if (keys & KEY_A)
            load_sprite(scene);
        else {
            // 0 down, 1 up, 2 left, 3 right
            int direction = keys & KEY_LEFT    ? 2
                            : keys & KEY_RIGHT ? 3
                            : keys & KEY_UP    ? 1
                            : keys & KEY_DOWN  ? 0
                                               : -1;
            if (direction >= 0) {
                scene->unused = 0;
                scene->actor[19] = direction;
            }
        }
        break;
    }
    return 0;
}

// Fade in from black and wait for A.
typedef struct {
    const int *table;
    u16 time;
} FadedPicture;
#define BLDCNT (*(volatile u16 *)0x04000050)
#define BLDY (*(volatile u8 *)0x04000054)
#define PLAY_MUSIC(song) LINK(start_music, void (*)(u32))(song)
// 08004ee4.
void enter_faded_picture(FadedPicture *scene) {
    *(volatile u16 *)0x04000000 = 0x0800;
    *(volatile u16 *)0x0400000e = 0x1f83;
    BLDCNT = 0x88;
    BLDY = 16;
    scene->time = 0;
    *(volatile u32 *)(0x0202b600 + 16) = 0x0600f800;
    SHOW_PICTURE(ROM_ADDR(rom_085e9d8c));
    for (int i = 0; i < 4; i++)
        ((volatile u16 *)0x04000010)[i] = 0;
    for (int i = 0; i < 4; i++)
        ((volatile u16 *)0x04000018)[i] = 0;
    PLAY_MUSIC(ROM_ADDR(rom_085b8414));
}
// 08004f34  Each fade lasts 64 frames.
void draw_faded_picture(FadedPicture *scene) {
    unsigned time = scene->time;
    BLDY = time < 64 ? (int)(64 - time) >> 2 : (int)(time - 64) >> 2;
}
// 08004f4e.
int faded_picture_input(FadedPicture *scene) {
    if (scene->time != 64)
        scene->time++;
    else if (PRESSED & KEY_A) {
        BLDCNT = 0xc8;
        scene->time++;
    }
    if (scene->time > 128) {
        LINK(clear_video, void (*)(void))();
        PLAY_MUSIC(ROM_ADDR(rom_085b8414) - 24);
        CHANGE_SCENE((void *)0x03000018);
        DEPTH = 0;
    }
    return 0;
}

// Dialogue window (scene 03000860).
#define MESSAGE_FRAME ROM_ADDR(rom_0801114e)
// 08004fc4.
void enter_message_box(void) {
    CLEAR(WINDOW);
    DRAW_FRAME(WINDOW, MESSAGE_FRAME);
}
// 08004fd6  Restore the 15 game colors in palette 0.
void reenter_message_box(void) {
    CLEAR(WINDOW);
    DRAW_FRAME(WINDOW, MESSAGE_FRAME);
    volatile u32 *dma = (volatile u32 *)0x040000d4;
    dma[0] = *(const u32 *)ROM_ADDR(rom_085ea904) + 2;
    dma[1] = 0x05000002;
    ((volatile u16 *)dma)[4] = 15;
    ((volatile u16 *)dma)[5] = 0x8000;
}
// 08004ffe.
void submit_message_box(void) { SUBMIT(WINDOW); }
// 08005008  Finish when the message queue is empty.
int message_box_done(void) {
    LINK(step_message, void (*)(u32, u32))(WINDOW, LINK_ADDRESS(enter_message_box));
    return ((volatile u32 *)WINDOW)[5] == 0;
}
// 08005020  Restore the menu border after the message.
void show_message(u32 unused, const char *text) {
    (void)unused;
    volatile u16 *rect = (volatile u16 *)(WINDOW + 2);
    for (int i = 0; i < 4; i++)
        rect[i] = ((const u16 *)(MESSAGE_FRAME + 8))[i];
    LINK(begin_message, void (*)(u32, const char *))(WINDOW, text);
    RUN_SCENE((void *)0x03000860);
    for (int i = 0; i < 4; i++)
        rect[i] = ((const u16 *)ROM_ADDR(rom_08142510))[i];
}

// Game over.
void animate_death(volatile u8 *goku) {
    volatile int *time = (volatile int *)(goku + 36);
    if (*time == 128)
        LINK(start_fade, void (*)(u32, u32, u32))(0x030000ec, 0x03000858, 0x0300010c);
    (*time)++;
}

// Pause menu (scene 03000590).
#define PAUSE_MENU ROM_ADDR(rom_080103ac)
typedef unsigned long long u64;
// 0800e9a0  Signed quotient in r0 and remainder in r1.
#define DIVMOD(d, n) signed_divmod(d, n)
// 080012f4.
void enter_pause(Scene *scene) {
    scene->cursor = 0;
    DISPCNT = 0x80;
    REG16(0x04000008) = 0x1c0f;
    REG16(0x0400000a) = 0x1d0f;
    REG16(0x0400000c) = 0x1e0f;
    REG16(0x0400000e) = 0x1f83;
    REG16(0x04000050) = 0x844;
    REG8(0x04000052) = 16;
    REG8(0x04000053) = 12;
    LINK(clear_video, void (*)(void))();
    *(volatile u32 *)(0x0202b600 + 16) = 0x0600f800;
    SHOW_PICTURE(ROM_ADDR(rom_081de578));
    OPEN_WINDOW(WINDOW, 0x0600e000, 0x0600c000, 15, ROM_ADDR(rom_08142510));
    OPEN_WINDOW(BACK, 0x0600e800, 0x0600c000, 14, ROM_ADDR(rom_08142510));
    OPEN_WINDOW(FRAME, 0x0600f000, 0x0600c000, 15, ROM_ADDR(rom_08142510));
    init_menu_pointer(0, 1);
    // Resume by redrawing borders and cursor.
    ((void (*)(Scene *))scene_method(scene->table, 5))(scene);
    DISPCNT = 0x1f00;
    for (int i = 0; i < 6; i++)
        REG16(0x04000014 + 2 * i) = 0;
}
// 08001398  Play time uses 60 frames per second.
extern unsigned player_level(void);
extern int player_xp_left(void);
void draw_pause(void) {
    CLEAR(WINDOW);
    MENU_ITEMS(PAUSE_MENU, WINDOW);
    MENU_ITEMS(PAUSE_MENU + 44, WINDOW);
    CURSOR[0] = 20;
    CURSOR[1] = 3;
    PRINTF(WINDOW, (const char *)ROM_ADDR(rom_080015ac), (int)player_level());
    CURSOR[0] = 20;
    CURSOR[1] = 5;
    PRINTF(WINDOW, (const char *)ROM_ADDR(rom_080015ac), *(volatile int *)0x030007d4);
    CURSOR[0] = 20;
    CURSOR[1] = 7;
    PRINTF(WINDOW, (const char *)ROM_ADDR(rom_080015ac), player_xp_left());
    CURSOR[0] = 21;
    CURSOR[1] = 12;
    PRINTF(WINDOW, (const char *)ROM_ADDR(rom_080015b8), *(volatile int *)0x030007cc);
    CURSOR[0] = 21;
    CURSOR[1] = 14;
    PRINTF(WINDOW, (const char *)ROM_ADDR(rom_080015b8), *(volatile int *)0x030007c4);
    CURSOR[0] = 20;
    CURSOR[1] = 17;
    int time = (int)elapsed_frames(GAME_STATE);
    if (time > 0x14996c4)
        PRINTF(WINDOW, (const char *)ROM_ADDR(rom_080015c8));
    u64 seconds = DIVMOD(60, time);
    u64 minutes = DIVMOD(60, (int)seconds);
    u64 hours = DIVMOD(60, (int)minutes);
    PRINTF(WINDOW, (const char *)ROM_ADDR(rom_080015d4), (int)hours, (int)(hours >> 32),
           (int)(minutes >> 32));
    pulse_menu_pointer();
    SUBMIT(WINDOW);
}
// 08001468  A or Start selects an entry. B closes the menu.
int pause_input(Scene *scene) {
    if (MENU_INPUT(PAUSE_MENU, &scene->cursor)) {
        POINTER(2, scene->first + 11);
        QUEUE_EFFECT(0);
    }
    u16 keys = PRESSED;
    if (keys & KEY_B) {
        QUEUE_EFFECT(0);
        LEAVE_SCENE();
    } else if (keys & KEY_A || keys & KEY_START) {
        static void *const entries[] = {
            (void *)0x03000598, (void *)0x030005a0,
            (void *)0x030005b8,                     // Quests, inventory and attacks
            (void *)0x030005c0, (void *)0x03000808, // Save and options
        };
        unsigned entry = scene->first;
        if (entry < 5) {
            QUEUE_EFFECT(1);
            PUSH_SCENE(entries[entry]);
        } else if (entry == 5) {
            PUSH_SCENE((void *)0x030005d4); // Silent credits
        } else if (entry == 6) {
            QUEUE_EFFECT(0);
            LEAVE_SCENE();
        }
    }
    return 0;
}
// 08001520  Redraw the three borders on return.
void reenter_pause(Scene *scene) {
    HIDE(BACK);
    CLEAR(FRAME);
    DRAW_FRAME(FRAME, PAUSE_MENU - 24);
    DRAW_FRAME(FRAME, PAUSE_MENU - 16);
    DRAW_FRAME(FRAME, PAUSE_MENU - 8);
    SUBMIT(FRAME);
    POINTER(2, scene->first + 11);
}

// Map and script messages.
#define ITEM_TEXT ((const u8 *)ROM_ADDR(rom_085ea8df))
#define SAY(text) LINK(show_message, void (*)(u32, const char *))(0x03000860, text)
#define SPRINTF LINK(print_text, void (*)(char *, const char *, ...))
#define REMOVE_OBJECT(o) LINK(retire_effect, void (*)(void *))(o)
// Item counts follow the save flags.
#define ITEM_COUNT(item) (*(volatile u8 *)(GAME_STATE + 38 + (item)))
typedef struct {
    const int *table;
    u8 item;
} ItemObject;
// 08004bc6  Skip pickups when the bag is full.
void pick_up_item(ItemObject *object) {
    if (bag_full(GAME_STATE, object->item))
        return;
    SAY(TEXT(ITEM_TEXT[object->item]));
    ITEM_COUNT(object->item)++;
}
// 0800d4c8  Show the message and remove the triggering object.
void item_message(void *object, unsigned item) {
    SAY(TEXT(ITEM_TEXT[item]));
    REMOVE_OBJECT(object);
}
// 0800d4ec  Also add the item to the bag.
void give_item(void *object, unsigned item) {
    ITEM_COUNT(item)++;
    SAY(TEXT(ITEM_TEXT[item]));
    REMOVE_OBJECT(object);
}
typedef struct {
    const int *table;
    int amount;
} RewardObject;
#define EXPERIENCE (*(volatile int *)0x030007d4)
#define GOKU (*(u8 *volatile *)0x030007b4)
// 08004c16  Award experience before checking for a level increase.
void gain_experience(RewardObject *reward) {
    char text[64];
    SPRINTF(text, TEXT(65), reward->amount);
    SAY(text);
    EXPERIENCE += reward->amount;
    u8 *stats = *(u8 **)(GOKU + 60);
    volatile int *total = (volatile int *)(stats + 0x84);
    *total += reward->amount;
    LINK(set_xp, void (*)(int))(*total);
    if (LINK(update_level, int (*)(u8 *))(stats)) {
        LINK(level_up_message, void (*)(void))();
        LINK(refresh_player, void (*)(void))();
    }
}
// 08004c8a  Speed increase.
void speed_up(ItemObject *object) {
    QUEUE_EFFECT(6);
    SAY(TEXT(66));
    *(volatile u16 *)0x030007ae += object->item;
}
// 08005d6c  Levels at 03000984 are zero-based.
void level_up_message(void) {
    char text[64];
    SPRINTF(text, TEXT(67), *(volatile int *)0x03000984 + 1);
    QUEUE_EFFECT(6);
    SAY(text);
}
// 08006394  Display a sign or character message.
int object_message(u8 *object) {
    SAY(TEXT(object[13]));
    LINK(remove_zone, void (*)(u8 *))(object);
    return 1;
}

// Map items use the table at 085e9dd4.
#define OBJECT_BOUNDS(out, o) LINK(object_bounds, void (*)(s16 *, u8 *))(out, o)
#define GROW_RECT(out, in, n) LINK(grow_rect, void (*)(s16 *, s16 *, int))(out, in, n)
#define INTERACTION_POINT() LINK(interaction_point, u32 (*)(void))()
#define SET_PASSABILITY(rect, open)                                                                \
    LINK(set_passability, void (*)(u32, s16 *, int, int))                                          \
    (*(volatile u32 *)0x030005fc, rect, open, 0)
// Spawn event 6 blocks the tile.
int collectible_event(u8 *object, int event) {
    s16 bounds[4], rect[4], area[4];
    if (event == 0) {
        OBJECT_BOUNDS(bounds, object);
        for (int i = 0; i < 4; i++)
            rect[i] = bounds[i];
        GROW_RECT(area, rect, 2);
        u32 point = INTERACTION_POINT();
        s16 x = point, y = point >> 16;
        if (x < area[0] || x >= area[2] || y < area[1] || y >= area[3])
            return 0;
        unsigned item = *(volatile u32 *)(object + 60);
        if (bag_full(GAME_STATE, item)) {
            QUEUE_EFFECT(5);
            SAY(TEXT(item == 19 ? 69 : 68)); // Out of beans or herbs
            return 1;
        }
        QUEUE_EFFECT(7);
        ((void (*)(u8 *, unsigned, u32))ITEMS[item].data[3])(object, item, ITEMS[item].data[3]);
        SET_PASSABILITY(rect, 1);
        return 1;
    }
    if (event == 6) {
        OBJECT_BOUNDS(rect, object);
        SET_PASSABILITY(rect, 0);
    }
    return 0;
}

// The table at 0815c110 holds 80 conversations with 24-byte lines.
typedef struct {
    u8 speaker, next, unused[2];
    const char *text[5];
} Line;
#define CONVERSATIONS ((const Line *const *)ROM_ADDR(rom_0815c110))
#define PORTRAITS ((const u32 *const *)ROM_ADDR(rom_0815a678))
#define DIALOGUE_PALETTE (*(const u32 *)ROM_ADDR(rom_085ea904))
#define TEXT_BOX ((volatile s16 *)0x03000868)
#define PORTRAIT_BOX ((volatile s16 *)0x03000870)
#define WINDOW_RECT ((volatile s16 *)0x02029d96)
#define DEFAULT_RECT ((const s16 *)ROM_ADDR(rom_08142510))
#define DIALOGUE_SCENE ((void *)0x03000864)
#define GOKU_Y (*(volatile s16 *)0x030007be)
#define CAMERA_Y (*(volatile s16 *)0x03000606)
typedef struct {
    u32 source, target;
    u16 count, control;
} Dma;
#define DMA3 ((volatile Dma *)0x040000d4)
#define FREE_OBJECT(o) LINK(unregister_object, void (*)(volatile u8 *))(o)
#define UPDATE_OBJECTS() LINK(prepare_sprites, void (*)(unsigned, unsigned))(0, 1)
#define REFRESH() LINK(upload_sprites, void (*)(void))()
#define BEGIN_MESSAGE(w, s) LINK(begin_message, void (*)(u32, const char *))(w, s)
#define STEP_MESSAGE(w, f) LINK(step_message, void (*)(u32, u32))(w, f)
#define LOAD_SPRITE(s) LINK(unpack_graphic, u32 (*)(const u32 *))(s)

// Place the dialogue window opposite the player.
void run_conversation(int conversation, volatile u8 *state) {
    const Line *lines = CONVERSATIONS[conversation];
    struct {
        u8 conversation, unused;
        u16 first;
    } event;
    event.conversation = conversation;
    event.first = *state;
    DMA3->source = DIALOGUE_PALETTE + 2;
    DMA3->target = 0x05000002;
    DMA3->count = 15;
    DMA3->control = 0x8000;
    for (;;) {
        const Line *line = &lines[*state];
        *state = line->next;
        if (line->speaker == 0xff) {
            CLEAR(WINDOW);
            SUBMIT(WINDOW);
            notify_quests(3, (int)&event);
            return;
        }
        s16 top = (s16)(GOKU_Y >> 4) - CAMERA_Y > 64 ? 3 : 13;
        TEXT_BOX[1] = top;
        PORTRAIT_BOX[1] = top;
        if (line->speaker == 0x34 || line->speaker == 0x62) {
            PORTRAIT_BOX[0] = 2;
            TEXT_BOX[0] = 8;
        } else {
            PORTRAIT_BOX[0] = 24;
            TEXT_BOX[0] = 3;
        }
        TEXT_BOX[2] = TEXT_BOX[0] + 19;
        TEXT_BOX[3] = top + 4;
        PORTRAIT_BOX[2] = PORTRAIT_BOX[0] + 4;
        PORTRAIT_BOX[3] = top + 4;
        for (int i = 0; i < 4; i++)
            WINDOW_RECT[i] = TEXT_BOX[i];
        CLEAR(WINDOW);
        BEGIN_MESSAGE(WINDOW, line->text[LANGUAGE]);
        s16 grown[4];
        GROW_RECT(grown, (s16 *)TEXT_BOX, 1);
        for (int i = 0; i < 4; i++)
            TEXT_BOX[i] = grown[i];
        const u32 *portrait = PORTRAITS[(s8)line->speaker];
        volatile u8 *object = NEW_OBJECT();
        object[13] = TYPE_OF(*portrait);
        *(volatile u32 *)object = (u16)(PORTRAIT_BOX[0] * 8) | (u32)(u16)(PORTRAIT_BOX[1] * 8)
                                                                   << 16;
        object[12] = 0;
        *(volatile u32 *)(object + 8) = LOAD_SPRITE(portrait);
        SET_GRAPHIC(object, ROM_ADDR(rom_08011160));
        UPDATE_OBJECTS();
        CLEAR(WINDOW);
        DRAW_FRAME(WINDOW, (u32)TEXT_BOX);
        DRAW_FRAME(WINDOW, (u32)PORTRAIT_BOX);
        RUN_SCENE(DIALOGUE_SCENE);
        for (int i = 0; i < 4; i++)
            WINDOW_RECT[i] = DEFAULT_RECT[i];
        TYPE_USERS[2 * object[13]]--;
        FREE_OBJECT(object);
        UPDATE_OBJECTS();
        REFRESH();
    }
}

// 08005500  Resume at line start.
void talk(int conversation, int start) {
    volatile u8 *state = (volatile u8 *)0x03000028 + 0x4e + conversation;
    *state = start;
    run_conversation(conversation, state);
}

// Dialogue scene methods (0800f3c0).
void draw_dialogue_frames(void) {
    CLEAR(WINDOW);
    DRAW_FRAME(WINDOW, (u32)TEXT_BOX);
    DRAW_FRAME(WINDOW, (u32)PORTRAIT_BOX);
}
// 08005514.
void submit_dialogue(void) { SUBMIT(WINDOW); }
// 0800551e.
void refresh_dialogue(void) { REFRESH(); }
// 08005526  Advance the text and redraw borders.
int dialogue_done(void) {
    STEP_MESSAGE(WINDOW, LINK_ADDRESS(draw_dialogue_frames));
    return *(volatile u32 *)(WINDOW + 20) == 0;
}

// 080052a0  Copy a 32 by 32 portrait.
typedef struct {
    u16 index, tile;
    u32 target;
} SpriteCursor;
#define OAM_SHADOW ((volatile u32 *)0x0202be24)
void draw_portrait(volatile u8 *object, SpriteCursor *cursor) {
    DMA3->source = *(volatile u32 *)(object + 8);
    DMA3->target = cursor->target;
    DMA3->count = 0x80;
    DMA3->control = 0x8400;
    volatile u32 *entry = OAM_SHADOW + 2 * cursor->index++;
    entry[0] = 0x80000000u | (*(volatile u16 *)object & 0x1ff) << 16 |
               (*(volatile u16 *)(object + 2) & 0xff);
    entry[1] = (entry[1] & 0xffff0000u) | (object[13] & 15) << 12 | (cursor->tile & 0x3ff);
    cursor->target += 0x200;
    cursor->tile += 16;
}

// 080056da  Quest titles for the menu.
#define QUEST_COUNT 75
#define QUEST_DATA ((const u8 *const *)ROM_ADDR(rom_08569e24))
#define QUEST_TITLES ((const char *const *const *)ROM_ADDR(rom_08569f50))
#define QUEST_STARTED ((volatile u8 *)0x03000038)
void list_quests(volatile int *list) {
    list[0] = 0;
    for (int i = 0; i < QUEST_COUNT; i++) {
        unsigned title = QUEST_DATA[i][0];
        if (title == 0 || !(QUEST_STARTED[i >> 3] & 1 << (i & 7)))
            continue;
        list[1 + list[0]++] = (int)QUEST_TITLES[LANGUAGE][title];
    }
}

// Script commands for dialogue, images and fades.
#define SHOW_IMAGE(scene, n) LINK(show_image, void (*)(u32, unsigned))(scene, n)
#define CURRENT_MAP (*(volatile int *)0x030005f8)
// 0800cf4c  Start conversation command[4].
void script_conversation(const u8 *command) {
    u8 state = command[5];
    LINK(run_conversation, void (*)(int, u8 *))(command[4], &state);
}
// 0800cf60  Full-screen image from 085e9d20.
void script_image(const u8 *command) {
    SHOW_IMAGE(0x030000e8, command[4]);
    PRESSED = 0;
    REG8(0x03003d0c) = 0;
}
// 0800df70  Message record at command + 8.
void script_message(const u8 *command) {
    if ((s8)command[4] == CURRENT_MAP)
        SHOW_MESSAGE((u32)(command + 8));
}

// Fade all 512 colors to black.
typedef struct {
    const int *table;
    int count;
    u16 palette[512];
} DarkFade;
// 0800cf84.
void enter_dark_fade(DarkFade *fade) {
    fade->count = 64;
    DMA3->source = 0x05000000;
    DMA3->target = (u32)fade->palette;
    DMA3->count = 0x200;
    DMA3->control = 0x8000;
}
// 0800cfa0  Only the low halfword of each product matters.
void draw_dark_fade(DarkFade *fade) {
    volatile u16 colors[512]; // Keep this DMA source
    u32 level = fade->count << 10;
    for (int i = 0; i < 512; i++) {
        u32 c = fade->palette[i];
        int r = (int)((c & 31) * level) >> 16;
        int g = (int)((c >> 5 & 31) * level) >> 16;
        int b = (int)((c >> 10 & 31) * level) >> 16;
        colors[i] = r | g << 5 | b << 10;
    }
    DMA3->source = (u32)colors;
    DMA3->target = 0x05000000;
    DMA3->count = 0x200;
    DMA3->control = 0x8000;
}
// 0800d004.
int dark_fade_done(DarkFade *fade) { return --fade->count == 0; }
// 0800d014  Full fade to black.
void script_dark_fade(void) {
    DarkFade fade;
    fade.table = (const int *)ROM_ADDR(rom_0800f748);
    RUN_SCENE(&fade);
}
