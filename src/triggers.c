#include "maps.h"
#include "map_events.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(start_music);
LINKED_ROUTINE(set_passability);
LINKED_ROUTINE(run_conversation);
LINKED_ROUTINE(change_scene);
// Event names are provisional.
typedef unsigned char u8;
typedef unsigned int u32;
typedef struct {
    short x, y;
} Pixel;
typedef struct {
    Pixel start, end;
} Box;
typedef struct Trigger Trigger;
struct Trigger {
    int (*activate)(Trigger *);
    Box area;
    u8 modes, id, arg;
};
typedef struct {
    int count;
    Trigger *items[];
} Zones;
typedef struct {
    u32 source, target;
    unsigned short count, control;
} Dma;
#define ZONES ((Zones *)0x03000a10)
#define MAP (*(int *)0x030005f8)
extern int pending_here(const u8 *);
extern int read_flag(const u8 *);
extern void player_area(Box *);

typedef struct Listener Listener;
typedef struct {
    void (*reset)(Listener *);
    int (*apply)(Listener *);
    void (*setup)(Listener *);
    int (*event)(Listener *, int, int);
} Methods;
struct Listener {
    Methods *methods;
};
typedef struct {
    int count;
    Listener *items[];
} Listeners;

typedef struct {
    u32 title;
    int required_count;
    Listener **required;
    int action_count;
    Listener **actions;
} Quest;

int quest_ready(const Quest *q) {
    for (int i = 0; i < q->required_count; i++)
        if (!read_flag((const u8 *)q->required[i]))
            return 0;
    return 1;
}

int check_requirements(const Quest *q) {
    for (int i = 0; i < q->required_count; i++) {
        Listener *obj = q->required[i];
        if (obj->methods->apply(obj))
            return 1;
    }
    return 0;
}

int quest_event(const Quest *q, int event, int arg) {
    for (int i = 0; i < q->required_count; i++) {
        Listener *obj = q->required[i];
        if (obj->methods->event(obj, event, arg))
            return 1;
    }
    return 0;
}

void apply_quest_actions(const Quest *q) {
    for (int i = 0; i < q->action_count; i++) {
        Listener *obj = q->actions[i];
        obj->methods->apply(obj);
    }
}

void reset_quest_actions(const Quest *q) {
    for (int i = 0; i < q->action_count; i++) {
        Listener *obj = q->actions[i];
        obj->methods->reset(obj);
    }
}

// 08005610  Callbacks may mutate the list during dispatch.
int notify_quests(int event, int arg) {
    Listeners *list = (Listeners *)0x03000878;
    for (int i = 0; i < list->count; i++) {
        Listener *obj = list->items[i];
        if (obj->methods->event(obj, event, arg))
            return 1;
    }
    return 0;
}

// 08005646  Stop dispatch at the first handler that accepts the event.
void scan_progress(void) {
    u8 *flags = (u8 *)0x03000038;
    Quest *const *rules = (Quest *const *)ROM_ADDR(rom_08569e24);
    for (int i = 0; i < 75; i++) {
        unsigned mask = 1u << (i % 8);
        if (flags[i / 8] & mask)
            continue;
        if (!quest_ready(rules[i]))
            continue;
        flags[i / 8] |= mask;
        apply_quest_actions(rules[i]);
        if (notify_quests(4, i))
            return;
    }
}

void mark_progress(int id) {
    ((u8 *)0x03000028)[id >> 3] |= 1u << (id & 7);
    scan_progress();
}

typedef struct {
    u8 type, pad;
    short value;
} EventData;
int match_progress_event(const u8 *record, int event, const EventData *data) {
    if (event != 3 || record[6] != data->type || record[7] != data->value || read_flag(record))
        return 0;
    mark_progress(record[4]);
    return 1;
}

void setup_map_record(u8 *record) {
    if ((signed char)record[5] == MAP)
        spawn_map_object(record);
}

// DMA3 copies backward on insertion and forward on removal.
static void shift_zones(u32 src, u32 dst, int n, unsigned control) {
    volatile Dma *dma = (volatile Dma *)0x040000d4;
    dma->source = src;
    dma->target = dst;
    dma->count = n;
    dma->control = control;
}

void remove_zone(Trigger *zone) {
    int i = 0;
    while (i < ZONES->count && ZONES->items[i] != zone)
        i++;
    if (i >= ZONES->count)
        i = -1;
    int last = --ZONES->count;
    if (last != i) {
        u32 dst = (u32)ZONES->items + 4u * i;
        shift_zones(dst + 4, dst, last - i, 0x8400);
    }
}

void prepend_zone(Trigger *zone) {
    int n = ZONES->count;
    u32 dst = (u32)ZONES->items + 4u * n;
    if (n)
        shift_zones(dst - 4, dst, n, 0x84a0);
    ZONES->items[0] = zone;
    ZONES->count = n + 1;
}

void register_zone(u8 *record) {
    if (pending_here(record))
        prepend_zone((Trigger *)(record + 8));
}

void check_zones(void) {
    Box b;
    player_area(&b);
    int mode = *(int *)0x030007d8 ? 2 : 1;
    for (int i = 0; i < ZONES->count; i++) {
        Trigger *z = ZONES->items[i];
        if ((z->modes & mode) && z->area.start.x <= b.start.x && z->area.start.y <= b.start.y &&
            z->area.end.x >= b.end.x && z->area.end.y >= b.end.y && z->activate(z))
            return;
    }
}

int zone_event(Trigger *z) {
    u8 arg = z->arg;
    LINK(run_conversation, void (*)(int, u8 *))(z->id, &arg);
    remove_zone(z);
    return 1;
}

void setup_map_area(u8 *record) {
    if ((signed char)record[12] == MAP)
        LINK(set_passability, void (*)(void *, u8 *, int, int))
        (*(void **)0x030005fc, record + 4, 1, 0);
}

int zone_progress(Trigger *z) {
    remove_zone(z);
    mark_progress(z->id);
    return 1;
}

// Event method tables.
int obstacle_pending(const u8 *r) { return pending_here(r); }
int item_pending(const u8 *r) { return pending_here(r); }
int actor_pending(const u8 *r) { return pending_here(r); }
int exchange_pending(const u8 *r) { return pending_here(r); }
int event_one_pending(const u8 *r) { return pending_here(r); }
int event_three_pending(const u8 *r) { return pending_here(r); }
int object_pending(const u8 *r) { return pending_here(r); }
int zone_pending(const u8 *r) { return pending_here(r); }
int category_pending(const u8 *r) { return pending_here(r); }
int event_two_pending(const u8 *r) { return pending_here(r); }

void setup_obstacle(u8 *r) {
    if (pending_here(r))
        spawn_obstacle(r);
}

void setup_pending_actor(u8 *r) {
    if (pending_here(r))
        spawn_pending_actor(r);
}

void setup_completed_actor(u8 *r) {
    if ((signed char)r[5] == MAP && read_flag(r))
        spawn_completed_actor(r);
}

void setup_local_action(u8 *r) {
    if ((signed char)r[5] == MAP)
        spawn_flag_object(r);
}

extern u8 *queue_effect(unsigned index);
extern void talk(int conversation, int start);
#define COUNTS ((u8 *)0x0300004e)
#define CATEGORIES ((const u8 *)ROM_ADDR(rom_081f41f4))

static int give_item(const u8 *r, unsigned slot) {
    COUNTS[slot]--;
    queue_effect(7);
    talk(r[8], r[9]);
    mark_progress(r[4]);
    return 1;
}

int give_specific_item(const u8 *r, int event, int id) {
    if (event || !COUNTS[r[6]] || r[7] != id || read_flag(r))
        return 0;
    return give_item(r, r[6]);
}

int give_category_item(const u8 *r, int event, int id) {
    if (event || r[7] != id || read_flag(r))
        return 0;
    for (unsigned i = 0; i < 34; i++)
        if (CATEGORIES[i] == r[6] && COUNTS[i])
            return give_item(r, i);
    return 0;
}

int exchange_event(const u8 *r, int event, int id) {
    if (event || r[7] != id || *(u8 *)0x030007ac != r[6] || read_flag(r))
        return 0;
    talk(r[8], r[9]);
    mark_progress(r[4]);
    finish_exchange();
    return 1;
}

int match_event_one(const u8 *r, int event, int id) {
    if (event != 1 || r[6] != id || read_flag(r))
        return 0;
    mark_progress(r[4]);
    return 1;
}

int match_event_two(const u8 *r, int event, int id) {
    if (event != 2 || r[6] != id || read_flag(r))
        return 0;
    mark_progress(r[4]);
    return 1;
}

int linked_quest_pending(const u8 *r) {
    Quest *const *quests = (Quest *const *)ROM_ADDR(rom_08569e24);
    return !read_flag(r) && check_requirements(quests[r[6]]);
}

int match_quest_start(const u8 *r, int event, int id) {
    // Event 4 advances progress even when its bit is already set.
    if (event != 4 || r[6] != id)
        return 0;
    mark_progress(r[4]);
    return 1;
}

void apply_record_data(u8 *r) { load_map(*(u32 *)(r + 4), r + 8); }

void start_record_dialogue(const u8 *r) { talk(r[4], r[5]); }

void set_record_bit(const u8 *r) {
    if (r[4] < 8)
        *(u8 *)0x0300004d |= 1u << r[4];
}

void switch_record_scene(void) {
    *(u8 *)0x03003b5c = 0;
    LINK(change_scene, void (*)(void *))((void *)0x030005dc);
}

void play_record_music(const u8 *r) {
    LINK(start_music, void (*)(const void *))((const u8 *)ROM_ADDR(rom_085b8348) + 12 * r[4]);
}

// 08005588  Register active conditions on state changes.
void init_map_quests(void) {
    const u8 *flags = (const u8 *)0x03000038;
    Quest *const *rules = (Quest *const *)ROM_ADDR(rom_08569e24);
    Listeners *list = (Listeners *)0x03000878;
    list->count = 0;
    for (int i = 0; i < 75; i++) {
        const Quest *q = rules[i];
        for (int j = 0; j < q->required_count; j++) {
            Listener *obj = q->required[j];
            obj->methods->setup(obj);
            if (obj->methods->reset && obj->methods->apply(obj))
                list->items[list->count++] = obj;
        }
        if (flags[i / 8] & (1u << (i % 8)))
            reset_quest_actions(q);
    }
}
