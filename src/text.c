// Text windows, borders, dialogue and decompression.
#include "maps.h"
#include "text.h"
#include "save.h"
#include <stdarg.h>
#include "link.h"
#include "rom.h"
LINKED_ROUTINE(change_scene);
LINKED_ROUTINE(matches_key_sequence);
LINKED_ROUTINE(mix_frame);
LINKED_ROUTINE(queue_effect);
LINKED_ROUTINE(run_commands);
LINKED_ROUTINE(wait_frame);
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef struct {
    u32 source, target;
    u16 count, control;
} Dma;
#define DMA3 ((volatile Dma *)0x040000d4)
#define CALL(addr, type) ((type)((addr) | 1u))
#define PRESSED (*(volatile u16 *)0x03003d10)
#define HELD (*(volatile u16 *)0x03003d0e)
#define OPTIONS ((const u8 *)0x03000020)
typedef void (*Action)(int);

typedef struct {
    short x, y;
} Point;
typedef TextRect Rect;
// A 32 by 32 tile map uses eight-pixel cells.
struct TextWindow {
    u8 palette, reserved;
    short left, top, right, bottom, x, y;
    u16 pad;
    u32 destination;
    const u8 *text;
    int lines;
    s8 delay;
    u8 pad2[3];
    int full;
    u16 tiles[1024];
};
_Static_assert(__builtin_offsetof(TextWindow, text) == 20, "text");
_Static_assert(__builtin_offsetof(TextWindow, delay) == 28, "delay");
_Static_assert(__builtin_offsetof(TextWindow, tiles) == 36, "tiles");
// Palette, compressed data and decoding flags.
typedef struct {
    const void *data;
    u8 flags;
} Packed;
typedef struct {
    u8 x, y, id;
} MenuItem;
typedef struct {
    int count;
    const MenuItem *items[];
} Menu;
#define FONT ((const Graphic *)ROM_ADDR(rom_0815b340))
#define SPEEDS ((const int *)ROM_ADDR(rom_08011394))
#define BUFFERS ((void *const *)ROM_ADDR(rom_080113a0))
// Language order is English, French, German, Italian and Spanish.
#define STRINGS ((const u8 *const *const *)ROM_ADDR(rom_085ea164))

void dma_copy_words(volatile Dma *dma, u32 dst, u32 src, u32 bytes);

void submit_tiles(TextWindow *w) {
    DMA3->source = (u32)w->tiles;
    DMA3->target = w->destination;
    DMA3->count = 1024;
    DMA3->control = 0x8000;
}
void clear_tiles(TextWindow *w) {
    DMA3->target = (u32)w->tiles;
    *(volatile u16 *)0x03004cb4 = (u16)(w->palette << 12);
    DMA3->source = 0x03004cb4;
    DMA3->count = 1024;
    DMA3->control = 0x8100;
    w->x = w->left;
    w->y = w->top;
}
void reset_tiles(TextWindow *w) {
    clear_tiles(w);
    submit_tiles(w);
}
static void next_line(TextWindow *w) {
    w->x = w->left;
    w->y++;
    if (--w->lines == 0)
        w->full = 1;
}
void draw_glyph(TextWindow *w, unsigned ch) {
    w->tiles[32 * w->y + w->x] = (w->palette << 12) + ch - 30;
    if (++w->x >= w->right)
        next_line(w);
}
void draw_text(TextWindow *w, const u8 *s) {
    for (; *s; s++) {
        if (*s == '\n')
            next_line(w);
        else
            draw_glyph(w, *s);
    }
}

// 08008f5e  Load the font palette and glyphs before clearing the tile map.
void open_window(TextWindow *w, u32 destination, void *chars, unsigned palette, const Rect *r) {
    w->destination = destination;
    w->palette = palette;
    w->left = r->left;
    w->top = r->top;
    w->right = r->right;
    w->bottom = r->bottom;
    DMA3->source = (u32)FONT->palette;
    DMA3->target = 0x05000000 + w->palette * 32;
    DMA3->count = 16;
    DMA3->control = 0x8000;
    DMA3->source = (u32)unpack_graphic(FONT);
    DMA3->target = (u32)chars;
    DMA3->count = 0x980;
    DMA3->control = 0x8000;
    clear_tiles(w);
}

// 0800905e  Only digits 1 through 8 increase the width.
static void emit(TextWindow *w, s8 *buf, int n, int width, int pad) {
    if (width && n < width)
        while (n < width)
            buf[n++] = (s8)pad;
    while (n)
        draw_glyph(w, buf[--n]);
}
void window_printf(TextWindow *w, const char *format, ...) {
    static const char hex[] = "0123456789ABCDEF";
    va_list ap;
    va_start(ap, format);
    for (const u8 *p = (const u8 *)format; *p; p++) {
        if (*p == '\n') {
            next_line(w);
            continue;
        }
        if (*p != '%') {
            draw_glyph(w, *p);
            continue;
        }
        int width = 0, pad = ' ';
        for (;;) {
            unsigned c = *++p;
            if (c == 0)
                goto done;
            if (c == '0') {
                pad = '0';
                continue;
            }
            if (c >= '1' && c <= '8') {
                width = width * 10 + c - '0';
                continue;
            }
            s8 buf[16];
            int n = 0;
            switch (c) {
            case 'd': {
                int v = va_arg(ap, int), negative = 0;
                if (v < 0) {
                    negative = 1;
                    v = (int)(0u - (u32)v);
                }
                while (v >= 10) {
                    buf[n++] = v % 10 + '0';
                    v /= 10;
                }
                buf[n++] = v + '0';
                if (negative)
                    buf[n++] = '-';
                emit(w, buf, n, width, pad);
                break;
            }
            case 'p':
                width = 8;
                pad = '0';
                // fallthrough
            case 'x': {
                u32 v = va_arg(ap, u32);
                do {
                    buf[n++] = hex[v & 15];
                    v >>= 4;
                } while (v);
                emit(w, buf, n, width, pad);
                break;
            }
            case 's': {
                const u8 *s = va_arg(ap, const u8 *);
                if (!s)
                    draw_text(w, (const u8 *)"<null>");
                else if (!width)
                    draw_text(w, s);
                else
                    while (*s && width--)
                        draw_glyph(w, (s8)*s++);
                break;
            }
            case 'c':
                draw_glyph(w, va_arg(ap, int));
                break;
            case '%':
                draw_glyph(w, '%');
                break;
            case 'P': {
                Point q = va_arg(ap, Point);
                window_printf(w, "(%d, %d)", q.x, q.y);
                break;
            }
            case 'B': {
                Rect r = va_arg(ap, Rect);
                window_printf(w, "{%d,%d | %d,%d}", r.left, r.top, r.right, r.bottom);
                break;
            }
            default:
                continue;
            }
            break;
        }
    }
done:
    va_end(ap);
}

// 0800928c  Draw text without automatic wrapping.
void write_lines(TextWindow *w, const u8 *s) {
    short column = w->x;
    for (; *s; s++) {
        if (*s == '\n') {
            w->x = column;
            w->y = (w->y + 1) & 31;
        } else {
            w->tiles[32 * w->y + w->x] = (w->palette << 12) + *s - 30;
            w->x++;
        }
    }
}

// 080092d6  Border tiles use bit 10 for horizontal mirroring.
static u16 *frame_row(TextWindow *w, const Rect *r, int row, u16 left, u16 middle, u16 right,
                      int inner, int fill) {
    u16 *t = &w->tiles[32 * row + r->left];
    *t++ = left;
    if (fill)
        for (int i = 0; i < inner; i++)
            *t++ = middle;
    else
        t += inner;
    *t = right;
    return t;
}
void draw_frame(TextWindow *w, const Rect *r) {
    int inner = r->right - r->left - 2, row = r->top;
    u16 pal = w->palette << 12;
    frame_row(w, r, row++, pal | 0x64, pal | 0x66, pal | 0x464, inner, 1);
    for (; row < r->bottom - 1; row++)
        frame_row(w, r, row, pal | 0x67, pal | 0x68, pal | 0x467, inner, 1);
    frame_row(w, r, row, pal | 0x65, pal | 0x866, pal | 0x465, inner, 1);
}
void draw_border(TextWindow *w, const Rect *r) {
    int inner = r->right - r->left - 2, row = r->top;
    u16 pal = w->palette << 12;
    frame_row(w, r, row++, pal | 0x64, pal | 0x66, pal | 0x464, inner, 1);
    for (; row < r->bottom - 1; row++)
        frame_row(w, r, row, pal | 0x67, 0, pal | 0x467, inner, 0);
    frame_row(w, r, row, pal | 0x65, pal | 0x866, pal | 0x465, inner, 1);
}

// 080094cc  Number the 30 by 20 visible tiles.
void fill_tile_map(TextWindow *w) {
    u16 n = 0;
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 30; x++)
            w->tiles[32 * y + x] = n++;
}

// 080094f2  Scroll the region up one row.
void scroll_up(TextWindow *w) {
    for (int y = w->top; y < w->bottom; y++)
        for (int x = w->left; x < w->right; x++)
            w->tiles[32 * y + x] = w->tiles[32 * (y + 1) + x];
}

// 08009532  Reveal dialogue progressively.
void begin_message(TextWindow *w, const u8 *text) {
    w->text = text;
    clear_tiles(w);
    w->delay = 0;
    w->full = 0;
    w->lines = w->bottom - w->top;
}
static int word_end(const u8 *text) {
    const u8 *p = text + 2;
    for (;;) {
        while (*p > ' ')
            p++;
        // Keep French punctuation with the preceding word.
        if (*p == ' ' && (p[1] == '?' || p[1] == '!' || p[1] == ':' || p[1] == ';')) {
            p++;
            continue;
        }
        return p - text - 1;
    }
}
// A or B advances a page. Holding A speeds up text.
void step_message(TextWindow *w, Action next) {
    if (w->full) {
        u16 keys = PRESSED;
        if (keys & 1 || keys & 2) {
            LINK(queue_effect, Action)(17);
            const u8 *t = w->text;
            if (!t || !*t) {
                PRESSED = 0;
                *(volatile u8 *)0x03003d0c = 0;
                w->text = 0;
                return;
            }
            if (next)
                next(*t);
            else
                clear_tiles(w);
            w->delay = 0;
            w->lines = w->bottom - w->top;
            w->full = 0;
        }
        return;
    }
    do {
        int step = SPEEDS[OPTIONS[1]];
        if (HELD & 1)
            step = w->delay;
        w->delay = (s8)((u8)w->delay - step);
        if (w->delay > 0 && !(HELD & 2))
            return;
        w->delay = 50;
        const u8 *t = w->text;
        switch (*t) {
        case 0:
            w->full = 1;
            return;
        case '\t':
            w->delay = 120;
            break;
        case '\v':
            w->full = 1;
            break;
        case '\n':
            next_line(w);
            break;
        case ' ': {
            short x = ++w->x;
            if (t[1] > ' ' && x + word_end(t) >= w->right)
                next_line(w);
            break;
        }
        default:
            draw_glyph(w, *t);
            if (!(HELD & 2))
                LINK(queue_effect, Action)(16);
        }
        w->text++;
    } while ((HELD & 2) && !w->full);
}

// 080096a6  Localized labels and cursor.
void draw_menu_label(const MenuItem *item, TextWindow *w) {
    w->x = item->x;
    w->y = item->y;
    draw_text(w, STRINGS[OPTIONS[0]][item->id]);
}
void draw_menu(const Menu *menu, TextWindow *w) {
    for (int i = 0; i < menu->count; i++)
        draw_menu_label(menu->items[i], w);
}
// Up moves back. Down or Select advances.
int menu_cursor(const Menu *menu, s8 *cursor) {
    u16 keys = PRESSED;
    if (keys & 0x40) {
        if (*(u8 *)cursor == 0)
            *cursor = menu->count - 1;
        else
            *cursor = *(u8 *)cursor - 1;
        return 1;
    }
    if (keys & 4 || keys & 0x80) {
        if (menu->count - 1 == *cursor)
            *cursor = 0;
        else
            *cursor = *cursor + 1;
        return 1;
    }
    return 0;
}

// 08009784  Flags select Huffman (16), LZ77 (8), RLE (4) and differential filters (2, 1).
#define BIOS(n, src, dst)                                                                          \
    do {                                                                                           \
        register const void *r0 __asm__("r0") = (src);                                             \
        register void *r1 __asm__("r1") = (dst);                                                   \
        __asm__ volatile("svc " #n : "+r"(r0), "+r"(r1) : : "r2", "r3", "memory");                 \
    } while (0)
__attribute__((noinline)) const void *unpack(const void *src, unsigned flags) {
    int i = 0;
    void *dst;
    if (flags & 16) {
        dst = BUFFERS[0];
        i = 1;
        BIOS(0x13, src, dst);
        src = dst;
    }
    if (flags & 8) {
        dst = BUFFERS[i];
        i = (i + 1) & 1;
        BIOS(0x11, src, dst);
        src = dst;
    }
    if (flags & 4) {
        dst = BUFFERS[i];
        i = (i + 1) & 1;
        BIOS(0x14, src, dst);
        src = dst;
    }
    if (flags & 2) {
        dst = BUFFERS[i];
        i = (i + 1) & 1;
        BIOS(0x18, src, dst);
        src = dst;
    }
    if (flags & 1) {
        dst = BUFFERS[i];
        BIOS(0x16, src, dst);
        src = dst;
    }
    return src;
}
const void *unpack_resource(const Packed *p) { return unpack(p->data, p->flags); }
__attribute__((noinline)) const void *unpack_graphic(const Graphic *g) {
    return unpack(g->data, g->flags);
}

// 080097e6  Display a 240 by 160 indexed bitmap.
void show_picture(const Graphic *g, TextWindow *w, void *bitmap) {
    const void *pixels = unpack(g->data, g->flags);
    fill_tile_map(w);
    LINK(mix_frame, void (*)(void))();
    LINK(wait_frame, Action)(1);
    DMA3->source = (u32)g->palette;
    DMA3->target = 0x05000000;
    DMA3->count = 256;
    DMA3->control = 0x8000;
    dma_copy_words(DMA3, (u32)bitmap, (u32)pixels, 240 * 160);
    submit_tiles(w);
}

// 08009850  DMA copies halfwords in chunks of up to 4 KiB.
void dma_wait(volatile Dma *dma) {
    while (dma->control & 0x8000)
        ;
}
void dma_copy_halves(volatile Dma *dma, u32 dst, u32 src, u32 bytes) {
    do {
        u32 n = bytes < 4096 ? bytes : 4096;
        bytes -= n;
        dma->source = src;
        dma->target = dst;
        dma->count = n >> 1;
        dma->control = 0x8000;
        dst += n;
        src += n;
    } while (bytes);
}

// Custom text formatter.
int format_text(char *out, const char *format, const u32 **args) {
    char *start = out;
    for (;; format++) {
        char c = *format;
        if (c == 0)
            break;
        if (c != '%') {
            *out++ = c;
            continue;
        }
        int width = 0, pad = ' ';
        char digits[16];
        int n = 0;
        for (;;) {
            c = *++format;
            if (c >= '1' && c <= '8') {
                width = width * 10 + c - '0';
                continue;
            }
            if (c == '0') {
                pad = '0';
                continue;
            }
            if (c == 0) {
                *out = 0;
                return out - start;
            }
            if (c == '%') {
                *out++ = '%';
                break;
            }
            if (c == 'd' || c == 'i') {
                int value = *(*args)++, negative = 0;
                if (value < 0) {
                    negative = 1;
                    value = -value;
                }
                while (value >= 10) {
                    digits[n++] = (unsigned)value % 10 + '0';
                    value = (unsigned)value / 10;
                }
                digits[n++] = value + '0';
                if (negative)
                    digits[n++] = '-';
            } else if (c == 'x' || c == 'p') {
                if (c == 'p') {
                    width = 8;
                    pad = '0';
                }
                u32 value = *(*args)++;
                do
                    digits[n++] = "0123456789ABCDEF"[value & 15];
                while (value >>= 4);
            } else if (c == 'c') {
                *out++ = *(*args)++;
                break;
            } else if (c == 's') {
                const char *s = (const char *)*(*args)++;
                if (width == 0)
                    while (*s)
                        *out++ = *s++;
                else
                    while (*s && width--)
                        *out++ = *s++;
                break;
            } else
                continue;
            if (width)
                while (n < width)
                    digits[n++] = pad;
            while (n)
                *out++ = digits[--n];
            break;
        }
    }
    *out = 0;
    return out - start;
}

int print_text(char *out, const char *format, ...) {
    __builtin_va_list list;
    __builtin_va_start(list, format);
    const u32 *args = *(const u32 **)&list;
    int length = format_text(out, format, &args);
    __builtin_va_end(list);
    return length;
}

// Startup logos.
typedef struct {
    u32 methods;
    u8 frame, next;
} Logo;
#define LOGOS ((const Graphic *)ROM_ADDR(rom_080102fc))
#define BLDY (*(volatile u8 *)0x04000054)

void load_logo(Logo *scene) {
    scene->frame = 0;
    BLDY = 16;
    const void *pixels = unpack_graphic(&LOGOS[scene->next]);
    DMA3->source = (u32)LOGOS[scene->next].palette;
    DMA3->target = 0x05000000;
    DMA3->count = 256;
    DMA3->control = 0x8000;
    DMA3->source = (u32)pixels;
    DMA3->target = 0x06000000;
    DMA3->count = 240 * 160 / 2;
    DMA3->control = 0x8000;
    scene->next++;
}

void init_logos(Logo *scene) {
    scene->next = 0;
    *(volatile u16 *)0x04000000 = 0x1f04;
    *(volatile u32 *)0x04000028 = 0;
    *(volatile u32 *)0x0400002c = 0;
    volatile u16 *matrix = (volatile u16 *)0x04000020;
    matrix[0] = 256;
    matrix[1] = 0;
    matrix[2] = 0;
    matrix[3] = 256;
    *(volatile u16 *)0x04000050 = 0x84;
    load_logo(scene);
    *(volatile u8 *)0x03003b5c = 0;

    // Preserve the unaligned ARM7TDMI LDRH at 08000336.
    volatile u8 *probe;
    __asm__ volatile("ldrh %0, [%1]" : "=l"(probe) : "l"(ROM_ADDR(rom_080102f1)) : "memory");
    u8 first = probe[0], second = probe[1];
    unsigned i;
    for (i = 0; i < 5; i++) {
        u8 a = (19 * i) ^ 53, b = 23 * i + 128;
        probe[0] = a;
        probe[1] = b;
        if (probe[0] != a || probe[1] != b)
            break;
    }
    if (i == 5)
        (*(volatile u32 *const *)ROM_ADDR(rom_086f50e8))[2] = 0x03000104;
    probe[0] = first;
    probe[1] = second;
}

void fade_startup_logo(const Logo *scene) {
    unsigned frame = scene->frame;
    BLDY = frame < 32 ? (32 - frame) / 2 : frame < 212 ? 0 : (frame - 212) / 2;
}

int update_logos(Logo *scene) {
    if (LINK(matches_key_sequence,
             int (*)(int, const void *))(4, (const void *)ROM_ADDR(rom_080102f2))) {
        scene->frame = 244;
        scene->next = 2;
    }
    if (scene->frame++ >= 244) {
        if (scene->next < 2)
            load_logo(scene);
        else {
            const u32 *const *scripts = (const u32 *const *)ROM_ADDR(rom_083638c8);
            LINK(run_commands, int (*)(const u32 *, int))(scripts[OPTIONS[0]], 0);
            LINK(change_scene, void (*)(void *))(*(void **)0x03000008);
        }
    }
    return 0;
}

// Starfield scenes at 030000fc and 03000104.
typedef struct {
    u32 methods;
    u8 countdown;
} Banner;
#define MESSAGE_WINDOW ((TextWindow *)0x02029d94)
#define FRAME_WINDOW ((TextWindow *)0x0202addc)
extern void init_block(u8 *state);

// 08000f94  Border and text use separate layers.
void enter_intro_banner(Banner *scene) {
    setup_starfield(scene);
    const Rect *area = (const Rect *)ROM_ADDR(rom_0801038c);
    MESSAGE_WINDOW->left = area->left;
    MESSAGE_WINDOW->top = area->top;
    MESSAGE_WINDOW->right = area->right;
    MESSAGE_WINDOW->bottom = area->bottom;
    begin_message(MESSAGE_WINDOW, STRINGS[OPTIONS[0]][0]);
    draw_frame(FRAME_WINDOW, (const Rect *)ROM_ADDR(rom_08010384));
    submit_tiles(FRAME_WINDOW);
    BLDY = 16;
    *(volatile u16 *)0x04000050 = 0x88;
    scene->countdown = 64;
}

// 08000fe2  Method 6 runs from update_stars.
void draw_banner(Banner *scene) {
    submit_tiles(MESSAGE_WINDOW);
    if (scene->countdown)
        BLDY = --scene->countdown >> 2;
}

// 08001002  Start the map after the last page is acknowledged.
int step_intro_banner(void) {
    step_message(MESSAGE_WINDOW, 0);
    if (!MESSAGE_WINDOW->text) {
        init_block(GAME_STATE);
        load_map(0, (const void *)ROM_ADDR(rom_08010380));
    }
    return 0;
}

// 08001028  Message 70 remains visible.
void enter_hardware_warning(Banner *scene) {
    enter_intro_banner(scene);
    begin_message(MESSAGE_WINDOW, STRINGS[OPTIONS[0]][70]);
}

int step_hardware_warning(void) {
    step_message(MESSAGE_WINDOW, 0);
    return 0;
}
