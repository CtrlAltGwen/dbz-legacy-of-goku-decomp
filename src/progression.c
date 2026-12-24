// Gauge names are provisional.
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(select_behavior);
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef struct {
    int threshold;
    u32 health, energy, capacity;
} Level;
typedef struct {
    int xp;
    unsigned index;
} Progress;
typedef struct {
    u8 pad[76];
    u32 hp, max_hp, energy, max_energy;
    u8 gap[40];
    int xp;
    u8 unknown[20];
    u16 timer;
} Stats;
typedef struct {
    u8 pad[60];
    Stats *stats;
} Entity;
typedef struct {
    u8 capacity, units, limit, count, form, flag;
    u16 step;
    void *other;
    Entity *entity;
    void *target;
    short x, y;
    u32 max_energy, energy, max_hp, hp, unknown;
    int xp;
    u32 pending, parameter;
} Player;
_Static_assert(__builtin_offsetof(Player, xp) == 44, "xp");
_Static_assert(__builtin_offsetof(Stats, timer) == 156, "timer");
#define P ((Player *)0x030007a8)
#define PROGRESS ((Progress *)0x03000980)
#define LEVELS ((const Level *)ROM_ADDR(rom_08011188))
#define CURRENT LEVELS[PROGRESS->index]

unsigned level_number(void) { return PROGRESS->index + 1; }
unsigned level_hp(void) { return CURRENT.health; }
unsigned level_energy(void) { return CURRENT.energy; }
unsigned level_capacity(void) { return CURRENT.capacity; }
int current_xp(void) { return PROGRESS->xp; }

void set_xp(int xp) {
    PROGRESS->xp = xp;
    unsigned i = 0;
    while (LEVELS[i].threshold && LEVELS[i].threshold <= xp)
        ++i;
    PROGRESS->index = i - 1;
}
int remaining_xp(void) {
    int next = LEVELS[PROGRESS->index + 1].threshold;
    return next ? next - PROGRESS->xp : 0;
}
static void fill_stats(void) {
    set_xp(P->xp);
    P->max_energy = P->energy = level_energy();
    P->max_hp = P->hp = level_hp();
    P->capacity = P->units = level_capacity();
    P->count = P->limit = 20;
    P->flag = 0;
}
void reset_player(void) {
    P->step = 16;
    P->xp = 0;
    fill_stats();
    P->form = 0;
    P->target = 0;
    P->x = P->y = 0;
    P->parameter = 32;
}
void restore_player(void) {
    const u8 *record = (const u8 *)0x030000c8;
    P->xp = *(const int *)record;
    P->form = record[5];
    P->step = record[6];
    P->parameter = record[4];
    fill_stats();
}
void refresh_player(void) {
    Stats *s = P->entity->stats;
    P->xp = s->xp;
    P->max_hp = s->max_hp;
    P->max_energy = s->max_energy;
    P->hp = s->hp;
    P->energy = s->energy;
    P->capacity = level_capacity();
}
void set_health(int value) {
    Stats *s = P->entity->stats;
    if (P->hp) {
        if (value <= 0) {
            LINK(select_behavior, void (*)(Entity *, unsigned))(P->entity, 2);
            s->timer = 0;
            P->hp = 0;
        } else
            P->hp = (unsigned)value > P->max_hp ? P->max_hp : (unsigned)value;
    }
    s->hp = P->hp;
}
void set_energy(unsigned value) { P->energy = P->entity->stats->energy = value; }
int consume_unit(void) {
    if (!P->units)
        return 0;
    --P->units;
    return 1;
}
void add_units(unsigned amount) {
    P->units += amount;
    if (P->units > P->capacity)
        P->units = P->capacity;
}

int heal_quarter(void) {
    if (P->hp == P->max_hp)
        return 0;
    unsigned next = P->hp + P->max_hp / 4;
    set_health(next > P->max_hp ? P->max_hp : next);
    return 1;
}
int heal_full(void) {
    if (P->hp == P->max_hp)
        return 0;
    set_health(P->max_hp);
    return 1;
}
