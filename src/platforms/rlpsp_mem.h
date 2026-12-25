/*
 * rlpsp_mem.h - PSP allocator layer, stats and scoped arenas (P11-S16 / Sprint 153).
 *
 * RL_MALLOC/RL_CALLOC/RL_REALLOC/RL_FREE on PLATFORM_PSP route through these exported
 * wrappers (see src/raylib.h). PSP_ALLOC=0 keeps newlib as the backing allocator (control);
 * PSP_ALLOC=1 uses the counting, 16-byte-aligned slab allocator with optional guards.
 * Raw application malloc/free buffers stay libc-owned; every RL_* pointer is freed by RL_FREE.
 *
 * Arenas are caller-owned backing buffers with O(1) reset and no individual free. A load-scope
 * arena can be installed with rlpspMemSetLoadArena(); while active, transient LoadFileData
 * buffers allocate from it and RL_FREE on those pointers is a no-op until scope reset (buffers
 * must not be used after reset).
 */

#ifndef RLPSP_MEM_H
#define RLPSP_MEM_H

#include <stddef.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

typedef struct RlpspMemStats {
    unsigned int mode;          // 0 = libc wrappers, 1 = custom slab allocator
    unsigned int allocs;
    unsigned int frees;
    unsigned int liveBlocks;
    unsigned int peakBlocks;
    size_t liveBytes;
    size_t peakBytes;
    size_t slabBytes;
    unsigned int alignedAllocs;
    unsigned int failures;
    unsigned int guardFailures;
    unsigned int badFrees;
    unsigned int arenaFrees;
} RlpspMemStats;

void *rlpspMalloc(size_t size);
void *rlpspCalloc(size_t count, size_t size);
void *rlpspRealloc(void *ptr, size_t size);
void rlpspFree(void *ptr);
void *rlpspAllocAligned(size_t size, size_t align);     // free with rlpspFree / RL_FREE
int rlpspMemMode(void);                                 // 0 control, 1 slab allocator
void rlpspMemGetStats(RlpspMemStats *out);
void rlpspMemResetPeak(void);

typedef struct RlpspArena {
    unsigned char *base;
    size_t capacity;
    size_t offset;
    size_t peak;
    unsigned int overflows;
    unsigned int resets;
} RlpspArena;

int rlpspArenaInit(RlpspArena *arena, void *backing, size_t capacity);
void *rlpspArenaAlloc(RlpspArena *arena, size_t size);
void *rlpspArenaAllocAligned(RlpspArena *arena, size_t size, size_t align);
void rlpspArenaReset(RlpspArena *arena);
size_t rlpspArenaUsed(const RlpspArena *arena);
size_t rlpspArenaPeak(const RlpspArena *arena);
unsigned int rlpspArenaOverflows(const RlpspArena *arena);

void rlpspMemSetLoadArena(RlpspArena *arena);           // NULL disables the scope
void *rlpspMemLoadAlloc(size_t size, size_t align);    // arena if active/fits, else aligned alloc
int rlpspMemIsArenaPtr(const void *ptr);

#if defined(__cplusplus)
}
#endif

#endif // RLPSP_MEM_H
