// The runtime takes the divisor before the dividend.
#include "runtime.h"
#include "rom.h"
void divide_by_zero(void);

static DivResult results(unsigned quotient, unsigned remainder) {
    return quotient | ((DivResult)remainder << 32);
}

// 0800ea78.
DivResult unsigned_divmod(unsigned divisor, unsigned value) {
    if (!divisor) {
        divide_by_zero();
        return 0;
    }
    return results(value / divisor, value % divisor);
}

// 0800e9a0  Unsigned magnitudes also handle INT_MIN divided by -1.
DivResult signed_divmod(int divisor, int value) {
    if (!divisor) {
        divide_by_zero();
        return 0;
    }
    unsigned d = divisor < 0 ? 0u - divisor : (unsigned)divisor;
    unsigned n = value < 0 ? 0u - value : (unsigned)value;
    unsigned q = n / d, r = n % d;
    return results((value ^ divisor) < 0 ? -q : q, value < 0 ? -r : r);
}

DivResult signed_div10(int value) { return signed_divmod(10, value); }          // 0800eb3c
DivResult unsigned_div10(unsigned value) { return unsigned_divmod(10, value); } // 0800eb80

// 0800e930  Copy aligned, non-overlapping blocks forward.
void copy_block(unsigned char *dst, const unsigned char *src, unsigned count) {
    while (count--)
        *dst++ = *src++;
}

// 0800ebb0
unsigned string_length(const unsigned char *s) {
    unsigned size = 0;
    while (s[size])
        ++size;
    return size;
}

// An allocated block stores its size in the first word.
typedef struct Block {
    unsigned size;
    struct Block *next;
} Block;

typedef struct {
    Block head;
    Block *cursor;
} Heap;

typedef struct {
    unsigned reserved[2];
    Heap *heap;
    unsigned other[10];
    void (*failure)(void);
} Runtime;

Runtime *runtime_state(void) { return (Runtime *)0x03004b20; } // 0800ec48
unsigned heap_header_size(void) { return sizeof(Heap); }       // 0800ed72

void heap_reset(Heap *heap) { // 0800ed68
    heap->head = (Block){0, 0};
    heap->cursor = &heap->head;
}

static Block *previous_block(Heap *heap, unsigned address) {
    Block *prev = &heap->head;
    while (prev->next && (unsigned)prev->next < address)
        prev = prev->next;
    return prev;
}

void heap_release(Heap *heap, void *data) { // 0800ef4c
    Block *block = (Block *)((unsigned)data - 4);
    Block *prev = previous_block(heap, (unsigned)block);
    Block *next = prev->next;
    if ((unsigned)prev + prev->size == (unsigned)block) {
        prev->size += block->size;
        block = prev;
    } else {
        prev->next = block;
    }
    if ((unsigned)block + block->size == (unsigned)next) {
        block->next = next->next;
        block->size += next->size;
    } else {
        block->next = next;
    }
}

void heap_add(Heap *heap, unsigned address, unsigned size) { // 0800ede0
    Block *prev = previous_block(heap, address);
    if ((unsigned)prev + prev->size != address)
        address = ((address + 3) & ~7u) + 4;
    ((Block *)address)->size = size;
    heap_release(heap, (void *)(address + 4));
}

// The reserve depends on SP in heap.s.
extern unsigned reserve_memory(unsigned size, unsigned *address);
void runtime_signal(unsigned number, unsigned detail);

int heap_grow(Heap *heap, unsigned size) { // 0800ec5c
    unsigned address;
    unsigned granted = reserve_memory(size, &address);
    if (!granted)
        return 0;
    heap_add(heap, address, granted);
    return 1;
}

void heap_init(unsigned start, unsigned end) { // 0800ec96
    if (start + sizeof(Heap) > end) {
        unsigned address;
        unsigned granted = reserve_memory(sizeof(Heap), &address);
        if (!granted)
            runtime_signal(9, 0);
        if (address != end)
            start = address;
        end = address + granted;
    }
    Heap *heap = (Heap *)start;
    runtime_state()->heap = heap;
    heap_reset(heap);
    start += sizeof(Heap);
    if (start != end)
        heap_add(heap, start, end - start);
}

void *heap_alloc(Heap *heap, unsigned count) { // 0800ed76
    unsigned size = count + 4;
    if (size < 8)
        size = 8;
    size = (size + 7) & ~7u;
    if (size <= count - 1)
        return 0;
    do {
        for (Block *prev = &heap->head; prev->next; prev = prev->next) {
            Block *block = prev->next;
            if (block->size < size)
                continue;
            if (block->size >= size + 8) {
                Block *tail = (Block *)((unsigned)block + size);
                tail->next = block->next;
                tail->size = block->size - size;
                prev->next = tail;
                block->size = size;
            } else {
                prev->next = block->next;
            }
            return (void *)((unsigned)block + 4);
        }
    } while (heap_grow(heap, size));
    return 0;
}

void *runtime_alloc(unsigned count) { // 0800ecee
    return heap_alloc(runtime_state()->heap, count);
}

void *allocate_bytes(unsigned count) { // 0800ebfc
    void *result = runtime_alloc(count ? count : 1);
    if (!result && runtime_state()->failure)
        runtime_state()->failure();
    return result;
}

void *allocate_storage(unsigned count) { return allocate_bytes(count); } // 0800e914

extern void runtime_putchar(unsigned ch);
extern void runtime_exit(void) __attribute__((noreturn));

// 0800ee34  Thirteen messages of 23 bytes each.
int report_signal(unsigned number, unsigned detail) {
    const char *message = "Unknown signal";
    const char *extra = "";
    if (number - 1 < 13) {
        message = (const char *)ROM_ADDR(rom_080122f4) + 23 * (number - 1);
        if (number == 2) {
            if (detail & (1u << 26))
                extra = "Invalid Operation";
            else if (detail & 0x08000002)
                extra = "Divide By Zero";
            else if (detail & (1u << 28))
                extra = "Overflow";
            else if (detail & (1u << 29))
                extra = "Underflow";
            else if (detail & (1u << 30))
                extra = "Inexact Result";
        } else if (number == 8)
            extra = (const char *)detail;
        else if (number == 9 && detail == 1)
            message = ": Heap memory corrupted";
    }
    runtime_putchar(10);
    while (*message)
        runtime_putchar(*message++);
    while (*extra)
        runtime_putchar(*extra++);
    runtime_putchar(10);
    return 1;
}

// 0800ed24  The original BL at 0800ed32 targets the next instruction.
int dispatch_signal(unsigned number, unsigned detail) { return report_signal(number, detail); }

void runtime_signal(unsigned number, unsigned detail) { // 0800ed04
    if (dispatch_signal(number, detail))
        runtime_exit();
}

int raise_signal(unsigned number) { // 0800ec28
    runtime_signal(number, 0);
    return 0;
}

void pure_virtual_call(void) { raise_signal(12); }  // 0800e920
void divide_by_zero(void) { runtime_signal(2, 2); } // 0800ec38
void heap_corrupt(void) { runtime_signal(9, 1); }   // 0800ec86

// GCC may emit this call even in a freestanding build.
__attribute__((optimize("no-tree-loop-distribute-patterns"))) void *
memcpy(void *target, const void *source, unsigned size) {
    unsigned char *out = target;
    const unsigned char *in = source;
    while (size--)
        *out++ = *in++;
    return target;
}
