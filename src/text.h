#pragma once

typedef struct TextWindow TextWindow;
typedef struct {
    short left, top, right, bottom;
} TextRect;
typedef struct {
    const void *palette, *data;
    unsigned char flags;
} Graphic;

const void *unpack_graphic(const Graphic *graphic);
void clear_tiles(TextWindow *w);
void submit_tiles(TextWindow *w);
void open_window(TextWindow *w, unsigned destination, void *chars, unsigned palette,
                 const TextRect *r);
void draw_frame(TextWindow *w, const TextRect *r);
void draw_text(TextWindow *w, const unsigned char *s);
