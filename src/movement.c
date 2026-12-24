#include "map_events.h"
#include "movement.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(ignore_object_event);

void finish_rect(Rect *r, const Point *size) {
    r->end.x = r->start.x + size->x;
    r->end.y = r->start.y + size->y;
}

void actor_bounds(Rect *r, const Actor *a) {
    const Rect *shape = *a->shape;
    r->start.x = a->position.x + shape->start.x;
    r->start.y = a->position.y + shape->start.y;
    finish_rect(r, &shape->end); // The second pair holds dimensions
}

int passable(const Map *map, const Rect *r, unsigned layer) {
    int left = r->start.x >> 3, top = r->start.y >> 3;
    int right = (r->end.x + 7) >> 3, bottom = (r->end.y + 7) >> 3;
    if (left < 0 || top < 0 || right > map->width || bottom > map->height)
        return 0;
    const u8 *bits = (const u8 *)(0x02001800u + layer * 0x1d4c);
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++) {
            int tile = y * map->width + x;
            if (!(bits[tile >> 3] & (1u << (tile & 7))))
                return 0;
        }
    return 1;
}

void move_actor(Actor *a, int speed, unsigned layer) {
    Point *pos = (Point *)0x030007bc;
    const Point *extent = (const Point *)0x030005f4;
    int delta = speed * *(u16 *)0x030007ae;
    unsigned keys = *(volatile u16 *)0x03003d0e;
    int x = pos->x, y = pos->y;
    if (keys & 64) {
        a->facing = 1;
        y -= delta;
        if (y < 0)
            y = 0;
    } else if (keys & 128) {
        a->facing = 0;
        y += delta;
        int max = (extent->y - 8) * 16;
        if (y > max)
            y = max;
    } else if (keys & 32) {
        a->facing = 2;
        x -= delta;
        if (x < 0)
            x = 0;
    } else if (keys & 16) {
        a->facing = 3;
        x += delta;
        int max = (extent->x - 16) * 16;
        if (x > max)
            x = max;
    } else
        return;
    Rect box = {.start = {x >> 4, y >> 4}};
    finish_rect(&box, (const Point *)ROM_ADDR(rom_080104fc));
    if (passable(*(Map **)0x030005fc, &box, layer))
        *pos = (Point){x, y};
    a->position = (Point){pos->x >> 4, pos->y >> 4};
    actor_bounds(&box, a);
    follow_camera(&box);
}

int current_map_passable(const Rect *r, unsigned layer) {
    return passable(*(Map **)0x030005fc, r, layer);
}
void set_passability(const Map *map, const Rect *r, int enabled, unsigned layer) {
    u8 *bits = (u8 *)(0x02001800u + layer * 0x1d4c);
    for (int y = r->start.y >> 3; y < (r->end.y + 7) >> 3; y++) {
        for (int x = r->start.x >> 3; x < (r->end.x + 7) >> 3; x++) {
            int tile = y * map->width + x;
            unsigned mask = 1u << (tile & 7);
            if (enabled)
                bits[tile >> 3] |= mask;
            else
                bits[tile >> 3] &= ~mask;
        }
    }
}

unsigned rect_center(const Rect *r) {
    s16 x = r->start.x + r->end.x, y = r->start.y + r->end.y;
    return (u16)(x >> 1) | ((unsigned)(y >> 1) << 16);
}
unsigned squared_distance(const Point *a, const Point *b) {
    s16 x = a->x - b->x, y = a->y - b->y;
    return (unsigned)(x * x) + (unsigned)(y * y);
}
static unsigned magnitude(unsigned x) { return x >> 31 ? 0u - x : x; }
unsigned grid_distance(unsigned x, unsigned y, unsigned a, unsigned b) {
    return magnitude(x - a) + magnitude(y - b);
}

void object_bounds(Rect *r, const Object *obj) {
    r->start.x = obj->position.x;
    r->start.y = obj->position.y;
    finish_rect(r, &obj->size);
}
void enter_behavior(Object *obj, Behavior *state) {
    obj->current = state;
    state->enter(obj);
}
void select_behavior(Object *obj, unsigned index) {
    obj->frame = obj->definition->frames[index];
    enter_behavior(obj, &obj->states[index]);
}
void init_behavior(Object *obj, Definition *def, Behavior *states, unsigned index) {
    obj->definition = def;
    obj->states = states;
    extern unsigned acquire_palette(const u16 *);
    obj->slot = acquire_palette((const u16 *)def->resource);
    select_behavior(obj, index);
}

static void resume_idle(Object *obj);
void animate_attack(Object *obj) {
    if (obj->tick < 16) {
        obj->pose = obj->tick++ >> 2;
    } else
        resume_idle(obj);
}

extern u8 *queue_effect(unsigned index);
void reset_action(Object *obj) {
    obj->flags = 0x28;
    obj->pose = obj->tick = 0;
}
void begin_charge(Object *obj) {
    reset_action(obj);
    obj->phase = 0;
}
void animate_charge(Object *obj) {
    if (!obj->phase) {
        if (!(*(volatile u16 *)0x03003d0e & 2))
            obj->phase = 1;
    } else if (obj->tick < 16) {
        obj->pose = 1 + (obj->tick++ >> 3);
    }
}
void finish_charge(Object *obj) {
    if (obj->phase == 2 && obj->tick >= 16)
        select_behavior(obj, 0);
}
void reset_flight(Object *obj) {
    obj->flags = 0x18;
    obj->pose = obj->tick = 0;
}
void begin_flight(Object *obj) {
    reset_flight(obj);
    obj->phase = 0;
}
void animate_flight(Object *obj) {
    unsigned t = obj->tick;
    obj->pose = t < 24 ? t >> 3 : 2 - ((t >> 3) & 1);
    obj->tick = t < 24 ? t + 1 : 32 + ((t + 1) & 31);
}
void begin_idle_sequence(Object *obj) { reset_action(obj); }
void animate_idle_sequence(Object *obj) {
    unsigned t = obj->tick;
    obj->pose = t < 48 ? t >> 4 : 4 - ((t >> 4) & 1);
    obj->tick = t < 48 ? t + 1 : 64 + ((t + 1) & 63);
}
void reset_knockdown(Object *obj) {
    obj->flags = 0x2f;
    obj->tick = 0;
    obj->phase = 0;
}
void begin_knockdown(Object *obj) {
    reset_knockdown(obj);
    queue_effect(13);
}
void animate_knockdown(Object *obj) {
    if (obj->tick >= 64)
        return;
    obj->pose = obj->tick++ >> 4;
    if (obj->tick == 64)
        notify_quests(2, obj->id);
}

int behavior_index(Object *obj) {
    unsigned offset = (unsigned)obj->current - (unsigned)obj->states;
    return (int)(offset * 0xccd) >> 16;
}
void retire_effect(Object *obj) {
    enter_behavior(obj, (Behavior *)ROM_ADDR(rom_08568f88));
    obj->event = LINK_ADDRESS(ignore_object_event);
}
void position_charge(Object *obj) {
    typedef struct {
        s16 dx, dy, layer;
    } Offset;
    Object *owner = obj->owner;
    obj->facing = owner->facing;
    const Offset *p = &((const Offset *)ROM_ADDR(rom_08011b30))[obj->facing];
    obj->position.x = owner->position.x + p->dx;
    obj->position.y = owner->position.y + p->dy;
    obj->flags = p->layer;
}
void sustain_charge(Object *obj, int cost) {
    extern int object_in_use(unsigned);
    position_charge(obj);
    Object *owner = obj->owner;
    if (!object_in_use((unsigned)owner) || behavior_index(owner) != 5) {
        retire_effect(obj);
    } else if (!(*(volatile unsigned *)0x03003b68 & 7)) {
        int *energy = &owner->stats[0x54 / 4];
        if (*energy >= cost) {
            *energy -= cost;
            obj->phase += cost;
        }
    }
}
void animate_charge_glow(Object *obj) {
    obj->pose = obj->tick >> 1;
    obj->tick = obj->tick >= 5 ? 0 : obj->tick + 1;
}
void begin_impact(Object *obj) { obj->tick = 0; }
void animate_impact(Object *obj) {
    obj->pose = obj->tick++ >> 3;
    if (obj->tick >= 24)
        retire_effect(obj);
}
void begin_bolt(Object *obj) {
    position_charge(obj);
    obj->phase = 10;
}
void begin_flash(Object *obj) {
    position_charge(obj);
    obj->phase = 0;
}
void begin_beam(Object *obj) {
    position_charge(obj);
    obj->phase = 0;
}
void animate_flash(Object *obj) {
    obj->pose = obj->tick++ >> 3;
    if (obj->tick >= 32) {
        retire_effect(obj);
        obj->owner->phase = 2;
    }
}
static int charging(Object *obj) {
    if (!(*(volatile u16 *)0x03003d0e & 2))
        return 0;
    sustain_charge(obj, (obj->owner->stats[0x58 / 4] + 15) >> 4);
    return 1;
}
void update_bolt(Object *obj) {
    if (charging(obj))
        return;
    obj->pad2[0] = 0;
    int charge = (int)obj->phase;
    int shift = charge < 21 ? 5 : charge < 73 ? 4 : 0;
    obj->definition = (Definition *)(charge < 21   ? ROM_ADDR(rom_086f22bc)
                                     : charge < 73 ? ROM_ADDR(rom_086f2140)
                                                   : ROM_ADDR(rom_086f2114));
    obj->position.x += shift;
    obj->position.y += shift;
    select_behavior(obj, 1);
}
void update_beam(Object *obj) {
    if (charging(obj))
        return;
    queue_effect((int)(obj->phase * 2) < obj->owner->stats[0x58 / 4] ? 8 : 12);
    obj->pad2[0] = 0;
    select_behavior(obj, 1);
}
void update_flash(Object *obj) {
    if (!charging(obj))
        select_behavior(obj, 1);
}

void launch_beam(Object *obj) {
    const Point *offset = &((const Point *)ROM_ADDR(rom_08011bc8))[obj->facing];
    obj->tick = obj->unknown = 0;
    obj->size.x = obj->size.y = 8;
    obj->position.x += offset->x;
    obj->position.y += offset->y;
    obj->reserved[0] = ROM_ADDR(rom_08011b68) + 8 * obj->facing;
}
void step_beam(Object *obj) {
    const Point *delta = (const Point *)obj->reserved[0];
    obj->position.x += delta[0].x;
    obj->position.y += delta[0].y;
    obj->size.x += delta[1].x;
    obj->size.y += delta[1].y;
}

void extend_beam(Object *obj) {
    extern int broadcast_objects(unsigned, unsigned);
    ProjectileHit hit;
    step_beam(obj);
    object_bounds(&hit.bounds, obj);
    hit.charge = obj->phase;
    hit.flag = obj->pad2[0] != 0;
    hit.kind = 1;
    hit.source = obj->owner->stats;
    broadcast_objects(1, (unsigned)&hit);
    if (!passable(*(Map **)0x030005fc, &hit.bounds, 2))
        obj->reserved[0] = ROM_ADDR(rom_08011ba8) + 8 * obj->facing;
    else if (++obj->tick >= 16)
        obj->reserved[0] = ROM_ADDR(rom_08011b88) + 8 * obj->facing;
    else
        return;
    select_behavior(obj, 2);
}
void shade_beam(Object *obj) {
    int ratio = (int)(obj->phase * obj->tick) / obj->owner->stats[0x58 / 4];
    obj->unknown = ratio >> 1;
    if (obj->unknown > 2)
        obj->unknown = 2;
}
void release_beam(Object *obj) {
    obj->tick = 0;
    obj->owner->phase = 2;
}
void expire_beam(Object *obj) {
    if (++obj->tick >= 8)
        retire_effect(obj);
}

// 0800c2f8  Consecutive entries describe behavior.
struct Instance;
extern struct Instance *allocate_object(struct Instance *);
void spawn_projectile(void *source, unsigned type, int power) {
    Object *shooter = source;
    const unsigned *resources = (const unsigned *)ROM_ADDR(rom_08011d4c);
    select_behavior(shooter, 5);
    Object *shot = (Object *)allocate_object((struct Instance *)shooter);
    shot->owner = shooter;
    shot->power = power;
    const u8 *name = (const u8 *)shooter->stats[1];
    unsigned def = (*name == 0x76) ? ROM_ADDR(rom_086f1a6c) : resources[type + 1];
    init_behavior(shot, (Definition *)def, (Behavior *)resources[type], 0);
}

void begin_enemy_bolt(Object *shot) { begin_bolt(shot); }

void update_enemy_bolt(Object *shot) {
    if ((int)shot->phase < shot->power) {
        sustain_charge(shot, (int)((unsigned)shot->power + 7) >> 3);
    } else {
        shot->pad2[0] = 1;
        select_behavior(shot, 1);
    }
}

// 0800b83c  Impact power replaces the charge threshold.
void launch_enemy_bolt(Object *shot) {
    const Point *trajectory = &((const Point *)ROM_ADDR(rom_08011b48))[2 * shot->facing];
    shot->pose = 0;
    shot->position.x += trajectory[0].x;
    shot->position.y += trajectory[0].y;
    shot->velocity = trajectory[1];
    shot->owner->phase = 2;
    queue_effect(3);
    shot->power = shot->owner->stats[80 / 4] / 3;
}

// 0800c236  Visibility uses the object dimensions.
void step_enemy_bolt(Object *shot) {
    extern int dispatch_objects(unsigned, unsigned);
    const Rect *view = (const Rect *)0x03000604;
    shot->position.x += shot->velocity.x;
    shot->position.y += shot->velocity.y;
    Rect box;
    object_bounds(&box, shot);
    if (box.start.x >= view->end.x || box.end.x <= view->start.x || box.start.y >= view->end.y ||
        box.end.y <= view->start.y) {
        select_behavior(shot, 2);
        return;
    }
    ProjectileHit hit;
    hit.bounds.start = shot->position;
    finish_rect(&hit.bounds, &shot->definition->size);
    hit.charge = shot->power;
    hit.flag = shot->pad2[0] != 0;
    hit.kind = 0;
    hit.source = shot->owner->stats;
    if (dispatch_objects(1, (unsigned)&hit) || !current_map_passable(&hit.bounds, 2))
        select_behavior(shot, 2);
}

void swap_behaviors(Object *obj, Behavior *states) {
    int index = behavior_index(obj);
    obj->saved_states = obj->states;
    obj->saved_current = obj->current;
    obj->states = states;
    obj->current = states + index;
}
void restore_behaviors(Object *obj) {
    obj->states = obj->saved_states;
    obj->current = obj->saved_current;
}
#define HIT_STATES ((Behavior *)ROM_ADDR(rom_08011bf8))
int has_hit_palette(const Object *obj) { return obj->states == HIT_STATES; }
void enter_saved_behavior(Object *obj) {
    obj->saved_current = obj->saved_states + (obj->current - obj->states);
    obj->saved_current->enter(obj);
}
void update_saved_behavior(Object *obj) { ((void (*)(Object *))obj->saved_current->other[0])(obj); }
void prepare_saved_behavior(Object *obj) {
    ((void (*)(Object *))obj->saved_current->other[1])(obj);
}
void update_hit_palette(Object *obj) {
    update_saved_behavior(obj);
    unsigned remaining = --obj->timer;
    if (remaining & 15)
        return;
    obj->timer = 0;
    unsigned slot = *(u8 *)0x0300481c;
    ((unsigned *)0x03000990)[2 * slot]--;
    obj->slot >>= 4;
    restore_behaviors(obj);
    if (remaining & 16)
        select_behavior(obj, 2);
}
static void apply_hit_palette(Object *obj, unsigned timer) {
    obj->timer = timer;
    if (has_hit_palette(obj))
        return;
    extern unsigned acquire_palette(const u16 *);
    unsigned slot = acquire_palette((const u16 *)ROM_ADDR(rom_08011bd8));
    *(u8 *)0x0300481c = slot;
    obj->slot = (obj->slot << 4) + slot;
    swap_behaviors(obj, HIT_STATES);
}
void flash_hit(Object *obj) {
    if (!(obj->timer & 16))
        apply_hit_palette(obj, 8);
}
void flash_defeat(Object *obj) { apply_hit_palette(obj, 24); }

// Both fighter lists store the next pointer at +160.
void change_actor_state(void *, int);
static void flash_list(u8 *actor, unsigned duration) {
    while (actor) {
        if (actor[10] > duration)
            actor[10] -= duration;
        if (actor[9] != 3)
            change_actor_state(actor, 0);
        actor = *(u8 **)(actor + 160);
    }
}
void flash_actors(unsigned duration) {
    *(unsigned *)0x03003b30 = duration;
    u8 *head = *(u8 **)0x03004cc0;
    flash_list(*(u8 **)(head + 160), duration);
    flash_list(*(u8 **)0x03003b54, duration);
}
void release_flash(Object *obj) {
    obj->pose = obj->tick = 0;
    int *stats = obj->owner->stats;
    queue_effect(10);
    int maximum = stats[88 / 4];
    if ((int)obj->phase > maximum)
        obj->phase = maximum;
    unsigned duration = 60 + (int)(300 * obj->phase) / maximum;
    flash_actors(duration);
    *(unsigned *)0x030007e0 = *(volatile unsigned *)0x03003b68 + duration + 60;
}

// 08008124  Logical state and animation use separate indices.
static void set_actor_state(u8 *actor, u8 state) {
    if (actor[9] > 3)
        actor[10] = 45;
    actor[9] = state;
}
void change_actor_state(void *data, int state) {
    u8 *actor = data;
    if (actor[9] != (u8)state)
        set_actor_state(actor, state);
    else if (state != 6)
        return;

    if (state == 7 && *(u16 *)(actor + 154) == 2) {
        extern void move_defeated_actor(void *, int);
        move_defeated_actor(actor, actor[11]);
    }
    Object *obj = *(Object **)(actor + 628);
    if (state == 6) {
        flash_hit(obj);
        select_behavior(obj, 0);
        set_actor_state(actor, 0);
        if (*(u16 *)(actor + 154) == 2) {
            actor[10] = 20;
            *(u16 *)(actor + 20) = 80;
        }
    } else if (state == 7) {
        flash_defeat(obj);
        queue_effect(23);
        *(u16 *)(actor + 136) = 7;
    } else {
        unsigned index = ((const unsigned *)ROM_ADDR(rom_086f46d4))[state];
        if (*(unsigned *)obj->definition->frames[index] && obj->states[index].enter)
            select_behavior(obj, index);
    }
}

// Ground and air movement for the follower.
void begin_walk(Object *obj) { obj->flags = 40; }
void begin_idle(Object *obj) { obj->flags = 40; }
void begin_follower_flight(Object *obj) {
    begin_walk(obj);
    obj->frame = obj->definition->frames[1];
}
int step_follower(Object *obj, unsigned direction) {
    if (direction > 3)
        return 0;
    Point *fixed = (Point *)&obj->reserved[0];
    Point size = obj->definition->size;
    int speed = *(u16 *)0x030007ae;
    int horizontal = direction >= 2;
    int positive = direction == 0 || direction == 3;
    s16 *coord = horizontal ? &fixed->x : &fixed->y;
    int next = *coord + (positive ? speed : -speed);
    Rect edge = {.start = obj->position};
    finish_rect(&edge, &size);
    if (horizontal) {
        if (positive) {
            edge.start.x = edge.end.x;
            edge.end.x = (next >> 4) + size.x;
        } else {
            edge.end.x = edge.start.x;
            edge.start.x = next >> 4;
        }
    } else {
        if (positive) {
            edge.start.y = edge.end.y;
            edge.end.y = (next >> 4) + size.y;
        } else {
            edge.end.y = edge.start.y;
            edge.start.y = next >> 4;
        }
    }
    if (!current_map_passable(&edge, 0))
        return 0;
    obj->facing = direction;
    *coord = next;
    if (horizontal)
        obj->position.x = next >> 4;
    else
        obj->position.y = next >> 4;
    return 1;
}
static Point follower_delta(Object *obj) {
    Point fixed = *(Point *)0x030007bc;
    return (Point){(fixed.x >> 4) - obj->position.x, (fixed.y >> 4) - obj->position.y};
}
void follow_on_ground(Object *obj) {
    Point delta = follower_delta(obj);
    int x2 = delta.x * delta.x, y2 = delta.y * delta.y;
    int distance = (int)((unsigned)x2 + y2);
    if (distance > 6400) {
        enter_behavior(obj, (Behavior *)ROM_ADDR(rom_0801135c));
        return;
    }
    if (distance < 100) {
        select_behavior(obj, 0);
        return;
    }
    const signed char *table = (const signed char *)ROM_ADDR(rom_08011350);
    int d = obj->facing;
    short diff[2] = {delta.x, delta.y};
    if (diff[(int)table[d]] * table[4 + d] > 0 && step_follower(obj, d))
        return;
    int axis = y2 > x2;
    if (!step_follower(obj, table[8 + axis * 2 + (diff[axis] > 0)])) {
        axis ^= 1;
        step_follower(obj, table[8 + axis * 2 + (diff[axis] > 0)]);
    }
}
void follow_in_flight(Object *obj) {
    Point delta = follower_delta(obj);
    if ((int)((unsigned)(delta.x * delta.x) + delta.y * delta.y) < 16) {
        if (*(int *)0x030007d8)
            enter_behavior(obj, (Behavior *)ROM_ADDR(rom_08011370));
        else
            select_behavior(obj, 0);
        return;
    }
    if (delta.y > 1) {
        obj->position.y += 3;
        obj->facing = 0;
    }
    if (delta.y < -1) {
        obj->position.y -= 3;
        obj->facing = 1;
    }
    if (delta.x > 1) {
        obj->position.x += 3;
        obj->facing = 3;
    }
    if (delta.x < -1) {
        obj->position.x -= 3;
        obj->facing = 2;
    }
}

// Behavior table methods.
extern int read_flag(const u8 *);
extern unsigned random_below(unsigned);
extern void init_marker_a(u8 *);
extern void init_marker_b(u8 *);

int ignore_object_event(Object *obj, unsigned event, unsigned arg) {
    (void)obj;
    (void)event;
    (void)arg;
    return 0;
}

static void resume_idle(Object *obj) {
    select_behavior(obj, 0);
    ((void (*)(Object *))obj->current->other[1])(obj);
}

void animate_four_poses(Object *obj) {
    obj->pose = obj->tick++ >> 3;
    if (obj->tick >= 32)
        resume_idle(obj);
}

void start_idle_cycle(Object *obj) {
    begin_idle(obj);
    obj->phase = 0;
}

void idle_cycle(Object *obj) {
    unsigned t = obj->tick & 127;
    if (t == 112) {
        if (obj->phase == 4 && *(unsigned *)obj->definition->frames[15] && obj->states[15].enter)
            select_behavior(obj, 15);
        else
            obj->phase++;
    } else
        obj->pose = t > 112;
    obj->tick++;
}

static void directional_action(Object *obj, int walking) {
    int direction = (*(volatile u16 *)0x03003d0e & 0xf0) != 0;
    if (direction != walking)
        select_behavior(obj, direction);
    ground_input(obj);
}

void idle_input(Object *obj) { directional_action(obj, 0); }
void walk_input(Object *obj) { directional_action(obj, 1); }
void alternate_idle_input(Object *obj) { directional_action(obj, 0); }

void begin_sound_action(Object *obj) {
    reset_action(obj);
    queue_effect(2);
}

void animate_sound_action(Object *obj) { animate_attack(obj); }
void start_three_poses(Object *obj) { reset_action(obj); }

void animate_three_poses(Object *obj) {
    obj->pose = obj->tick++ >> 4;
    if (obj->tick >= 48)
        resume_idle(obj);
}

static u8 *record_of(Object *obj) { return (u8 *)obj->stats; }

void reset_obstacle(Object *obj) {
    begin_idle(obj);
    u8 *r = record_of(obj);
    if (r[9] > 3)
        r[10] = r[9] == 6 ? 20 : 45;
    r[9] = 0;
}

void sync_obstacle(Object *obj) {
    obj->position.x = *(s16 *)(record_of(obj) + 32);
    obj->position.y = *(s16 *)(record_of(obj) + 34);
    obj->facing = record_of(obj)[8];
}

void knock_down_obstacle(Object *obj) {
    reset_knockdown(obj);
    notify_quests(1, obj->id);
}

void obstacle_sound(Object *obj) {
    begin_sound_action(obj);
    obj->facing = record_of(obj)[8];
}

void start_obstacle_action(Object *obj) {
    reset_action(obj);
    obj->facing = record_of(obj)[8];
    obj->phase = 0;
}

void finish_obstacle_action(Object *obj) { finish_charge(obj); }

void animate_obstacle(Object *obj) {
    if (!obj->phase)
        obj->pose = 0;
    else if (obj->tick < 16)
        obj->pose = 1 + (obj->tick++ >> 3);
}

void center_map_sprite(Object *obj, unsigned id) {
    obj->unknown = id;
    enter_behavior(obj, (Behavior *)ROM_ADDR(rom_08011328));
    obj->position.x -= obj->size.x >> 1;
    obj->position.y -= obj->size.y >> 1;
}

// Keep camera-relative coordinates even off screen.
int project_sprite(Object *obj) {
    const Point *camera = (Point *)0x03000604;
    const Rect *screen = (Rect *)ROM_ADDR(rom_08011af4);
    Point p = {obj->position.x - camera->x, obj->position.y - camera->y};
    obj->screen = p;
    s16 right = p.x + obj->size.x, bottom = p.y + obj->size.y;
    return right > screen->start.x && p.x < screen->end.x && bottom > screen->start.y &&
           p.y < screen->end.y;
}

int project_if_flagged(Object *obj) { return read_flag(record_of(obj)) && project_sprite(obj); }

int visible_and_flagged(Object *obj) { return project_sprite(obj) && read_flag(record_of(obj)); }

void start_short_walk(Object *obj) {
    begin_walk(obj);
    obj->phase = 32;
}

void short_walk(Object *obj) {
    if ((obj->phase-- & 3) == 0) {
        obj->position.x += obj->velocity.x;
        obj->position.y += obj->velocity.y;
    }
    if (!obj->phase) {
        set_passability(*(Map **)0x030005fc, &obj->previous_bounds, 1, 0);
        select_behavior(obj, 0);
    }
}

void init_square_sprite(Object *obj) {
    obj->size.x = obj->size.y = 16;
    obj->flags = 40;
}

void start_random_idle(Object *obj) {
    begin_idle(obj);
    obj->tick = random_below(128);
}

void check_follow_distance(Object *obj) {
    Point fixed = *(Point *)0x030007bc;
    Point player = {fixed.x >> 4, fixed.y >> 4};
    if ((int)squared_distance(&player, &obj->position) > 256)
        select_behavior(obj, 1);
}

void start_follow_walk(Object *obj) {
    begin_walk(obj);
    obj->velocity = (Point){obj->position.x * 16, obj->position.y * 16};
}

Object *place_map_sprite(const Point *position, unsigned id) {
    Object *obj = (Object *)allocate_object((struct Instance *)position);
    obj->unknown = id;
    obj->position.x = position->x;
    obj->position.y = position->y;
    enter_behavior(obj, (Behavior *)ROM_ADDR(rom_08011ae0));
    return obj;
}

void create_linked_sprite(Object *source, unsigned index) {
    Object *obj = (Object *)allocate_object((struct Instance *)source);
    obj->owner = source;
    init_behavior(obj, ((Definition **)ROM_ADDR(rom_08011b18))[index],
                  ((Behavior **)ROM_ADDR(rom_08011b24))[index], 0);
}

#define SCRIPT_ACTOR (*(Object **)0x03004828)
void start_script_pose(Object *obj) { reset_action(obj); }

void finish_script_pose(Object *obj) {
    if (SCRIPT_ACTOR == obj && obj->tick == 32)
        SCRIPT_ACTOR = 0;
}

void animate_script_pose(Object *obj) {
    obj->tick++;
    obj->pose = (!SCRIPT_ACTOR || SCRIPT_ACTOR == obj) ? 0 : 1 + ((obj->tick >> 2) & 1);
}

void animate_transformation(Object *obj) {
    obj->pose = obj->tick++ >> 4;
    if (obj->tick >= 80) {
        replace_character(obj, (Definition *)ROM_ADDR(rom_085e9b08), 0, 0);
        ((void (*)(Object *))obj->current->other[1])(obj);
        *(unsigned *)0x030007dc = 72;
    }
}

static void release_script_at(Object *obj, unsigned tick) {
    if (obj->tick == tick) {
        SCRIPT_ACTOR = 0;
        obj->tick++;
    }
}
void finish_script_80(Object *obj) { release_script_at(obj, 80); }
void finish_script_64(Object *obj) { release_script_at(obj, 64); }
void script_marker_a(Object *obj) {
    init_marker_a((u8 *)obj);
    SCRIPT_ACTOR = 0;
}
void script_marker_b(Object *obj) {
    init_marker_b((u8 *)obj);
    SCRIPT_ACTOR = 0;
}
