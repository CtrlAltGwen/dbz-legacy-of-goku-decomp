// Camera tracking and map object behavior.
#include "movement.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(break_map_object);
LINKED_ROUTINE(collectible_event);
LINKED_ROUTINE(ignore_object_event);
LINKED_ROUTINE(player_attack_event);

extern unsigned rect_center(const Rect *), interaction_point(void);
extern void player_area(Rect *), sprite_bounds(Rect *, const Object *);
extern void object_bounds(Rect *, const Object *), actor_bounds(Rect *, const Actor *);
extern void grow_rect(Rect *, const Rect *, int);
extern int current_map_passable(const Rect *, unsigned);
extern void set_passability(const Map *, const Rect *, int, unsigned);
extern void init_behavior(Object *, Definition *, Behavior *, unsigned);
extern void enter_behavior(Object *, Behavior *), select_behavior(Object *, unsigned);
extern void move_actor(Actor *, int, unsigned), create_linked_sprite(Object *, unsigned);
extern void begin_idle(Object *), retire_effect(Object *), flash_hit(Object *);
extern int has_hit_palette(const Object *), consume_unit(void), random_test(unsigned);
extern unsigned acquire_palette(const u16 *), random_below(unsigned), level_capacity(void);
extern void clear_player_link(void), add_units(unsigned), mark_progress(int), talk(int, int);
extern int dispatch_objects(unsigned, unsigned), broadcast_objects(unsigned, unsigned);
extern int object_in_use(unsigned);
extern u8 *queue_effect(unsigned);
struct Instance;
extern struct Instance *allocate_object(struct Instance *);

#define MAP (*(Map **)0x030005fc)
#define PLAYER ((u8 *)0x030007a8)
#define FIELD(type, n) (*(type *)(PLAYER + (n)))
#define FIXED FIELD(Point, 20)
#define PARTNER FIELD(Object *, 16)
#define HERO FIELD(Object *, 12)
#define DEFINITIONS ((Definition **)ROM_ADDR(rom_085e8824))
#define IGNORE_EVENT LINK_ADDRESS(ignore_object_event)

static int overlaps(Rect a, Rect b) {
    return a.start.x < b.end.x && b.start.x < a.end.x && a.start.y < b.end.y && b.start.y < a.end.y;
}
static int in_range(const Rect *r) {
    unsigned p = interaction_point();
    s16 x = p, y = p >> 16;
    return x >= r->start.x && x < r->end.x && y >= r->start.y && y < r->end.y;
}

// 080021d0  The camera has a 16-pixel dead zone and moves at most eight pixels per step.
static int follow_axis(s16 *origin, s16 center, s16 delta, int size, int limit) {
    int step = delta > 16 ? delta - 16 : delta < -16 ? delta + 16 : 0;
    if (step > 8)
        step = 8;
    if (step < -8)
        step = -8;
    *origin = center + step - size / 2;
    if (*origin < 0) {
        *origin = 0;
        step = 0;
    }
    if (*origin > limit - size) {
        *origin = limit - size;
        step = 0;
    }
    return step != 0;
}
int follow_camera(const Rect *target) {
    Rect *view = (Rect *)0x03000604;
    Point limit = *(Point *)0x030005f4;
    unsigned center = rect_center(view), goal = rect_center(target);
    int moved = follow_axis(&view->start.x, center, goal - center, 240, limit.x);
    moved |= follow_axis(&view->start.y, center >> 16, (goal >> 16) - (center >> 16), 160, limit.y);
    view->end = (Point){view->start.x + 240, view->start.y + 160};
    return moved;
}

// 08002554  The high nibble selects the flash palette.
void replace_character(Object *obj, Definition *def, Behavior *states, unsigned index) {
    unsigned *users = (unsigned *)0x03000990;
    int flashing = has_hit_palette(obj);
    users[2 * (flashing ? obj->slot >> 4 : obj->slot & 15)]--;
    init_behavior(obj, def, states ? states : obj->states, index);
    if (flashing) {
        users[2 * obj->slot]++;
        obj->slot |= obj->slot << 4;
    }
}

static void land_player(Object *obj) {
    clear_player_link();
    select_behavior(obj, 1);
    if (PLAYER[4]) {
        PARTNER->position = obj->position;
        select_behavior(PARTNER, 0);
    }
}
static int can_land(Object *obj) {
    Rect r;
    sprite_bounds(&r, obj);
    return current_map_passable(&r, 0);
}
void flight_input(Object *obj) {
    if (*(volatile u16 *)0x03003d10 & 256) {
        if (can_land(obj))
            land_player(obj);
        else
            queue_effect(19);
        return;
    }
    move_actor((Actor *)obj, 2, 1);
    if (!(*(volatile u16 *)0x03003d0e & 240) || (int)++obj->phase < 8)
        return;
    obj->phase = 0;
    if (consume_unit())
        return;
    if (!can_land(obj)) {
        FIXED = FIELD(Point, 40);
        obj->position = (Point){FIXED.x >> 4, FIXED.y >> 4};
        Rect r;
        actor_bounds(&r, (Actor *)obj);
        follow_camera(&r);
        flash_hit(obj);
        queue_effect(19);
    }
    land_player(obj);
}

void ground_input(Object *obj) {
    move_actor((Actor *)obj, 1, 0);
    volatile u16 *pressed = (volatile u16 *)0x03003d10;
    volatile int *frame = (volatile int *)0x03003b68;
    if ((*pressed & 1) && !dispatch_objects(0, 0))
        select_behavior(obj, 3 + (*frame & 1));
    if (*pressed & 256) {
        Rect r;
        player_area(&r);
        if (!current_map_passable(&r, 1) || !PLAYER[1]) {
            queue_effect(19);
            return;
        }
        FIELD(Point, 40) = FIXED;
        select_behavior(obj, 14);
        FIELD(unsigned, 48) = 1;
        FIELD(u8 *, 8) = queue_effect(18);
        if (PLAYER[4])
            enter_behavior(PARTNER, (Behavior *)ROM_ADDR(rom_0801135c));
    } else if (*pressed & 2) {
        unsigned map = *(unsigned *)0x030005f8;
        if (map == 13 || map == 14 || (PLAYER[5] == 2 && *frame < FIELD(int, 56)))
            return;
        create_linked_sprite(obj, PLAYER[5]);
        select_behavior(obj, 5);
    }
}

void set_partner(unsigned id, Object *obj) {
    PLAYER[4] = id;
    if (!object_in_use((unsigned)obj))
        return;
    PARTNER = obj;
    obj->id = id;
    int index = ((const signed char *)ROM_ADDR(rom_0815a899))[id];
    init_behavior(obj, DEFINITIONS[index], (Behavior *)ROM_ADDR(rom_0818e678), 0);
}

void spawn_player_party(struct Instance *incoming) {
    extern void init_combatant(void *, unsigned, unsigned);
    extern void attach_node(void *, void *, void *);
    HERO = (Object *)allocate_object(incoming);
    init_behavior(HERO, DEFINITIONS[FIELD(unsigned, 52)], (Behavior *)ROM_ADDR(rom_08191604), 0);
    HERO->position = (Point){FIXED.x >> 4, FIXED.y >> 4};
    HERO->event = LINK_ADDRESS(player_attack_event);
    int *stats = *(int **)0x03004b80;
    *(int **)0x03004b80 = stats + 158;
    HERO->stats = stats;
    HERO->id = 52;
    init_combatant(stats, 1, 0);
    FIELD(int, 44) = stats[33];
    FIELD(int, 32) = stats[20];
    FIELD(int, 24) = stats[22];
    FIELD(int, 36) = stats[19];
    FIELD(int, 28) = stats[21];
    PLAYER[0] = level_capacity();
    attach_node((void *)0x03004cbc, stats, HERO);
    if (PLAYER[4]) {
        PARTNER = (Object *)allocate_object((struct Instance *)(unsigned)PLAYER[4]);
        PARTNER->position = HERO->position;
        set_partner(PLAYER[4], PARTNER);
    }
}

static int near_sprite(Object *obj, Rect *bounds, int use_definition) {
    Rect area;
    if (use_definition)
        sprite_bounds(bounds, obj);
    else
        object_bounds(bounds, obj);
    grow_rect(&area, bounds, 2);
    return in_range(&area);
}

int invite_partner(Object *obj, unsigned event) {
    Rect bounds;
    u8 *record = (u8 *)obj->stats;
    if (event || !near_sprite(obj, &bounds, 1))
        return 0;
    obj->facing = HERO->facing ^ 1;
    if (PLAYER[4])
        talk(record[7], record[9]);
    else {
        talk(record[7], record[8]);
        mark_progress(record[4]);
        sprite_bounds(&bounds, obj);
        set_passability(MAP, &bounds, 1, 0);
        obj->event = IGNORE_EVENT;
        set_partner(record[6], obj);
    }
    return 1;
}

int activate_map_item(Object *obj, unsigned event) {
    Rect bounds;
    if (event || !near_sprite(obj, &bounds, 0))
        return 0;
    u8 *record = (u8 *)obj->stats;
    queue_effect(7);
    unsigned id = record[6];
    typedef void (*Action)(Object *, unsigned);
    (*(Action *)(ROM_ADDR(rom_085e9dd4) + 24 * id + 12))(obj, id);
    mark_progress(record[4]);
    set_passability(MAP, &bounds, 1, 0);
    return 1;
}

#define ITEMS ((u8 *)0x0300004e)
int offer_map_item(Object *obj, unsigned event) {
    u8 *record = (u8 *)obj->stats;
    if (event || !in_range((Rect *)(record + 8)))
        return 0;
    for (unsigned i = 0; i < 34; i++) {
        if (((const u8 *)ROM_ADDR(rom_081f41f4))[i] != record[6] || !ITEMS[i])
            continue;
        obj->event = IGNORE_EVENT;
        ((u8 *)0x03000070)[record[7]] = i;
        ITEMS[i]--;
        queue_effect(7);
        center_map_sprite(obj, i);
        mark_progress(record[4]);
        return 1;
    }
    return 0;
}

int use_map_item(Object *obj, unsigned event) {
    u8 *record = (u8 *)obj->stats;
    if (event || !ITEMS[record[6]] || !in_range((Rect *)(record + 8)))
        return 0;
    obj->event = IGNORE_EVENT;
    ITEMS[record[6]]--;
    queue_effect(7);
    mark_progress(record[4]);
    return 1;
}

void begin_wandering(Object *obj) {
    Rect bounds, player;
    begin_idle(obj);
    obj->tick = random_below(128);
    sprite_bounds(&bounds, obj);
    player_area(&player);
    if (!overlaps(bounds, player)) {
        sprite_bounds(&bounds, obj);
        set_passability(MAP, &bounds, 0, 0);
    }
}

void try_random_walk(Object *obj) {
    if (!*(unsigned *)obj->definition->frames[1] || !obj->states[1].enter || !random_test(300))
        return;
    Rect next, player;
    sprite_bounds(&next, obj);
    obj->previous_bounds.start.x = next.start.x;
    obj->previous_bounds.start.y = next.start.y;
    obj->previous_bounds.end.x = next.end.x;
    obj->previous_bounds.end.y = next.end.y;
    unsigned dir = random_below(4);
    static const Point steps[] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
    if (dir >= 4)
        return;
    obj->walk_step.x = steps[dir].x;
    obj->walk_step.y = steps[dir].y;
    // Only check the newly occupied eight-pixel strip.
    if (dir < 2) {
        next.start.y += 8 * obj->walk_step.y;
        next.end.y += 8 * obj->walk_step.y;
    } else if (dir == 2) {
        next.end.x = next.start.x;
        next.start.x -= 8;
    } else {
        next.start.x = next.end.x;
        next.end.x += 8;
    }
    if (!current_map_passable(&next, 0))
        return;
    player_area(&player);
    if (overlaps(player, next))
        return;
    obj->facing = dir;
    set_passability(MAP, &next, 0, 0);
    select_behavior(obj, 1);
}

int break_map_object(Object *obj, unsigned event, const ProjectileHit *hit) {
    Rect bounds;
    if (!event)
        return near_sprite(obj, &bounds, 0);
    if (event != 1 || hit->flag)
        return 0;
    object_bounds(&bounds, obj);
    if (!overlaps(bounds, hit->bounds))
        return 0;
    set_passability(MAP, &bounds, 1, 0);
    retire_effect(obj);
    queue_effect(22);
    broadcast_objects(6, 0);
    return 1;
}

typedef struct {
    const u16 *palette;
    u8 *tiles;
} Image;
static void block_object(Object *obj) {
    Rect r;
    object_bounds(&r, obj);
    set_passability(MAP, &r, 0, 0);
}
void spawn_breakable(const u16 *record) {
    Object *obj = (Object *)allocate_object((struct Instance *)record);
    const Image *image = ((const Image **)ROM_ADDR(rom_0815bb30))[record[0]];
    obj->position.x = record[2];
    obj->position.y = record[3];
    obj->frame = image->tiles;
    obj->slot = acquire_palette(image->palette);
    enter_behavior(obj, (Behavior *)ROM_ADDR(rom_0801133c));
    obj->event = LINK_ADDRESS(break_map_object);
    block_object(obj);
}

void init_item_sprite(Object *obj) {
    typedef struct {
        Point size;
        u8 dimensions[2];
        Image *image;
        unsigned action, other[2];
    } Item;
    const Item *item = &((const Item *)ROM_ADDR(rom_085e9dd4))[obj->unknown];
    obj->flags = 56;
    obj->size = item->size;
    obj->tile_count = ((unsigned)(u16)obj->size.x * (u16)obj->size.y) >> 6;
    obj->frame = item->image->tiles;
    obj->sprite_size = item->dimensions[0];
    obj->shape = item->dimensions[1];
    obj->slot = acquire_palette(item->image->palette);
}

typedef struct {
    u16 index, tile;
    unsigned dest;
} Draw;
typedef struct {
    unsigned position, texture;
} Oam;
static void write_sprite(const Object *obj, Draw *draw, unsigned size, unsigned shape,
                         unsigned priority) {
    Oam *entry = &((Oam *)0x0202be24)[draw->index++];
    entry->position =
        (obj->screen.y & 255) | ((obj->screen.x & 511) << 16) | ((shape & 3) << 14) | (size << 30);
    entry->texture = (entry->texture & 0xffff0000) | (draw->tile & 1023) | (priority << 10) |
                     ((obj->slot & 15) << 12);
}
static void copy_tiles(const Object *obj, const Draw *draw, unsigned count) {
    typedef struct {
        u8 *source;
        unsigned dest;
        u16 words, control;
    } Dma;
    volatile Dma *dma = (volatile Dma *)0x040000d4;
    dma->source = obj->frame;
    dma->dest = draw->dest;
    dma->words = count * 8;
    dma->control = 0x8400;
}
void draw_item_sprite(const Object *obj, Draw *draw) {
    write_sprite(obj, draw, obj->sprite_size, obj->shape, 3);
    copy_tiles(obj, draw, obj->tile_count);
    draw->dest += 32 * obj->tile_count;
    draw->tile += obj->tile_count;
}
void draw_square_sprite(const Object *obj, Draw *draw) {
    copy_tiles(obj, draw, 4);
    write_sprite(obj, draw, 1, 0, 2);
    draw->dest += 128;
    draw->tile += 4;
}

void step_player_bolt(Object *shot) {
    shot->position.x += shot->velocity.x;
    shot->position.y += shot->velocity.y;
    if (--shot->phase) {
        ProjectileHit hit;
        sprite_bounds(&hit.bounds, shot);
        hit.charge = shot->power;
        hit.flag = shot->pad2[0] != 0;
        hit.kind = 0;
        hit.source = shot->owner->stats;
        if (!dispatch_objects(1, (unsigned)&hit) && current_map_passable(&hit.bounds, 2))
            return;
    }
    select_behavior(shot, 2);
}

void restore_pickup(Object *obj) {
    if (obj->phase) {
        obj->phase--;
        return;
    }
    Rect player, bounds;
    player_area(&player);
    object_bounds(&bounds, obj);
    if (overlaps(player, bounds)) {
        obj->phase = 900;
        return;
    }
    enter_behavior(obj, (Behavior *)ROM_ADDR(rom_08011ae0));
    obj->event = LINK_ADDRESS(collectible_event);
    block_object(obj);
}
void spawn_pickup(unsigned id, const Point *position) {
    Object *obj = place_map_sprite(position, id);
    obj->event = LINK_ADDRESS(collectible_event);
    obj->stats = (int *)id;
    block_object(obj);
}
void collect_units(Object *obj, unsigned id) {
    enter_behavior(obj, (Behavior *)ROM_ADDR(rom_08011ddc));
    obj->event = IGNORE_EVENT;
    if (id >= 31 && id <= 33)
        add_units(5u << (id - 31));
}
