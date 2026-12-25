/*
 * rlpsp_mem.c - PSP allocator layer, scoped arenas and load-scope hook (P11-S16 / Sprint 153).
 *
 * PSP_ALLOC=0 keeps newlib as the backing allocator (control wrappers still provide call
 * counters and aligned allocation). PSP_ALLOC=1 enables the slab allocator: 16-byte aligned
 * small size classes carved from 8 KiB slabs, large/aligned blocks from libc, header per
 * allocation with stats/peak/guards, and a PSP semaphore for thread safety. Arena APIs are
 * always available; a load-scope arena can back transient LoadFileData buffers.
 */

#include "rlpsp_mem.h"

#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifndef PSP_ALLOC
    #define PSP_ALLOC 0
#endif
#ifndef PSP_ALLOC_GUARD
    #define PSP_ALLOC_GUARD 0
#endif

#if !defined(RLPSP_MEM_HOST_TEST) && defined(PLATFORM_PSP)
    #include <pspkernel.h>
    #define RLPSP_MEM_PSP 1
#endif

#if defined(RLPSP_MEM_HOST_TEST)
    #include <stdlib.h>
    static void *rlpsp_libc_memalign(size_t align, size_t size)
    {
        void *p = NULL;
        if (align < sizeof(void*)) align = sizeof(void*);
        if ((align & (align - 1u)) != 0u) return NULL;
        if (posix_memalign(&p, align, size) != 0) return NULL;
        return p;
    }
#else
    #include <malloc.h>
    static void *rlpsp_libc_memalign(size_t align, size_t size)
    {
        return memalign(align, size);
    }
#endif

/* Lock: a short critical section on the single-core PSP; interrupt suspension avoids a
 * syscall-sized semaphore round-trip per RL_* call, and all work under it is non-blocking
 * (slab metadata, or newlib malloc/memalign/free). No-op on host/single-thread tests. */
#if defined(RLPSP_MEM_PSP)
#include <pspintrman.h>
typedef unsigned int MemLock;
static MemLock mem_lock(void) { return sceKernelCpuSuspendIntr(); }
static void mem_unlock(MemLock state) { sceKernelCpuResumeIntr(state); }
#else
typedef unsigned int MemLock;
static MemLock mem_lock(void) { return 0u; }
static void mem_unlock(MemLock state) { (void)state; }
#endif

static RlpspMemStats g_stats;
static RlpspArena *g_loadArena = NULL;

static void stats_account_alloc(size_t size)
{
    g_stats.allocs++;
    g_stats.liveBlocks++;
    if (g_stats.liveBlocks > g_stats.peakBlocks) g_stats.peakBlocks = g_stats.liveBlocks;
#if PSP_ALLOC
    g_stats.liveBytes += size;
    if (g_stats.liveBytes > g_stats.peakBytes) g_stats.peakBytes = g_stats.liveBytes;
#else
    (void)size;
#endif
}

static void stats_account_free(size_t size)
{
    if (g_stats.liveBlocks > 0) g_stats.liveBlocks--;
    g_stats.frees++;
#if PSP_ALLOC
    if (g_stats.liveBytes >= size) g_stats.liveBytes -= size;
    else g_stats.liveBytes = 0;
#else
    (void)size;
#endif
}

/*----------------------------------------------------------------------------------
 * Scoped arena (caller-owned backing buffer; O(1) reset, no individual free)
 *---------------------------------------------------------------------------------*/

int rlpspArenaInit(RlpspArena *arena, void *backing, size_t capacity)
{
    if ((arena == NULL) || (backing == NULL) || (capacity == 0u)) return 0;
    arena->base = (unsigned char *)backing;
    arena->capacity = capacity;
    arena->offset = 0u;
    arena->peak = 0u;
    arena->overflows = 0u;
    arena->resets = 0u;
    return 1;
}

void *rlpspArenaAllocAligned(RlpspArena *arena, size_t size, size_t align)
{
    if ((arena == NULL) || (arena->base == NULL) || (arena->capacity == 0u)) return NULL;
    if (align == 0u) align = 16u;
    if ((align & (align - 1u)) != 0u) { arena->overflows++; return NULL; }
    if (align < 16u) align = 16u;
    if (size == 0u) size = 1u;

    uintptr_t baseAddr = (uintptr_t)arena->base;
    uintptr_t p = baseAddr + arena->offset;
    uintptr_t aligned = (p + (align - 1u)) & ~(uintptr_t)(align - 1u);
    size_t off = (size_t)(aligned - baseAddr);
    if ((off > arena->capacity) || (size > arena->capacity - off))
    {
        arena->overflows++;
        return NULL;
    }
    arena->offset = off + size;
    if (arena->offset > arena->peak) arena->peak = arena->offset;
    return (void *)aligned;
}

void *rlpspArenaAlloc(RlpspArena *arena, size_t size)
{
    return rlpspArenaAllocAligned(arena, size, 16u);
}

void rlpspArenaReset(RlpspArena *arena)
{
    if (arena == NULL) return;
    arena->offset = 0u;
    arena->peak = 0u;
    arena->resets++;
}

size_t rlpspArenaUsed(const RlpspArena *arena)
{
    return (arena != NULL)? arena->offset : 0u;
}

size_t rlpspArenaPeak(const RlpspArena *arena)
{
    return (arena != NULL)? arena->peak : 0u;
}

unsigned int rlpspArenaOverflows(const RlpspArena *arena)
{
    return (arena != NULL)? arena->overflows : 0u;
}

void rlpspMemSetLoadArena(RlpspArena *arena)
{
    g_loadArena = arena;
}

int rlpspMemIsArenaPtr(const void *ptr)
{
    if ((ptr == NULL) || (g_loadArena == NULL) || (g_loadArena->base == NULL)) return 0;
    uintptr_t p = (uintptr_t)ptr;
    uintptr_t lo = (uintptr_t)g_loadArena->base;
    uintptr_t hi = lo + g_loadArena->capacity;
    return (p >= lo) && (p < hi);
}

/*----------------------------------------------------------------------------------
 * Custom slab allocator (PSP_ALLOC=1) and libc control (PSP_ALLOC=0)
 *---------------------------------------------------------------------------------*/

int rlpspMemMode(void) { return PSP_ALLOC; }

void rlpspMemGetStats(RlpspMemStats *out)
{
    if (out == NULL) return;
    MemLock lk = mem_lock();
    *out = g_stats;
    out->mode = (unsigned int)PSP_ALLOC;
    mem_unlock(lk);
}

void rlpspMemResetPeak(void)
{
    MemLock lk = mem_lock();
    g_stats.peakBlocks = g_stats.liveBlocks;
    g_stats.peakBytes = g_stats.liveBytes;
    mem_unlock(lk);
}

#if PSP_ALLOC

#define MEM_MAGIC 0x524C4D4Du
#define MEM_HDR_SIZE 16u
#define MEM_CLASSES 6u
#define MEM_SLAB_BYTES 8192u
#define MEM_CLS_LARGE 0xFFu
#define MEM_CLS_ALIGNED 0xFEu
#define MEM_GUARD_BYTES (PSP_ALLOC_GUARD? 8u : 0u)
#define MEM_GUARD_BYTE 0x5Au

/* Keep the header exactly 16 bytes so small-class payloads stay 16-byte aligned. */
typedef struct MemHdr {
    uint32_t magic;
    uint16_t cls;
    uint16_t flags;        // alignment used for this block
    uint32_t size;         // requested size
    uint32_t baseDelta;    // aligned blocks: header - raw base
} MemHdr;
typedef char rlpsp_mem_hdr_size_check[(sizeof(MemHdr) == MEM_HDR_SIZE)? 1 : -1];

static const uint16_t kSlotBytes[MEM_CLASSES] = { 32u, 64u, 128u, 256u, 512u, 1024u };
static MemHdr *g_freeHead[MEM_CLASSES];
static unsigned char *g_slabCur[MEM_CLASSES];
static size_t g_slabRem[MEM_CLASSES];

static void mem_write_guard(unsigned char *payload, size_t size)
{
#if PSP_ALLOC_GUARD
    memset(payload + size, MEM_GUARD_BYTE, MEM_GUARD_BYTES);
#else
    (void)payload; (void)size;
#endif
}

static int mem_check_guard(const unsigned char *payload, size_t size)
{
#if PSP_ALLOC_GUARD
    for (size_t i = 0; i < MEM_GUARD_BYTES; i++)
        if (payload[size + i] != MEM_GUARD_BYTE) return 0;
    return 1;
#else
    (void)payload; (void)size;
    return 1;
#endif
}

static void *mem_alloc_locked(size_t size, size_t align, int aligned)
{
    size_t need;
    unsigned char *payload = NULL;
    MemHdr *hdr = NULL;

    if (size == 0u) size = 1u;
    if (align == 0u) align = 16u;
    if (((align & (align - 1u)) != 0u) || (align > 0xFFFFu)) { g_stats.failures++; return NULL; }
    if (align < 16u) align = 16u;
    need = size + MEM_GUARD_BYTES;

    if (align == 16u)
    {
        int cls = -1;
        for (int c = 0; c < (int)MEM_CLASSES; c++)
        {
            if (need <= (size_t)kSlotBytes[c] - MEM_HDR_SIZE) { cls = c; break; }
        }
        if (cls >= 0)
        {
            unsigned char *slot;
            if (g_freeHead[cls] != NULL)
            {
                slot = (unsigned char *)g_freeHead[cls];
                MemHdr **next = (MemHdr **)slot;
                g_freeHead[cls] = *next;
            }
            else
            {
                size_t slotBytes = kSlotBytes[cls];
                if (g_slabRem[cls] < slotBytes)
                {
                    unsigned char *chunk = (unsigned char *)rlpsp_libc_memalign(16u, MEM_SLAB_BYTES);
                    if (chunk == NULL) { g_stats.failures++; return NULL; }
                    g_slabCur[cls] = chunk;
                    g_slabRem[cls] = MEM_SLAB_BYTES;
                    g_stats.slabBytes += MEM_SLAB_BYTES;
                }
                slot = g_slabCur[cls];
                g_slabCur[cls] += slotBytes;
                g_slabRem[cls] -= slotBytes;
            }
            hdr = (MemHdr *)slot;
            payload = slot + MEM_HDR_SIZE;
            hdr->magic = MEM_MAGIC;
            hdr->cls = (uint16_t)cls;
            hdr->flags = 16u;
            hdr->size = (uint32_t)size;
            hdr->baseDelta = 0u;
            mem_write_guard(payload, size);
            if (aligned) g_stats.alignedAllocs++;
            stats_account_alloc(size);
            return payload;
        }
        else
        {
            unsigned char *raw = (unsigned char *)rlpsp_libc_memalign(16u, MEM_HDR_SIZE + need);
            if (raw == NULL) { g_stats.failures++; return NULL; }
            hdr = (MemHdr *)raw;
            payload = raw + MEM_HDR_SIZE;
            hdr->magic = MEM_MAGIC;
            hdr->cls = (uint16_t)MEM_CLS_LARGE;
            hdr->flags = 16u;
            hdr->size = (uint32_t)size;
            hdr->baseDelta = 0u;
            mem_write_guard(payload, size);
            if (aligned) g_stats.alignedAllocs++;
            stats_account_alloc(size);
            return payload;
        }
    }

    {
        unsigned char *raw = (unsigned char *)malloc(size + align + MEM_HDR_SIZE + MEM_GUARD_BYTES);
        if (raw == NULL) { g_stats.failures++; return NULL; }
        uintptr_t p = ((uintptr_t)raw + MEM_HDR_SIZE + (align - 1u)) & ~(uintptr_t)(align - 1u);
        payload = (unsigned char *)p;
        hdr = (MemHdr *)(payload - MEM_HDR_SIZE);
        hdr->magic = MEM_MAGIC;
        hdr->cls = (uint16_t)MEM_CLS_ALIGNED;
        hdr->flags = (uint16_t)align;
        hdr->size = (uint32_t)size;
        hdr->baseDelta = (uint32_t)((uintptr_t)hdr - (uintptr_t)raw);
        mem_write_guard(payload, size);
        g_stats.alignedAllocs++;
        stats_account_alloc(size);
        return payload;
    }
}

static void mem_free_locked(void *ptr)
{
    if (ptr == NULL) return;
    MemHdr *hdr = (MemHdr *)((unsigned char *)ptr - MEM_HDR_SIZE);
    if (hdr->magic != MEM_MAGIC)
    {
        g_stats.badFrees++;
        return;
    }
    size_t size = hdr->size;
    if (!mem_check_guard((const unsigned char *)ptr, size))
    {
        g_stats.guardFailures++;
        g_stats.failures++;
    }
    uint16_t cls = hdr->cls;
    hdr->magic = 0u;
    if (cls < MEM_CLASSES)
    {
        *(void **)hdr = (void *)g_freeHead[cls];
        g_freeHead[cls] = hdr;
    }
    else if (cls == (uint16_t)MEM_CLS_LARGE)
    {
        free(hdr);
    }
    else if (cls == (uint16_t)MEM_CLS_ALIGNED)
    {
        unsigned char *raw = (unsigned char *)hdr - hdr->baseDelta;
        free(raw);
    }
    else
    {
        g_stats.badFrees++;
        return;
    }
    stats_account_free(size);
}

void *rlpspMalloc(size_t size)
{
    MemLock lk = mem_lock();
    void *p = mem_alloc_locked(size, 16u, 0);
    mem_unlock(lk);
    return p;
}

void *rlpspCalloc(size_t count, size_t size)
{
    if ((count != 0u) && (size > (size_t)-1 / count)) { g_stats.failures++; return NULL; }
    size_t total = count * size;
    MemLock lk = mem_lock();
    void *p = mem_alloc_locked(total, 16u, 0);
    mem_unlock(lk);
    if (p != NULL) memset(p, 0, total);
    return p;
}

void *rlpspRealloc(void *ptr, size_t size)
{
    MemLock lk = mem_lock();
    if (ptr == NULL)
    {
        void *p = mem_alloc_locked(size, 16u, 0);
        mem_unlock(lk);
        return p;
    }
    if (rlpspMemIsArenaPtr(ptr))
    {
        g_stats.failures++;
        mem_unlock(lk);
        return NULL;
    }
    if (size == 0u)
    {
        mem_free_locked(ptr);
        mem_unlock(lk);
        return NULL;
    }
    MemHdr *hdr = (MemHdr *)((unsigned char *)ptr - MEM_HDR_SIZE);
    if (hdr->magic != MEM_MAGIC)
    {
        g_stats.badFrees++;
        mem_unlock(lk);
        return NULL;
    }
    size_t oldSize = hdr->size;
    if (hdr->cls < MEM_CLASSES)
    {
        size_t cap = (size_t)kSlotBytes[hdr->cls] - MEM_HDR_SIZE - MEM_GUARD_BYTES;
        if (size <= cap)
        {
            if (size >= oldSize) g_stats.liveBytes += size - oldSize;
            else g_stats.liveBytes -= oldSize - size;
            if (g_stats.liveBytes > g_stats.peakBytes) g_stats.peakBytes = g_stats.liveBytes;
            hdr->size = (uint32_t)size;
            mem_write_guard((unsigned char *)ptr, size);
            mem_unlock(lk);
            return ptr;
        }
    }
    void *np = mem_alloc_locked(size, (hdr->cls == (uint16_t)MEM_CLS_ALIGNED)? hdr->flags : 16u,
                                (hdr->cls == (uint16_t)MEM_CLS_ALIGNED));
    if (np == NULL) { mem_unlock(lk); return NULL; }
    size_t copy = (oldSize < size)? oldSize : size;
    memcpy(np, ptr, copy);
    mem_free_locked(ptr);
    mem_unlock(lk);
    return np;
}

void rlpspFree(void *ptr)
{
    if (ptr == NULL) return;
    if (rlpspMemIsArenaPtr(ptr)) { g_stats.arenaFrees++; return; }
    MemLock lk = mem_lock();
    mem_free_locked(ptr);
    mem_unlock(lk);
}

void *rlpspAllocAligned(size_t size, size_t align)
{
    MemLock lk = mem_lock();
    void *p = mem_alloc_locked(size, align, 1);
    mem_unlock(lk);
    return p;
}

#else /* PSP_ALLOC == 0: libc control wrappers */

void *rlpspMalloc(size_t size)
{
    MemLock lk = mem_lock();
    void *p = malloc(size);
    if (p != NULL) stats_account_alloc(size); else g_stats.failures++;
    mem_unlock(lk);
    return p;
}

void *rlpspCalloc(size_t count, size_t size)
{
    MemLock lk = mem_lock();
    void *p = calloc(count, size);
    if (p != NULL) stats_account_alloc(count * size); else g_stats.failures++;
    mem_unlock(lk);
    return p;
}

void *rlpspRealloc(void *ptr, size_t size)
{
    MemLock lk = mem_lock();
    if (ptr == NULL)
    {
        void *p = malloc(size);
        if (p != NULL) stats_account_alloc(size); else g_stats.failures++;
        mem_unlock(lk);
        return p;
    }
    if (rlpspMemIsArenaPtr(ptr))
    {
        g_stats.failures++;
        mem_unlock(lk);
        return NULL;
    }
    if (size == 0u)
    {
        free(ptr);
        stats_account_free(0u);
        mem_unlock(lk);
        return NULL;
    }
    void *p = realloc(ptr, size);
    if (p == NULL) g_stats.failures++;
    mem_unlock(lk);
    return p;
}

void rlpspFree(void *ptr)
{
    if (ptr == NULL) return;
    if (rlpspMemIsArenaPtr(ptr)) { g_stats.arenaFrees++; return; }
    MemLock lk = mem_lock();
    free(ptr);
    stats_account_free(0u);
    mem_unlock(lk);
}

void *rlpspAllocAligned(size_t size, size_t align)
{
    if (align == 0u) align = 16u;
    if (((align & (align - 1u)) != 0u) || (align > 0xFFFFu))
    {
        MemLock lk = mem_lock();
        g_stats.failures++;
        mem_unlock(lk);
        return NULL;
    }
    if (align < 16u) align = 16u;
    MemLock lk = mem_lock();
    void *p = rlpsp_libc_memalign(align, size? size : 1u);
    if (p != NULL) { g_stats.alignedAllocs++; stats_account_alloc(size); }
    else g_stats.failures++;
    mem_unlock(lk);
    return p;
}

#endif /* PSP_ALLOC */

void *rlpspMemLoadAlloc(size_t size, size_t align)
{
    if ((g_loadArena != NULL) && (g_loadArena->base != NULL) && (size > 0u))
    {
        void *p = rlpspArenaAllocAligned(g_loadArena, size, align? align : 16u);
        if (p != NULL) return p;
    }
    return rlpspAllocAligned(size, align? align : 16u);
}

/* Host/device helper for tests: ABI-visible symbols are exported from libraylib.a. */
