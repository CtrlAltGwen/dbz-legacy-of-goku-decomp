#include "pointer.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(ignore_object_event);
// OBJ palettes and active object storage.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef struct {
    u32 source, target;
    u16 count, control;
} Transfer;
static void transfer(u32 dst, u32 src, u16 count, u16 control) {
    volatile Transfer *dma = (volatile Transfer *)0x040000d4;
    dma->source = src;
    dma->target = dst;
    dma->count = count;
    dma->control = control;
}
static void zero_words(u32 dst, u16 count) {
    *(volatile u32 *)0x03004cb8 = 0;
    transfer(dst, 0x03004cb8, count, 0x8500);
}
typedef struct {
    u32 users;
    const u16 *colors;
} Palette;
#define BANK ((volatile Palette *)0x03000990)
static void load_colors(unsigned slot, const u16 *colors) {
    transfer(0x05000200 + 32 * slot, (u32)colors, 16, 0x8000);
}
void clear_palettes(void) { zero_words((u32)BANK, 32); }
unsigned acquire_palette(const u16 *colors) {
    unsigned free_slot = 0;
    for (unsigned i = 0; i < 16; i++) {
        if (!BANK[i].users) {
            free_slot = i;
            continue;
        }
        const u16 *other = BANK[i].colors;
        unsigned j = 1;
        while (j < 16 && colors[j] == other[j])
            j++;
        if (j == 16) {
            BANK[i].users++;
            return i;
        }
    }
    // Fall back to slot zero when full.
    BANK[free_slot].users++;
    BANK[free_slot].colors = colors;
    load_colors(free_slot, colors);
    return free_slot;
}
unsigned count_palettes(void) {
    unsigned result = 0;
    for (int i = 0; i < 16; i++)
        result += BANK[i].users != 0;
    return result;
}
void save_palettes(Palette *out) {
    transfer((u32)out, (u32)BANK, 32, 0x8400);
    clear_palettes();
}
void restore_palettes(const Palette *in) {
    transfer((u32)BANK, (u32)in, 32, 0x8400);
    for (int i = 0; i < 16; i++)
        if (BANK[i].users)
            load_colors(i, BANK[i].colors);
}

typedef struct Instance Instance;
typedef struct {
    u16 cursor, tile;
    u32 end;
    u16 initial_cursor, initial_tile;
} SpriteBatch;
typedef struct {
    void (*enter)(Instance *);
    void (*update)(Instance *);
    void (*prepare)(Instance *);
    int (*visible)(Instance *);
    void (*draw)(Instance *, SpriteBatch *);
} Actions;
struct Instance {
    short x, y, width, height;
    u32 frame;
    u8 layer, slot, pad[2], tick, unused, pose, facing, unknown, id, gap[10];
    u32 position, reserved[4];
    Actions *actions;
    int (*event)(Instance *, u32, u32);
    u8 *stats;
};
_Static_assert(sizeof(Instance) == 64, "instance");
typedef struct {
    int count;
    Instance *items[96];
} Registry;
#define REG ((Registry *)0x0300060c)
#define USED ((u8 *)0x0300079c)
Instance *allocate_object(Instance *incoming) {
    // Preserve r0 when all 96 bits are set.
    Instance *obj = incoming;
    for (int i = 0; i < 96; i++) {
        u8 bit = 1u << (i & 7);
        if (!(USED[i / 8] & bit)) {
            USED[i / 8] |= bit;
            obj = (Instance *)(0x02000000u + 64 * i);
            break;
        }
    }
    REG->items[REG->count++] = obj;
    zero_words((u32)obj, 16);
    obj->event = LINK(ignore_object_event, int (*)(Instance *, u32, u32));
    obj->id = 255;
    return obj;
}
int object_in_use(u32 address) {
    int index = (int)(address - 0x02000000u) / 64;
    // The original comparison includes index 96, just beyond the mask.
    return index >= 0 && index <= 96 && (USED[index / 8] & (1 << (index & 7)));
}
Instance *find_object(u32 id) {
    for (int i = 0; i < REG->count; i++)
        if (REG->items[i]->id == id)
            return REG->items[i];
    return 0;
}
int dispatch_objects(u32 event, u32 arg) {
    for (int i = REG->count - 1; i >= 0; i--) {
        Instance *item = REG->items[i];
        if (item->event(item, event, arg))
            return 1;
    }
    return 0;
}
void sync_pose(Instance *obj) {
    obj->position = *(u32 *)(obj->stats + 32);
    obj->facing = obj->stats[8];
}
extern int read_flag(const u8 *);
int pending_here(const u8 *record) {
    return !read_flag(record) && (signed char)record[5] == *(int *)0x030005f8;
}

typedef struct Node Node;
struct Node {
    u8 pad[160];
    Node *next, *prev;
    u8 rest[460];
    Instance *obj;
};
_Static_assert(__builtin_offsetof(Node, obj) == 628, "obj");
typedef struct {
    unsigned size;
    Node *head, *tail;
} Chain;
void append_node(Chain *list, Node *n) {
    n->next = 0;
    n->prev = list->head ? list->tail : 0;
    if (list->head)
        list->tail->next = n;
    else
        list->head = n;
    list->tail = n;
    list->size++;
}
void attach_node(Chain *list, Node *n, Instance *obj) {
    n->obj = obj;
    append_node(list, n);
}
void unlink_node(Chain *list, Node *n) {
    if (n->next)
        n->next->prev = n->prev;
    else
        list->tail = n->prev;
    if (n->prev)
        n->prev->next = n->next;
    else
        list->head = n->next;
    n->prev = n->next = 0;
    list->size--;
}

#define BATCH ((SpriteBatch *)0x03000790)
#define TILE_BUFFER 0x020077e4u
extern void reset_oam(void);
extern void upload_oam(void);

void update_objects(void) {
    for (int i = REG->count - 1; i >= 0; i--) {
        Instance *obj = REG->items[i];
        obj->actions->update(obj);
    }
}

void prepare_sprites(u16 cursor, u16 tile) {
    Instance *visible[96];
    int n = 0;
    reset_oam();
    *BATCH = (SpriteBatch){cursor, tile, TILE_BUFFER, cursor, tile};
    int count = REG->count;
    for (int i = 0; i < count; i++) {
        Instance *obj = REG->items[i];
        obj->actions->prepare(obj);
        if (obj->actions->visible(obj))
            visible[n++] = obj;
    }
    // Stable sort by ascending layer and descending sprite bottom.
    for (int end = n - 1; end > 0; end--) {
        int changed = 0;
        for (int i = 0; i < end; i++) {
            Instance *a = visible[i], *b = visible[i + 1];
            if (a->layer > b->layer ||
                (a->layer == b->layer && a->y + a->height < b->y + b->height)) {
                visible[i] = b;
                visible[i + 1] = a;
                changed = 1;
            }
        }
        if (!changed)
            break;
    }
    for (int i = 0; i < n; i++)
        visible[i]->actions->draw(visible[i], BATCH);
}

void upload_sprites(void) {
    upload_oam();
    u32 bytes = BATCH->end - TILE_BUFFER;
    if (bytes)
        transfer(0x06010000 + 32 * BATCH->initial_tile, TILE_BUFFER, bytes >> 2, 0x8400);
}

// The caller must pass a registered object.
void unregister_object(Instance *obj) {
    int i = 0;
    while (i < REG->count && REG->items[i] != obj)
        i++;
    if (i == REG->count)
        i = -1;
    int remaining = --REG->count - i;
    u32 dst = 0x03000610u + 4 * i;
    if (remaining)
        transfer(dst, dst + 4, remaining, 0x8400);
    int index = (int)((u32)obj - 0x02000000u) / 64;
    USED[index >> 3] &= ~(1u << (index & 7));
}

void release_object(Instance *obj) {
    BANK[obj->slot].users--;
    unregister_object(obj);
}

typedef struct {
    short dx, dy, width, height;
    u8 tiles, flags, size, shape;
    u32 pixels;
} SpriteFrame;
_Static_assert(sizeof(SpriteFrame) == 16, "sprite frame");
static const SpriteFrame *current_frame(Instance *obj) {
    return ((const SpriteFrame **)obj->frame)[obj->facing];
}
void animate_walk(Instance *obj) { obj->pose = (obj->tick++ >> 3) & 3; }
void animate_idle(Instance *obj) { obj->pose = (obj->tick++ & 127) > 112; }
int sprite_visible(Instance *obj) {
    const SpriteFrame *f = current_frame(obj);
    const short *camera = (const short *)0x03000604;
    obj->width = f->width;
    obj->height = f->height;
    obj->x = (short)obj->position + f->dx - camera[0];
    obj->y = (short)(obj->position >> 16) + f->dy - camera[1];
    return (short)(obj->x + obj->width) > 0 && obj->x < 240 && (short)(obj->y + obj->height) > 0 &&
           obj->y < 160;
}
void draw_sprite(Instance *obj, SpriteBatch *batch) {
    const SpriteFrame *f = current_frame(obj);
    u16 *attrs = (u16 *)0x0202be24 + 4 * batch->cursor++;
    attrs[0] = (obj->y & 255) | (f->shape << 14);
    attrs[1] = (obj->x & 511) | ((f->flags & 31) << 9) | (f->size << 14);
    attrs[2] = (batch->tile & 1023) | (((obj->layer >> 4) & 3) << 10) | (obj->slot << 12);
    u32 bytes = 32 * f->tiles;
    transfer(batch->end, f->pixels + bytes * obj->pose, bytes / 4, 0x8400);
    batch->end += bytes;
    batch->tile += f->tiles;
}

int broadcast_objects(u32 event, u32 arg) {
    int result = 0;
    for (int i = REG->count - 1; i >= 0; i--) {
        Instance *item = REG->items[i];
        result |= item->event(item, event, arg);
    }
    return result;
}
int project_beam(Instance *obj) {
    const short *camera = (const short *)0x03000604;
    obj->x = (short)obj->position - camera[0];
    obj->y = (short)(obj->position >> 16) - camera[1];
    return 1;
}
void draw_beam(Instance *obj, SpriteBatch *batch) {
    int vertical = obj->facing < 2;
    int length = vertical ? obj->height : obj->width;
    int x = obj->x, y = obj->y;
    while (length > 0 && obj->facing < 4) {
        int n = length >= 32 ? 32 : length >= 16 ? 16 : 8;
        // The final tile may overlap the previous one.
        int offset = length < n ? length - n : 0;
        u16 *attrs = (u16 *)0x0202be24 + 4 * batch->cursor++;
        attrs[0] = ((y + (vertical ? offset : 0)) & 255) | (n == 8     ? 0
                                                            : vertical ? 0x8000
                                                                       : 0x4000);
        attrs[1] = ((x + (vertical ? 0 : offset)) & 511) | (n == 32 ? 0x4000 : 0);
        attrs[2] = (batch->tile & 1023) | (((obj->layer >> 4) & 3) << 10) | (obj->slot << 12);
        if (vertical)
            y += n;
        else
            x += n;
        length -= n;
    }
    const u32 *tiles = (const u32 *)ROM_ADDR(rom_081f4254);
    transfer(batch->end, tiles[4 * obj->unknown + obj->facing], 32, 0x8400);
    batch->end += 128;
    batch->tile += 4;
}

// Move defeated enemies off their active list.
void move_defeated_actor(void *actor, int mode) {
    Chain *active = (Chain *)(mode == 2 ? 0x03003b50 : 0x03004cbc);
    unlink_node(active, actor);
    append_node((Chain *)0x03003b44, actor);
}

void transfer_actor(void *from, void *to, void *actor) {
    unlink_node(from, actor);
    append_node(to, actor);
}
void register_combatant(void *list, void *actor, void *obj) { attach_node(list, actor, obj); }

// 080009a0  The menu cursor occupies one 4 bpp tile.
#define POINTER_COLORS ((const u16 *)ROM_ADDR(rom_081918b0))
#define POINTER_SLOT (*(volatile u8 *)0x030000d0)

void init_menu_pointer(unsigned sprite, unsigned tile) {
    unsigned slot = acquire_palette(POINTER_COLORS);
    POINTER_SLOT = slot;
    transfer(0x06010000 + tile * 32, ROM_ADDR(rom_08191890), 16, 0x8000);
    volatile u32 *attrs = (volatile u32 *)(0x0202be24 + sprite * 8);
    *(volatile u32 **)0x030000d4 = attrs;
    // Preserve the coordinates and fourth OAM halfword.
    attrs[0] &= 0x01ff00ff;
    attrs[1] = (attrs[1] & 0xffff0000) | (tile & 1023) | ((slot & 15) << 12);
}

void pulse_menu_pointer(void) {
    unsigned phase = (*(volatile u32 *)0x03003b68 >> 2) & 31;
    unsigned light = phase > 16 ? 32 - phase : phase;
    u16 colors[16];
    for (unsigned i = 0; i < 11; i++)
        colors[i] = POINTER_COLORS[i];
    for (unsigned i = 11; i < 16; i++) {
        unsigned color = 0;
        for (unsigned shift = 0; shift < 15; shift += 5) {
            unsigned channel = ((POINTER_COLORS[i] >> shift) & 31) + light;
            color |= (channel > 31 ? 31 : channel) << shift;
        }
        colors[i] = color;
    }
    __asm__ volatile("" ::: "memory");
    load_colors(POINTER_SLOT, colors);
}
