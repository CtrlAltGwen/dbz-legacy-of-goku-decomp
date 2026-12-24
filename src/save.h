#ifndef SAVE_H
#define SAVE_H

#define GAME_STATE ((unsigned char *)0x03000028)
int has_saved_game(void);
int valid_save_slot(unsigned index);
void load_save_slot(unsigned char *state, unsigned index);
int write_save_slot(unsigned char *state, unsigned index);
unsigned elapsed_frames(const unsigned char *state);
int bag_full(const unsigned char *state, unsigned item);

#endif
