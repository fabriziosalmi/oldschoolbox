// macOS-only malloc counter, loaded with DYLD_INSERT_LIBRARIES.
// perf_bench toggles counting around processBlock via osb_malloc_count_set().
// Counting is thread-local so background JUCE TimerThread allocations do not
// pollute the audio-thread measurement.
#include <malloc/malloc.h>
#include <stdatomic.h>
#include <stdlib.h>

static _Thread_local int counting = 0;
static _Atomic unsigned long long count = 0;

void osb_malloc_count_set(int on) { counting = on; }
unsigned long long osb_malloc_count_get(void) { return atomic_load(&count); }

static void* my_malloc(size_t n)            { if (counting) atomic_fetch_add(&count, 1); return malloc(n); }
static void* my_calloc(size_t a, size_t b)  { if (counting) atomic_fetch_add(&count, 1); return calloc(a, b); }
static void* my_realloc(void* p, size_t n)  { if (counting) atomic_fetch_add(&count, 1); return realloc(p, n); }
static int   my_posix_memalign(void** r, size_t a, size_t n) { if (counting) atomic_fetch_add(&count, 1); return posix_memalign(r, a, n); }

#define INTERPOSE(rep, orig) \
    __attribute__((used)) static struct { const void* r; const void* o; } interpose_##orig \
    __attribute__((section("__DATA,__interpose"))) = { (const void*)(rep), (const void*)(orig) };
INTERPOSE(my_malloc, malloc)
INTERPOSE(my_calloc, calloc)
INTERPOSE(my_realloc, realloc)
INTERPOSE(my_posix_memalign, posix_memalign)
