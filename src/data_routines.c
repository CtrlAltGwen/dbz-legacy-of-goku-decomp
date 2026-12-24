// Table-only callbacks have no direct BL references or PUSH prologues.
typedef unsigned char u8;
typedef unsigned int u32;

// 08002794  These stubs return via BX LR with registers unchanged.
void empty_routine(void) {}

// 08002790  Shared callbacks.
int return_zero(void) { return 0; }

// 08003ecc.
int return_one(void) { return 1; }

// 080029fc  Set a 40-frame delay at +12 and clear pose and counter.
void reset_pose_counter(u8 *obj) {
    obj[12] = 40;
    obj[18] = 0;
    obj[16] = 0;
}

// Shift the counter to select a pose until the limit.
static inline void count_poses(u8 *obj, unsigned limit, unsigned shift) {
    unsigned count = obj[16];
    if (count < limit) {
        obj[18] = count >> shift;
        obj[16] = count + 1;
    }
}
// 08003bbc  Five poses of 16 frames each.
void count_five_poses(u8 *obj) { count_poses(obj, 80, 4); }
// 0800de84  Four poses of 16 frames each.
void count_four_poses(u8 *obj) { count_poses(obj, 64, 4); }

// 08003bd8  After three poses, alternate between poses 2 and 1 every eight frames.
void count_then_alternate(u8 *obj) {
    unsigned count = obj[16];
    if (count < 24) {
        obj[18] = count >> 3;
        obj[16] = count + 1;
        return;
    }
    obj[18] = 2 - ((count >> 3) & 1);
    obj[16] = ((count + 1) & 15) + 16;
}

// 08005292  Test the word at +8.
int has_word_8(const u8 *obj) { return *(const u32 *)(obj + 8) != 0; }

// 0800d320  Set a 900-frame delay at +36.
void set_delay_900(u8 *obj) { *(u32 *)(obj + 36) = 900; }

// 0800616e  Copy byte 5 to game state index 78 + byte 4.
void set_state_byte(const u8 *record) { ((volatile u8 *)0x03000028)[record[4] + 78] = record[5]; }
