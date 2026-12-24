#ifndef MAPS_H
#define MAPS_H
// Map descriptor table.
extern const unsigned char cartes[];
void load_map(unsigned id, const void *position);
void reset_map_objects(void);
void setup_map_display(void);
void setup_starfield(void *scene);
#endif
