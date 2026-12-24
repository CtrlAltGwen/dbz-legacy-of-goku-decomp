// Paths use tile coordinates except for collision geometry.
typedef unsigned char u8;
typedef struct {
    short x, y;
} __attribute__((aligned(4))) Tile;
typedef struct {
    Tile lo, hi;
} Bounds;
typedef struct {
    u8 pad[16];
    unsigned short layer;
    u8 pad2[4];
    short visits;
    u8 pad3[8];
    Tile pos, fixed;
    u8 dims[4], pad4[28];
    short radius;
    u8 pad5[54];
    Tile goal;
    u8 pad6[36];
    int cursor, count;
    Tile path[100];
} Walker;
_Static_assert(__builtin_offsetof(Walker, path) == 176, "path");
typedef struct {
    Tile p;
    short depth, unused;
    int score, key, priority;
} Node;
#define OPEN ((Node *)0x03000c24)
#define CLOSED ((Node *)0x030023a8)
#define NOPEN (*(int *)0x03000c1c)
#define NCLOSED (*(int *)0x03000c20)
#define TOP (*(volatile Node *)0x03004cc8)
extern int current_map_passable(const Bounds *, unsigned);
static int distance(Tile a, Tile b) {
    int x = a.x - b.x, y = a.y - b.y;
    return (x < 0 ? -x : x) + (y < 0 ? -y : y);
}
static int clear(Walker *w, int x, int y, unsigned layer) {
    x += w->dims[0];
    y += w->dims[1];
    Bounds r = {{x, y}, {x + w->dims[2], y + w->dims[3]}};
    return current_map_passable(&r, layer);
}
int route_neighbors(unsigned xy, Walker *w, Tile *out) {
    const Bounds *b = (const Bounds *)0x03003b3c;
    int x = (short)xy, y = (short)(xy >> 16), n = 0;
    w->visits++;
    for (int i = 0; i < 4; i++) {
        if ((i == 0 && x <= b->lo.x) || (i == 1 && x >= b->hi.x) || (i == 2 && y <= b->lo.y) ||
            (i == 3 && y >= b->hi.y))
            continue;
        int a = x + (i == 0 ? -8 : i == 1 ? 8 : 0), c = y + (i == 2 ? -8 : i == 3 ? 8 : 0);
        if (clear(w, a, c, w->layer))
            out[n++] = (Tile){a >> 3, c >> 3};
    }
    return n;
}
void push_open(const Node *item, Node *heap, int *count) {
    int i = ++*count;
    if (i > 1)
        heap[0].priority = -100000;
    while (i > 1 && item->priority < heap[i / 2].priority) {
        heap[i] = heap[i / 2];
        i /= 2;
    }
    heap[i] = *item;
}
void push_closed(const Node *item, Node *list, int *count) {
    list[++*count] = *item;
    // Keep the final element separate until the next insertion.
    for (int i = *count - 1; i > 1 && list[i].key < list[i - 1].key; i--) {
        Node temp = list[i];
        list[i] = list[i - 1];
        list[i - 1] = temp;
    }
}
int find_closed(const Node *item, int *index, const Node *list, int n) {
    if (!n)
        return 0;
    int lo = 1, hi = n, key = item->key;
    if (key == list[lo].key) {
        *index = lo;
        return 1;
    }
    if (key == list[hi].key) {
        *index = hi;
        return 1;
    }
    while (hi - lo > 1) {
        int mid = (lo + hi) / 2;
        if (key == list[mid].key) {
            *index = mid;
            return 1;
        }
        if (key < list[mid].key)
            hi = mid;
        else
            lo = mid;
    }
    return 0;
}
static void pop_open(void) {
    for (int k = 0; k < 5; k++)
        ((volatile int *)&TOP)[k] = ((int *)&OPEN[1])[k];
    Node last = OPEN[NOPEN--];
    int i = 1;
    while (2 * i <= NOPEN) {
        int child = i * 2;
        if (child < NOPEN && OPEN[child + 1].priority <= OPEN[child].priority)
            child++;
        if (last.priority < OPEN[child].priority)
            break;
        OPEN[i] = OPEN[child];
        i = child;
    }
    OPEN[i] = last;
}
static Node node(Tile p, int depth, Tile goal) {
    int score = distance(p, goal) + depth;
    return (Node){p, depth, 0, score, p.x * 1024 + p.y, score * 128 + 127 - depth};
}
static int direct(Walker *w, Tile p) {
    w->path[0] = w->goal = p;
    w->count = 1;
    w->cursor = 0;
    return 1;
}
int search_route(const Tile *start, const Tile *goal, Walker *w, int tolerance) {
    w->cursor = w->count = 0;
    int d = distance(*start, *goal);
    if (!d)
        return 1;
    NOPEN = NCLOSED = 0;
    if (d == 1)
        return direct(w, *goal);
    int limit = d < 3 ? 6 : d * 2, used = 0, partial = 1, index;
    Node current = node(*start, 0, *goal);
    for (;;) {
        push_closed(&current, CLOSED, &NCLOSED);
        Tile around[4];
        int n = route_neighbors((unsigned short)(current.p.x * 8) | ((unsigned)current.p.y << 19),
                                w, around);
        for (int i = 0; i < n; i++) {
            if (used && !distance(around[i], *goal)) {
                w->path[used++] = *goal;
                partial = 0;
                goto reconstruct;
            }
            Node next = node(around[i], current.depth + 1, *goal);
            if (!used || !find_closed(&next, &index, CLOSED, NCLOSED))
                push_open(&next, OPEN, &NOPEN);
        }
        do {
            if (!NOPEN)
                goto reconstruct;
            pop_open();
        } while (find_closed((const Node *)&TOP, &index, CLOSED, NCLOSED));
        for (int k = 0; k < 5; k++)
            ((int *)&current)[k] = ((volatile int *)&TOP)[k];
        w->path[used++] = current.p;
        if (current.depth + current.score > limit || used > 98 || w->visits > 7)
            break;
    }
reconstruct:
    if (partial && !tolerance)
        return 0;
    w->path[used].x = w->path[used].y = -1;
    if (used < 2)
        return 0;
    int last = used - 1, n = 0;
    for (int i = used - 2; i >= 0; i--) {
        if (distance(w->path[i], w->path[last]) == 1)
            last = i;
        else
            w->path[i].x = w->path[i].y = -1;
    }
    for (int i = 0; i < used; i++)
        if (w->path[i].x != -1)
            w->path[n++] = w->path[i];
    if (partial) {
        int i = 0;
        while (i < n && distance(w->path[i], *goal) > tolerance)
            i++;
        if (i == n)
            return 0;
        w->path[i].x = w->path[i].y = -1;
        n = i;
    } else if (!n || distance(w->path[n - 1], *goal))
        return 0;
    w->count = n;
    w->goal = *goal;
    return 1;
}
static int attempt(Walker *w, Tile from, Tile to) {
    return clear(w, to.x * 8, to.y * 8, 0) && search_route(&from, &to, w, 2);
}
int plan_route(Walker *w, const Tile *goal, int strict) {
    Tile from = {w->pos.x >> 3, w->pos.y >> 3}, to = *goal;
    int d = distance(from, to);
    if (!d || !distance(w->goal, to))
        return 1;
    const Bounds *b = (const Bounds *)0x03003b34;
    if (to.x < b->lo.x || to.y < b->lo.y || to.x >= b->hi.x || to.y >= b->hi.y)
        return 0;
    if (d == 1)
        return clear(w, to.x * 8, to.y * 8, 0) && direct(w, to);
    int dx = to.x - from.x, dy = to.y - from.y;
    if (d > w->radius) {
        int horizontal = dx * dx > dy * dy;
        int x = horizontal ? (dx < 0 ? -1 : 1) : 0;
        int y = horizontal ? 0 : (dy < 0 ? -1 : 1);
        Tile far = {to.x + x * (w->radius >> 1), to.y + y * (w->radius >> 1)};
        if (attempt(w, from, far))
            return 1;
        Tile step = {from.x + x, from.y + y};
        return clear(w, step.x * 8, step.y * 8, 0) && direct(w, step);
    }
    if (attempt(w, from, to))
        return 1;
    if (strict == 1)
        return 0;
    Tile mid = {from.x + (dx >> 1), from.y + (dy >> 1)};
    if (!distance(mid, from))
        return 0;
    if (attempt(w, from, mid))
        return 1;
    dx >>= 2;
    dy >>= 2;
    if (!dx && !dy)
        return 0;
    // 080072fc  The second case intentionally uses the target Y as X.
    Tile fallback = dx * dx > dy * dy ? (Tile){from.x + dx, to.y} : (Tile){to.y, from.y + dy};
    return attempt(w, from, fallback);
}
