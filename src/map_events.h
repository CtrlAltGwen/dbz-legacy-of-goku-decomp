#ifndef MAP_EVENTS_H
#define MAP_EVENTS_H
int notify_quests(int event, int arg);
void finish_exchange(void);
void spawn_pending_actor(unsigned char *record);
void spawn_completed_actor(unsigned char *record);
void spawn_obstacle(unsigned char *record);
void spawn_map_object(unsigned char *record);
void spawn_flag_object(unsigned char *record);
void spawn_zone(unsigned char *record);
void notify_map_objects(unsigned char *record);
void replace_map_fighter(unsigned char *record);
#endif
