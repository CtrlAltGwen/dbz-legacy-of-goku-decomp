// Map object creation and transformation.
#include "map_events.h"
#include "movement.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(activate_map_item);
LINKED_ROUTINE(attach_node);
LINKED_ROUTINE(enter_behavior);
LINKED_ROUTINE(global_interaction);
LINKED_ROUTINE(init_behavior);
LINKED_ROUTINE(init_combatant);
LINKED_ROUTINE(invite_partner);
LINKED_ROUTINE(object_bounds);
LINKED_ROUTINE(offer_map_item);
LINKED_ROUTINE(position_combatant);
LINKED_ROUTINE(set_passability);
LINKED_ROUTINE(sprite_bounds);
LINKED_ROUTINE(unlink_node);
LINKED_ROUTINE(use_map_item);
typedef unsigned char u8;
typedef unsigned int u32;
typedef struct {
    Point start, end;
} Area;
typedef struct Instance Instance;
typedef struct Trigger Trigger;
extern Instance *allocate_object(Instance *);
extern Instance *find_object(u32);
extern int dispatch_objects(u32, u32);
extern int read_flag(const u8 *);
extern void prepend_zone(Trigger *);

#define MAP_ID (*(int *)0x030005f8)
#define WORLD (*(void **)0x030005fc)
#define FIELD(type, p, n) (*(type *)((p) + (n)))
#define ROM(addr, type) ((type)((addr) | 1u))
typedef void (*Init)(u8 *, u32, u32, int);
typedef void (*Bounds)(Area *, u8 *);
typedef void (*Pair)(void *, void *);

static u8 *allocate(u8 *record) { return (u8 *)allocate_object((Instance *)record); }

static int sprite_index(u8 id) { return ((const signed char *)ROM_ADDR(rom_0815a899))[id]; }

static u32 definition(u8 id) { return ((const u32 *)ROM_ADDR(rom_085e8824))[sprite_index(id)]; }

static void passability(const Area *area, int enabled) {
    LINK(set_passability, void (*)(void *, const Area *, int, int))(WORLD, area, enabled, 0);
}

static void update_area(u8 *obj, Bounds bounds, int enabled) {
    Area area;
    bounds(&area, obj);
    passability(&area, enabled);
}

// Truncate each sum to 16 bits before signed division.
static Point midpoint(const Area *a) {
    return (Point){(short)(a->start.x + a->end.x) >> 1, (short)(a->start.y + a->end.y) >> 1};
}

void finish_exchange(void) {
    u8 *state = (u8 *)0x030007a8;
    if (!state[4])
        return;
    u8 *obj = FIELD(u8 *, state, 16);
    LINK(init_behavior, Init)(obj, FIELD(u32, obj, 28), ROM_ADDR(rom_085ea178), 0);
    update_area(FIELD(u8 *, state, 16), LINK(sprite_bounds, Bounds), 1);
    state[4] = 0;
    FIELD(u8 *, state, 16) = 0;
}

void spawn_pending_actor(u8 *r) {
    u8 *obj = allocate(r);
    FIELD(short, obj, 32) = FIELD(short, r, 10);
    FIELD(short, obj, 34) = FIELD(short, r, 12);
    obj[21] = r[6];
    LINK(init_behavior, Init)(obj, definition(r[6]), ROM_ADDR(rom_08011174), 0);
    FIELD(u32, obj, 56) = LINK_ADDRESS(invite_partner);
    FIELD(u8 *, obj, 60) = r;
    update_area(obj, LINK(sprite_bounds, Bounds), 0);
}

void spawn_completed_actor(u8 *r) {
    u8 *obj = allocate(r);
    LINK(init_behavior, Init)(obj, definition(r[6]), ROM_ADDR(rom_085ea178), 0);
    FIELD(u32, obj, 32) = FIELD(u32, r, 12);
    obj[21] = r[6];
    obj[22] = r[10];
    FIELD(u32, obj, 56) = LINK_ADDRESS(global_interaction);
}

void spawn_obstacle(u8 *r) {
    u8 *obj = (u8 *)place_map_sprite((Point *)(r + 8), r[6]);
    FIELD(u32, obj, 56) = LINK_ADDRESS(activate_map_item);
    FIELD(u8 *, obj, 60) = r;
    update_area(obj, LINK(object_bounds, Bounds), 0);
}

void spawn_map_object(u8 *r) {
    u8 *obj = allocate(r);
    FIELD(Point, obj, 32) = midpoint((Area *)(r + 8));
    FIELD(u8 *, obj, 60) = r;
    if (read_flag(r)) {
        center_map_sprite((Object *)obj, ((u8 *)0x03000070)[r[7]]);
    } else {
        LINK(enter_behavior, Pair)(obj, (void *)ROM_ADDR(rom_08011328));
        FIELD(u32, obj, 56) = LINK_ADDRESS(offer_map_item);
    }
}

void spawn_zone(u8 *r) {
    if ((signed char)r[4] != MAP_ID)
        return;
    Area *area = (Area *)(r + 12);
    Point pos = {area->start.x + 15, area->start.y + 8};
    place_map_sprite(&pos, r[5]);
    passability(area, 1);
    prepend_zone((Trigger *)(r + 8));
}

void spawn_flag_object(u8 *r) {
    u8 *obj = allocate(r);
    obj[20] = r[6];
    LINK(enter_behavior, Pair)(obj, (void *)ROM_ADDR(rom_08011b04));
    Point center = midpoint((Area *)(r + 8)), size = FIELD(Point, obj, 4);
    FIELD(Point, obj, 32) = (Point){center.x - (size.x >> 1), center.y - (size.y >> 1)};
    FIELD(u8 *, obj, 60) = r;
    if (read_flag(r))
        update_area(obj, LINK(object_bounds, Bounds), 0);
    else
        FIELD(u32, obj, 56) = LINK_ADDRESS(use_map_item);
}

void notify_map_objects(u8 *r) {
    if ((signed char)r[4] == MAP_ID)
        dispatch_objects(2, r[5]);
}

void replace_map_fighter(u8 *r) {
    // This map ID is unsigned. The one in spawn_zone is signed.
    if (r[4] != MAP_ID)
        return;
    u8 *obj = (u8 *)find_object(r[5]);
    if (!obj)
        return;
    if (r[5] == 52) {
        *(int *)0x030007dc = sprite_index(r[6]);
    } else {
        obj[21] = r[6];
        u8 *node = FIELD(u8 *, obj, 60);
        void *active = (void *)0x03004cbc;
        void *old = !FIELD(unsigned short, node, 156) ? (void *)0x03003b44
                    : node[11] == 2                   ? (void *)0x03003b50
                                                      : active;
        LINK(unlink_node, Pair)(old, node);
        int id = ((const signed char *)ROM_ADDR(rom_0815a82c))[obj[21]];
        LINK(init_combatant, void (*)(u8 *, int, int))(node, 2, id);
        LINK(attach_node, void (*)(void *, u8 *, u8 *))(active, node, obj);
        LINK(position_combatant, Pair)(node, obj + 32);
    }
    replace_character((Object *)obj, (Definition *)definition(r[6]), 0, 0);
}
