#include "runtime.h"
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(change_scene);
LINKED_ROUTINE(clear_video);
LINKED_ROUTINE(matches_key_sequence);
LINKED_ROUTINE(queue_effect);
LINKED_ROUTINE(run_scene);
// FLIC video decoder for FLI and FLC streams.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed char s8;
typedef short s16;
#define CALL(address, type) ((type)((address) | 1u))
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))
#define FRAMES (*(volatile u32 *)0x03003b68)
#define PRESSED (*(volatile u16 *)0x03003d10)
#define KEY_A 1
// Little-endian input fields may be unaligned.
#define LE16(p) ((p)[0] | (p)[1] << 8)
#define LE32(p) ((u32)((p)[0] | (p)[1] << 8 | (p)[2] << 16 | (p)[3] << 24))

typedef struct {
    u32 unused;
    u16 width, height;
    u32 size;
    u16 frames, frame; // Frame count and current frame (zero before playback)
    u16 kind, depth;   // 1 for FLI or 2 for FLC, both 8 bpp
    u32 delay;         // Frame duration in sixteenths of a display frame
    u32 shown_at;      // Last display time scaled by 16
    u16 new_palette, unused2;
    u8 *palette; // 256 three-byte colors
    const u8 *first, *current, *loop;
    u8 *pixels;
    const u8 *start;
} Flic;
_Static_assert(sizeof(Flic) == 56, "Flic");
#define FLIC ((Flic *)0x03000820)
#define PIXELS 0x0202c224
#define PALETTE 0x02035824
#define ZERO (*(volatile u16 *)0x03004cb4)

typedef volatile struct {
    u32 source, target;
    u16 count, control;
} Dma;
#define DMA3 ((Dma *)0x040000d4)

static void dma(u32 source, u32 target, u16 count, u16 control) {
    DMA3->source = source;
    DMA3->target = target;
    DMA3->count = count;
    DMA3->control = control;
}

// 08004430  Parse the 128-byte header.
int flic_open(Flic *flic, const u8 *data, int mode) {
    ZERO = 0;
    dma(0x03004cb4, (u32)flic, 28, 0x8100);
    if (mode != 1 && mode != 2)
        return 0;
    unsigned magic = LE16(data + 4);
    if (magic != 0xaf11 && magic != 0xaf12)
        return 0;
    unsigned width = LE16(data + 8);
    flic->width = width;
    unsigned height = LE16(data + 10);
    flic->height = height;
    flic->size = width * height;
    flic->frames = LE16(data + 6);
    flic->kind = LE16(data + 4) == 0xaf11 ? 1 : 2;
    flic->depth = 8;
    if (flic->kind == 1) {
        // FLI speed uses units of 1/70 second.
        unsigned speed = LE16(data + 16);
        flic->delay = (u32)unsigned_divmod(70, speed ? 1000 * speed : 1000);
    } else {
        flic->delay = LE16(data + 16);
    }
    flic->start = data + 128;
    flic->first = data + 128;
    flic->current = data + 128;
    flic->loop = data + 128;
    return 1;
}

// 080044e8  COLOR_256 and COLOR_64 palette packets.
static void set_palette(Flic *flic, const u8 *chunk, int shift) {
    unsigned packets = LE16(chunk);
    const u8 *p = chunk + 2;
    unsigned index = 0;
    while (packets--) {
        index += *p++;
        unsigned count = *p++;
        if (!count)
            count = 256;
        while (count--) {
            flic->palette[index * 3] = *p++ << shift;
            flic->palette[index * 3 + 1] = *p++ << shift;
            flic->palette[index * 3 + 2] = *p++ << shift;
            index++;
        }
    }
    flic->new_palette = 1;
}
void flic_palette256(Flic *flic, const u8 *chunk) { set_palette(flic, chunk, 0); }
void flic_palette64(Flic *flic, const u8 *chunk) { set_palette(flic, chunk, 2); }

// 080045a2  DELTA_FLC updates changed lines in pixel pairs.
void flic_delta_flc(Flic *flic, const u8 *chunk) {
    u8 *line = flic->pixels;
    unsigned lines = LE16(chunk);
    const u8 *p = chunk + 2;
    while (lines--) {
        s16 word = LE16(p);
        p += 2;
        while ((u16)word >> 14) {
            if ((u16)word >> 14 == 3)
                line -= flic->width * word; // Skipped lines
            else if (word < 0)
                line[flic->width - 1] = word; // Last pixel
            word = LE16(p);
            p += 2;
        }
        u8 *pixel = line;
        for (int packet = word; packet; packet--) {
            pixel += *p++;
            int count = (s8)*p++;
            if (count >= 0) {
                while (count--) {
                    *pixel++ = *p++;
                    *pixel++ = *p++;
                }
            } else {
                u8 a = p[0], b = p[1];
                p += 2;
                do {
                    *pixel++ = a;
                    *pixel++ = b;
                } while (++count);
            }
        }
        line += flic->width;
    }
}

// 08004676  DELTA_FLI chunk.
void flic_delta_fli(Flic *flic, const u8 *chunk) {
    unsigned skip = LE16(chunk);
    unsigned lines = LE16(chunk + 2);
    const u8 *p = chunk + 4;
    u8 *line = flic->pixels + flic->width * skip;
    while (lines--) {
        unsigned packets = *p++;
        u8 *pixel = line;
        while (packets--) {
            pixel += *p++;
            int count = (s8)*p++;
            if (count >= 0) {
                unsigned n = count; // Zero would cause 2^32 iterations
                do
                    *pixel++ = *p++;
                while (--n);
            } else {
                u8 value = *p++;
                do
                    *pixel++ = value;
                while (++count);
            }
        }
        line += flic->width;
    }
}

// 080046ea  BYTE_RUN encodes a full frame with run lengths.
void flic_byte_run(Flic *flic, const u8 *chunk) {
    unsigned lines = flic->height;
    u8 *pixel = flic->pixels;
    const u8 *p = chunk;
    while (lines--) {
        unsigned packets = *p++;
        while (packets--) {
            int count = (s8)*p++;
            if (count < 0) {
                do
                    *pixel++ = *p++;
                while (++count);
            } else {
                u8 value = *p++;
                while (count--)
                    *pixel++ = value;
            }
        }
    }
}

// 08004734  Decode the next frame when due.
int flic_next_frame(Flic *flic, int force) {
    int shown = 1;
    if (force != 1 && flic->frame && FRAMES * 16 < flic->shown_at + flic->delay)
        return 0;
    if (flic->frame >= flic->frames) {
        flic->frame = 1;
        flic->current = flic->loop;
    } else {
        flic->frame++;
    }
    const u8 *frame = flic->current;
    if (LE16(frame + 4) == 0xf100) { // Skip the prefix chunk
        frame += LE32(frame);
        flic->current = frame;
    }
    if (LE16(frame + 4) == 0xf1fa) {
        const u8 *chunk = frame + 16;
        for (int i = 0; i < LE16(frame + 6); i++) {
            const u8 *data = chunk + 6;
            switch (LE16(chunk + 4)) {
            case 4:
                flic_palette256(flic, data);
                break;
            case 7:
                flic_delta_flc(flic, data);
                break;
            case 11:
                flic_palette64(flic, data);
                break;
            case 12:
                flic_delta_fli(flic, data);
                break;
            case 13: // BLACK
                ZERO = 0;
                dma(0x03004cb4, (u32)flic->pixels, flic->size >> 1, 0x8100);
                break;
            case 15:
                flic_byte_run(flic, data);
                break;
            case 16: // FLI_COPY
                dma((u32)data, (u32)flic->pixels, flic->size >> 1, 0x8000);
                break;
            }
            chunk += LE32(chunk);
        }
    } else {
        shown = 0;
    }
    flic->current = flic->current + LE32(frame);
    flic->shown_at = FRAMES * 16;
    return shown;
}

// 080048b0  Clear the frame buffer.
void flic_clear(Flic *flic) {
    ZERO = 0;
    dma(0x03004cb4, (u32)flic->pixels, flic->width * flic->height >> 1, 0x8100);
}
// 080048d0  Rewind the stream.
void flic_rewind(Flic *flic) {
    flic->current = flic->first;
    flic->frame = 0;
}

// Playback scene at 03000814.
typedef struct {
    const int *table;
    void *next; // Next scene or zero to resume the script
    u8 page;
} VideoScene;

// 080048e8  Scale BG2 to fill the screen. The cartridge test restores the original two bytes.
void enter_video(VideoScene *scene) {
    LINK(clear_video, void (*)(void))();
    REG16(0x04000000) = 0x0404;
    scene->page = 0;
    REG32(0x04000028) = 0;
    REG32(0x0400002c) = 0;
    REG16(0x04000020) = FLIC->width * 274 >> 8;
    REG16(0x04000022) = 0;
    REG16(0x04000024) = 0;
    REG16(0x04000026) = FLIC->height * 410 >> 8;
    REG16(0x04000050) = 0;
    volatile u8 *probe = (volatile u8 *)(u32) * (volatile u16 *)ROM_ADDR(rom_08011141);
    u8 saved[2] = {probe[0], probe[1]};
    int i;
    for (i = 0; i < 5; i++) {
        u8 a = 62 * i ^ 0x9c, b = 227 * i + 37;
        probe[0] = a;
        probe[1] = b;
        if (probe[0] != a || probe[1] != b)
            break;
    }
    if (i == 5)
        *(volatile u32 *)(*(const u32 *)ROM_ADDR(rom_086f50e4) + 7) = 0x03000104;
    probe[0] = saved[0];
    probe[1] = saved[1];
}

// 08004982  Update the palette if needed and flip the hidden page into view.
void draw_video(VideoScene *scene) {
    Flic *flic = FLIC;
    if (flic->frame >= flic->frames)
        return;
    if (!flic_next_frame(flic, 0))
        return;
    if (flic->new_palette) {
        volatile u16 colors[256];
        const u8 *rgb = (const u8 *)PALETTE;
        for (int i = 0; i < 256; i++)
            colors[i] = rgb[3 * i] >> 3 | (rgb[3 * i + 1] >> 3) << 5 | (rgb[3 * i + 2] >> 3) << 10;
        dma((u32)colors, 0x05000000, 256, 0x8000);
    }
    u32 page = scene->page ? 0x06000000 : 0x0600a000;
    unsigned width = flic->width;
    int height = flic->height;
    for (int y = 0; y < height; y++)
        dma(PIXELS + width * y, page + 240 * y, width >> 1, 0x8000);
    REG16(0x04000000) = scene->page ? 0x0404 : 0x0414;
    scene->page ^= 1;
}

// 08004a4a  A skips playback. With a successor scene the clip loops until A.
int video_input(VideoScene *scene) {
    if (LINK(matches_key_sequence, int (*)(u32, u32))(6, ROM_ADDR(rom_08011142))) {
        LINK(queue_effect, void (*)(u32))(7);
        REG32(0x03000c14) = 1;
        return 0;
    }
    if (PRESSED & KEY_A || (!scene->next && FLIC->frame >= FLIC->frames)) {
        if (!scene->next)
            return 1;
        LINK(clear_video, void (*)(void))();
        LINK(change_scene, void (*)(void *))(scene->next);
    }
    return 0;
}

// 08004a9a  Script entry point for scene 03000814.
void play_video(VideoScene *scene, const u8 *data, void *next) {
    scene->next = next;
    flic_open(FLIC, data, 2);
    FLIC->pixels = (u8 *)PIXELS;
    FLIC->palette = (u8 *)PALETTE;
    if (scene->next)
        LINK(change_scene, void (*)(void *))(scene);
    else
        LINK(run_scene, void (*)(void *))(scene);
}
