// Interrupts, frame timing and display reset.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef struct {
    u32 source, target;
    u16 count, control;
} Dma;
#define DMA3 ((volatile Dma *)0x040000d4)
#define REG16(a) (*(volatile u16 *)(a))
typedef struct {
    short left, top, right, bottom;
} Rect;

void dma_fill_words(volatile Dma *dma, u32 dst, u32 value, u32 bytes);

// Shared with the ARM dispatcher at 03003bbc.
typedef struct {
    u8 load;
    u8 pad;
    short flags;
} Irq;
#define IRQ ((volatile Irq *)0x03003b80)
// Fourteen interrupt vectors at 03003b84.
#define HANDLERS 0x03003b84

// 08009b38  Reset affine matrices and hide all 128 objects.
void reset_affine(void) {
    volatile u16 *oam = (volatile u16 *)0x07000000;
    for (int i = 0; i < 32; i++) {
        volatile u16 *p = oam + 16 * i;
        p[3] = 0x100;
        p[11] = 0;
        p[7] = 0;
        p[15] = 0x100;
    }
    for (int i = 0; i < 128; i++) {
        oam[4 * i] = 0x200;
        oam[4 * i + 1] = 0;
        oam[4 * i + 2] = 0;
    }
}

// 08009ba4  Clear background palette and 96 KiB of VRAM.
void clear_video(void) {
    *(volatile u16 *)0x03004cb4 = 0;
    DMA3->source = 0x03004cb4;
    DMA3->target = 0x05000000;
    DMA3->count = 256;
    DMA3->control = 0x8100;
    dma_fill_words(DMA3, 0x06000000, 0, 0x18000);
    *(volatile u32 *)0x03004cb8 = 0;
    DMA3->source = 0x03004cb8;
    DMA3->target = 0x0202be24;
    DMA3->count = 256;
    DMA3->control = 0x8500;
    reset_affine();
}

// 08009bf8  Expand each edge by n.
void grow_rect(Rect *dst, const Rect *src, int n) {
    u16 left = src->left, top = src->top, right = src->right, bottom = src->bottom;
    dst->left = left - n;
    dst->top = top - n;
    dst->right = right + n;
    dst->bottom = bottom + n;
}

// 08009c18  Default interrupt handler.
void ignore_interrupt(void) {}

// 08009c1a  Copy the ARM dispatcher and install Thumb handlers.
extern const u8 dispatch_irq[];
void init_interrupts(void) {
    DMA3->source = (u32)dispatch_irq;
    DMA3->target = 0x03003bbc;
    DMA3->count = 79;
    DMA3->control = 0x8400;
    *(volatile u32 *)0x03004cb8 = (u32)ignore_interrupt;
    DMA3->source = 0x03004cb8;
    DMA3->target = HANDLERS;
    DMA3->count = 14;
    DMA3->control = 0x8500;
    *(volatile u32 *)0x03007ffc = 0x03003bbc;
    REG16(0x04000200) = 0x2000;
    REG16(0x04000208) = 1;
    REG16(0x04000004) = 8;
}

// 08009c62  Bit zero requests frame timing.
void wait_frame(unsigned mask) {
    if (mask & 1) {
        if (IRQ->flags & 1) {
            IRQ->load = 100;
        } else {
            int line = *(volatile u8 *)0x04000006 - 160;
            if (line < 0)
                line += 227;
            IRQ->load = (line * 0x70e4) >> 16;
        }
    }
    IRQ->flags = 0;
    do {
        __asm__ volatile("svc 2" ::: "r0", "r1", "r2", "r3", "memory");
    } while (!(IRQ->flags & mask));
    IRQ->flags = (mask & (u16)IRQ->flags) ^ (u16)IRQ->flags;
}

// 0800adce  Timer 0 and audio shutdown.
void stop_sound_timer(void) {
    wait_frame(0x400);
    REG16(0x04000102) = 0;
}
void start_sound_timer(void) { REG16(0x04000102) = 0x80; }
void shutdown_sound(void) {
    REG16(0x04000200) |= 0x400;
    wait_frame(0x400);
    REG16(0x04000102) = 0;
    REG16(0x040000c6) = 0;
    REG16(0x040000d2) = 0;
    REG16(0x04000084) = 0;
}

// 0800af9a  Sixteen 64-byte effect channels at 0203f400.
#define SLOT(i) ((u8 *)(0x0203f400 + (i) * 64))
void stop_effects(void) {
    for (int i = 0; i < 16; i++)
        SLOT(i)[12] &= ~1;
}
u8 *play_effect(const void *data, unsigned volume, unsigned param) {
    for (int i = 0; i < 16; i++) {
        u8 *slot = SLOT(i);
        if (slot[12] & 1)
            continue;
        *(const void **)(slot + 36) = data;
        *(u32 *)(slot + 44) = 0x4000;
        slot[16] = volume;
        slot[17] = param;
        slot[12] = 31;
        return slot;
    }
    return 0;
}

// 0800deb0  Reset key combination invokes BIOS SoftReset.
void soft_reset(void) {
    shutdown_sound();
    REG16(0x04000208) = 0;
    __asm__ volatile("swi 0" ::: "memory");
}
