#ifndef OBJECT_ACTIONS_H
#define OBJECT_ACTIONS_H
typedef struct {
    short x, y;
} Point;
typedef struct Object Object;
Object *place_map_sprite(const Point *position, unsigned id);
void center_map_sprite(Object *obj, unsigned id);
#endif
