#include "maps.h"
#include "link.h"
// Map descriptors start at 081f42f8.
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef struct {
    short x, y;
} Pair;
typedef struct {
    u32 source, target;
    u16 count, control;
} Dma;
typedef struct {
    u8 music, speed;
    u16 first_tile, tile_count;
    u8 pad, mask;
    int actor_count;
    u8 *actors;
    int pickup_count;
    const u32 *pickups;
    int count;
    const u32 *items;
    int breakable_count;
    const u16 *breakables;
} Extras;
typedef struct {
    Pair screens, tiles;
    u32 collision[3];
    const Extras *extras;
    const u8 *banks;
    u32 graphics, layers[3], palette, common;
} MapData;
_Static_assert(sizeof(MapData) == 52, "map descriptor");

unsigned map_bank(const MapData *map, const Pair *pos) {
    int w = map->screens.x;
    const u8 *p = map->banks + pos->y * w + pos->x;
    int right = pos->x < w - 1;
    if (*p)
        return *p;
    if (right && p[1])
        return p[1];
    if (pos->y >= map->screens.y - 1)
        return 0;
    if (p[w])
        return p[w];
    return right ? p[w + 1] : 0;
}
void dma_copy_words(volatile Dma *dma, u32 dst, u32 src, u32 bytes) {
    do {
        u32 n = bytes < 4096 ? bytes : 4096;
        dma->source = src;
        dma->target = dst;
        dma->count = n >> 2;
        dma->control = 0x8400;
        dst += n;
        src += n;
        bytes -= n;
    } while (bytes);
}
void dma_fill_words(volatile Dma *dma, u32 dst, u32 value, u32 bytes) {
    do {
        u32 n = bytes < 4096 ? bytes : 4096;
        *(volatile u32 *)0x03004cb8 = value;
        dma->source = 0x03004cb8;
        dma->target = dst;
        dma->count = n >> 2;
        dma->control = 0x8500;
        dst += n;
        bytes -= n;
    } while (bytes);
}
void load_map_collision(const MapData *map) {
    volatile Dma *dma = (volatile Dma *)0x040000d4;
    int *count = (int *)0x03000a10;
    u32 *items = (u32 *)0x03000a14;
    *count = 0;
    dma_fill_words(dma, 0x02001800, ~0u, 0x57e4);
    int bytes = (map->tiles.x * map->tiles.y + 31) >> 3;
    for (int i = 0; i < 3; i++)
        if (map->collision[i])
            dma_copy_words(dma, 0x02001800 + i * 0x1d4c, map->collision[i], bytes);
    if (map->extras)
        for (int i = 0; i < map->extras->count; i++)
            items[(*count)++] = map->extras->items[i];
}

// Camera coordinates use pixels. Each screen contains 30 by 20 tiles.
#include "movement.h"
#include "rom.h"
typedef struct {
    Pair screens, tiles, pixels;
    unsigned id;
    const MapData *data;
    const Extras *extras;
    Rect view;
} World;
typedef struct {
    u8 width, height, bank, pad;
    Pair origin;
    u32 layers[3][2][2];
} Cache;
#define WORLD (*(World *)0x030005ec)
#define CACHE (*(Cache *)0x03004abc)
#define PHASE (*(u32 *)0x0300097c)
#define DMA ((volatile Dma *)0x040000d4)
#define VIDEO ((volatile u16 *)0x04000000)
#define WINDOW(n) ((u8 *)(0x02029d94u + 0x824u * (n)))
#define BOUNDS ((const short *)ROM_ADDR(rom_08142510))
#define FONT ((const void *)ROM_ADDR(rom_085ea904))
#define TILES 0x06000000u
#define ANIM 0x02006fe4u
_Static_assert(__builtin_offsetof(World, view) == 24, "camera");
_Static_assert(__builtin_offsetof(Cache, layers) == 8, "layers");

extern const void *unpack_resource(const void *), *unpack_graphic(const void *);
extern void dma_copy_halves(volatile Dma *, u32, u32, u32);
extern void set_route_extent(Pair), clear_video(void), clear_tiles(void *), submit_tiles(void *);
extern void prepare_sprites(u16, u16), open_window(void *, u32, void *, unsigned, const short *);
extern void fill_tile_map(void *);
extern u32 next_random(void);

static void transfer(volatile Dma *dma, u32 src, u32 dst, u16 count, u16 mode) {
    dma->source = src;
    dma->target = dst;
    dma->count = count;
    dma->control = mode;
}

// 0800d588  All three layers share one empty fallback screen.
void cache_map_screens(void *scene, const Pair *origin) {
    (void)scene;
    CACHE.origin.x = origin->x;
    CACHE.origin.y = origin->y;
    const MapData *map = WORLD.data;
    for (int y = 0; y < CACHE.height; y++)
        for (int x = 0; x < CACHE.width; x++) {
            int index = (origin->y + y) * map->screens.x + origin->x + x;
            for (int layer = 0; layer < 3; layer++) {
                u32 screen = ((const u32 *)map->layers[layer])[index];
                CACHE.layers[layer][y][x] = screen ? screen : ROM_ADDR(rom_08011df2);
            }
        }
    unsigned bank = map_bank(map, origin);
    if (!bank || bank == CACHE.bank)
        return;
    CACHE.bank = bank;
    const void *packed = ((const void **)map->graphics)[bank - 1];
    dma_copy_words(DMA, 0x06005680, (u32)unpack_resource(packed), 0x8980);
}

void load_map_tiles(void) {
    CACHE.bank = 0;
    CACHE.width = WORLD.screens.x < 2 ? 1 : 2;
    CACHE.height = WORLD.screens.y < 2 ? 1 : 2;
    CACHE.origin = (Pair){-1, -1};
    Pair start = {WORLD.view.start.x * 0x445 >> 18, WORLD.view.start.y * 0x667 >> 18};
    if (start.x > WORLD.screens.x - CACHE.width)
        start.x = WORLD.screens.x - CACHE.width;
    // 080010e6  The original subtracts the cache width even on this axis.
    if (start.y > WORLD.screens.y - CACHE.height)
        start.y = WORLD.screens.y - CACHE.width;
    cache_map_screens(0, &start);
    transfer(DMA, *(const u32 *)FONT, 0x05000000, 16, 0x8000);
    if (WORLD.data->common) {
        const void *data = unpack_resource((const void *)WORLD.data->common);
        dma_copy_words(DMA, 0x06002480, (u32)data, 0x3200);
        const Extras *e = WORLD.extras;
        if (e && e->tile_count)
            transfer(DMA, TILES + 64 * e->first_tile, ANIM, e->tile_count * 16, 0x8400);
        PHASE = 0;
    }
    transfer(DMA, WORLD.data->palette + 32, 0x05000020, 120, 0x8400);
    set_route_extent(WORLD.tiles);
}

void setup_map_display(void) {
    VIDEO[0] = 128;
    clear_video();
    dma_copy_halves(DMA, TILES, (u32)unpack_graphic(FONT), 0x1300);
    load_map_tiles();
    VIDEO[4] = 0x1c00;
    VIDEO[5] = 0x1d81;
    VIDEO[6] = 0x1e83;
    VIDEO[7] = 0x1f83;
    *(u32 *)(WINDOW(0) + 16) = 0x0600e000;
    for (int i = 0; i < 4; i++)
        ((short *)WINDOW(0))[1 + i] = BOUNDS[i];
    WINDOW(0)[0] = 0;
    clear_tiles(WINDOW(0));
    for (int i = 1; i < 4; i++)
        *(u32 *)(WINDOW(i) + 16) = 0x0600e000 + i * 0x800;
    VIDEO[0x50 / 2] = 0;
    VIDEO[0] = 0x1f40;
    for (int i = 10; i < 16; i += 2) {
        VIDEO[i] = WORLD.view.start.x;
        VIDEO[i + 1] = WORLD.view.start.y;
    }
}

typedef struct {
    const u32 *methods;
} MapScene;
static int map_method(MapScene *scene, unsigned slot) {
    const u32 *table = scene->methods;
    return ((int (*)(MapScene *))scene_method(table, slot))(scene);
}

// Scene method 3 forwards the result of method 7 to the main loop.
int animate_map_tiles(MapScene *scene) {
    map_method(scene, 6);
    const Extras *e = WORLD.extras;
    PHASE += e->speed;
    unsigned frame = PHASE >> 6;
    for (unsigned i = 0; i < e->tile_count; i++) {
        unsigned tile = (i & ~e->mask) + ((i + frame) & e->mask);
        transfer(DMA, ANIM + 64 * tile, TILES + 64 * (e->first_tile + i), 16, 0x8400);
    }
    return map_method(scene, 7);
}

// A viewport can span adjacent screens on either axis.
typedef struct {
    int screen, skip, extra, dest;
} Axis;
static Axis scroll_axis(int pixel, int screens, int cached, int length, int scale) {
    if (cached == 1)
        return (Axis){0, 0, 0, 0};
    int screen = (pixel * scale) >> 20;
    int offset = pixel - screen * length * 8;
    int dest = (pixel >> 3) & 31;
    if (screen + cached > screens)
        return (Axis){screens - cached, length, length, dest};
    return (Axis){screen, offset >> 3, (offset + 7) >> 3, dest};
}

static void copy_rows(volatile Dma *dma, int sx, int sy, int x, int y, int dx, int dy, int w,
                      int h) {
    int first = w < 32 - dx ? w : 32 - dx;
    for (int row = 0; row < h; row++) {
        int dst = ((dy + row) & 31) * 64;
        int src = ((y + row) * 30 + x) * 2;
        for (int part = 0; part < 2; part++) {
            int count = part ? w - first : first;
            if (!count)
                continue;
            for (int layer = 0; layer < 3; layer++)
                transfer(dma, CACHE.layers[layer][sy][sx] + src + (part ? first * 2 : 0),
                         (u32)WINDOW(layer + 1) + 36 + dst + (part ? 0 : dx * 2), count, 0x8000);
        }
    }
}

void render_map(MapScene *scene) {
    Axis x = scroll_axis(WORLD.view.start.x, WORLD.screens.x, CACHE.width, 30, 0x1112);
    Axis y = scroll_axis(WORLD.view.start.y, WORLD.screens.y, CACHE.height, 20, 0x199a);
    Pair start = {x.screen, y.screen};
    if (start.x != CACHE.origin.x || start.y != CACHE.origin.y)
        cache_map_screens(scene, &start);
    // The odd LDRH rotates to 040000d4 on ARM7TDMI.
    u32 address;
    __asm__ volatile("ldrh %0, [%1]" : "=l"(address) : "l"(ROM_ADDR(rom_08011df1)) : "memory");
    volatile Dma *dma = (volatile Dma *)address;
    for (int sx = 0; sx < 2; sx++) {
        int width = sx ? x.extra : 30 - x.skip;
        if (!width)
            continue;
        int dx = sx ? (x.dest + 30 - x.skip) & 31 : x.dest;
        int column = sx ? 0 : x.skip;
        copy_rows(dma, sx, 0, column, y.skip, dx, y.dest, width, 20 - y.skip);
        copy_rows(dma, sx, 1, column, 0, dx, (y.dest + 20 - y.skip) & 31, width, y.extra);
    }
    clear_tiles(WINDOW(0));
    prepare_sprites(0, 1);
    map_method(scene, 8);
    for (int i = 0; i < 4; i++)
        submit_tiles(WINDOW(i));
}

extern void clear_palettes(void), clear_player_link(void), create_hud(u8 *);
extern void set_player_pixel(const Point *), play_music(const void *);
struct Instance;
extern void spawn_player_party(struct Instance *);
extern void *spawn_map_actor(void *);
extern void spawn_pickup(unsigned, const Point *), spawn_breakable(const u16 *);
extern void actor_bounds(Rect *, const Actor *);
extern unsigned rect_center(const Rect *);
extern void init_map_quests(void), change_scene(void *), push_scene(void *);
extern void update_actors(void), refresh_player(void), check_zones(void), update_objects(void);
extern void save_palettes(void *), restore_palettes(const void *);
extern void save_sounds(void *), restore_sounds(void *);
extern u8 *queue_effect(unsigned);

void reset_map_objects(void) {
    *(u32 *)0x0300060c = 0;
    *(volatile u16 *)0x03004cb4 = 0;
    transfer(DMA, 0x03004cb4, 0x0300079c, 6, 0x8100);
    clear_palettes();
}

static void clear_chain(u32 *list) { list[1] = list[2] = list[0] = 0; }
static short initial_scroll(short center, int length, int extent) {
    short pos = center - length / 2;
    if (pos < 0)
        pos = 0;
    if (pos > extent - length)
        pos = extent - length;
    return pos;
}
void load_map(unsigned id, const void *position) {
    *(u8 *)0x0300004c = id;
    *(u32 *)0x03000048 = *(const u32 *)position;
    clear_player_link();
    WORLD.id = id;
    const MapData *map = ((const MapData **)ROM_ADDR(cartes))[id];
    WORLD.data = map;
    WORLD.extras = map->extras;
    WORLD.screens = map->screens;
    WORLD.tiles = map->tiles;
    WORLD.pixels = (Pair){map->tiles.x * 8, map->tiles.y * 8};
    reset_map_objects();
    *(u32 *)0x03004b80 = 0x0200f9e4;
    clear_chain((u32 *)0x03004cbc);
    clear_chain((u32 *)0x03003b44);
    clear_chain((u32 *)0x03003b50);
    create_hud((u8 *)0x03003b50);
    set_player_pixel(position);
    // A full registry leaves r0 unchanged.
    spawn_player_party(*(struct Instance **)0x030007bc);
    load_map_collision(WORLD.data);
    const Extras *e = WORLD.extras;
    play_music((const u8 *)ROM_ADDR(rom_085b8348) + 12 * e->music);
    for (int i = 0; i < e->actor_count; i++)
        spawn_map_actor(e->actors + 12 * i);
    for (int i = 0; i < e->pickup_count; i++)
        spawn_pickup(e->pickups[2 * i + 1], (const Point *)&e->pickups[2 * i]);
    for (int i = 0; i < e->breakable_count; i++)
        spawn_breakable(e->breakables + 4 * i);
    Rect bounds;
    actor_bounds(&bounds, *(const Actor **)0x030007b4);
    unsigned center = rect_center(&bounds);
    WORLD.view.start.x = initial_scroll(center, 240, WORLD.pixels.x);
    WORLD.view.start.y = initial_scroll(center >> 16, 160, WORLD.pixels.y);
    WORLD.view.end = (Point){WORLD.view.start.x + 240, WORLD.view.start.y + 160};
    init_map_quests();
    *(u8 *)0x03003b5c = 0;
    change_scene((void *)0x0300010c);
}

void update_map_zones(void) { check_zones(); }

int collision_bit(const MapData *map, int index, unsigned layer) {
    (void)map;
    const u8 *bits = (const u8 *)(0x02001800 + 0x1d4c * layer);
    return (bits[index >> 3] >> (index & 7)) & 1;
}

void update_map_actors(void) {
    update_actors();
    refresh_player();
    update_map_zones();
}

void enter_map(void) { setup_map_display(); }
void idle_map_method(void) {}

int update_map(void) {
    update_map_actors();
    update_objects();
    if ((*(volatile u16 *)0x03003d10 & 8) && *(u32 *)0x030007cc) {
        save_palettes((void *)0x03000110);
        save_sounds((void *)0x03000190);
        queue_effect(0);
        push_scene((void *)0x03000590);
    }
    return 0;
}

void resume_map(void) {
    restore_palettes((void *)0x03000110);
    setup_map_display();
    restore_sounds((void *)0x03000190);
}

// 0800dfa8  The intro starfield shares these windows.
void setup_starfield(void *scene) {
    (void)scene;
    VIDEO[0] = 128;
    clear_video();
    open_window(WINDOW(0), 0x0600e000, (void *)0x0600c000, 15, BOUNDS);
    open_window(WINDOW(2), 0x0600f000, (void *)TILES, 1, BOUNDS);
    open_window(WINDOW(3), 0x0600f800, (void *)TILES, 0, BOUNDS);
    volatile u16 *palette = (volatile u16 *)0x05000000;
    palette[0] = 0;
    palette[2] = 0;
    for (int i = 0; i < 8; i++)
        palette[i + 3] = (31 - 2 * i) * 0x421;
    dma_fill_words(DMA, TILES, 0x02020202, 0x9600);
    fill_tile_map(WINDOW(3));
    submit_tiles(WINDOW(3));
    VIDEO[4] = 0x1c0c;
    VIDEO[6] = 0x1e0c;
    VIDEO[7] = 0x1f80;
    VIDEO[0] = 0x0d20;
    u16 *stars = (u16 *)0x02035824;
    for (int i = 0; i < 400; i++)
        stars[i] = next_random();
    for (int i = 0; i < 100; i++)
        stars[4 * i + 3] = 0;
    dma_fill_words(DMA, 0x0202c224, 0x02020202, 0x9600);
}
