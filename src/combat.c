#include "map_events.h"
// Names reflect observed behavior.
#include "movement.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(actor_bounds);
LINKED_ROUTINE(check_attack);
LINKED_ROUTINE(flash_hit);
LINKED_ROUTINE(global_interaction);
LINKED_ROUTINE(init_behavior);
LINKED_ROUTINE(level_up_message);
LINKED_ROUTINE(local_interaction);
LINKED_ROUTINE(plan_route);
LINKED_ROUTINE(queue_effect);
LINKED_ROUTINE(run_conversation);
LINKED_ROUTINE(select_behavior);
LINKED_ROUTINE(set_passability);
typedef unsigned short u16;
typedef unsigned int u32;
typedef struct {
    short x, y;
} Pixel;
typedef struct Combatant {
    u16 id, category;
    u32 name;
    u8 pad[2], blocked, mode;
    short speed;
    u16 radius2, movement, wander, cooldown, visits;
    int next_sound;
    u16 pad28, delay;
    u8 rest32[20];
    u32 speed_index;
    u8 rest56[4];
    short idle_policy, engagement, response;
    u8 rest66[4];
    u16 airborne;
    short radius;
    u16 rest74;
    int hp, max_hp, ep, max_ep, ep_step, reduction;
    int home_range, home_x, home_y, post_x, post_y;
    int tile_x, tile_y;
    Pixel goal;
    int xp;
    u8 unknown136[18];
    u16 kind, active;
    u16 gap;
    struct Combatant *next, *previous;
    int pending, route_length;
    Pixel route[100];
    Pixel patrol[5];
    short patrol_index;
    u16 rest598;
    struct Combatant *target, *attacker;
    struct Combatant *known[5];
    void *entity;
} Combatant;
_Static_assert(__builtin_offsetof(Combatant, idle_policy) == 60, "idle_policy");
_Static_assert(__builtin_offsetof(Combatant, patrol) == 576, "patrol");
_Static_assert(__builtin_offsetof(Combatant, known) == 608, "known");
_Static_assert(__builtin_offsetof(Combatant, hp) == 76, "hp");
_Static_assert(__builtin_offsetof(Combatant, kind) == 154, "kind");
#define GLOBAL ((int *)0x03000c14)

int random_inclusive(u32 limit) {
    u32 *state = (u32 *)0x03000988;
    u32 b = state[1];
    u32 a = (state[0] + 0x02cbbc71u) ^ b;
    b = (((b << 3) | (b >> 29)) + 0x0632d80fu) ^ a;
    state[0] = a;
    state[1] = b;
    return (int)(((a * b) & 65535u) * (limit + 1)) >> 16;
}

int apply_hit(const Combatant *source, Combatant *target, int unused, int amount) {
    (void)source;
    (void)unused;
    int defense = target->reduction;
    if (target->kind != 1 && (target->blocked || (target->mode == 2 && defense)))
        return 0;
    if (defense) {
        int roll = random_inclusive(10000);
        if (roll > 5000) {
            int shift = roll > 9000 ? 0 : roll > 7500 ? 1 : 2;
            int absorbed = defense >> shift;
            amount = amount < absorbed ? 0 : amount - absorbed;
        } else if (roll > 4800)
            return 0;
    }
    if (!amount && target->hp > 0)
        return 0;
    if (GLOBAL[0] && target->kind == 1)
        return 2;
    if (amount >= target->hp) {
        target->hp = 0;
        target->active = 0;
        return 1;
    }
    target->hp -= amount;
    return 2;
}

void update_rates(Combatant *c) {
    c->ep_step = c->max_ep >> 6;
    if (c->kind == 1)
        GLOBAL[1] = c->max_hp / 3 + 1;
}

int update_level(Combatant *c) {
    extern unsigned level_hp(void), level_energy(void);
    int old = c->max_hp;
    c->max_ep = level_energy();
    c->max_hp = level_hp();
    update_rates(c);
    c->hp += c->max_hp - old;
    return c->max_hp > old;
}

typedef struct {
    u32 src, dst;
    u16 count, control;
} Dma;
typedef struct {
    u32 id, name, category, counter;
    short values[18];
    int ep, hp, reduction;
} Record;
_Static_assert(sizeof(Record) == 64, "record");

void init_combatant(Combatant *c, unsigned kind, unsigned id) {
    if ((kind != 1 && kind != 2) || id > 34)
        return;
    volatile Dma *dma = (volatile Dma *)0x040000d4;
    *(volatile u32 *)0x03004cb8 = 0;
    dma->src = 0x03004cb8;
    dma->dst = (u32)c + 8;
    dma->count = 11;
    dma->control = 0x8500;
    // W and H take byte offsets.
#define W(off) (*(u32 *)((u8 *)c + (off)))
#define H(off) (*(u16 *)((u8 *)c + (off)))
    c->id = id;
    c->kind = kind;
    c->active = 1;
    W(160) = W(164) = W(148) = W(144) = W(168) = W(172) = 0;
    H(152) = 0;
    W(600) = W(604) = 0;
    for (unsigned i = 0; i < 5; i++) {
        W(608 + i * 4) = 0;
        H(576 + i * 4) = 0xffff;
        H(578 + i * 4) = 1;
    }
    H(596) = H(598) = 0;
    if (kind == 1) {
        int *p = (int *)0x030007c0;
        W(132) = p[5];
        c->max_ep = p[0];
        c->ep = p[1];
        c->max_hp = p[2];
        c->hp = p[3];
        W(40) = 0x08100000; // Dimensions {0, 0, 16, 8}
        c->reduction = 250;
    } else {
        const Record *r = &((const Record *)ROM_ADDR(rom_086f4700))[id];
        c->ep = c->max_ep = r->ep;
        c->hp = r->hp;
        c->max_hp = r->hp > 0 ? r->hp : 1;
        c->name = r->name;
        c->category = r->category;
        W(132) = r->counter;
        const short *v = r->values;
        for (int i = 0; i < 7; i++)
            H(60 + 2 * i) = v[i];
        if (v[4] >= 2) {
            W(144) = (u32)c;
            H(152) = 1;
        }
        W(104) = v[7];
        W(108) = v[8];
        W(100) = v[9];
        W(112) = v[10];
        W(116) = v[11];
        W(52) = v[12];
        W(120) = v[13];
        W(124) = v[14];
        H(128) = v[15];
        H(130) = v[16];
        c->reduction = r->reduction;
    }
    update_rates(c);
#undef W
#undef H
}
_Static_assert(__builtin_offsetof(Combatant, entity) == 628, "entity");
#define TICKS (*(volatile int *)0x03003b68)
#define CALL(addr, type) ((type)((addr) | 1u))
typedef void (*Action)(u32);
typedef void (*State)(void *, int);
static void deflect(Combatant *t) {
    if (t->next_sound < TICKS) {
        LINK(queue_effect, Action)(29);
        t->next_sound = TICKS + 20;
    }
    LINK(flash_hit, Action)((u32)t->entity);
}
extern void change_actor_state(void *, int);
void resolve_hit(Combatant *s, Combatant *t, int ranged, int amount) {
    extern void set_xp(int);
    if (t->cooldown) {
        deflect(t);
        return;
    }
    if (!s->active || !t->active) {
        Combatant *dead = !s->active ? s : t;
        Combatant *other = dead == s ? t : s;
        dead->target = 0;
        if (other->attacker == dead)
            other->attacker = 0;
        return;
    }
    if (s->kind == 2) {
        if (!ranged)
            change_actor_state(s, 5);
        s->pending = 0;
        if (amount > GLOBAL[1])
            amount = GLOBAL[1];
    } else
        t->delay = 900 + random_inclusive(900);
    s->target = t;
    t->attacker = s;
    switch (apply_hit(s, t, ranged, amount)) {
    case 2:
        LINK(queue_effect, Action)(t->kind == 2 ? (ranged ? 22 : 28) : 20);
        change_actor_state(t, 6);
        break;
    case 1:
        s->target = 0;
        if (s->attacker == t)
            s->attacker = 0;
        t->attacker = t->target = 0;
        change_actor_state(t, 7);
        if (s->kind == 1) {
            s->xp += t->xp;
            set_xp(s->xp);
            if (update_level(s))
                LINK(level_up_message, void (*)(void))();
        }
        break;
    default:
        deflect(t);
    }
}

u32 next_random(void) {
    u32 *state = (u32 *)0x03003d20;
    u32 b = state[1], a = (state[0] + 0x02cbbc71u) ^ b;
    state[1] = (((b << 3) | (b >> 29)) + 0x0632d80fu) ^ a;
    state[0] = a;
    return a * state[1];
}
u32 random_below(u32 limit) { return ((next_random() >> 16) * limit) >> 16; }
int random_test(u32 threshold) { return (next_random() >> 16) < threshold; }

typedef struct {
    Pixel start, end;
} Box;
typedef struct {
    Pixel size;
    Box hit[4];
} Geometry;
typedef struct {
    u8 pad[12], layer, rest[3], tick, unused, pose, facing, variant, id, message, reserved;
    u32 states;
    const Geometry *geometry;
    Pixel position;
    u32 phase, timer, gap[3], event;
    Combatant *stats;
} Sprite;
_Static_assert(__builtin_offsetof(Sprite, stats) == 60, "sprite");
static Pixel translate(Pixel a, Pixel b) { return (Pixel){a.x + b.x, a.y + b.y}; }
void sprite_bounds(Box *out, const Sprite *obj) {
    out->start.x = obj->position.x;
    out->start.y = obj->position.y;
    out->end = translate(obj->position, obj->geometry->size);
}
void hit_bounds(Box *out, const Sprite *obj) {
    Box local = obj->geometry->hit[obj->facing];
    out->start = translate(obj->position, local.start);
    out->end = translate(obj->position, local.end);
}
u32 strike_point(void) {
    const Pixel *fixed = (const Pixel *)0x030007bc;
    const Sprite *player = *(Sprite **)0x030007b4;
    int x = fixed->x >> 4, y = fixed->y >> 4;
    switch (player->facing) {
    case 0:
        x += 8;
        y += 8;
        break;
    case 1:
        x += 8;
        y -= 8;
        break;
    case 3:
        x += 18;
        y -= 8;
        break;
    default:
        x -= 2;
        y -= 8;
        break;
    }
    return (u16)x | ((u32)(u16)y << 16);
}
typedef struct {
    Box box;
    int amount, targets_player;
    u8 flag;
    Combatant *source;
} Attack;

typedef void (*MapOp)(void *, Box *, int, int);
int check_attack(Sprite *obj, int event, Attack *attack) {
    Box b;
    if (event == 5) {
        sprite_bounds(&b, obj);
        LINK(set_passability, MapOp)(*(void **)0x030005fc, &b, 1, 0);
        return 0;
    }
    if (event != 0 && event != 1)
        return event == 3;
    Combatant *t = obj->stats;
    if (!t->active || (event && attack->targets_player))
        return 0;
    hit_bounds(&b, obj);
    if (!event) {
        u32 packed = strike_point();
        short x = packed, y = packed >> 16;
        if (x < b.start.x || x >= b.end.x || y < b.start.y || y >= b.end.y)
            return 0;
        Sprite *volatile *player = (Sprite *volatile *)0x030007b4;
        obj->facing = (*player)->facing ^ 1;
        LINK(select_behavior, State)(*player, 3 + (TICKS & 1));
        u32 power = 384 + random_below(128);
        u32 hp = *(u32 *)0x030007c8;
        resolve_hit((*player)->stats, t, 0, (hp * power) >> 9);
    } else {
        Box a = attack->box;
        if (b.start.x >= a.end.x || a.start.x >= b.end.x || b.start.y >= a.end.y ||
            a.start.y >= b.end.y)
            return 0;
        if (!attack->flag || (short)t->cooldown <= 0)
            resolve_hit(attack->source, t, 1, attack->amount);
    }
    return 1;
}

// After orientation selection.
void enemy_strike(Combatant *s, Combatant *t) {
    int roll = random_inclusive(s->hp >> 1);
    resolve_hit(s, t, 0, (s->hp >> 2) + roll);
}

// Shared Thumb coordinate helpers.
void set_pixel(Pixel *p, int x, int y) {
    p->x = x;
    p->y = y;
}
void copy_box(Box *out, const Box *in) {
    out->start.x = in->start.x;
    out->start.y = in->start.y;
    out->end.x = in->end.x;
    out->end.y = in->end.y;
}
u32 scale_point(const Pixel *p, u32 shift) {
    shift &= 255;
    if (shift >= 16)
        return 0;
    return (u16)((u32)p->x << shift) | ((u32)p->y << (16 + shift));
}
void offset_box(Box *out, const u8 *dimensions, const Pixel *origin) {
    int x = origin->x + dimensions[0], y = origin->y + dimensions[1];
    out->start.x = x;
    out->start.y = y;
    out->end.x = x + dimensions[2];
    out->end.y = y + dimensions[3];
}

// Movement also uses the fighter record at +8.
typedef struct {
    u8 facing, state, lock, pad[17];
    short failures;
    u16 delay;
    Pixel pos, fixed;
    u8 dimensions[4];
    Box bounds;
} Motion;
_Static_assert(__builtin_offsetof(Motion, pos) == 24, "motion position");
static Motion *motion(Combatant *c) { return (Motion *)((u8 *)c + 8); }

u32 motion_center(const Motion *m) {
    u16 x = m->pos.x + (m->dimensions[2] >> 1);
    u16 y = m->pos.y + (m->dimensions[3] >> 1);
    return x | ((u32)y << 16);
}
void place_actor(Motion *m, u32 xy) {
    m->pos.x = xy;
    m->pos.y = xy >> 16;
    m->fixed.x = m->pos.x * 16;
    m->fixed.y = m->pos.y * 16;
    offset_box(&m->bounds, m->dimensions, &m->pos);
}
void sync_actor_bounds(Motion *m) {
    m->pos.x = m->fixed.x >> 4;
    m->pos.y = m->fixed.y >> 4;
    offset_box(&m->bounds, m->dimensions, &m->pos);
}

typedef int (*Route)(Combatant *, Pixel *, int);
void enemy_shoot(Combatant *s, int type, int power) {
    extern void spawn_projectile(void *, unsigned, int);
    spawn_projectile(s->entity, type, power);
}
static int seek(Combatant *s, Pixel *tile) { return LINK(plan_route, Route)(s, tile, 0); }
static short clamp_tile(short v, short lo, short hi) {
    if (v < lo)
        v = lo;
    return v > hi ? hi : v;
}
void try_detour(Combatant *s, int x, int y) {
    const Box *limits = (const Box *)0x03003b34;
    int radius = s->radius;
    if (s->pending < s->route_length - 1 || radius <= 0)
        return;
    if (radius > 14)
        radius = 14;
    Pixel p;
    p.x = clamp_tile(x + radius / 2 - random_inclusive(radius), limits->start.x, limits->end.x);
    p.y = clamp_tile(y + radius / 2 - random_inclusive(radius), limits->start.y, limits->end.y);
    Pixel origin = {p.x * 8, p.y * 8};
    Box area;
    offset_box(&area, motion(s)->dimensions, &origin);
    extern int current_map_passable(const Box *, unsigned);
    if (current_map_passable(&area, 0))
        seek(s, &p);
}
static int aligned_axis(int a, int b, int size) {
    return a > b - size / 2 && a < b + size + size / 2;
}
void enemy_action(Combatant *s, Combatant *t, int range) {
    Motion *a = motion(s), *b = motion(t);
    int flying = *(int *)0x030007d8;
    u32 center = motion_center(a);
    int x = (short)center, y = (short)(center >> 16);
    if (range < 2) {
        if (flying)
            return;
    } else if (s->ep > (s->max_ep >> 4) &&
               (aligned_axis(x, b->pos.x, b->dimensions[2]) ||
                aligned_axis(y, b->pos.y, b->dimensions[3])) &&
               random_inclusive(100) < 2 && !flying) {
        if (a->state == 4)
            return;
        if (a->state > 3)
            a->lock = 45;
        a->state = 4;
    } else {
        if (a->failures >= 15) {
            try_detour(s, s->tile_x, s->tile_y);
            a->failures = 0;
        } else {
            Pixel tile = {b->pos.x >> 3, b->pos.y >> 3};
            a->failures = seek(s, &tile) ? 0 : a->failures + 1;
        }
        return;
    }
    u32 other = motion_center(b);
    int dx = x - (short)other, dy = y - (short)(other >> 16);
    a->facing = (int)((u32)dx * dx) < (int)((u32)dy * dy) ? (dy < 0 ? 0 : 1) : (dx < 0 ? 3 : 2);
    if (range < 2)
        enemy_strike(s, t);
    else
        enemy_shoot(s, 0, (s->ep >> 2) + random_inclusive(s->ep >> 1));
}

// 080030ce  Field +12 identifies shots aimed at the player.
int player_attack_event(Sprite *obj, int event, Attack *attack) {
    if (event == 1) {
        if (!attack->targets_player || *(int *)0x030007d8)
            return 0;
        Box b;
        hit_bounds(&b, obj);
        Box a = attack->box;
        if (b.start.x >= a.end.x || a.start.x >= b.end.x || b.start.y >= a.end.y ||
            a.start.y >= b.end.y)
            return 0;
        Sprite *player = *(Sprite **)0x030007b4;
        resolve_hit(attack->source, player->stats, 1, attack->amount);
        return 1;
    }
    if (event == 4) {
        u8 **slot = (u8 **)0x030007b0;
        if (*slot) {
            (*slot)[12] &= ~1u;
            *slot = 0;
        }
    } else if (event == 5) {
        Box b;
        sprite_bounds(&b, obj);
        LINK(set_passability, MapOp)(*(void **)0x030005fc, &b, 1, 0);
    }
    return event == 3;
}

_Static_assert(__builtin_offsetof(Combatant, next) == 160, "next");
_Static_assert(__builtin_offsetof(Combatant, target) == 600, "target");
typedef struct {
    int count;
    Combatant *head, *tail;
} ActorList;
#define ACTIVE_ACTORS ((ActorList *)0x03004cbc)
#define WAITING_ACTORS ((ActorList *)0x03003b50)
extern void transfer_actor(void *, void *, void *);
extern unsigned grid_distance(unsigned, unsigned, unsigned, unsigned);
extern u32 squared_distance(const Pixel *, const Pixel *);

static void recover_energy(Combatant *c) {
    if (!(TICKS & 15) && c->ep < c->max_ep) {
        c->ep = (int)((u32)c->ep + c->ep_step);
        if (c->ep > c->max_ep)
            c->ep = c->max_ep;
    }
}

static int refresh_player_tile(Combatant *player, Pixel pos) {
    Motion *m = motion(player);
    int *timer = (int *)0x03003b2c;
    if ((pos.x >> 3) != (m->pos.x >> 3) || (pos.y >> 3) != (m->pos.y >> 3)) {
        place_actor(m, (u16)pos.x | ((u32)(u16)pos.y << 16));
        player->tile_x = m->pos.x >> 3;
        player->tile_y = m->pos.y >> 3;
        return 1;
    }
    if (*timer) {
        --*timer;
        return 0;
    }
    *timer = 30 + random_inclusive(60);
    return 1;
}

static void wake_actors(Pixel player, Pixel center) {
    for (Combatant *c = WAITING_ACTORS->head, *next; c; c = next) {
        next = c->next;
        Pixel *p = &motion(c)->pos;
        if (squared_distance(&player, p) < c->radius2 || c->delay) {
            if (squared_distance(&center, p) > 144 * 144)
                continue;
            c->mode = 1;
        } else {
            if (!c->wander || ACTIVE_ACTORS->count >= 4 ||
                squared_distance(&center, p) >= 144 * 144 || random_inclusive(65535) >= 200)
                continue;
            c->mode = 3;
        }
        transfer_actor(WAITING_ACTORS, ACTIVE_ACTORS, c);
    }
}

static int walking_state(const Combatant *c) {
    return c->movement == *(const u32 *)ROM_ADDR(rom_086f46f4) ? 1 : 3;
}
static Pixel waypoint(const Combatant *c) {
    Pixel p = c->route[c->pending];
    return (Pixel){p.x * 8, p.y * 8};
}

static void resolve_overlap(Combatant *moving) {
    // Compare the first active enemy with each subsequent enemy.
    Combatant *first = ACTIVE_ACTORS->head->next;
    for (Combatant *other = moving; other; other = other->next) {
        if (first == other || !motion(first)->state)
            continue;
        Box a = motion(first)->bounds, b = motion(other)->bounds;
        if (a.start.x >= b.end.x || b.start.x >= a.end.x || a.start.y >= b.end.y ||
            b.start.y >= a.end.y)
            continue;
        Combatant *stop = first->speed > other->speed ? other : first;
        change_actor_state(stop, 0);
        motion(stop)->lock = 8;
        if (stop == other)
            break;
    }
}

static void advance_towards(Combatant *c, Pixel goal) {
    Motion *m = motion(c);
    int horizontal = goal.x != m->pos.x;
    short *fixed = horizontal ? &m->fixed.x : &m->fixed.y;
    int target = horizontal ? goal.x : goal.y;
    int forward = target > (horizontal ? m->pos.x : m->pos.y);
    *fixed += forward ? c->speed : -c->speed;
    if (forward ? (*fixed >> 4) > target : (*fixed >> 4) < target)
        *fixed = target * 16;
    sync_actor_bounds(m);
    if (horizontal) {
        m->facing = forward ? 3 : 2;
        c->tile_x = m->pos.x >> 3;
    } else {
        m->facing = forward ? 0 : 1;
        c->tile_y = m->pos.y >> 3;
    }
}

static void follow_route(Combatant *c) {
    Motion *m = motion(c);
    Pixel goal = waypoint(c);
    if (goal.x == m->pos.x && goal.y == m->pos.y) {
        if (c->mode != 2) {
            c->tile_x = m->pos.x >> 3;
            c->tile_y = m->pos.y >> 3;
            ++c->pending;
        }
        if (c->pending >= c->route_length) {
            c->mode = 0;
            return;
        }
        goal = waypoint(c);
        c->mode = 1;
    }
    advance_towards(c, goal);
    if (m->state < 3)
        resolve_overlap(c);
}

void choose_enemy_action(Combatant *c);

// 080081ee  Update fighters.
void update_actors(void) {
    Combatant *player = ACTIVE_ACTORS->head;
    if (!player)
        return;
    if (!*(int *)0x030007d8)
        recover_energy(player);
    u32 *pause = (u32 *)0x03003b30;
    if (*pause) {
        --*pause;
        return;
    }
    Pixel fixed = *(Pixel *)0x030007bc;
    Pixel pos = {fixed.x >> 4, fixed.y >> 4};
    int refresh = refresh_player_tile(player, pos);
    Box view = *(Box *)0x03000604;
    Pixel center = {(short)(view.start.x + view.end.x) >> 1,
                    (short)(view.start.y + view.end.y) >> 1};
    if (refresh)
        wake_actors(pos, center);
    for (Combatant *c = player->next, *next; c; c = next) {
        next = c->next;
        Motion *m = motion(c);
        if (c->delay) {
            --c->delay;
            if ((!c->delay && c->engagement != 1) || random_inclusive(10000) > 9800)
                c->target = c->attacker = 0;
        }
        if (c->cooldown)
            --c->cooldown;
        if (m->lock) {
            if (!--m->lock && (c->pending < c->route_length || ((m->pos.x | m->pos.y) & 7)))
                change_actor_state(c, walking_state(c));
            c->mode = 0;
            continue;
        }
        if (m->state > 3)
            continue;
        if (refresh && c->mode != 3 &&
            ((squared_distance(&pos, &m->pos) > c->radius2 && !c->delay) ||
             squared_distance(&center, &m->pos) > 144 * 144)) {
            c->mode = 2;
            if (m->state < 3)
                change_actor_state(c, 0);
            else
                m->facing = 0;
            transfer_actor(ACTIVE_ACTORS, WAITING_ACTORS, c);
            continue;
        }
        recover_energy(c);
        if (refresh || c->pending >= c->route_length) {
            c->mode = 0;
            c->visits = 0;
            choose_enemy_action(c);
            if (c->pending >= c->route_length) {
                if (m->state <= 3)
                    change_actor_state(c, 0);
                continue;
            }
            if (!m->state)
                change_actor_state(c, walking_state(c));
        }
        if (m->state == 1 || m->state == 3)
            follow_route(c);
    }
}

// 0800fe5c  Long routes use pathfinding. The fallback writes the first tile directly.
static int retreat_to(Combatant *c, int x, int y, int single_step) {
    Pixel tile = {x, y}, origin = {tile.x * 8, tile.y * 8};
    Box area;
    offset_box(&area, motion(c)->dimensions, &origin);
    extern int current_map_passable(const Box *, unsigned);
    if (!current_map_passable(&area, *(const u32 *)ROM_ADDR(rom_086f46f4)))
        return 0;
    if (!single_step)
        return LINK(plan_route, Route)(c, &tile, 1);
    c->goal = c->route[0] = tile;
    c->route_length = 1;
    c->pending = 0;
    return 1;
}

void retreat_enemy(Combatant *c, Combatant *target) {
    if (!c || !target)
        return;
    int x = c->tile_x, y = c->tile_y;
    int dx = target->tile_x - x, dy = target->tile_y - y;
    int sx = dx > 0 ? -1 : 1, sy = dy > 0 ? -1 : 1;
    int half = c->radius >> 1;
    if (dx * dx + dy * dy >= c->radius * c->radius && retreat_to(c, x - dx, y - dy, 0))
        return;
    if (retreat_to(c, x + sx * half, y, 0) || retreat_to(c, x, y + sy * half, 0))
        return;
    if (retreat_to(c, x, y + sy, 1) || retreat_to(c, x + sx, y, 1))
        return;

    // Try the opposite directions if retreat fails.
    int horizontal = dx * dx < dy * dy;
    for (int step = 0; step <= 1; step++) {
        int distance = step ? 1 : half + 1;
        if (horizontal) {
            if (retreat_to(c, x - sx * distance, y, step) ||
                retreat_to(c, x, y - sy * distance, step))
                return;
        } else {
            if (retreat_to(c, x, y - sy * distance, step) ||
                retreat_to(c, x - sx * distance, y, step))
                return;
        }
    }
}

static void idle_route(Combatant *c, int skip_next) {
    if (c->pending < c->route_length - 1)
        return;
    int x = c->tile_x, y = c->tile_y;
    Pixel p;
    switch (c->idle_policy) {
    case 2:
        p = (Pixel){c->post_x, c->post_y};
        if (p.x != x || p.y != y)
            seek(c, &p);
        return;
    case 3:
        for (int i = 0; i < 5; i++) {
            if (c->patrol[i].x != x || c->patrol[i].y != y)
                continue;
            if (skip_next)
                break;
            c->patrol_index = (i + 1) % 5;
            p = c->patrol[c->patrol_index];
            if (seek(c, &p))
                return;
        }
        p = c->patrol[c->patrol_index];
        if (p.x >= 0 && p.y >= 0 && seek(c, &p))
            return;
        break;
    case 4:
        break;
    case 5:
        p = (Pixel){c->home_x, c->home_y};
        if ((int)grid_distance(x, y, p.x, p.y) >= c->home_range && seek(c, &p))
            return;
        break;
    default:
        return;
    }
    try_detour(c, x, y);
}

// 08007732  Capture the signs of two uninitialized stack words before the C prologue.
__attribute__((naked)) void choose_enemy_action(Combatant *c __attribute__((unused))) {
    __asm__("sub sp, #60\n"
            "ldr r1, [sp]\n"
            "ldr r2, [sp, #4]\n"
            "orr r1, r2\n"
            "add sp, #60\n"
            "b decide_enemy");
}

void decide_enemy(Combatant *c, int stack_bits) {
    Combatant *t = c->attacker ? c->attacker : c->target;
    int flee = 0;
    if (t) {
        if (c->engagement == 4) {
            retreat_enemy(c, t);
            return;
        }
        switch (c->response) {
        case 1:
            flee = (int)((u32)t->hp + (t->hp >> 3)) >= t->max_hp;
            break;
        case 2:
            flee = c->hp <= t->hp;
            break;
        case 3:
            flee = c->hp < (c->max_hp >> 1) && random_inclusive(100) <= 5;
            break;
        }
    } else {
        t = ACTIVE_ACTORS->head;
        if ((int)grid_distance(c->tile_x, c->tile_y, t->tile_x, t->tile_y) > c->radius) {
            idle_route(c, stack_bits < 0);
            return;
        }
        switch (c->engagement) {
        case 1:
            break;
        case 2:
            flee = 1;
            for (int i = 0; i < 5; i++)
                if (c->known[i] == t)
                    flee = 0;
            break;
        case 3:
            flee = !t->attacker;
            break;
        default:
            flee = 1;
        }
    }
    if (flee)
        retreat_enemy(c, t);
    else
        enemy_action(c, t, grid_distance(c->tile_x, c->tile_y, t->tile_x, t->tile_y));
}

// 0800893c  Routes use tiles and neighbor checks use pixels.
void set_route_extent(Pixel tiles) {
    *(Box *)0x03003b34 = (Box){{0, 0}, tiles};
    *(Box *)0x03003b3c = (Box){{0, 0}, {tiles.x * 8, tiles.y * 8}};
}

static void mark_area(Box *box, int open) {
    LINK(set_passability, MapOp)(*(void **)0x030005fc, box, open, 0);
}
static void mark_sprite(Sprite *obj, int open) {
    Box box;
    sprite_bounds(&box, obj);
    mark_area(&box, open);
}
static u32 pack_pixel(Pixel p) { return (u16)p.x | ((u32)(u16)p.y << 16); }
static Pixel player_pixel(void) {
    Pixel p = *(Pixel *)0x030007bc;
    return (Pixel){p.x >> 4, p.y >> 4};
}
void player_area(Box *box) {
    box->start = player_pixel();
    box->end = translate(box->start, *(Pixel *)ROM_ADDR(rom_080104fc));
}

// 08008778  The fighter is already on the active list.
void position_combatant(Combatant *c, const Pixel *pos) {
    if (!c)
        return;
    Motion *m = motion(c);
    c->tile_x = pos->x >> 3;
    c->tile_y = pos->y >> 3;
    m->facing = 0;
    change_actor_state(c, 0);
    m->lock = 0;
    c->next_sound = 0;
    int radius = (short)(c->radius * 8);
    unsigned square = radius * radius;
    c->radius2 = square + (square >> 1);
    Sprite *obj = c->entity;
    mark_sprite(obj, 1);
    m->dimensions[0] = m->dimensions[1] = 0;
    m->dimensions[2] = obj->geometry->size.x;
    m->dimensions[3] = obj->geometry->size.y;
    place_actor(m, pack_pixel(*pos));
    c->movement = ((const u32 *)ROM_ADDR(rom_086f46f4))[c->airborne == 1];
    c->speed = ((const short *)ROM_ADDR(rom_08011384))[c->speed_index];
    if (c->kind == 1)
        return;
    if (!c->idle_policy) {
        transfer_actor(ACTIVE_ACTORS, (void *)0x03003b44, c);
        mark_area(&m->bounds, 0);
    } else {
        Pixel player = player_pixel();
        Box view = *(Box *)0x03000604;
        Pixel center = {(short)(view.start.x + view.end.x) >> 1,
                        (short)(view.start.y + view.end.y) >> 1};
        if (squared_distance(&player, pos) > c->radius2 ||
            squared_distance(&center, &m->pos) > 144 * 144) {
            c->mode = 2;
            transfer_actor(ACTIVE_ACTORS, WAITING_ACTORS, c);
        } else
            c->mode = 0;
    }
    c->wander = c->idle_policy >= 2 && c->idle_policy <= 5;
}

static void map_behavior(Sprite *obj, u32 states) {
    int index = ((const signed char *)ROM_ADDR(rom_0815a899))[obj->id];
    u32 def = ((const u32 *)ROM_ADDR(rom_085e8824))[index];
    typedef void (*Init)(Sprite *, u32, u32, int);
    LINK(init_behavior, Init)(obj, def, states, 0);
}
_Static_assert(sizeof(Combatant) == 632, "actor stride");
void activate_enemy(Sprite *obj) {
    mark_sprite(obj, 1);
    Combatant **pool = (Combatant **)0x03004b80;
    Combatant *c = (*pool)++;
    init_combatant(c, 2, ((const signed char *)ROM_ADDR(rom_0815a82c))[obj->id]);
    extern void register_combatant(void *, void *, void *);
    register_combatant(ACTIVE_ACTORS, c, obj);
    obj->stats = c;
    obj->timer = 0;
    map_behavior(obj, ROM_ADDR(rom_0818ceb4));
    obj->event = LINK_ADDRESS(check_attack);
    position_combatant(c, &obj->position);
}

typedef struct {
    Pixel pos;
    u8 id, condition;
    u16 flag_index;
    u8 type, message, variant;
} Spawn;
Sprite *spawn_map_actor(Spawn *record) {
    unsigned bit = ((const u8 *)ROM_ADDR(rom_08569dcc))[record->flag_index];
    int set = ((const u8 *)0x03000038)[bit / 8] & (1u << (bit % 8));
    if ((record->condition == 1 && set) || (record->condition == 2 && !set))
        return 0;
    struct Instance;
    extern struct Instance *allocate_object(struct Instance *);
    Sprite *obj = (Sprite *)allocate_object((struct Instance *)record);
    obj->position.x = record->pos.x;
    obj->position.y = record->pos.y;
    obj->id = record->id;
    if (record->type == 2)
        activate_enemy(obj);
    else if (record->type < 2) {
        map_behavior(obj, ROM_ADDR(rom_085ea178));
        obj->message = record->message;
        if (!record->type)
            obj->variant = record->variant;
        obj->event =
            record->type ? LINK_ADDRESS(global_interaction) : LINK_ADDRESS(local_interaction);
    }
    return obj;
}

u32 interaction_point(void) {
    Box b;
    player_area(&b);
    Pixel p = {(short)(b.start.x + b.end.x) >> 1, (short)(b.start.y + b.end.y) >> 1};
    switch ((*(Sprite **)0x030007b4)->facing) {
    case 0:
        p.y = b.end.y + 2;
        break;
    case 1:
        p.y = b.start.y - 2;
        break;
    case 3:
        p.x = b.end.x + 2;
        break;
    default:
        p.x = b.start.x - 2;
    }
    return pack_pixel(p);
}
static int interact(Sprite *obj, int event, u32 value, int global) {
    if (event == 2 && obj->id == value)
        activate_enemy(obj);
    if (event != 0)
        return 0;
    Box b;
    sprite_bounds(&b, obj);
    u32 point = interaction_point();
    short x = point, y = point >> 16;
    if (x < (short)(b.start.x - 2) || x >= (short)(b.end.x + 2) || y < (short)(b.start.y - 2) ||
        y >= (short)(b.end.y + 2))
        return 0;
    obj->facing = (*(Sprite **)0x030007b4)->facing ^ 1;
    if (!notify_quests(0, obj->id)) {
        u8 *context = global ? (u8 *)0x03000076 + obj->message : &obj->variant;
        LINK(run_conversation, void (*)(int, u8 *))(obj->message, context);
    }
    return 1;
}
int global_interaction(Sprite *obj, int event, u32 value) { return interact(obj, event, value, 1); }
int local_interaction(Sprite *obj, int event, u32 value) { return interact(obj, event, value, 0); }

// Scripted movement uses the route record at +16.
typedef struct {
    Sprite *sprite;
    Combatant *linked;
    Pixel destination;
    int stalled;
    Combatant walker;
} ScriptMove;
#define SCRIPT ((ScriptMove *)0x03004828)
static Pixel to_tile(Pixel p) { return (Pixel){p.x >> 3, p.y >> 3}; }
static void update_tile(Combatant *c, Pixel p) {
    c->tile_x = p.x >> 3;
    c->tile_y = p.y >> 3;
}
void start_script_move(Sprite *obj, Combatant *linked, const Pixel *dest) {
    ScriptMove *s = SCRIPT;
    s->sprite = obj;
    s->linked = linked;
    Pixel size = obj->geometry->size, extent = *(Pixel *)0x030005f4;
    short xmax = extent.x - size.x, ymax = extent.y - size.y;
    s->destination = (Pixel){clamp_tile(dest->x, 0, xmax), clamp_tile(dest->y, 0, ymax)};
    Combatant *c = &s->walker;
    c->kind = c->active = 1;
    c->airborne = 0;
    c->radius = 12;
    c->speed_index = 4;
    c->pending = c->route_length = 0;
    c->visits = 0x8001;
    update_tile(c, obj->position);
    c->goal = (Pixel){0, 0};
    c->entity = obj;
    position_combatant(c, &obj->position);
    mark_sprite(obj, 1);
    Box b;
    player_area(&b);
    mark_area(&b, 1);
    Pixel tile = to_tile(s->destination);
    seek(c, &tile);
    LINK(select_behavior, State)(obj, 1);
}

static int same_pixel(Pixel a, Pixel b) { return a.x == b.x && a.y == b.y; }
static void direct_script_step(Sprite *obj, Combatant *c, Pixel destination) {
    const signed char *table = (const signed char *)ROM_ADDR(rom_08011dac);
    short delta[2] = {destination.x - obj->position.x, destination.y - obj->position.y};
    int d = obj->facing;
    if (delta[(int)table[d]] * table[4 + d] <= 0) {
        int axis = delta[1] * delta[1] > delta[0] * delta[0];
        d = table[8 + 2 * axis + (delta[axis] > 0)];
        obj->facing = d;
    }
    obj->position = translate(obj->position, ((const Pixel *)ROM_ADDR(rom_08011db8))[d]);
    obj->layer = 24;
    motion(c)->pos = obj->position;
    update_tile(c, obj->position);
    c->pending = c->route_length = 0;
    c->goal = to_tile(destination);
}
void step_script_move(Sprite *obj) {
    ScriptMove *s = SCRIPT;
    Combatant *c = &s->walker;
    Motion *m = motion(c);
    Pixel *last = (Pixel *)0x03000000;
    if (same_pixel(obj->position, s->destination)) {
        mark_sprite(obj, 0);
        LINK(select_behavior, State)(obj, 0);
    } else {
        Pixel tile = to_tile(s->destination);
        if (!same_pixel(*last, obj->position)) {
            *last = obj->position;
            s->stalled = 0;
        } else if (++s->stalled >= 32) {
            c->pending = c->route_length = 0;
            c->goal = tile;
        }
        if (c->pending >= c->route_length) {
            if (same_pixel(c->goal, tile) || !seek(c, &tile))
                direct_script_step(obj, c, s->destination);
        } else {
            Pixel goal = waypoint(c);
            if (same_pixel(goal, m->pos)) {
                update_tile(c, m->pos);
                if (++c->pending >= c->route_length) {
                    obj->position = m->pos;
                    return;
                }
                goal = waypoint(c);
            }
            advance_towards(c, goal);
            obj->position = m->pos;
            obj->facing = m->facing;
        }
        Box view;
        LINK(actor_bounds, void (*)(Box *, Sprite *))(&view, obj);
        follow_camera((const Rect *)&view);
    }
    if (s->linked) {
        place_actor(motion(s->linked), pack_pixel(obj->position));
        update_tile(s->linked, obj->position);
    }
}
void end_script_idle(Sprite *obj) {
    if (obj->tick == 64) {
        SCRIPT->sprite = 0;
        obj->tick = 65;
    }
}
void reset_script_move(Sprite *obj) {
    obj->layer = 40;
    SCRIPT->sprite = 0;
}
