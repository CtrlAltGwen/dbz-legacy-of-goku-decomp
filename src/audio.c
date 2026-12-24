#include "link.h"
#include "rom.h"
LINKED_ROUTINE(mix_silent);
// S3M-like sequencer. Fifteen voices at 0203ee24 drive channels at 0203f040.
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef unsigned int u32;

typedef struct Voice Voice;
typedef void (*Tick)(Voice *);
// Last row at +24..30. Masks select note (0x11), volume (0x44) and effect (0x88).
typedef struct {
    const s8 *data;
    u8 flags;
    u8 pad;
    u16 loop_start, loop_end, rate;
} Sample;
_Static_assert(sizeof(Sample) == 12, "sample");
typedef struct {
    u32 position; // Fixed point with 14 fractional bits
    int step;
    const s8 *data;
    u8 flags; // 1 active, 2 frequency, 4 start, 8 sample, 16 volume
    u8 mode;  // Bit 2 selects reverse playback
    u8 left, right, volume;
    s8 pan;
    u16 rate;
    u32 mixer; // ARM mixing routine
    u32 delta;
    int loop_start, loop_end;
    const Sample *sample;
    Voice *voice;
    u32 frequency;
    u8 master;
    u8 pad[15];
} Channel;
_Static_assert(sizeof(Channel) == 64, "channel");
struct Voice {
    u32 frequency, target;
    s8 volume;
    u8 pan;
    u8 flags; // Bits 0-1 tick mode, 2 active note, 3 portamento target
    u8 slide, slide_param, porta, retrig, vib_speed, vib_depth, vib_pos, counter;
    u8 pad;
    Tick tick;
    u8 row, last_row, note, instrument, row_volume, effect, param, pad2;
    Channel *channel;
};
_Static_assert(sizeof(Voice) == 36, "voice");
typedef struct {
    const u8 *const *patterns;
    const u8 *orders; // 255 ends the order list
    u8 tempo, speed;
} Song;
typedef struct {
    u8 playing, row_tick, row_length, countdown, speed, tempo;
    short order;
    u16 tick_samples, remaining;
    const Song *song;
    const u8 *cursor;
} Player;
#define PLAYER ((volatile Player *)0x03003cf8)
#define RATE (*(volatile u16 *)0x03003d2a)
#define FRAME_SAMPLES (*(volatile short *)0x03003d2c)
#define STEP_SCALE (*(volatile u32 *)0x03003d38)
#define MIX_BUFFER 0x03004018
#define VOICES ((Voice *)0x0203ee24)
#define CHANNELS ((Channel *)0x0203f040)
#define NOTES ((const u32 *)ROM_ADDR(rom_080113a8))
#define SAMPLES ((const Sample *)ROM_ADDR(rom_085b8258))
// FALL and RISE frequency factors, followed by fine variants.
#define FALL ((const u16 *)ROM_ADDR(rom_08011888))
#define FALL_FINE ((const u16 *)ROM_ADDR(rom_08011808))
#define RISE ((const u16 *)ROM_ADDR(rom_08011608))
#define RISE_FINE ((const u16 *)ROM_ADDR(rom_08011588))
#define SINE ((const s8 *)ROM_ADDR(rom_08011a88))
#define ROW_MODES ((const u8 *)ROM_ADDR(rom_08142516))
// ARM mixer routines run from IWRAM.
#define MIX_SILENT LINK_ADDRESS(mix_silent)
#define MIX_MONO 0x03003d44
#define MIX_CENTER (0x03003d44 + 168)
#define MIX_STEREO 0x03003ec0

static void update_frequency(Voice *v, u32 f) {
    v->channel->frequency = f;
    v->channel->flags |= 2;
}
static void update_volume(Voice *v) {
    v->channel->volume = v->volume;
    v->channel->flags |= 16;
}

// 08009ccc  Note, cut (255) or volume only.
void trigger_note(Voice *v) {
    u8 row = v->row;
    if (row & 0x11) {
        if (v->note == 255) {
            v->channel->flags &= ~1;
            v->flags &= ~4;
            return;
        }
        v->volume = v->row_volume;
        v->frequency = NOTES[v->note];
        v->flags = 4;
        Channel *c = v->channel;
        c->frequency = v->frequency;
        if (row & 0x20) {
            c->volume = v->volume;
            c->flags |= 0x17;
        } else {
            c->sample = &SAMPLES[v->instrument];
            c->volume = v->volume;
            c->flags |= 0x1f;
        }
    } else if (row & 0x44) {
        v->volume = v->row_volume;
        v->channel->volume = v->row_volume;
        v->channel->flags |= 16;
    }
}
void fx_speed(Voice *v) {
    trigger_note(v);
    PLAYER->speed = v->param;
}
void fx_jump(Voice *v) {
    trigger_note(v);
    PLAYER->row_tick = PLAYER->row_length - 1;
    PLAYER->order = v->param - 1;
}
// 08009d7e  Stop the tick effect when volume reaches 0 or 64.
void volume_down(Voice *v) {
    v->volume = (s8)(v->volume - v->slide);
    if (v->volume <= 0) {
        v->volume = 0;
        v->flags &= ~3;
    }
    update_volume(v);
}
void volume_up(Voice *v) {
    v->volume = (s8)(v->volume + v->slide);
    if (v->volume >= 64) {
        v->volume = 64;
        v->flags &= ~3;
    }
    update_volume(v);
}
// Dxy slides up (x0) or down (0y). xF and Fy apply once.
static int volume_command(Voice *v, Tick up, Tick down) {
    u8 p = v->slide_param;
    if ((p & 15) == 0) {
        v->slide = p >> 4;
        v->tick = up;
        v->flags |= 1;
        if (v->slide == 15)
            volume_up(v);
        return 1;
    }
    if ((p >> 4) == 0) {
        v->slide = p;
        v->tick = down;
        v->flags |= 1;
        if (v->slide == 15)
            volume_down(v);
        return 2;
    }
    if ((p & 15) == 15) {
        v->slide = p >> 4;
        volume_up(v);
        return 3;
    }
    if ((p >> 4) == 15) {
        v->slide = p & 15;
        volume_down(v);
        return 4;
    }
    return 0;
}
void fx_volume_slide(Voice *v) {
    trigger_note(v);
    if (v->param)
        v->slide_param = v->param;
    volume_command(v, volume_up, volume_down);
}

// Portamento scales the frequency on each tick.
void tick_fall(Voice *v) {
    v->frequency = v->frequency * FALL[v->porta] >> 16;
    update_frequency(v, v->frequency);
}
void tick_rise(Voice *v) {
    v->frequency = v->frequency * RISE[v->porta] >> 14;
    update_frequency(v, v->frequency);
}
// Exy uses fine (xF), extra fine (xE) or regular steps.
void fx_fall(Voice *v) {
    trigger_note(v);
    if (v->param)
        v->porta = v->param;
    u8 flags = v->flags;
    if (!(flags & 4))
        return;
    u8 p = v->porta;
    if ((p >> 4) == 15) {
        v->frequency = v->frequency * FALL[p & 15] >> 16;
        update_frequency(v, v->frequency);
    } else if ((p >> 4) == 14) {
        v->frequency = v->frequency * FALL_FINE[p & 15] >> 16;
        update_frequency(v, v->frequency);
    } else {
        v->tick = tick_fall;
        v->flags = flags | 1;
    }
}
void fx_rise(Voice *v) {
    trigger_note(v);
    if (v->param)
        v->porta = v->param;
    u8 flags = v->flags;
    if (!(flags & 4))
        return;
    u8 p = v->porta;
    if ((p >> 4) == 15) {
        v->frequency = v->frequency * RISE[p & 15] >> 14;
        update_frequency(v, v->frequency);
    } else if ((p >> 4) == 14) {
        v->frequency = v->frequency * RISE_FINE[p & 15] >> 15;
        update_frequency(v, v->frequency);
    } else {
        v->tick = tick_rise;
        v->flags = flags | 1;
    }
}
static void reach_target(Voice *v) {
    v->frequency = v->target;
    update_frequency(v, v->target);
    v->flags = (v->flags & ~8) & ~3;
}
void tick_glide_down(Voice *v) {
    tick_fall(v);
    if (v->frequency < v->target)
        reach_target(v);
}
void tick_glide_up(Voice *v) {
    tick_rise(v);
    if (v->frequency > v->target)
        reach_target(v);
}
// Gxx slides to the target without retriggering.
void fx_glide(Voice *v) {
    if (v->param)
        v->porta = v->param;
    u8 flags = v->flags;
    if (!(flags & 4))
        return;
    u8 row = v->row;
    if (row & 0x11) {
        if (v->note == 255)
            goto volume;
        v->target = NOTES[v->note];
        v->flags = flags | 8;
    } else if (!(flags & 8)) {
        goto volume;
    }
    v->tick = v->target > v->frequency ? tick_glide_up : tick_glide_down;
    v->flags |= 1;
volume:
    if (row & 0x44) {
        v->volume = v->row_volume;
        update_volume(v);
    }
}

// Vibrato uses a 64-step sine wave.
void tick_vibrato(Voice *v) {
    u8 pos = (v->vib_pos + v->vib_speed) & 63;
    v->vib_pos = pos;
    int depth = v->vib_depth * SINE[pos] >> 6;
    u32 f;
    if (depth < 0)
        f = v->frequency * FALL_FINE[-depth] >> 16;
    else
        f = v->frequency * RISE_FINE[depth] >> 15;
    update_frequency(v, f);
}
static void vibrato_params(Voice *v, u8 depth_scale) {
    if (v->row & 0x11)
        v->vib_pos = 0;
    u8 p = v->param;
    if (p & 15)
        v->vib_depth = (p & 15) * depth_scale;
    if (p >> 4)
        v->vib_speed = p >> 4;
    v->tick = tick_vibrato;
}
void fx_vibrato(Voice *v) {
    trigger_note(v);
    u8 flags = v->flags;
    if (!(flags & 4))
        return;
    vibrato_params(v, 4);
    v->flags = flags | 1;
    tick_vibrato(v);
}
void fx_fine_vibrato(Voice *v) {
    trigger_note(v);
    vibrato_params(v, 1);
    v->flags |= 1;
    tick_vibrato(v);
}
void tick_vibrato_down(Voice *v) {
    v->volume = (s8)(v->volume - v->slide);
    if (v->volume <= 0) {
        v->volume = 0;
        v->tick = tick_vibrato;
    }
    update_volume(v);
    tick_vibrato(v);
}
void tick_vibrato_up(Voice *v) {
    v->volume = (s8)(v->volume + v->slide);
    if (v->volume >= 64) {
        v->volume = 64;
        v->tick = tick_vibrato;
    }
    update_volume(v);
    tick_vibrato(v);
}
// Kxy combines vibrato and volume slide.
void fx_vibrato_volume(Voice *v) {
    trigger_note(v);
    if (v->param)
        v->slide_param = v->param;
    if (!(v->flags & 4))
        return;
    if (v->row & 0x11)
        v->vib_pos = 0;
    if (volume_command(v, tick_vibrato_up, tick_vibrato_down) >= 3)
        v->tick = tick_vibrato;
    v->flags |= 1;
    tick_vibrato(v);
}

// Portamento with volume slide.
static int glide_step(Voice *v, int rise, int keep_below) {
    if (rise)
        v->frequency = v->frequency * RISE[v->porta] >> 14;
    else
        v->frequency = v->frequency * FALL[v->porta] >> 16;
    update_frequency(v, v->frequency);
    int keep = keep_below ? v->frequency <= v->target : v->frequency >= v->target;
    if (keep)
        return 0;
    v->frequency = v->target;
    update_frequency(v, v->target);
    v->flags &= ~8;
    return 1;
}
static void slide_up_until(Voice *v) {
    v->volume = (s8)(v->volume + v->slide);
    if (v->volume >= 64) {
        v->volume = 64;
        v->tick = tick_glide_down;
    }
    update_volume(v);
}
static void slide_down_until(Voice *v) {
    v->volume = (s8)(v->volume - v->slide);
    if (v->volume <= 0) {
        v->volume = 0;
        v->tick = tick_glide_down;
    }
    update_volume(v);
}
void tick_rise_up(Voice *v) {
    if (glide_step(v, 1, 0)) {
        v->tick = volume_up;
        volume_up(v);
    } else
        slide_up_until(v);
}
void tick_fall_up(Voice *v) {
    if (glide_step(v, 0, 0)) {
        v->tick = volume_up;
        volume_up(v);
    } else
        slide_up_until(v);
}
void tick_rise_down(Voice *v) {
    if (glide_step(v, 1, 1)) {
        v->tick = volume_down;
        volume_down(v);
    } else
        slide_down_until(v);
}
void tick_fall_down(Voice *v) {
    if (glide_step(v, 0, 0)) {
        v->tick = volume_down;
        volume_down(v);
    } else
        slide_down_until(v);
}
// Lxy uses 08011ac8 for higher targets and 08011ad4 for lower ones.
static const Tick GLIDE_UP[3] = {tick_glide_up, tick_rise_up, tick_rise_down};
static const Tick GLIDE_DOWN[3] = {tick_glide_down, tick_fall_up, tick_fall_down};
void fx_glide_volume(Voice *v) {
    if (v->param)
        v->slide_param = v->param;
    if (!(v->flags & 4))
        return;
    if (v->row & 0x44) {
        v->volume = v->row_volume;
        update_volume(v);
    }
    int mode = 0;
    u8 p = v->slide_param;
    if ((p & 15) == 0) {
        v->slide = p >> 4;
        mode = 1;
        if (v->slide == 15)
            volume_up(v);
    } else if ((p >> 4) == 0) {
        v->slide = p;
        mode = 2;
        if (v->slide == 15)
            volume_down(v);
    } else if ((p & 15) == 15) {
        v->slide = p >> 4;
        volume_up(v);
    } else if ((p >> 4) == 15) {
        v->slide = p & 15;
        volume_down(v);
    }
    if (v->row & 0x11) {
        if (v->note == 255)
            return;
        v->target = NOTES[v->note];
        v->flags |= 8;
    } else if (!(v->flags & 8) && mode) {
        v->tick = mode == 1 ? volume_up : volume_down;
        v->flags |= 1;
    }
    v->tick = v->target > v->frequency ? GLIDE_UP[mode] : GLIDE_DOWN[mode];
    v->flags |= 1;
}

// Oxx starts at sample offset xx * 256.
void fx_offset(Voice *v) {
    trigger_note(v);
    if (v->row & 0x11) {
        v->channel->position = v->param << 22;
        v->channel->flags &= ~4;
    }
}
// Qxy retriggers every y ticks.
void tick_retrig(Voice *v) {
    if (--v->counter)
        return;
    v->channel->flags |= 5;
    v->counter = v->retrig & 15;
    v->flags = 4;
}
void fx_retrig(Voice *v) {
    trigger_note(v);
    if (v->param)
        v->retrig = v->param;
    v->tick = tick_retrig;
    v->counter = v->retrig & 15;
    v->flags = (v->flags & ~3) + 2;
}
// Delay the row by xx ticks.
void tick_delay(Voice *v) {
    if (--v->counter == 0)
        trigger_note(v);
}
void fx_delay(Voice *v) {
    v->counter = v->param;
    v->tick = tick_delay;
    v->flags = (v->flags & ~3) + 2;
}
void set_tempo(unsigned tempo);
void fx_tempo(Voice *v) {
    trigger_note(v);
    set_tempo(v->param);
}
void fx_panning(Voice *v) {
    trigger_note(v);
    v->pan = v->param;
    v->channel->pan = v->param;
    v->channel->flags |= 16;
}

// 0800a620  Samples per tick = 2.5 * rate / tempo.
void set_tempo(unsigned tempo) {
    PLAYER->tempo = tempo;
    u32 rate = RATE;
    PLAYER->tick_samples = (rate * 2 + (rate >> 1)) / tempo;
}
// 0800a638  Mode 1 runs on the first tick only. Modes 2 and 3 run on every tick.
void run_tick(Voice *v) {
    u8 flags = v->flags;
    unsigned mode = flags & 3;
    if (!mode)
        return;
    if (mode == 1 && !(flags & 4))
        return;
    v->tick(v);
}
// Command table at 0818cdf8.
static const Tick EFFECTS[32] = {
    trigger_note, fx_speed,          fx_jump,         trigger_note, fx_volume_slide,
    fx_fall,      fx_rise,           fx_glide,        fx_vibrato,   trigger_note,
    trigger_note, fx_vibrato_volume, fx_glide_volume, trigger_note, trigger_note,
    fx_offset,    trigger_note,      fx_retrig,       trigger_note, trigger_note,
    fx_tempo,     fx_fine_vibrato,   trigger_note,    trigger_note, fx_panning,
    trigger_note, trigger_note,      fx_delay,        trigger_note, trigger_note,
    trigger_note, trigger_note,
};
// 0800a652  Start a row for one voice.
void start_row(Voice *v) {
    v->flags &= ~3;
    if (v->flags & 4) {
        Channel *c = v->channel;
        if (c->frequency != v->frequency)
            update_frequency(v, v->frequency);
    }
    u8 row = v->row;
    if (row)
        EFFECTS[row & 0x88 ? v->effect : 0](v);
}
// 0800a692  Low nibble selects the voice. High nibble selects a new, previous or indexed mask.
void read_row(void) {
    volatile Player *p = PLAYER;
    if (++p->row_tick >= p->row_length) {
        short order = ++p->order;
        const Song *song = p->song;
        if (song->orders[order] == 255)
            p->order = 0;
        const u8 *pattern = song->patterns[song->orders[p->order]];
        p->row_tick = 0;
        p->row_length = *pattern;
        p->cursor = pattern + 1;
    }
    for (int i = 0; i < 15; i++)
        VOICES[i].row = 0;
    for (;;) {
        const u8 *c = p->cursor;
        u8 b = *c++;
        p->cursor = c;
        if (!b)
            return;
        Voice *v = &VOICES[(b & 15) - 1];
        unsigned mode = b >> 4;
        if (mode == 0) {
            u8 m = *c++;
            p->cursor = c;
            v->last_row = m;
            v->row = m;
        } else if (mode == 1) {
            v->row = v->last_row;
        } else {
            v->row = ROW_MODES[mode];
        }
        u8 row = v->row;
        if (row & 1) {
            c = p->cursor;
            v->note = *c++;
            p->cursor = c;
        }
        if (row & 2) {
            c = p->cursor;
            v->instrument = *c++;
            p->cursor = c;
        }
        if (row & 4) {
            c = p->cursor;
            v->row_volume = *c++;
            p->cursor = c;
        }
        if (row & 8) {
            c = p->cursor;
            v->effect = *c++;
            v->param = *c++;
            p->cursor = c;
        }
    }
}
void update_channel(Channel *c);
// 0800a772  Advance one tick before updating channels.
void sequencer_tick(void) {
    if (--PLAYER->countdown == 0) {
        read_row();
        for (int i = 0; i < 15; i++)
            start_row(&VOICES[i]);
        PLAYER->countdown = PLAYER->speed;
    } else {
        for (int i = 0; i < 15; i++)
            run_tick(&VOICES[i]);
    }
    for (int i = 0; i < 15; i++)
        update_channel(&CHANNELS[i]);
}
void mix_channel(Channel *c, int *buffer, int count);
#define MIX_CHANNEL(c, buf, n) mix_channel(c, (int *)(buf), n)
void mix_music(u32 buffer, int count) {
    for (int i = 0; i < 15; i++)
        MIX_CHANNEL(&CHANNELS[i], buffer, count);
}
// 0800a7fa  Interleave ticks while filling the frame buffer.
void render_music(void) {
    if (PLAYER->playing != 1)
        return;
    int count = FRAME_SAMPLES;
    u32 buffer = MIX_BUFFER;
    for (;;) {
        u16 remaining = PLAYER->remaining;
        if (remaining >= count) {
            for (int i = 0; i < 15; i++)
                MIX_CHANNEL(&CHANNELS[i], buffer, count);
            PLAYER->remaining -= count;
            return;
        }
        if (remaining) {
            for (int i = 0; i < 15; i++)
                MIX_CHANNEL(&CHANNELS[i], buffer, remaining);
            remaining = PLAYER->remaining;
            buffer += remaining * 8;
            count -= remaining;
        }
        sequencer_tick();
        PLAYER->remaining = PLAYER->tick_samples;
    }
}
void stop_music(void) { PLAYER->playing = 0; }
void reset_voices(void) {
    for (int i = 0; i < 15; i++) {
        Voice *v = &VOICES[i];
        v->flags = 0;
        v->pad2 = 0;
        v->row = 0;
        v->channel = &CHANNELS[i];
        CHANNELS[i].flags = 0;
        CHANNELS[i].voice = v;
    }
}
void start_music(const Song *song) {
    volatile Player *p = PLAYER;
    p->row_length = 1;
    p->countdown = 1;
    p->row_tick = 0;
    p->song = song;
    p->speed = song->speed;
    p->order = -1;
    reset_voices();
    set_tempo(song->tempo);
    p->playing = 1;
}
void play_music(const Song *song) {
    if (PLAYER->song != song)
        start_music(song);
}

// 0800a9f4  Prepare a channel for mixing.
void update_channel(Channel *c) {
    u8 flags = c->flags;
    if (!(flags & 1))
        return;
    if (flags & 16) {
        int level = c->master * c->volume, pan = c->pan;
        u8 left = (64 - pan) * level >> 10, right = (pan + 64) * level >> 10;
        c->left = left;
        c->right = right;
        if (!(left | right))
            c->mixer = MIX_SILENT;
        else if (!left) {
            c->left = right;
            c->right = 1;
            c->mixer = MIX_MONO;
        } else if (!right)
            c->mixer = MIX_MONO;
        else if (left == right)
            c->mixer = MIX_CENTER;
        else
            c->mixer = MIX_STEREO;
    }
    if (flags & 8) {
        const Sample *s = c->sample;
        c->data = s->data;
        c->loop_start = s->loop_start << 14;
        c->loop_end = s->loop_end << 14;
        c->rate = s->rate;
        c->mode = s->flags;
    }
    if (flags & 4) {
        c->position = 0;
        c->mode &= ~4;
    }
    if (flags & 2) {
        u32 delta = ((c->frequency * c->rate >> 14) * STEP_SCALE + 0x7ff) >> 12;
        c->delta = delta;
        c->step = c->mode & 4 ? -(int)delta : (int)delta;
    }
    c->flags = 1;
}
// 0800ac38  Start sample playback.
void start_channel(Channel *c, const Sample *s, unsigned volume, unsigned pan) {
    c->sample = s;
    c->frequency = 0x4000;
    c->volume = volume;
    c->pan = pan;
    c->flags = 31;
}

// DMA2 advances played by 16 bytes. Both cursors wrap at 1024.
typedef struct {
    u8 music_level, sound_level;
    u16 rate;
    short frame;
    u16 pad;
    u32 played, mixed, scale, busy;
    void (*clip)(u8 *left, u8 *right, int *mix, int count);
} Mixer;
_Static_assert(sizeof(Mixer) == 28, "mixer");
#define MIXER ((volatile Mixer *)0x03003d28)
#define SOUNDS ((Channel *)0x0203f400)
#define LEFT ((u8 *)0x0203f800)
#define RIGHT ((u8 *)0x0203fc00)
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))
#define HANDLERS ((void (*volatile *)(void))0x03003b84)

static int bios_div(int a, int b) {
    register int r0 __asm__("r0") = a;
    register int r1 __asm__("r1") = b;
    __asm__ volatile("svc 6" : "+r"(r0), "+r"(r1) : : "r3");
    return r0;
}
typedef void (*Mix)(Channel *, int *, int);
// Round up to reach the boundary.
static int samples_to(Channel *c, int distance) {
    return bios_div(distance + (int)c->delta - 1, c->delta);
}

// 0800aaba  Forward loops wrap. Mode 3 reverses at each end. One-shot samples release the voice.
void mix_channel(Channel *c, int *buffer, int count) {
    if (!(c->flags & 1))
        return;
    if (!(c->mode & 1)) {
        int position = c->position, end = position + c->step * count;
        if (c->loop_end > end) {
            ((Mix)c->mixer)(c, buffer, count);
            c->position = end;
            return;
        }
        ((Mix)c->mixer)(c, buffer, samples_to(c, c->loop_end - position));
        c->flags = 0;
        if (c->voice)
            c->voice->flags &= ~4;
        return;
    }
    if (!(c->mode & 2)) {
        do {
            int position = c->position, end = position + c->step * count;
            if (c->loop_end > end) {
                ((Mix)c->mixer)(c, buffer, count);
                c->position = end;
                return;
            }
            int n = samples_to(c, c->loop_end - position);
            int next = c->position + c->delta * n - (c->loop_end - c->loop_start);
            ((Mix)c->mixer)(c, buffer, n);
            buffer += n * 2;
            count -= n;
            c->position = next;
        } while (count > 0);
        return;
    }
    do {
        int position = c->position, end = position + c->step * count, n, next;
        if (c->mode & 4) {
            if (c->loop_start <= end) {
                ((Mix)c->mixer)(c, buffer, count);
                c->position = end;
                return;
            }
            n = samples_to(c, position - c->loop_start);
            next = c->loop_start * 2 - c->position - c->delta * n;
        } else {
            if (c->loop_end > end) {
                ((Mix)c->mixer)(c, buffer, count);
                c->position = end;
                return;
            }
            n = samples_to(c, c->loop_end - position);
            next = c->loop_end * 2 - c->position - c->delta * n;
        }
        ((Mix)c->mixer)(c, buffer, n);
        buffer += n * 2;
        count -= n;
        c->position = next;
        c->mode ^= 4;
        c->step = c->mode & 4 ? -(int)c->delta : (int)c->delta;
    } while (count > 0);
}

extern const u32 mix_side[42], mix_center[53], mix_stereo[49], clip_output[37];
void dma2_interrupt(void);
static void dma3(const void *src, void *dst, u32 control) {
    REG32(0x040000d4) = (u32)src;
    REG32(0x040000d8) = (u32)dst;
    REG16(0x040000dc) = control;
    REG16(0x040000de) = control >> 16;
}
#define IWRAM_MIXERS 0x03003d44
// 0800aca2  Timer 0 clocks DMA1 (left) and DMA2 (right).
void init_audio(unsigned rate) {
    volatile Mixer *m = MIXER;
    m->played = 0;
    rate = (u16)rate;
    m->mixed = 0;
    m->rate = rate;
    m->busy = 0;
    u32 scale = (rate + 0x3ffffff) / rate;
    m->scale = scale;
    for (int i = 0; i < 15; i++)
        CHANNELS[i].voice = &VOICES[i];
    REG16(0x04000084) = 0x80;
    REG16(0x04000082) = 0x9a0e;
    REG32(0x040000bc) = (u32)LEFT;
    REG32(0x040000c0) = 0x040000a0;
    REG16(0x040000c4) = 4;
    REG16(0x040000c6) = 0xb660;
    REG32(0x040000c8) = (u32)(RIGHT + 512);
    REG32(0x040000cc) = 0x040000a4;
    REG16(0x040000d0) = 4;
    REG16(0x040000d2) = 0xf660;
    REG16(0x04000080) = 0;
    dma3(mix_side, (void *)IWRAM_MIXERS, 0x84000000 | 42);
    dma3(mix_center, (void *)(IWRAM_MIXERS + 168), 0x84000000 | 53);
    dma3(mix_stereo, (void *)(IWRAM_MIXERS + 380), 0x84000000 | 49);
    dma3(clip_output, (void *)(IWRAM_MIXERS + 576), 0x84000000 | 37);
    m->clip = (void *)(IWRAM_MIXERS + 576);
    *(volatile u32 *)0x03004cb8 = 0;
    dma3((void *)0x03004cb8, VOICES, 0x85000000 | 0x477);
    HANDLERS[10] = dma2_interrupt;
    REG16(0x04000200) |= 0x400;
    REG16(0x04000100) = -(scale + 3) >> 2;
    REG16(0x04000102) = 0x80;
    m->music_level = 4;
    for (int i = 0; i < 15; i++) {
        CHANNELS[i].master = 4;
        CHANNELS[i].flags |= 16;
    }
    m->sound_level = 8;
    for (int i = 0; i < 16; i++) {
        SOUNDS[i].master = 8;
        SOUNDS[i].flags |= 16;
    }
}

// The right buffer and its DMA restart are half a buffer out of phase.
static void clip_at(volatile Mixer *m, int at, int *mix, int count) {
    m->clip(LEFT + (at & 1023), RIGHT + ((at + 512) & 1023), mix, count);
}
// 0800ae0c  Mix up to 256 samples per pass. Leave gaps of 64 samples or less alone.
void mix_frame(void) {
    volatile Mixer *m = MIXER;
    m->busy = 1;
    u32 played = m->played;
    int at = m->mixed, missing = (played - at) & 1023;
    if (missing > 64) {
        m->mixed = played;
        for (int i = 0; i < 16; i++)
            update_channel(&SOUNDS[i]);
        do {
            short frame = missing;
            m->frame = frame;
            if (frame > 256)
                m->frame = 256;
            render_music();
            for (int i = 0; i < 16; i++)
                mix_channel(&SOUNDS[i], (int *)MIX_BUFFER, m->frame);
            int count = m->frame, limit = at < 512 ? 512 : 1024;
            if (at + count > limit) {
                int first = limit - at;
                clip_at(m, at, (int *)MIX_BUFFER, first);
                clip_at(m, limit, (int *)MIX_BUFFER + first * 2, at + count - limit);
            } else
                clip_at(m, at, (int *)MIX_BUFFER, count);
            count = m->frame;
            at = (at + count) & 1023;
            missing -= count;
        } while (missing);
    }
    m->busy = 0;
}

// 0800b022  Active effect channels.
int count_sounds(void) {
    int n = 0;
    for (int i = 0; i < 16; i++)
        if (SOUNDS[i].flags & 1)
            n++;
    return n;
}
// 0800b03c  Save and mute 16 effect channels, then restore at the current volume.
void save_sounds(Channel *copy) {
    dma3(SOUNDS, copy, 0x84000000 | 256);
    for (int i = 0; i < 16; i++)
        SOUNDS[i].flags &= ~1;
}
void restore_sounds(Channel *copy) {
    u8 level = MIXER->sound_level;
    for (int i = 0; i < 16; i++) {
        copy[i].master = level;
        copy[i].flags |= 16;
    }
    dma3(copy, SOUNDS, 0x84000000 | 256);
}
