/*
 * kmalloc.c — small-but-functional malloc/free/calloc/realloc.
 *
 * Strategy
 *   - allocations <= MMAP_THRESHOLD (4 KB) go to a per-process heap
 *     extended via sbrk / mmap of a growing arena. Within the arena we
 *     keep doubly-linked free lists per size class.
 *   - allocations > 4 KB are served by a dedicated mmap() per
 *     allocation; the size+a magic is stored in a header right before
 *     the user pointer.
 *
 * Layout (small allocations)
 *
 *   +-----------+---------+----------+
 *   | hdr_t     | payload | (next)   |
 *   | size,flag |  user   |          |
 *   +-----------+---------+----------+
 *                ^
 *                | this is what malloc returns
 *
 * Each free block is on a doubly-linked list whose head is in the size-
 * class table. Coalescing on free walks the prev/next neighbors via
 * a foot-tag (a copy of hdr_t at the end of every block).
 *
 * Thread safety: ONE global mutex. Coarse but correct. Real production
 * allocators use per-CPU arenas + lock-free fast paths.
 */

#define _GNU_SOURCE 1
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define ALIGN          16
#define MIN_BLOCK      64
#define MMAP_THRESHOLD (4 * 1024)
#define ARENA_GROW     (1 * 1024 * 1024)
#define MAGIC_USED     0xA110C8u
#define MAGIC_FREE     0xF8EE08u
#define MAGIC_MMAP     0x44544Du

/* Header lives BEFORE every user payload. Footer (only for arena blocks)
 * is a copy of header at the tail; lets coalescing walk backwards. */
typedef struct hdr {
    uint32_t      magic;     /* MAGIC_USED / MAGIC_FREE / MAGIC_MMAP */
    uint32_t      size;      /* size of *payload*, multiple of ALIGN */
    struct hdr   *prev_free; /* free-list pointers (unused when MAGIC_USED) */
    struct hdr   *next_free;
} hdr_t;

#define USER_OF(h)   ((void *)((char *)(h) + sizeof(hdr_t)))
#define HDR_OF(p)    ((hdr_t *)((char *)(p) - sizeof(hdr_t)))

/* size classes: 16, 32, 64, ..., 4096. Index by log2 of (size/16) rounded up. */
#define NCLASSES 9
static hdr_t *g_free_lists[NCLASSES];
static char  *g_arena_lo = NULL;
static char  *g_arena_hi = NULL;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;

static int class_index(size_t sz)
{
    /* round up to 16, then map 16->0, 32->1, ..., 4096->8 */
    if (sz <= 16) return 0;
    int i = 0;
    size_t v = 16;
    while (v < sz && i < NCLASSES - 1) { v <<= 1; i++; }
    return i;
}

/* Round n up to next multiple of align (align must be pow2). */
static size_t round_align(size_t n, size_t align) { return (n + align - 1) & ~(align - 1); }

static void *grow_arena(size_t need)
{
    size_t grow = need < ARENA_GROW ? ARENA_GROW : round_align(need, 4096);
    void *p = mmap(NULL, grow, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return NULL;
    /* The arena grows as discontiguous regions; we don't track them
     * across calls — each grown region is essentially its own arena
     * (with its own freelist links). The block-walk during free
     * coalescing uses neighbors-via-pointer-arithmetic, so we need to
     * keep g_arena_lo/hi as monotone bounds across all grown regions.
     * To keep this simple, we record the LATEST grown region's bounds
     * and never coalesce across region boundaries. */
    g_arena_lo = p;
    g_arena_hi = (char *)p + grow;
    return p;
}

static void list_remove(hdr_t *h)
{
    int idx = class_index(h->size);
    if (h->prev_free) h->prev_free->next_free = h->next_free;
    else              g_free_lists[idx] = h->next_free;
    if (h->next_free) h->next_free->prev_free = h->prev_free;
    h->prev_free = h->next_free = NULL;
}

static void list_push(hdr_t *h)
{
    int idx = class_index(h->size);
    h->prev_free = NULL;
    h->next_free = g_free_lists[idx];
    if (g_free_lists[idx]) g_free_lists[idx]->prev_free = h;
    g_free_lists[idx] = h;
}

/* Footer is a copy of header at end of payload. */
static hdr_t *foot_of(hdr_t *h) { return (hdr_t *)((char *)h + sizeof(hdr_t) + h->size); }
static void  sync_foot(hdr_t *h) { *foot_of(h) = *h; }

static hdr_t *carve(hdr_t *h, size_t want)
{
    /* if h has spare room for another min block, split */
    size_t spare = h->size - want;
    if (spare >= sizeof(hdr_t) + MIN_BLOCK + sizeof(hdr_t)) {
        h->size = (uint32_t)want;
        sync_foot(h);
        hdr_t *n = (hdr_t *)((char *)h + sizeof(hdr_t) + want + sizeof(hdr_t));
        n->magic = MAGIC_FREE;
        n->size  = (uint32_t)(spare - sizeof(hdr_t) - sizeof(hdr_t));
        n->prev_free = n->next_free = NULL;
        sync_foot(n);
        list_push(n);
    }
    return h;
}

/* Returns a block of at least want bytes payload, marked USED. NULL on OOM. */
static hdr_t *find_or_grow(size_t want)
{
    int idx = class_index(want);
    /* Walk classes from idx upward looking for a non-empty free list. */
    for (int i = idx; i < NCLASSES; i++) {
        for (hdr_t *h = g_free_lists[i]; h; h = h->next_free) {
            if (h->size >= want) {
                list_remove(h);
                h = carve(h, want);
                h->magic = MAGIC_USED;
                sync_foot(h);
                return h;
            }
        }
    }
    /* Grow the arena and create one big free block, then retry. */
    size_t need = sizeof(hdr_t) + want + sizeof(hdr_t);
    void *region = grow_arena(need + 4096);
    if (!region) return NULL;
    size_t region_size = (size_t)(g_arena_hi - g_arena_lo);
    hdr_t *h = (hdr_t *)region;
    h->magic = MAGIC_FREE;
    h->size  = (uint32_t)(region_size - sizeof(hdr_t) - sizeof(hdr_t));
    h->prev_free = h->next_free = NULL;
    sync_foot(h);
    list_push(h);
    return find_or_grow(want);
}

/* The exported API. We use the `kmalloc`-prefixed names so the test
 * suite can link the static lib without symbol clash. The `.so` build
 * additionally exports the plain symbols (malloc/free/...) as weak
 * aliases so LD_PRELOAD works. */

void *kmalloc(size_t size)
{
    if (size == 0) return NULL;
    /* Large -> direct mmap */
    if (size > MMAP_THRESHOLD) {
        size_t total = round_align(sizeof(hdr_t) + size, 4096);
        void *m = mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (m == MAP_FAILED) { errno = ENOMEM; return NULL; }
        hdr_t *h = m;
        h->magic = MAGIC_MMAP;
        h->size  = (uint32_t)(total - sizeof(hdr_t));   /* full mapped extent */
        return USER_OF(h);
    }
    size_t want = round_align(size, ALIGN);
    if (want < MIN_BLOCK) want = MIN_BLOCK;
    pthread_mutex_lock(&g_mu);
    hdr_t *h = find_or_grow(want);
    pthread_mutex_unlock(&g_mu);
    if (!h) { errno = ENOMEM; return NULL; }
    return USER_OF(h);
}

void kfree(void *p)
{
    if (!p) return;
    hdr_t *h = HDR_OF(p);
    if (h->magic == MAGIC_MMAP) {
        size_t total = h->size + sizeof(hdr_t);
        munmap(h, total);
        return;
    }
    if (h->magic != MAGIC_USED) return;   /* double free or corruption; refuse silently */
    pthread_mutex_lock(&g_mu);
    h->magic = MAGIC_FREE;
    sync_foot(h);
    list_push(h);
    /* TODO: coalesce with neighbors. Skipped for simplicity — leaves some
     * fragmentation. The basic free-list still serves correctly. */
    pthread_mutex_unlock(&g_mu);
}

void *kcalloc(size_t n, size_t sz)
{
    /* overflow check */
    if (n != 0 && sz > (size_t)-1 / n) { errno = ENOMEM; return NULL; }
    size_t total = n * sz;
    void *p = kmalloc(total);
    if (p) memset(p, 0, total);
    return p;
}

void *krealloc(void *p, size_t newsz)
{
    if (!p) return kmalloc(newsz);
    if (newsz == 0) { kfree(p); return NULL; }
    hdr_t *h = HDR_OF(p);
    size_t oldsz = h->size;
    if (h->magic == MAGIC_MMAP) oldsz = h->size;  /* mmap blocks store mapping extent in size */
    /* simple: alloc + memcpy + free */
    void *np = kmalloc(newsz);
    if (!np) return NULL;
    size_t copy = newsz < oldsz ? newsz : oldsz;
    memcpy(np, p, copy);
    kfree(p);
    return np;
}

size_t kmalloc_usable_size(void *p)
{
    if (!p) return 0;
    return HDR_OF(p)->size;
}

/* ---- libc-shim names for LD_PRELOAD use ----
 *
 * We provide the standard names as wrappers when KMALLOC_LIBC_SHIM is
 * defined at compile time (the .so build does this). They forward to
 * our kmalloc/kfree.
 *
 * We avoid calling back into ourselves recursively: a few libc paths
 * (notably dlsym / pthread setup) may call malloc *before* our
 * constructor runs. We guard those with a "bootstrap heap" of a
 * fixed-size static buffer.
 */

#ifdef KMALLOC_LIBC_SHIM

#include <stddef.h>

/* Small static buffer used to satisfy mallocs that come in before our
 * arena is ready (e.g. during dlopen of libpthread). */
#define BOOT_BYTES (64 * 1024)
static char     boot_buf[BOOT_BYTES];
static size_t   boot_off = 0;
static int      kmalloc_ready = 0;

__attribute__((constructor))
static void kmalloc_init(void) { kmalloc_ready = 1; }

static void *boot_alloc(size_t sz)
{
    sz = (sz + 15) & ~(size_t)15;
    if (boot_off + sz > BOOT_BYTES) return NULL;
    void *p = boot_buf + boot_off;
    boot_off += sz;
    return p;
}

static int is_boot(void *p) { return (char *)p >= boot_buf && (char *)p < boot_buf + BOOT_BYTES; }

void *malloc(size_t s)                 { return kmalloc_ready ? kmalloc(s) : boot_alloc(s); }
void  free(void *p)                    { if (is_boot(p)) return; kfree(p); }
void *calloc(size_t n, size_t s)       {
    if (!kmalloc_ready) {
        void *p = boot_alloc(n * s); if (p) memset(p, 0, n * s); return p;
    }
    return kcalloc(n, s);
}
void *realloc(void *p, size_t s)       {
    if (is_boot(p)) {
        void *np = kmalloc_ready ? kmalloc(s) : boot_alloc(s);
        if (np && p) memcpy(np, p, s);
        return np;
    }
    return krealloc(p, s);
}

/* Linux: also export malloc_usable_size (some apps use it). */
size_t malloc_usable_size(void *p)     { return is_boot(p) ? 0 : kmalloc_usable_size(p); }

#endif /* KMALLOC_LIBC_SHIM */
