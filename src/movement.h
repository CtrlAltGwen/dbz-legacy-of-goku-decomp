#ifndef MOVEMENT_H
#define MOVEMENT_H
#include "object_actions.h"
typedef signed short s16;
typedef unsigned short u16;
typedef unsigned char u8;
typedef struct {
    Point start, end;
} Rect;
typedef struct {
    unsigned unknown;
    s16 width, height;
} Map;
typedef struct {
    u8 pad[8];
    const Rect **shape;
    u8 pad2[7], facing, pad3[12];
    Point position;
} Actor;
_Static_assert(__builtin_offsetof(Actor, position) == 32, "position");

typedef struct {
    void (*enter)(Object *);
    unsigned other[4];
} Behavior;
typedef struct {
    Point size;
    unsigned pad[8], resource;
    u8 (*frames)[16];
} Definition;
struct Object {
    Point screen;
    Point size;
    u8 *frame;
    u8 flags, slot, sprite_size, shape, tick, tile_count, pose, facing, unknown, id, pad2[2];
    Behavior *states;
    Definition *definition;
    Point position;
    unsigned phase;
    union {
        struct {
            unsigned timer;
            Behavior *saved_states, *saved_current;
        };
        unsigned reserved[3];
        struct {
            Point walk_step;
            Rect previous_bounds;
        };
        struct {
            Point velocity;
            int power;
            unsigned extra;
        };
    };
    Behavior *current;
    unsigned event;
    union {
        Object *owner;
        int *stats;
    };
};
_Static_assert(__builtin_offsetof(Object, current) == 52, "current");
typedef struct {
    Rect bounds;
    unsigned charge, flag;
    u8 kind;
    int *source;
} ProjectileHit;
int follow_camera(const Rect *);
void ground_input(Object *);
void replace_character(Object *, Definition *, Behavior *, unsigned);
#endif
