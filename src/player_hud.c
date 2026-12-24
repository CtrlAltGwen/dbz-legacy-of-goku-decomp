#include "maps.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(acquire_palette);
LINKED_ROUTINE(allocate_object);
LINKED_ROUTINE(draw_frame);
LINKED_ROUTINE(enter_behavior);
LINKED_ROUTINE(flash_hit);
LINKED_ROUTINE(hud_event);
// Player controls and HUD gauges.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef struct {
    short x, y;
} Point;
typedef struct {
    Point start, end;
} Rect;
typedef struct {
    u16 index, tile;
    u8 *dest;
} Draw;
typedef struct {
    u32 source, dest;
    u16 count, control;
} Dma;
typedef struct {
    u32 position, texture;
} Oam;
#define AT(type, addr) (*(type *)(addr))
#define PLAYER ((u8 *)0x030007a8)
#define INPUT AT(u16, 0x03003d0e)
#define PRESSED AT(u16, 0x03003d10)
#define CALL(addr, type) ((type)((addr) | 1u))
#define PALETTE_USERS(n) AT(u32, 0x03000990u + 8u * (n))
extern unsigned level_number(void);
extern int remaining_xp(void);
extern void player_area(Rect *);
extern u8 *queue_effect(unsigned);
extern void set_health(int);

void clear_player_link(void) {
    AT(u32, PLAYER + 48) = 0;
    u8 *obj = AT(u8 *, PLAYER + 8);
    if (obj) {
        obj[12] &= ~1u;
        AT(u8 *, PLAYER + 8) = 0;
    }
}

void set_player_pixel(const Point *p) {
    AT(short, PLAYER + 20) = p->x * 16;
    AT(short, PLAYER + 22) = p->y * 16;
}

unsigned player_level(void) { return level_number(); }
int player_xp_left(void) { return remaining_xp(); }

void player_front(Rect *out) {
    Rect b;
    player_area(&b);
    int x = b.start.x, y = b.start.y, right = b.end.x, bottom = b.end.y;
    switch (AT(u8 *, PLAYER + 12)[19]) {
    case 0:
        *out = (Rect){{x + 4, bottom + 2}, {right - 4, bottom + 4}};
        break;
    case 1:
        *out = (Rect){{x + 4, y - 4}, {right - 4, y - 2}};
        break;
    case 3:
        *out = (Rect){{right + 2, y + 2}, {right + 4, bottom - 2}};
        break;
    default:
        *out = (Rect){{x - 4, y + 2}, {x - 2, bottom - 2}};
        break;
    }
}

void cycle_technique(void) {
    u8 unlocked = AT(u8, 0x0300004d);
    while (++PLAYER[5] < 3)
        if (unlocked & (1u << PLAYER[5]))
            return;
    PLAYER[5] = 0;
}

void player_hit_effect(void) {
    LINK(flash_hit, void (*)(void *))(AT(void *, PLAYER + 12));
    queue_effect(21);
}

int apply_area_data(u8 *r) {
    load_map(AT(u16, r + 14), r + 16);
    return 1;
}

#define OVERLAY AT(u32, 0x030007e4)
#define TOGGLE AT(u32, 0x030007ec)
#define ORIGIN AT(Point, ROM_ADDR(rom_08010500))

int locate_overlay(u8 *obj) {
    if (!OVERLAY)
        return 0;
    Point p = *AT(Point **, obj + 8)[obj[19]];
    AT(short, obj) = p.x + ORIGIN.x;
    AT(short, obj + 2) = p.y + ORIGIN.y;
    return 1;
}

void init_overlay(u8 *obj) { obj[12] = 8; }
void toggle_overlay(void) {
    if (PRESSED & 4)
        TOGGLE = 1 - TOGGLE;
}
unsigned overlay_visible(void) { return OVERLAY ? ((INPUT >> 9) & 1) ^ TOGGLE : 0; }

static void dma(const void *src, u8 *dst, unsigned words, u16 control) {
    volatile Dma *d = (volatile Dma *)0x040000d4;
    d->source = (u32)src;
    d->dest = (u32)dst;
    d->count = words;
    d->control = control;
}

static void sprite(Draw *d, unsigned x, unsigned y, u32 shape, unsigned palette) {
    Oam *o = (Oam *)0x0202be24 + d->index++;
    o->position = shape | ((x & 511) << 16) | (y & 255);
    o->texture = (o->texture & 0xffff0000) | ((palette & 15) << 12) | 0x400 | (d->tile & 1023);
}

void draw_overlay(u8 *obj, Draw *d) {
    u8 *target = AT(u8 *, 0x030007fc);
    Rect *boxes = (Rect *)(AT(u8 *, target + 28) + 4);
    Rect b = boxes[target[19]];
    sprite(d, b.start.x + ORIGIN.x, b.start.y + ORIGIN.y, 0xc0000000, obj[13]);
    AT(u32, 0x03004cb8) = 0;
    dma((void *)0x03004cb8, d->dest, 512, 0x8500);
    // Each 8 by 8 tile packs two 4-bit pixels per byte.
    for (int y = 0; y < b.end.y - b.start.y; y++) {
        u8 *row = d->dest + (y / 8) * 256 + (y % 8) * 4;
        for (int x = 0; x < b.end.x - b.start.x; x++)
            row[(x / 8) * 32 + (x % 8) / 2] |= 1u << ((x & 1) * 4);
    }
    d->dest += 2048;
    d->tile += 64;
}

static void init_marker(u8 *obj) {
    obj[12] = 40;
    obj[18] = 0;
}
void init_marker_a(u8 *obj) { init_marker(obj); }
void init_marker_b(u8 *obj) { init_marker(obj); }

static u8 acquire(u32 resource) { return LINK(acquire_palette, int (*)(u32))(AT(u32, resource)); }
static void enter(u8 *obj, u32 state) { LINK(enter_behavior, void (*)(u8 *, u32))(obj, state); }

void init_gauges(u8 *obj) {
    AT(short, obj) = AT(short, obj + 2) = 8;
    AT(short, obj + 4) = AT(short, obj + 6) = 0;
    obj[12] = 16;
    obj[13] = acquire(ROM_ADDR(rom_085e8acc));
    obj[20] = acquire(ROM_ADDR(rom_085e8a20));
}

void update_gauges(u8 *obj) {
    if (PRESSED & 512)
        cycle_technique();
    if (AT(u32, 0x030007d8) || (INPUT & 4)) {
        PALETTE_USERS(obj[13])--;
        PALETTE_USERS(obj[20])--;
        enter(obj, ROM_ADDR(rom_08011118));
    }
}

static void icon(Draw *d, u32 resource, u8 palette, int x, int y, int wide) {
    int tiles = wide ? 8 : 4;
    dma(AT(void *, resource + 4), d->dest, tiles * 8, 0x8400);
    sprite(d, x, y, wide ? 0x80004000 : 0x40000000, palette);
    d->dest += tiles * 32;
    d->tile += tiles;
}

static void bar(u8 *dst, const u32 *offset, int n, u8 fill, u8 edge) {
    if (n > 44)
        n = 44;
    for (; n >= 2; n -= 2) {
        dst[*offset++] = fill;
        dst[*offset++] = fill;
        dst[*offset++] = edge;
    }
    if (n) {
        dst[*offset++] = 0xa0 | (fill & 15);
        dst[*offset++] = 0xa0 | (fill & 15);
        dst[*offset] = 0xa0 | (edge & 15);
    }
}

void draw_gauges(u8 *obj, Draw *d) {
    icon(d, ROM_ADDR(rom_085e8acc), obj[13], 8, 8, 0);
    icon(d, ((u32 *)ROM_ADDR(rom_08010cc8))[PLAYER[5]], obj[13], 72, 8, 0);
    u8 *base = d->dest;
    icon(d, ROM_ADDR(rom_085e8a20), obj[20], 24, 8, 0);
    icon(d, ROM_ADDR(rom_085e8b78), obj[20], 40, 8, 1);
    int energy = AT(u32, PLAYER + 28) * 44 / AT(u32, PLAYER + 24);
    int health = AT(u32, PLAYER + 36) * 44 / AT(u32, PLAYER + 32);
    bar(base, (u32 *)ROM_ADDR(rom_08010ef4), health, 0xcc, 0xee);
    bar(base, (u32 *)ROM_ADDR(rom_08010ce4), energy, 0xbb, 0xdd);
}

void init_counter(u8 *obj) {
    AT(short, obj) = AT(short, obj + 2) = 8;
    AT(short, obj + 4) = AT(short, obj + 6) = 0;
    AT(u32, obj + 36) = 0;
    obj[12] = 24;
    obj[13] = acquire(ROM_ADDR(rom_085e8974));
}

void update_counter(u8 *obj) {
    if (AT(u32, 0x030007d8) != 1 && !(INPUT & 4)) {
        PALETTE_USERS(obj[13])--;
        enter(obj, ROM_ADDR(rom_08011104));
    }
}

void draw_counter(u8 *obj, Draw *d) {
    LINK(draw_frame, void (*)(u32, u32))(0x02029d94, ROM_ADDR(rom_08010cc0));
    u16 *text = (u16 *)0x02029e40;
    text[0] = 18 + PLAYER[1] / 10;
    text[1] = 18 + PLAYER[1] % 10;
    text[2] = 17;
    text[3] = 18 + PLAYER[0] / 10;
    text[4] = 18 + PLAYER[0] % 10;
    icon(d, ROM_ADDR(rom_085e8974), obj[13], 6, 12, 0);
}

int hud_event(u8 *obj, unsigned event) {
    if (event == 4) {
        AT(u32, obj + 60) = AT(u32, obj + 52);
        enter(obj, ROM_ADDR(rom_0801112c));
    } else if (event == 5)
        enter(obj, AT(u32, obj + 60));
    return 0;
}

void create_hud(u8 *incoming) {
    u8 *obj = LINK(allocate_object, u8 * (*)(u8 *))(incoming);
    enter(obj, ROM_ADDR(rom_08011104));
    AT(u32, obj + 56) = LINK_ADDRESS(hud_event);
}

int area_health_event(u8 *r) {
    u32 now = AT(u32, 0x03003b68);
    if ((int)AT(u32, 0x03000810) < (int)(now - 60)) {
        AT(u32, 0x03000810) = now;
        if (AT(u32, PLAYER + 36)) {
            set_health(AT(u32, PLAYER + 36) + AT(u32, r + 16));
            if (AT(int, r + 16) < 0)
                player_hit_effect();
        }
    }
    return 0;
}
