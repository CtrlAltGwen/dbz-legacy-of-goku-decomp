#include "pointer.h"
#include "text.h"
#include "maps.h"
// Startup screens and language selection.
#include "movement.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(actor_bounds);
LINKED_ROUTINE(begin_message);
LINKED_ROUTINE(change_scene);
LINKED_ROUTINE(dma_copy_words);
LINKED_ROUTINE(start_music);
LINKED_ROUTINE(step_message);
LINKED_ROUTINE(sync_options);
LINKED_ROUTINE(update_objects);
typedef unsigned short u16;
typedef unsigned int u32;
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))
#define CALL(addr, type) ((type)((addr) | 1u))

// Scene methods use relative offsets.
typedef struct {
    const int *table;
    union {
        u8 frame;
        u8 index;
        u32 value;
    };
} Scene;
static u32 method(Scene *scene, unsigned slot) {
    return ((u32(*)(Scene *))scene_method(scene->table, slot))(scene);
}
extern void run_scene(void *);
extern void clear_video(void);
extern void place_indicator(unsigned x, unsigned y);
extern u8 *queue_effect(unsigned index);
#define CHANGE_SCENE(s) LINK(change_scene, void (*)(void *))(s)
#define START_MUSIC(song) LINK(start_music, void (*)(u32))(song)
#define SONGS ROM_ADDR(rom_085b8348)
#define LANGUAGE (*(volatile u8 *)0x03000020)
#define TEXTS ((const char *const *const *)ROM_ADDR(rom_085ea164))
#define WINDOW 0x02029d94
#define CURSOR ((volatile short *)0x02029d9e)

static void clear_scroll(void) {
    REG16(0x04000010) = 0;
    REG16(0x04000012) = 0;
    REG16(0x04000014) = 0;
    REG16(0x04000016) = 0;
    REG16(0x04000018) = 0;
    REG16(0x0400001a) = 0;
    REG16(0x0400001c) = 0;
    REG16(0x0400001e) = 0;
}
// 0800e07c  Reset scrolling on all four backgrounds.
void reset_star_scroll(void) { clear_scroll(); }
void reset_logo_scroll(void) { clear_scroll(); }

// The starfield stores 100 stars at 02035824.
typedef struct {
    short x, y;
    u16 depth, offset;
} Star;
#define STARS ((Star *)0x02035824)
#define CANVAS ((u8 *)0x0202c224)
// 0800e098  Erase each star before moving it.
void update_stars(Scene *scene) {
    Star *star = STARS;
    for (int i = 0; i < 100; i++, star++) {
        CANVAS[star->offset] = 2;
        unsigned depth = star->depth;
        if (!depth)
            star->offset = 0;
        else {
            unsigned scale = 0x100000 / depth;
            // Keep 32-bit products before the arithmetic shift.
            unsigned x = ((int)((u32)star->x * scale * 120) >> 20) + 120;
            unsigned y = ((int)((u32)star->y * scale * 80) >> 20) + 80;
            if (x < 240 && y < 160) {
                unsigned offset = 240 * (y & ~7) + ((int)x >> 3) * 64 + (x & 7) + (y & 7) * 8;
                CANVAS[offset] = (depth >> 13) + 3;
                star->offset = offset;
            }
        }
        star->depth -= 0x200;
    }
    LINK(dma_copy_words, void (*)(u32, u32, const void *, u32))
    (0x040000d4, 0x06000000, CANVAS, 0x9600);
    method(scene, 6);
}

// Intro messages over the starfield.
void enter_story(Scene *scene) {
    setup_starfield(scene);
    volatile u16 *rect = (volatile u16 *)(WINDOW + 2);
    const u16 *preset = (const u16 *)ROM_ADDR(rom_080122a2);
    rect[0] = preset[0];
    rect[1] = preset[1];
    rect[2] = preset[2];
    rect[3] = preset[3];
    LINK(begin_message, void (*)(u32, u32))(WINDOW, scene->value);
}
// 0800e1aa  Submit the text window.
void draw_story(void) { submit_tiles((TextWindow *)WINDOW); }
// 0800e1b4  Wait until all text is visible.
int story_finished(void) {
    LINK(step_message, void (*)(u32, unsigned))(WINDOW, 0);
    return *(volatile u32 *)(WINDOW + 20) == 0;
}
// 0800e1cc  Display the localized message.
void show_story(Scene *script) {
    Scene story = {(const int *)ROM_ADDR(rom_0800f6a8),
                   {.value = (u32)TEXTS[LANGUAGE][script->index]}};
    run_scene(&story);
}
// 0800e208  Finish when the camera stops.
int wait_for_area(Scene *script) {
    Rect box;
    LINK(update_objects, void (*)(void))();
    LINK(actor_bounds, void (*)(Rect *, u32))(&box, script->value);
    return 1 - follow_camera(&box);
}

// Logo scene at 03004b04.
#define BLDY (*(volatile u8 *)0x04000054)
#define LOGO ROM_ADDR(rom_081f42c0)

// 0800e22c  Mode 4 bitmap with BLDY fading.
void enter_logo(Scene *scene) {
    REG16(0x04000000) = 0x1f04;
    REG32(0x04000028) = 0;
    REG32(0x0400002c) = 0;
    REG16(0x04000020) = 0x100;
    REG16(0x04000022) = 0;
    REG16(0x04000024) = 0;
    REG16(0x04000026) = 0x100;
    REG16(0x04000050) = 0x84;
    scene->frame = 0;
    BLDY = 16;
    u32 pixels = (u32)unpack_graphic((const void *)LOGO);
    REG32(0x040000d4) = *(const u32 *)LOGO;
    REG32(0x040000d8) = 0x05000000;
    REG16(0x040000dc) = 0x100;
    REG16(0x040000de) = 0x8000;
    REG32(0x040000d4) = pixels;
    REG32(0x040000d8) = 0x06000000;
    REG16(0x040000dc) = 0x4b00;
    REG16(0x040000de) = 0x8000;
    *(volatile u8 *)0x03003b5c = 0;
}
// 0800e28c  Fade in over 32 frames.
void fade_logo(Scene *scene) {
    unsigned frame = scene->frame;
    if (frame < 32)
        BLDY = (int)(0x100000 - (frame << 15)) >> 16;
    else if (frame < 212)
        BLDY = 0;
    else
        BLDY = (int)((frame << 15) - 0x6a0000) >> 16;
}
// 0800e2d6  Check the language setting after 244 frames.
int finish_logo(Scene *scene) {
    if (scene->frame++ < 244)
        return 0;
    *(volatile u32 *)0x03003d14 = 1;
    if (LANGUAGE == 255) {
        LANGUAGE = 0;
        run_scene((void *)0x03004b0c);
    }
    START_MUSIC(SONGS + 12 * 15);
    CHANGE_SCENE((void *)0x0300000c);
    return 0;
}

// Language selection at 03004b0c.
#define FRAME_WINDOW 0x0202addc
#define LANGUAGE_NAMES ((const char *const *)ROM_ADDR(rom_080122b4))
// 0800e378.
void enter_language(void) {
    REG16(0x04000000) = 0x80;
    REG16(0x04000008) = 0x1c0f;
    REG16(0x0400000c) = 0x1e0f;
    REG16(0x04000050) = 0;
    clear_video();
    const TextRect *bounds = (const TextRect *)ROM_ADDR(rom_08142510);
    open_window((TextWindow *)WINDOW, 0x0600e000, (void *)0x0600c000, 15, bounds);
    open_window((TextWindow *)FRAME_WINDOW, 0x0600f000, (void *)0x0600c000, 15, bounds);
    draw_frame((TextWindow *)FRAME_WINDOW, (const TextRect *)ROM_ADDR(rom_080122ac));
    submit_tiles((TextWindow *)FRAME_WINDOW);
    init_menu_pointer(0, 1);
    REG16(0x04000000) = 0x1500;
}
// 0800e3d4  Localize the title and list five languages.
void draw_language(void) {
    TextWindow *window = (TextWindow *)WINDOW;
    clear_tiles(window);
    const char *title = TEXTS[LANGUAGE][1];
    CURSOR[0] = 6;
    CURSOR[1] = 6;
    draw_text(window, (const u8 *)title);
    for (int i = 0; i < 5; i++) {
        CURSOR[0] = 8;
        CURSOR[1] = i + 8;
        draw_text(window, (const u8 *)LANGUAGE_NAMES[i]);
    }
    place_indicator(6, LANGUAGE + 8);
    pulse_menu_pointer();
    submit_tiles((TextWindow *)WINDOW);
}
// 0800e430  Up and Down cycle through languages.
int choose_language(void) {
    u16 pressed = *(volatile u16 *)0x03003d10;
    if (pressed & 0x40) {
        LANGUAGE = LANGUAGE ? LANGUAGE - 1 : 4;
        queue_effect(0);
        return 0;
    }
    if (pressed & 0x80) {
        LANGUAGE = LANGUAGE == 4 ? 0 : LANGUAGE + 1;
        queue_effect(0);
        return 0;
    }
    if (pressed & 8 || pressed & 1) {
        queue_effect(1);
        LINK(sync_options, void (*)(volatile u8 *))(&LANGUAGE);
        return 1;
    }
    return 0;
}

// Script callbacks.
void enter_world(void) { setup_map_display(); }
int world_finished(void) { return 1; }
// 0800e34c  Start scene 0800f784.
void run_world(void) {
    Scene world = {(const int *)ROM_ADDR(rom_0800f784), {0}};
    run_scene(&world);
}
// 0800e360  Track index at +4.
void play_song(Scene *script) { START_MUSIC(SONGS + 12 * script->index); }
