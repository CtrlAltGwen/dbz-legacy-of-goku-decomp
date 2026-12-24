// Cutscene staging and script execution.
#include "movement.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(behavior_index);
LINKED_ROUTINE(broadcast_objects);
LINKED_ROUTINE(has_hit_palette);
LINKED_ROUTINE(mix_frame);
LINKED_ROUTINE(no_behavior);
LINKED_ROUTINE(object_in_use);
LINKED_ROUTINE(play_video);
LINKED_ROUTINE(queue_effect);
LINKED_ROUTINE(remove_zone);
LINKED_ROUTINE(retire_effect);
LINKED_ROUTINE(run_scene);
LINKED_ROUTINE(select_behavior);
LINKED_ROUTINE(set_passability);
LINKED_ROUTINE(spawn_map_actor);
LINKED_ROUTINE(sprite_bounds);
LINKED_ROUTINE(start_script_move);
LINKED_ROUTINE(unpack_graphic);
LINKED_ROUTINE(update_objects);
LINKED_ROUTINE(upload_sprites);
LINKED_ROUTINE(wait_frame);
typedef signed char s8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned int u32;
#define CALL(addr, type) ((type)((addr) | 1u))
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))
typedef struct {
    u32 source, target;
    u16 count, control;
} Dma;
#define DMA3 ((volatile Dma *)0x040000d4)
#define PRESSED REG16(0x03003d10)

// Map object fields.
#define O8(o, n) (*(u8 *)((u8 *)(o) + (n)))
#define O16(o, n) (*(s16 *)((u8 *)(o) + (n)))
#define O32(o, n) (*(u32 *)((u8 *)(o) + (n)))
#define PALETTE 13   // High nibble selects the hit palette
#define DIRECTION 19 // Facing direction
#define ID 21        // Script ID or 255 if absent
#define UPDATE 24    // Animation poses, 20 bytes each
#define GEOMETRY 28  // Size at word 0 and animations at word 10
#define POSITION 32  // Two halfwords for X and Y
#define FLASHING 40  // Word
#define METHODS 52   // Rendering method table
#define BEHAVIOR 56  // Behavior callback
#define LINKED 60    // Associated fighter

// Each scene starts with a table of relative method offsets.
typedef struct {
    const int *table;
} Scene;
#define METHOD(s, k, type) ((type)scene_method(((Scene *)(s))->table, k))
#define RUN_SCENE(s) LINK(run_scene, void (*)(void *))(s)

#define SET_STATE(o, n) LINK(select_behavior, void (*)(u8 *, unsigned))(o, n)
#define BEHAVIOR_INDEX(o) LINK(behavior_index, int (*)(u8 *))(o)
#define HAS_HIT_PALETTE(o) LINK(has_hit_palette, int (*)(u8 *))(o)
#define BROADCAST(e, v) LINK(broadcast_objects, void (*)(int, int))(e, v)
#define REMOVE_OBJECT(o) LINK(retire_effect, void (*)(u8 *))(o)
#define BOUNDS(r, o) LINK(sprite_bounds, void (*)(s16 *, u8 *))(r, o)
#define SET_PASSABILITY(r, open)                                                                   \
    LINK(set_passability, void (*)(u32, s16 *, int, int))(*(volatile u32 *)0x030005fc, r, open, 0)
#define SPAWN(d) LINK(spawn_map_actor, u8 *(*)(const u8 *))(d)
#define START_MOVE(o, c, p) LINK(start_script_move, void (*)(u8 *, u32, const void *))(o, c, p)
#define UPDATE_OBJECTS() LINK(update_objects, void (*)(void))()
#define OBJECT_ALIVE(o) LINK(object_in_use, int (*)(u32))(o)
#define REFRESH() LINK(upload_sprites, void (*)(void))()
#define QUEUE_EFFECT(n) LINK(queue_effect, void (*)(unsigned))(n)
#define PLAY_VIDEO(v) LINK(play_video, void (*)(u32, u32, int))(0x03000814, v, 0)
#define LOAD_SPRITE(s) LINK(unpack_graphic, u8 *(*)(u32))(s)

// Object count followed by pointers.
#define OBJECT_COUNT (*(volatile int *)0x0300060c)
#define OBJECT_LIST ((u8 *volatile *)0x03000610)
#define SCRIPT_SPRITE (*(u8 *volatile *)0x03004828) // Scripted movement in combat.c
#define CAMERA ((volatile u16 *)0x03000604)

// Stage records preserve map object state during cutscenes.
typedef struct {
    u8 *object;
    u32 linked, update, behavior;
    u8 animation, palette, unused[2];
    int fixed;
} Cast;
typedef struct {
    const int *table;
    int count;
    Cast cast[96];
} Stage;
_Static_assert(sizeof(Cast) == 24, "Cast");

// 0800c470.
int no_behavior(void) { return 0; }
static void hold(u8 *obj) {
    if (HAS_HIT_PALETTE(obj)) {
        O8(obj, PALETTE) >>= 4;
        O32(obj, FLASHING) = 1;
    }
    O32(obj, UPDATE) = ROM_ADDR(rom_08568f9c);
    O32(obj, BEHAVIOR) = LINK_ADDRESS(no_behavior);
}
// 080102bc  Find the stage entry for *key or return zero.
Cast *find_cast(int *list, u8 **key) {
    Cast *cast = (Cast *)(list + 1);
    for (int i = 0; i < list[0]; i++)
        if (cast[i].object == *key)
            return &cast[i];
    return 0;
}
// 0800c474  Add an object to the stage.
void add_to_stage(Stage *stage, u8 *obj) {
    if (O8(obj, ID) == 0xff)
        return;
    Cast *c = &stage->cast[stage->count++];
    c->linked = 0;
    c->object = obj;
    c->update = O32(obj, UPDATE);
    c->behavior = O32(obj, BEHAVIOR);
    c->animation = 0;
    c->palette = O8(obj, PALETTE);
    c->fixed = BEHAVIOR_INDEX(obj) == 2;
    if (((int (*)(u8 *, int, int))O32(obj, BEHAVIOR))(obj, 3, 0))
        c->linked = O32(obj, LINKED);
    if (c->fixed)
        return;
    hold(obj);
    SET_STATE(obj, c->animation);
}
// 0800c4f6  Stage all map objects.
void enter_stage(Stage *stage) {
    stage->count = 0;
    int count = OBJECT_COUNT;
    for (int i = 0; i < count; i++)
        add_to_stage(stage, OBJECT_LIST[i]);
}
// 0800c51e  Return one object to gameplay.
void restore_cast(Stage *stage, u8 *obj) {
    if (O8(obj, ID) == 0xff)
        return;
    Cast *c = find_cast(&stage->count, &obj);
    O8(obj, PALETTE) = c->palette;
    if (c->fixed)
        return;
    O32(obj, UPDATE) = c->update;
    O32(obj, BEHAVIOR) = c->behavior;
    SET_STATE(obj, c->animation);
}
// 0800c552  Release all staged objects.
void exit_stage(Stage *stage) {
    int count = OBJECT_COUNT;
    for (int i = 0; i < count; i++)
        restore_cast(stage, OBJECT_LIST[i]);
}
// 0800c59e  Remove an object from both the stage and the map.
void remove_from_stage(Stage *stage, u8 *obj) {
    if (O8(obj, ID) == 0xff)
        return;
    Cast *c = find_cast(&stage->count, &obj);
    int index = ((u8 *)c - (u8 *)stage->cast) / 24;
    int rest = --stage->count - index;
    if (rest) {
        DMA3->source = (u32)(c + 1);
        DMA3->target = (u32)c;
        DMA3->count = rest * 24 >> 2;
        DMA3->control = 0x8400;
    }
    REMOVE_OBJECT(obj);
}
// 0800c5f2  Set the animation to restore on release.
void set_cast_animation(Stage *stage, unsigned id, unsigned animation) {
    for (int i = 0; i < stage->count; i++)
        if (O8(stage->cast[i].object, ID) == id) {
            stage->cast[i].animation = animation;
            return;
        }
}
// 0800c624  Look up an object by ID.
u8 *find_actor(Stage *stage, unsigned id, int release) {
    for (int i = 0; i < stage->count; i++) {
        Cast *c = &stage->cast[i];
        if (O8(c->object, ID) != id)
            continue;
        u8 *obj = c->object;
        if (release && c->fixed) {
            c->fixed = 0;
            hold(obj);
        }
        return obj;
    }
    return 0;
}
// 0800c684  Find the associated fighter.
u32 linked_of(Stage *stage, u8 *obj) { return find_cast(&stage->count, &obj)->linked; }
// 0800c696  Turn objects toward point p.
void face_point(Stage *stage, const s16 *p) {
    for (int i = 0; i < stage->count; i++) {
        u8 *obj = stage->cast[i].object;
        if ((u16)p[0] == (u16)O16(obj, POSITION) && (u16)p[1] == (u16)O16(obj, POSITION + 2))
            continue;
        s16 d[2] = {p[0] - O16(obj, POSITION), p[1] - O16(obj, POSITION + 2)};
        int vertical = d[1] * d[1] > d[0] * d[0];
        O8(obj, DIRECTION) =
            ((const u32 *)ROM_ADDR(rom_08011d9c))[2 * vertical + (d[vertical] >= 0)];
    }
}

// Script interpreter.
typedef struct {
    int count;
    const u32 *const *commands;
} Script;
#define SCRIPTS ((const Script *)ROM_ADDR(rom_0815a91c))
// 0800c71a.
void run_cutscene(const Script *script) {
    Stage stage;
    BROADCAST(4, 0);
    stage.table = (const int *)ROM_ADDR(rom_0800f3a0);
    stage.count = 0;
    int count = OBJECT_COUNT;
    for (int i = 0; i < count; i++)
        add_to_stage(&stage, OBJECT_LIST[i]);
    for (int i = 0; i < script->count; i++) {
        const u32 *command = script->commands[i];
        ((void (*)(const u32 *, Stage *))command[0])(command, &stage);
    }
    exit_stage(&stage);
    BROADCAST(5, 0);
}
// 08006406  Run script command[4].
void script_cutscene(const u8 *command) { run_cutscene(&SCRIPTS[command[4]]); }
// 0800df8c  Trigger callback.
int cutscene_trigger(u8 *obj) {
    LINK(remove_zone, void (*)(u8 *))(obj);
    run_cutscene(&SCRIPTS[O8(obj, PALETTE)]);
    return 0;
}

// Script commands.
#define FIND(stage, id, release)                                                                   \
    METHOD(stage, 5, u8 *(*)(Stage *, unsigned, int))(stage, id, release)
// Check pose and animation availability.
static int has_state(u8 *obj, unsigned n) {
    return *(u32 *)(O32(O32(obj, GEOMETRY), 40) + 16 * n) && *(u32 *)(O32(obj, UPDATE) + 20 * n);
}
// 0800cd54  Execute a list of 12-byte commands.
int run_commands(const u32 *command, int skippable);
void script_list(const u8 *command) { run_commands(*(const u32 *const *)(command + 4), 0); }
// 0800cd60  Play animation command[5] on object command[4].
void script_animate(const u8 *command, Stage *stage) {
    u8 *obj = FIND(stage, command[4], 1);
    if (!obj)
        return;
    unsigned n = command[5];
    if (!has_state(obj, n))
        return;
    Scene scene = {(const int *)ROM_ADDR(rom_0800f6c4)};
    SCRIPT_SPRITE = obj;
    SET_STATE(obj, n);
    RUN_SCENE(&scene);
}
// The reserved rectangle follows the method table.
typedef struct {
    const int *table;
    s16 rect[4];
} MoveScene;
// 0800cdb4  Spawn the object described at command + 4.
void script_spawn(const u8 *command, Stage *stage) {
    u8 *obj = SPAWN(command + 4);
    METHOD(stage, 2, void (*)(Stage *, u8 *))(stage, obj);
    s16 rect[4];
    BOUNDS(rect, obj);
    SET_PASSABILITY(rect, 1);
    METHOD(stage, 7, void (*)(Stage *, void *))(stage, (u8 *)obj + POSITION);
    struct {
        const int *table;
        u8 *obj;
    } scene = {(const int *)ROM_ADDR(rom_0800f700), obj};
    RUN_SCENE(&scene);
}
// Reserve the destination rectangle before waiting.
static void wait_move(u8 *obj, u32 destination) {
    MoveScene scene;
    u32 size = *(u32 *)O32(obj, GEOMETRY);
    scene.rect[0] = destination;
    scene.rect[1] = destination >> 16;
    scene.rect[2] = scene.rect[0] + (s16)size;
    scene.rect[3] = scene.rect[1] + (s16)(size >> 16);
    SET_PASSABILITY(scene.rect, 1);
    scene.table = (const int *)ROM_ADDR(rom_0800f6c4);
    RUN_SCENE(&scene);
}
// 0800ce10  Walk the object to a point.
void script_move(const u8 *command, Stage *stage) {
    u8 *obj = FIND(stage, *(const u32 *)(command + 4), 1);
    if (!obj)
        return;
    u32 linked = METHOD(stage, 6, u32(*)(Stage *, u8 *))(stage, obj);
    START_MOVE(obj, linked, command + 8);
    wait_move(obj, *(const u32 *)(command + 8));
}
// 0800ceee  Flash for 64 frames before removal.
typedef struct {
    Stage *stage;
    int frames;
    const u32 *methods;
} Blink;
#define BLINK ((Blink *)0x03004ab0)
void script_blink(const u8 *command, Stage *stage) {
    u8 *obj = FIND(stage, command[4], 1);
    if (!obj)
        return;
    struct {
        const int *table;
        u8 *obj;
    } scene = {(const int *)ROM_ADDR(rom_0800f7a8), obj};
    BLINK->stage = stage;
    BLINK->methods = (const u32 *)O32(obj, METHODS);
    O32(obj, METHODS) = ROM_ADDR(rom_08011dc8);
    s16 rect[4];
    BOUNDS(rect, obj);
    SET_PASSABILITY(rect, 1);
    RUN_SCENE(&scene);
}
// 0800cee2  Set up flashing independently.
void start_blink(u8 *obj) {
    BLINK->methods = (const u32 *)O32(obj, METHODS);
    O32(obj, METHODS) = ROM_ADDR(rom_08011dc8);
}
// Flash rendering methods at 08011dc8.
void blink_update(u8 *obj) {
    ((void (*)(u8 *))BLINK->methods[1])(obj);
    if (BLINK->frames > 64)
        METHOD(BLINK->stage, 3, void (*)(Stage *, u8 *))(BLINK->stage, obj);
}
// 0800cec6  Alternate visibility every eight frames.
int blink_draw(u8 *obj) {
    if (++BLINK->frames & 8)
        return 0;
    return ((int (*)(u8 *))BLINK->methods[3])(obj);
}
// 0800ce8c  Finish when the object disappears.
int blink_done(Scene *scene) {
    UPDATE_OBJECTS();
    return 1 - OBJECT_ALIVE(((u32 *)scene)[1]);
}
// 0800d09a  Keep the player in front of the flash.
typedef struct {
    const int *table;
    int count;
    u16 palette[512];
} Flash;
void script_flash(const u8 *command, Stage *stage) {
    (void)command;
    Flash flash;
    flash.table = (const int *)ROM_ADDR(rom_0800f760);
    SCRIPT_SPRITE = FIND(stage, 0x34, 0);
    RUN_SCENE(&flash);
    SCRIPT_SPRITE = 0;
}
// 0800d038  Save the palette before filling it with white.
void enter_flash(Flash *flash) {
    flash->count = 30;
    DMA3->source = 0x05000000;
    DMA3->target = (u32)flash->palette;
    DMA3->count = 0x200;
    DMA3->control = 0x8000;
    REG16(0x03004cb4) = 0xffff;
    DMA3->source = 0x03004cb4;
    DMA3->target = 0x05000000;
    DMA3->count = 0x200;
    DMA3->control = 0x8100;
}
// 0800d06c  Restore the palette halfway through the 30-frame effect.
int flash_done(Flash *flash) {
    if (--flash->count == 15) {
        DMA3->source = (u32)flash->palette;
        DMA3->target = 0x05000000;
        DMA3->count = 0x200;
        DMA3->control = 0x8000;
    }
    return flash->count == 0;
}
// 0800d0e0  Spawn a neighboring object.
void script_spawn_near(const u8 *command, Stage *stage) {
    u8 *obj = SPAWN(command + 4);
    METHOD(stage, 2, void (*)(Stage *, u8 *))(stage, obj);
    u8 *ref = FIND(stage, *(const u32 *)(command + 16), 0);
    s16 x = O16(ref, POSITION) + *(const s16 *)(command + 20);
    s16 y = O16(ref, POSITION + 2) + *(const s16 *)(command + 22);
    O32(obj, POSITION) = (u16)x | (u32)(u16)y << 16;
    METHOD(stage, 7, void (*)(Stage *, void *))(stage, (u8 *)obj + POSITION);
    s16 rect[4];
    BOUNDS(rect, obj);
    SET_PASSABILITY(rect, 1);
    struct {
        const int *table;
        u8 *obj;
    } scene = {(const int *)ROM_ADDR(rom_0800f700), obj};
    RUN_SCENE(&scene);
}
// 0800d57c  Sound effect index at command[4].
void script_sound(const u8 *command) { QUEUE_EFFECT(*(const u32 *)(command + 4)); }
// Shared wait scene callbacks.
void scroll_planes(void) {
    u16 x = CAMERA[0], y = CAMERA[1];
    REG16(0x04000014) = x;
    REG16(0x04000016) = y;
    REG16(0x04000018) = x;
    REG16(0x0400001a) = y;
    REG16(0x0400001c) = x;
    REG16(0x0400001e) = y;
}
// 0800dc4a.
void refresh_planes(void) { REFRESH(); }
// 0800dc7c  Walk object command[4] toward object command[6].
void script_move_near(const u8 *command, Stage *stage) {
    u8 *obj = FIND(stage, *(const u16 *)(command + 4), 1);
    u8 *ref = FIND(stage, *(const u16 *)(command + 6), 0);
    if (!obj || !ref)
        return;
    u32 destination = (u16)(O16(ref, POSITION) + *(const s16 *)(command + 8)) |
                      (u32)(u16)(O16(ref, POSITION + 2) + *(const s16 *)(command + 10)) << 16;
    u32 linked = METHOD(stage, 6, u32(*)(Stage *, u8 *))(stage, obj);
    START_MOVE(obj, linked, &destination);
    wait_move(obj, destination);
}
// 0800dd24  Wait for scripted movement to end.
int move_done(void) {
    UPDATE_OBJECTS();
    return SCRIPT_SPRITE == 0;
}
// 0800dec4  Change the character using table 0815a899.
void script_costume(const u8 *command, Stage *stage) {
    u8 *obj = FIND(stage, command[4], 1);
    int actor = ((const s8 *)ROM_ADDR(rom_0815a899))[command[5]];
    replace_character((Object *)obj, ((Definition **)ROM_ADDR(rom_085e8824))[actor], 0, 0);
    O8(obj, ID) = command[5];
}
// 0800df00  Set a pose without waiting.
void script_pose(const u8 *command, Stage *stage) {
    u8 *obj = FIND(stage, command[4], 1);
    if (!obj)
        return;
    unsigned n = command[5];
    if (has_state(obj, n))
        SET_STATE(obj, n);
}
// 0800df3c  Single-frame scene.
void no_method(void) {}
int done_at_once(void) { return 1; }
// 0800df42  Change facing direction.
void script_turn(const u8 *command, Stage *stage) {
    u8 *obj = FIND(stage, command[4], 1);
    Scene scene = {(const int *)ROM_ADDR(rom_0800f724)};
    O8(obj, DIRECTION) = command[5];
    RUN_SCENE(&scene);
}

// Intro and ending command lists use 12-byte entries.
int run_commands(const u32 *command, int skippable) {
    int result = ((int (*)(const u32 *))command[0])(command);
    while (result) {
        if (skippable && PRESSED)
            return PRESSED;
        command += 3;
        result = ((int (*)(const u32 *))command[0])(command);
    }
    return result;
}
// 0800d27a  End of list.
int list_end(void) { return 0; }
// 0800d27e  Play the video command[2] + 1 times.
int list_video(const u32 *command) {
    for (int i = 0; i <= *(const u16 *)(command + 2); i++)
        PLAY_VIDEO(command[1]);
    return 1;
}
// Full-screen bitmap descriptor and duration.
typedef struct {
    const int *table;
    int frames;
    u32 picture;
} Bitmap;
// 0800d2a2  Show image command[1] for command[2] frames.
int list_picture(const u32 *command) {
    Bitmap scene = {(const int *)ROM_ADDR(rom_0800f690), *(const u16 *)(command + 2), command[1]};
    RUN_SCENE(&scene);
    return 1;
}
// 0800d1fc  Copy a mode 4 image to BG2 row by row.
void enter_bitmap(Bitmap *scene) {
    u8 *pixels = LOAD_SPRITE(scene->picture);
    LINK(mix_frame, void (*)(void))();
    LINK(wait_frame, void (*)(int))(1);
    REG16(0x04000000) = 0x404;
    REG32(0x04000028) = 0;
    REG32(0x0400002c) = 0;
    REG16(0x04000020) = 0x100;
    REG16(0x04000022) = 0;
    REG16(0x04000024) = 0;
    REG16(0x04000026) = 0x100;
    REG16(0x04000050) = 0;
    DMA3->source = *(const u32 *)scene->picture;
    DMA3->target = 0x05000000;
    DMA3->count = 0x100;
    DMA3->control = 0x8000;
    for (int y = 0; y < 160; y++) {
        DMA3->source = (u32)pixels + 240 * y;
        DMA3->target = 0x06000000 + 240 * y;
        DMA3->count = 120;
        DMA3->control = 0x8000;
    }
}
// 0800d262  A ends the wait early.
int bitmap_done(Bitmap *scene) {
    if (--scene->frames == 0)
        return 1;
    return PRESSED & 1 ? 1 : 0;
}
// 0800d2be  Fade to black.
typedef struct {
    const int *table;
    int count;
    u16 palette[512];
} Fade;
int list_fade(void) {
    Fade fade;
    fade.table = (const int *)ROM_ADDR(rom_0800f6e8);
    RUN_SCENE(&fade);
    return 1;
}
// 0800d16c  Shared fade methods.
void enter_dark_fade(void *fade);
void draw_dark_fade(void *fade);
int dark_fade_done(void *fade);
void enter_list_fade(Fade *fade) { enter_dark_fade(fade); }
void draw_list_fade(Fade *fade) { draw_dark_fade(fade); }
int list_fade_done(Fade *fade) { return dark_fade_done(fade); }

// Remaining flash methods at 08011dc8.
void reset_blink_frames(u8 *obj) {
    (void)obj;
    BLINK->frames = 0;
}
u32 blink_method2(u8 *obj) { return ((u32(*)(u8 *))BLINK->methods[2])(obj); }
u32 blink_method4(u8 *obj, u32 arg) { return ((u32(*)(u8 *, u32))BLINK->methods[4])(obj, arg); }
