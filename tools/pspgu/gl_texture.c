/*
 * gl_texture.c - texture objects on the GE.
 *
 * Task 6 of phase 5. Three things decide the shape of this file:
 *
 *  - The GE has no LUMINANCE or LUMINANCE_ALPHA texture, and raylib's GL11 path hands over
 *    both: every PNG that decodes to grey+alpha (our sprite sheet and the default font atlas)
 *    arrives as GL_LUMINANCE_ALPHA. Those are decoded to RGBA and packed into the texture's
 *    chosen PSM; the default 8888 keeps captures comparable to pspGL.
 *  - Sprint 015: per-texture PSM (default 8888; `PSP_GU_TEXFMT=auto` is the measured 5650/
 *    4444 build) and a direct per-block upload. One swizzle block is 16 bytes x 8 rows; a
 *    128-byte stack tile is filled and written through the uncached EDRAM alias, so the
 *    upload allocates no full-image heap scratch.
 */

#include <string.h>
#include <stdlib.h>

#include "pspgu_internal.h"

#define PSPGU_MAX_TEXTURES 256

typedef struct {
    int used;
    unsigned int offset;        // EDRAM offset of the texels (0 when non-resident)
    unsigned int requestedBytes; // logical allocation size, for reuse and freeing
    int resident;               // 1 = offset holds valid texels
    unsigned int lastUsed;      // pspgu.frames at the last bind/use
    float priority;             // 0..1, higher is kept (glPrioritizeTextures)
    unsigned char *shadow;      // packed linear texels in main RAM, for reload
    unsigned int shadowBytes;
    int width, height;          // logical size the application asked for
    int tbw;                    // texture buffer width: power of two >= width, as GU wants
    int padW, padH;             // allocated size: powers of two >= width/height
    float scaleU, scaleV;       // logical/allocated, for sceGuTexScale
    int swizzled;               // 1 when the texels are in the swizzled layout
    int renderTarget;           // attached to an FBO: no shadow, never evicted
    int pinned;                 // held by an FBO
    int dirty;                  // the GE wrote it; TexSync+TexFlush before sampling
    int warnedNonSwizzle;       // the dimensions were complained about once
    unsigned int guFormat;      // GU_PSM_*
    int cooked;                 // 109: palette + pre-swizzled levels from a blob
    int levels;                 // mip levels (1 for a cooked flat texture)
    int paletteBytes;           // 109: CLUT size in bytes
    unsigned char *paletteRam;  // 109: RAM copy for sceGuClutLoad
    unsigned int levelOffset[8];// 109: offsets relative to t->offset, palette first
    int levelBytes[8];
    int filter;                 // mag filter: GU_NEAREST / GU_LINEAR
    int minFilter;              // min filter, may be a GU_*_MIPMAP_* value
    int wrap;                   // GU_REPEAT / GU_CLAMP for both axes
} PspGuTexture;

static PspGuTexture textures[PSPGU_MAX_TEXTURES];
static unsigned int currentTexture = 0;
static unsigned int defaultTexture = 0;
static int textureLogEnabled = 1;       // probes turn the per-texture line off while timing

// T3: the standard 16-byte-block / 8-row swizzle, the same one PSPRuntime's SwizzleFast
// and the reference samples use. Swizzling changes no texel, only the order, so a correct
// implementation must leave every capture identical - that is exactly how it is verified.
// PSP_GU_NO_SWIZZLE=1 keeps the linear layout for the A/B.
#ifndef PSP_GU_NO_SWIZZLE
    #define PSPGU_SWIZZLE 1
#else
    #define PSPGU_SWIZZLE 0
#endif

// Where texel (x,y) lives in the swizzled layout - needed for sub-image updates. A
// swizzle block is 16 bytes x 8 rows: 4 texels wide at 8888, 8 at 16-bit.
static unsigned int swizzledOffset(int x, int y, int tbw, int bpp)
{
    unsigned int widthBytes = (unsigned int)tbw*(unsigned int)bpp;
    unsigned int texelsPerBlock = 16u/(unsigned int)bpp;
    unsigned int block = (unsigned int)((y/8)*(widthBytes/16) + (x/(int)texelsPerBlock))*128;

    return block + (unsigned int)((y%8)*16) +
           (unsigned int)((x%(int)texelsPerBlock)*bpp);
}

static int nextPow2(int v)
{
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

static PspGuTexture *lookup(unsigned int id)
{
    if ((id == 0) || (id >= PSPGU_MAX_TEXTURES)) return NULL;
    return (textures[id].used)? &textures[id] : NULL;
}

// A 2-byte source is EITHER a packed 16-bit colour (RGB565/RGBA5551/RGBA4444) OR two
// 8-bit channels (LUMINANCE_ALPHA). Confusing the two decodes grey+alpha as RGB565, which
// is what turned our sprite sheet and font atlas into nonsense colours - the last 32.6 %
// of the frame. Branch on the type, never on the byte count.
static int isPacked16(GLenum type)
{
    return (type == GL_UNSIGNED_SHORT_5_6_5) ||
           (type == GL_UNSIGNED_SHORT_5_5_5_1) ||
           (type == GL_UNSIGNED_SHORT_4_4_4_4);
}

static int sourceBytesPerPixel(GLenum format, GLenum type)
{
    if (type == GL_UNSIGNED_SHORT_5_6_5)    return 2;
    if (type == GL_UNSIGNED_SHORT_5_5_5_1)  return 2;
    if (type == GL_UNSIGNED_SHORT_4_4_4_4)  return 2;

    switch (format)
    {
        case GL_RGBA:            return 4;
        case GL_RGB:             return 3;
        case GL_LUMINANCE_ALPHA: return 2;
        case GL_LUMINANCE:       return 1;
        default:                 return 4;
    }
}

static int bytesPerTexel(unsigned int guFormat)
{
    return (guFormat == GU_PSM_8888)? 4 : 2;
}

// Decode one source pixel to 8-bit RGBA. Every upload path goes through this, so a
// packed 16-bit source is decoded by its TYPE: 565, 5551 and 4444 are different layouts,
// and the old code decoded all three as 565.
static void readSourceRGBA(const unsigned char *p, GLenum format, GLenum type,
                           int *r, int *g, int *b, int *a)
{
    if (isPacked16(type))
    {
        unsigned short v = *(const unsigned short *)p;

        switch (type)
        {
            case GL_UNSIGNED_SHORT_5_6_5:
                *r = (v & 0x1F) << 3; *g = ((v >> 5) & 0x3F) << 2;
                *b = ((v >> 11) & 0x1F) << 3; *a = 255; break;
            case GL_UNSIGNED_SHORT_5_5_5_1:
                *r = (v & 0x1F) << 3; *g = ((v >> 5) & 0x1F) << 3;
                *b = ((v >> 10) & 0x1F) << 3; *a = (v & 0x8000)? 255 : 0; break;
            case GL_UNSIGNED_SHORT_4_4_4_4:
                *r = (v & 0x0F) << 4; *g = ((v >> 4) & 0x0F) << 4;
                *b = ((v >> 8) & 0x0F) << 4; *a = ((v >> 12) & 0x0F) << 4; break;
            default:
                *r = *g = *b = *a = 255; break;
        }
        return;
    }

    switch (format)
    {
        case GL_RGBA:            *r = p[0]; *g = p[1]; *b = p[2]; *a = p[3]; break;
        case GL_RGB:             *r = p[0]; *g = p[1]; *b = p[2]; *a = 255; break;
        case GL_LUMINANCE_ALPHA: *r = *g = *b = p[0]; *a = p[1]; break;
        case GL_LUMINANCE:       *r = *g = *b = p[0]; *a = 255; break;
        default:                 *r = *g = *b = *a = 255; break;
    }
}

// Pack RGBA into the destination PSM. 5650 and 4444 put red in the low bits, matching the
// framebuffer expansion the readback proved; a red/blue swap in an `auto` capture means
// this order is wrong, not the source.
static unsigned int packRGBA(int r, int g, int b, int a, unsigned int fmt)
{
    if (fmt == GU_PSM_5650)
        return ((unsigned)(r >> 3) & 0x1F) |
               (((unsigned)(g >> 2) & 0x3F) << 5) |
               (((unsigned)(b >> 3) & 0x1F) << 11);

    if (fmt == GU_PSM_4444)
        return ((unsigned)(r >> 4) & 0x0F) |
               (((unsigned)(g >> 4) & 0x0F) << 4) |
               (((unsigned)(b >> 4) & 0x0F) << 8) |
               (((unsigned)(a >> 4) & 0x0F) << 12);

    // P10-S32: 5551 has one alpha bit; gradients cannot survive it, 4444 is the
    // translucency format. Packed here so an explicit request can reach the GE.
    if (fmt == GU_PSM_5551)
        return ((unsigned)(r >> 3) & 0x1F) |
               (((unsigned)(g >> 3) & 0x1F) << 5) |
               (((unsigned)(b >> 3) & 0x1F) << 10) |
               ((a >= 128)? 0x8000u : 0u);

    return ((unsigned)a << 24) | ((unsigned)b << 16) | ((unsigned)g << 8) | (unsigned)r;
}

// Sprint 015 T2: choose a format per texture. 8888 is the default (pixel parity); `auto`
// is the measured build. Only an opaque GL_RGB source becomes 5650; an RGBA source
// becomes 4444 only when every alpha is 0 or 255. A GRAY_ALPHA source (the font atlas)
// always stays 8888: its two bytes are luminance+alpha, not a packed 16-bit colour, and
// the 4444 path would turn glyphs into solid blocks.
static unsigned int chooseFormat(GLenum format, GLenum type, const unsigned char *pixels,
                                 int width, int height)
{
    // The font atlas arrives as luminance+alpha and has no packed-colour representation;
    // an explicit request must not turn glyphs into blocks.
    if ((format == GL_LUMINANCE_ALPHA) || (format == GL_LUMINANCE)) return GU_PSM_8888;

    // P10-S32: an explicit request wins over the build's heuristic. The app can choose
    // 5650 for an RGBA source deliberately (alpha is then dropped) - that is its call,
    // and the gate records the result.
    if (pspgu.textureFormat >= 0) return (unsigned int)pspgu.textureFormat;

    // 115: AUTO (-1) is an explicit per-app request or the build default, never an
    // implicit one. The heuristic is always compiled so the app switch works at runtime.
    if ((pspgu.textureFormat < 0) && (pixels != NULL))
    {
        if ((type == GL_UNSIGNED_BYTE) && (format == GL_RGB)) return GU_PSM_5650;

        if ((type == GL_UNSIGNED_BYTE) && (format == GL_RGBA))
        {
            // 4444 only when the source survives it: binary alpha AND a colour error of
            // at most 8 per channel after 4-bit quantisation (103's gate). 114's T2
            // showed the format matters to fetch; this keeps the pixel promise.
            int bytes = sourceBytesPerPixel(format, type);
            int ok = 1;
            unsigned char expand[16];

            for (int q = 0; q < 16; q++) expand[q] = (unsigned char)((q << 4) | q);

            for (int i = 0; i < width*height; i++)
            {
                const unsigned char *p = pixels + (size_t)i*bytes;
                if ((p[3] != 0) && (p[3] != 255)) { ok = 0; break; }

                for (int c = 0; c < 3; c++)
                {
                    int e = p[c] - expand[p[c] >> 4];
                    if (e < 0) e = -e;
                    if (e > 8) { ok = 0; break; }
                }
                if (!ok) break;
            }
            if (ok) return GU_PSM_4444;
        }
    }

    return GU_PSM_8888;
}

static unsigned int texBytes(const PspGuTexture *t)
{
    if (t->cooked)
    {
        unsigned int total = (unsigned int)t->paletteBytes;
        for (int i = 0; i < t->levels; i++) total += (unsigned int)t->levelBytes[i];
        return total;
    }
    return (unsigned int)t->padW*(unsigned int)t->padH*(unsigned int)bytesPerTexel(t->guFormat);
}

// P10-S56: one source read, one cached write to the shadow, then the swizzled blocks are
// written to VRAM directly from the shadow (the earlier 8-row band copy was removed).
// Only used when the source pitch equals tbw and the image is swizzled.
static inline void pspguCopy16(unsigned char *dst, const unsigned char *src)
{
    if ((((unsigned int)dst | (unsigned int)src) & 3u) == 0)
    {
        const unsigned int *s = (const unsigned int *)src;
        unsigned int *d = (unsigned int *)dst;
        d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
    }
    else memcpy(dst, src, 16);
}

#if PSPGU_FUSED_UPLOAD
// srcBpp is the SOURCE stride: 4 copies rows, 3 expands 24-bit rows with an opaque alpha.
static void uploadTexelsFused(PspGuTexture *t, const unsigned char *pixels, int srcBpp)
{
    int bpp = bytesPerTexel(t->guFormat);
    unsigned int widthBytes = (unsigned int)t->tbw*(unsigned int)bpp;
    unsigned int texelsPerBlock = 16u/(unsigned int)bpp;
    unsigned int chunkRow = (unsigned int)t->width*(unsigned int)bpp;
    unsigned int copyH = (unsigned int)t->height;
    unsigned char *base = (unsigned char *)0x44000000 + t->offset;

    for (unsigned int by = 0; by < copyH; by += 8)
    {
        unsigned int rows = copyH - by;
        if (rows > 8) rows = 8;

        for (unsigned int row = 0; row < rows; row++)
        {
            const unsigned char *src = pixels + (size_t)(by + row)*(unsigned int)t->width*(unsigned int)srcBpp;
            unsigned char *dst = t->shadow + (size_t)(by + row)*(size_t)widthBytes;

            if (srcBpp == 4)
            {
                memcpy(dst, src, chunkRow);
            }
            else if (srcBpp == 2)
            {
                unsigned int *dst32 = (unsigned int *)dst;
                unsigned int x = 0;

                if (((((unsigned int)src | (unsigned int)dst) & 3u) == 0) &&
                    (((unsigned int)t->width & 1u) == 0))
                {
                    const unsigned int *src32 = (const unsigned int *)src;
                    for (; x + 1 < (unsigned int)t->width; x += 2, src32++)
                    {
                        unsigned int s = *src32;
                        dst32[x] = (s & 0xFFu)*0x00010101u | ((s & 0xFF00u) << 16);
                        dst32[x + 1] = ((s >> 16) & 0xFFu)*0x00010101u | (s & 0xFF000000u);
                    }
                }
                else
                {
                    const unsigned short *src16 = (const unsigned short *)src;
                    for (; x + 1 < (unsigned int)t->width; x += 2, src16 += 2)
                    {
                        unsigned int s = (unsigned int)src16[0] | ((unsigned int)src16[1] << 16);
                        dst32[x] = (s & 0xFFu)*0x00010101u | ((s & 0xFF00u) << 16);
                        dst32[x + 1] = ((s >> 16) & 0xFFu)*0x00010101u | (s & 0xFF000000u);
                    }
                }
                if (x < (unsigned int)t->width)
                {
                    unsigned int s = ((const unsigned short *)src)[x];
                    dst32[x] = (s & 0xFFu)*0x00010101u | ((s & 0xFF00u) << 16);
                }
            }
            else
            {
                unsigned int *dst32 = (unsigned int *)dst;
                for (unsigned int x = 0; x < (unsigned int)t->width; x++, src += srcBpp)
                {
                    unsigned int p;

                    if (srcBpp == 3) p = (unsigned)src[0] | ((unsigned)src[1] << 8) | ((unsigned)src[2] << 16) |
                                         0xFF000000u;
                    else             p = (unsigned)src[0] | ((unsigned)src[0] << 8) | ((unsigned)src[0] << 16) |
                                         0xFF000000u;
                    dst32[x] = p;
                }
            }
        }

        for (unsigned int bx = 0; bx < (unsigned int)t->width; bx += texelsPerBlock)
        {
            unsigned int block = (by/8)*(widthBytes/16) + bx/texelsPerBlock;

            for (unsigned int row = 0; row < rows; row++)
                pspguCopy16(base + (size_t)block*128 + row*16,
                            t->shadow + (size_t)(by + row)*(size_t)widthBytes + bx*(unsigned int)bpp);
        }
    }

    sceKernelDcacheWritebackRange(base, (unsigned int)(copyH*widthBytes));
}
#endif

// Write the packed linear shadow to VRAM. The destination is the swizzled block layout,
// read directly from the cached shadow (P10-S56 removed the 8-row band copy), followed
// by one exact range writeback. No full-image scratch and no whole-cache invalidate.
static void uploadShadowToVram(PspGuTexture *t)
{
    if (t->cooked)
    {
        // 109: the shadow is the cooked blob (palette + pre-swizzled levels), so a reload
        // is one linear copy, not a re-cook.
        unsigned int total = texBytes(t);
        if (!t->shadow || (t->shadowBytes < total)) return;
        memcpy((unsigned char *)0x44000000 + t->offset, t->shadow, total);
        return;
    }

    int bpp = bytesPerTexel(t->guFormat);
    unsigned int widthBytes = (unsigned int)t->tbw*(unsigned int)bpp;
    unsigned int texelsPerBlock = 16u/(unsigned int)bpp;
    unsigned int bandRow = widthBytes;
    unsigned int total = bandRow*(unsigned int)t->padH;
    // P10-S33: only the logical area is sampled; the padding stays zero. Copying the
    // padded 512x256 image instead of 320x200 doubled the uncached EDRAM writes.
    unsigned int copyW = ((unsigned int)t->width + (texelsPerBlock - 1)) & ~(texelsPerBlock - 1);
    unsigned int copyH = (unsigned int)t->height;
    unsigned char *base = (unsigned char *)0x44000000 + t->offset;

    if (!t->shadow || (t->shadowBytes < total)) return;
    if (copyW > (unsigned int)t->tbw) copyW = (unsigned int)t->tbw;
    if (copyH > (unsigned int)t->padH) copyH = (unsigned int)t->padH;

    if (!t->swizzled)
    {
        for (unsigned int y = 0; y < copyH; y++)
            memcpy(base + (size_t)y*widthBytes, t->shadow + (size_t)y*bandRow, (size_t)copyW*bpp);
        sceKernelDcacheWritebackRange(base, (unsigned int)(copyH*widthBytes));
        return;
    }

    if ((t->tbw > 1024) || (t->padH > 1024))
    {
        pspguLog("texture %ux%u: %d x %d buffer exceeds the GE 1024-pixel limit",
                 t->width, t->height, t->tbw, t->padH);
        return;
    }

    // Swizzle directly from the cached shadow (removes the old 8-row band copy).
    for (unsigned int by = 0; by < copyH; by += 8)
    {
        unsigned int rows = copyH - by;
        if (rows > 8) rows = 8;

        for (unsigned int bx = 0; bx < copyW; bx += texelsPerBlock)
        {
            unsigned int block = (by/8)*(widthBytes/16) + bx/texelsPerBlock;
            for (unsigned int row = 0; row < rows; row++)
                pspguCopy16(base + (size_t)block*128 + row*16,
                            t->shadow + (size_t)(by + row)*bandRow + bx*(unsigned int)bpp);
        }
    }

    sceKernelDcacheWritebackRange(base, (unsigned int)(copyH*widthBytes));
}

// Decode the source into the packed linear shadow, then write it to VRAM. The shadow is
// the reload source for residency; padding is zeroed here, once.
static void uploadTexels(PspGuTexture *t, const unsigned char *pixels, GLenum format, GLenum type)
{
    int bpp = bytesPerTexel(t->guFormat);
    unsigned int bandRow = (unsigned int)t->tbw*(unsigned int)bpp;
    unsigned int total = bandRow*(unsigned int)t->padH;
    int bytes = sourceBytesPerPixel(format, type);

    if (!t->shadow || (t->shadowBytes < total)) return;

#if PSPGU_TEXTURE_LOG
    // P10-S32 T0: the format census, opt-in so the shipped driver stays byte-identical.
    if (textureLogEnabled)
        pspguLog("texture %ux%u fmt=%s bpp=%d", t->width, t->height,
                 (t->guFormat == GU_PSM_4444)? "4444" : (t->guFormat == GU_PSM_5551)? "5551" :
                 (t->guFormat == GU_PSM_5650)? "5650" : "8888", bpp);
#endif

    t->swizzled = PSPGU_SWIZZLE? 1 : 0;

    // P10-S42 T2c: every texel of the logical area is written below, so the only bytes
    // that need zeroing are padding. A power-of-two texture has none, and the 256 KB
    // memset cost 2.5 ms of the path for nothing.
    if (((unsigned int)t->width < (unsigned int)t->tbw) || ((unsigned int)t->height < (unsigned int)t->padH))
        memset(t->shadow, 0, total);

#if PSPGU_UPLOAD_STATS
    unsigned int tDecode0 = sceKernelGetSystemTimeLow();
#endif
    int usedRowCopy = 0;
    int didFused = 0;

    // P10-S42 T2: when the source is already the destination format, the per-texel
    // read/pack round trip is the identity. Copy rows at the shadow's tbw pitch; the
    // memset above has already zeroed the padding columns.
    if ((PSPGU_NO_ROWCOPY == 0) && (format == GL_RGBA) && (type == GL_UNSIGNED_BYTE) &&
        (t->guFormat == GU_PSM_8888) && (bytes == 4))
    {
        usedRowCopy = 1;
#if PSPGU_FUSED_UPLOAD
        if (t->swizzled && ((unsigned int)t->width == (unsigned int)t->tbw) &&
            (t->padH >= (unsigned int)t->height))
        {
            // Fused: source -> band -> {shadow, swizzled VRAM}. Replaces the shadow copy
            // and the later uploadShadowToVram read in one pass (P10-S42 T2d).
            uploadTexelsFused(t, pixels, bytes);
            usedRowCopy = 2;
            didFused = 1;
        }
        else
#endif
        if ((unsigned int)t->width == (unsigned int)t->tbw)
        {
            // Source and destination pitch are equal: one linear copy, no row loop.
            memcpy(t->shadow, pixels, (size_t)t->width*t->height*4);
        }
        else
        {
            for (unsigned int y = 0; y < (unsigned int)t->height; y++)
            {
                memcpy(t->shadow + (size_t)y*(unsigned int)t->tbw*4,
                       pixels + (size_t)y*(unsigned int)t->width*4,
                       (size_t)t->width*4);
            }
        }
    }
    else if ((format == GL_RGBA) && (type == GL_UNSIGNED_BYTE) && (bytes == 4) &&
             ((t->guFormat == GU_PSM_5650) || (t->guFormat == GU_PSM_4444)))
    {
        // P10-S42 T3: the common 16-bit upload — hoist both format switches out of the
        // loop, walk the source linearly and write 2 texels per iteration.
        for (unsigned int y = 0; y < (unsigned int)t->height; y++)
        {
            const unsigned char *src = pixels + (size_t)y*(unsigned int)t->width*4;
            unsigned short *dst = (unsigned short *)(t->shadow + (size_t)y*(unsigned int)t->tbw*2);

            unsigned int x = 0;

            if (t->guFormat == GU_PSM_5650)
            {
                // Two texels per 32-bit store: the console has no byte-pair store, and
                // two 16-bit stores per iteration cost most of this loop.
                for (; x + 1 < (unsigned int)t->width; x += 2, src += 8)
                {
                    // Two 32-bit loads, not eight byte loads: the source is 4-byte aligned.
                    unsigned int p0 = *(const unsigned int *)src;
                    unsigned int p1 = *(const unsigned int *)(src + 4);
                    unsigned int a = ((p0 >> 0) >> 3 & 0x1F) | (((p0 >> 8) >> 2 & 0x3F) << 5) |
                                     (((p0 >> 16) >> 3 & 0x1F) << 11);
                    unsigned int b = ((p1 >> 0) >> 3 & 0x1F) | (((p1 >> 8) >> 2 & 0x3F) << 5) |
                                     (((p1 >> 16) >> 3 & 0x1F) << 11);
                    *(unsigned int *)(dst + x) = a | (b << 16);
                }
                if (x < (unsigned int)t->width)
                    dst[x] = (unsigned short)(((src[0] >> 3) & 0x1F) | (((src[1] >> 2) & 0x3F) << 5) |
                                              (((src[2] >> 3) & 0x1F) << 11));
            }
            else
            {
                for (; x + 1 < (unsigned int)t->width; x += 2, src += 8)
                {
                    unsigned int p0 = *(const unsigned int *)src;
                    unsigned int p1 = *(const unsigned int *)(src + 4);
                    unsigned int a = ((p0 >> 4) & 0x0F) | (((p0 >> 12) & 0x0F) << 4) |
                                     (((p0 >> 20) & 0x0F) << 8) | (((p0 >> 28) & 0x0F) << 12);
                    unsigned int b = ((p1 >> 4) & 0x0F) | (((p1 >> 12) & 0x0F) << 4) |
                                     (((p1 >> 20) & 0x0F) << 8) | (((p1 >> 28) & 0x0F) << 12);
                    *(unsigned int *)(dst + x) = a | (b << 16);
                }
                if (x < (unsigned int)t->width)
                    dst[x] = (unsigned short)(((src[0] >> 4) & 0x0F) | (((src[1] >> 4) & 0x0F) << 4) |
                                              (((src[2] >> 4) & 0x0F) << 8) | (((src[3] >> 4) & 0x0F) << 12));
            }
        }
    }
    else if (((format == GL_LUMINANCE_ALPHA) || (format == GL_LUMINANCE)) &&
             (type == GL_UNSIGNED_BYTE) && (t->guFormat == GU_PSM_8888) && ((bytes == 2) || (bytes == 1)))
    {
        // P10-S44: the font atlas arrives as LUMINANCE_ALPHA (or L) and paid the per-texel
        // loop: 512x256 cost 30.3 ms of decode. Expand to grey+alpha, fused where possible.
#if PSPGU_FUSED_UPLOAD
        if (t->swizzled && ((unsigned int)t->width == (unsigned int)t->tbw) &&
            (t->padH >= (unsigned int)t->height))
        {
            uploadTexelsFused(t, pixels, bytes);
            usedRowCopy = 1;
            didFused = 1;
        }
        else
#endif
        for (unsigned int y = 0; y < (unsigned int)t->height; y++)
        {
            const unsigned char *src = pixels + (size_t)y*(unsigned int)t->width*(unsigned int)bytes;
            unsigned char *dst = t->shadow + (size_t)y*(unsigned int)t->tbw*4;

            for (unsigned int x = 0; x < (unsigned int)t->width; x++)
            {
                unsigned int p;

                if (bytes == 2) p = (unsigned)src[0] | ((unsigned)src[0] << 8) | ((unsigned)src[0] << 16) |
                                    ((unsigned)src[1] << 24);
                else            p = (unsigned)src[0] | ((unsigned)src[0] << 8) | ((unsigned)src[0] << 16) |
                                    0xFF000000u;

                *(unsigned int *)(dst + (size_t)x*4) = p;
                src += bytes;
            }
        }
    }
    else if ((PSPGU_NO_RGBFAST == 0) && (format == GL_RGB) && (type == GL_UNSIGNED_BYTE) && (bytes == 3) &&
             (t->guFormat == GU_PSM_8888))
    {
        // P10-S43: 24-bit sources are what a plain PNG decodes to (load_path's logo.png is
        // R8G8B8). The per-texel fallback cost 21 ms for 256^2; the fused one-read path
        // expands each band once and writes the shadow and VRAM from it.
#if PSPGU_FUSED_UPLOAD
        if (t->swizzled && ((unsigned int)t->width == (unsigned int)t->tbw) &&
            (t->padH >= (unsigned int)t->height))
        {
            uploadTexelsFused(t, pixels, 3);
            usedRowCopy = 1;
            didFused = 1;
        }
        else
#endif
        for (unsigned int y = 0; y < (unsigned int)t->height; y++)
        {
            const unsigned char *src = pixels + (size_t)y*(unsigned int)t->width*3;
            unsigned char *dst = t->shadow + (size_t)y*(unsigned int)t->tbw*4;

            for (unsigned int x = 0; x < (unsigned int)t->width; x++)
            {
                unsigned int p = (unsigned)src[0] | ((unsigned)src[1] << 8) | ((unsigned)src[2] << 16);
                *(unsigned int *)(dst + (size_t)x*4) = p | 0xFF000000u;
                src += 3;
            }
        }
    }
    else if ((PSPGU_NO_RGBFAST == 0) && (format == GL_RGB) && (type == GL_UNSIGNED_BYTE) && (bytes == 3) &&
             ((t->guFormat == GU_PSM_5650) || (t->guFormat == GU_PSM_4444)))
    {
        // Same expansion into a 16-bit destination. A 3-byte stride rules out the two-texel
        // 32-bit store the RGBA path uses, so the branch is hoisted per row instead.
        for (unsigned int y = 0; y < (unsigned int)t->height; y++)
        {
            const unsigned char *src = pixels + (size_t)y*(unsigned int)t->width*3;
            unsigned short *dst = (unsigned short *)(t->shadow + (size_t)y*(unsigned int)t->tbw*2);

            if (t->guFormat == GU_PSM_5650)
            {
                for (unsigned int x = 0; x < (unsigned int)t->width; x++, src += 3)
                    dst[x] = (unsigned short)(((src[0] >> 3) & 0x1F) | (((src[1] >> 2) & 0x3F) << 5) |
                                              (((src[2] >> 3) & 0x1F) << 11));
            }
            else
            {
                for (unsigned int x = 0; x < (unsigned int)t->width; x++, src += 3)
                    dst[x] = (unsigned short)(((src[0] >> 4) & 0x0F) | (((src[1] >> 4) & 0x0F) << 4) |
                                              (((src[2] >> 4) & 0x0F) << 8) | 0xF000);
            }
        }
    }
    else
    {
        for (unsigned int y = 0; y < (unsigned int)t->height; y++)
        {
            for (unsigned int x = 0; x < (unsigned int)t->width; x++)
            {
                int r, g, b, a;
                unsigned int texel;

                readSourceRGBA(pixels + ((size_t)y*t->width + x)*bytes, format, type, &r, &g, &b, &a);
                texel = packRGBA(r, g, b, a, t->guFormat);

                if (bpp == 4) *(unsigned int *)(t->shadow + ((size_t)y*t->tbw + x)*4) = texel;
                else *(unsigned short *)(t->shadow + ((size_t)y*t->tbw + x)*2) = (unsigned short)texel;
            }
        }
    }

#if PSPGU_UPLOAD_STATS
    unsigned int tDecode1 = sceKernelGetSystemTimeLow();
#endif

    if (!t->swizzled && !t->warnedNonSwizzle)
    {
        pspguLog("texture %ux%u: swizzle disabled by build (PSP_GU_NO_SWIZZLE)", t->width, t->height);
        t->warnedNonSwizzle = 1;
    }

    if (!didFused) uploadShadowToVram(t);

#if !PSPGU_UPLOAD_STATS
    (void)usedRowCopy;
#endif

#if PSPGU_UPLOAD_STATS
    {
        unsigned int tEnd = sceKernelGetSystemTimeLow();
        pspguLog("UPLOADSTAT %ux%u %s decode=%u copy=%u row=%d us", t->width, t->height,
                 (t->guFormat == GU_PSM_4444)? "4444" : (t->guFormat == GU_PSM_5551)? "5551" :
                 (t->guFormat == GU_PSM_5650)? "5650" : "8888",
                 tDecode1 - tDecode0, tEnd - tDecode1, usedRowCopy);
    }
#endif
}

// Push the bound texture's state into the GE, which has no texture objects of its own
static void applyTexture(PspGuTexture *t)
{
    pspguBeginFrame();

    // sceGuTexImage width/height are capped at 512. For a larger texture this binds the
    // first window; glDrawArrays replaces it with the correct window per draw.
    int winW = (t->padW > 512)? 512 : t->padW;
    int winH = (t->padH > 512)? 512 : t->padH;
    float scaleU = ((t->padW > 512) || (t->padH > 512))? 1.0f : t->scaleU;
    float scaleV = ((t->padW > 512) || (t->padH > 512))? 1.0f : t->scaleV;

    if (t->cooked)
    {
        // 109: palette first, then every level; the GE picks the mip by its own filter.
        unsigned char *base = (unsigned char *)sceGeEdramGetAddr() + t->offset;
        int clut_blocks = t->paletteBytes / 32;   // 8 blocks x 32 entries = 256 colours
        static unsigned int lastLogged = 0;

        if ((unsigned int)(t - textures) != lastLogged)
        {
            pspguLog("apply cooked id=%u off=%u tbw=%d levels=%d clut=%dB scale=%.2f",
                     (unsigned int)(t - textures), t->offset, t->tbw, t->levels,
                     t->paletteBytes, t->scaleU);
            lastLogged = (unsigned int)(t - textures);
        }

        if (t->paletteBytes > 0)
        {
            sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
            sceGuClutLoad(clut_blocks, t->paletteRam? (const void *)t->paletteRam : (const void *)base);
        }
        sceGuTexMode(t->guFormat, t->levels - 1, 0, GU_TRUE);

        // Per-level binding (T3). A single-base bind was tried on 2026-12-07 and crashed
        // the console; until that is understood, each level keeps its own TexImage.
        int lw = t->padW, lh = t->padH;
        for (int lv = 0; lv < t->levels; lv++)
        {
            sceGuTexImage(lv, (lw > 512)? 512 : lw, (lh > 512)? 512 : lh, lw,
                          base + t->levelOffset[lv]);
            lw = (lw > 1)? lw / 2 : 1;
            lh = (lh > 1)? lh / 2 : 1;
        }
    }
    else
    {
        sceGuTexMode(t->guFormat, 0, 0, t->swizzled? GU_TRUE : GU_FALSE);
        // GU samples the allocated (padded) image. The logical size is restored by TexScale.
        sceGuTexImage(0, winW, winH, t->tbw,
                      (void *)((unsigned char *)sceGeEdramGetAddr() + t->offset));
    }
    // GU_TCC_RGBA: take the ALPHA from the texture, not from the vertex colour. Without
    // it every texel is opaque (the fragment alpha becomes the vertex alpha, which the
    // batcher always sends as 255) - which is exactly how a 50 %-alpha texel rendered as
    // full opacity and a transparent one as opaque black. Every reference sets this pair;
    // PSPRuntime gpumanager.cpp:126, PGE pgeGfx.c:170.
    // GE draw buffers do not retain alpha in any tested format (8888, 4444 and 5551 all
    // read back alpha 0), so render targets are sampled as opaque RGB rather than letting
    // TCC_RGBA read a zero alpha and blend them away.
    sceGuTexFunc(pspgu.texEnvMode, t->renderTarget? GU_TCC_RGB : GU_TCC_RGBA);
    sceGuTexEnvColor(pspgu.texEnvColor);
    // P7-S7 T7a: honour the texture's own filters on render targets too (defaults stay
    // GU_NEAREST from rlLoadTexture; apps may request BILINEAR explicitly).
    sceGuTexFilter(t->minFilter, t->filter);
    sceGuTexWrap(t->wrap, t->wrap);
    // GU's texture coordinate transform is not identity by default, and every reference
    // engine sets it explicitly right here (PSPRuntime gpumanager.cpp:128, PGE pgeGfx.c:174).
    // Leaving it unset makes every sample come from one texel - "wrong texel" with the
    // right texture bound.
    // Sprint 012's open item: TexScale is identity only for a power-of-two texture. A
    // padded one needs the logical/allocated ratio, or every sample is compressed into
    // the top-left of the padded image.
    sceGuTexScale(scaleU, scaleV);
    sceGuTexOffset(0.0f, 0.0f);
#if PSPGU_TEXSYNC_FIRST
    // The reference samples (local notes §5) put the read-out barrier before the cache flush:
    // TexSync blocks texture read-out until the GE's frame-buffer write completes,
    // then TexFlush drops the cache (local notes §1: sceGuTexSync).
    if (t->dirty)
    {
        sceGuTexSync();
        t->dirty = 0;
    }
    sceGuTexFlush();
#else
    sceGuTexFlush();
    if (t->dirty)
    {
        // The GE wrote this target; make the next texture load wait for that write.
        sceGuTexSync();
        t->dirty = 0;
    }
#endif
}

// Evict until one span can satisfy `bytes`. Priority is the strong weight; age breaks
// ties. A texture used in the last 2 frames is pinned: a list in flight may still sample
// it. If every candidate is pinned, finish and wait for the lists, then retry. If the
// total free is enough but no single span is (fragmentation), the evictions coalesce it;
// that is counted as `coalesced`, not as a data-moving compaction.
static int residencyEvictFor(unsigned int bytes, PspGuTexture *exclude)
{
    int waited = 0, evicted = 0;
    int totalEnough = (pspguVramFreeBytes() >= bytes);

    while (pspguVramLargestBytes() < bytes)
    {
        int victim = -1;
        float bestPriority = 2.0f;
        unsigned int bestAge = 0;

        for (unsigned int i = 2; i < PSPGU_MAX_TEXTURES; i++)
        {
            PspGuTexture *t = &textures[i];

            if (!t->used || !t->resident || !t->shadow) continue;
            if (t == exclude) continue;
            if (i == pspgu.boundTexture) continue;
            if (!waited && ((pspgu.frames - t->lastUsed) <= 2)) continue;

            unsigned int age = pspgu.frames - t->lastUsed;

            if ((t->priority < bestPriority) ||
                ((t->priority == bestPriority) && (age > bestAge)))
            {
                bestPriority = t->priority;
                bestAge = age;
                victim = (int)i;
            }
        }

        if (victim < 0)
        {
            if (!waited)
            {
                pspguFinishAndWait();
                waited = 1;
                continue;
            }
            return 0;
        }

        PspGuTexture *v = &textures[victim];
        pspguVramFree(v->offset);
        v->offset = 0;
        v->resident = 0;
        pspgu.residencyEvictions++;
        evicted = 1;
    }

    if (evicted && totalEnough) pspgu.residencyCoalesced++;
    return 1;
}

static int residencyAlloc(PspGuTexture *t, unsigned int bytes)
{
    unsigned int off = pspguVramAlloc(bytes);

    if (off == 0)
    {
        if (!residencyEvictFor(bytes, t))
        {
            pspgu.residencyFailed++;
            return 0;
        }

        off = pspguVramAlloc(bytes);
        if (off == 0)
        {
            pspgu.residencyFailed++;
            return 0;
        }
    }

    t->offset = off;
    t->requestedBytes = bytes;
    t->resident = 1;
    return 1;
}

static int residencyMakeResident(PspGuTexture *t)
{
    if (t->resident) return 1;
    if (!t->shadow || (t->padW <= 0) || (t->padH <= 0)) return 0;

    unsigned int bytes = texBytes(t);

    if (!residencyAlloc(t, bytes)) return 0;

    uploadShadowToVram(t);
    pspgu.residencyReloads++;
#if PSPGU_TEXTURE_LOG
    pspguLog("texture %u reload fmt=%s bpp=%d", (unsigned int)(t - textures),
             (t->guFormat == GU_PSM_4444)? "4444" : (t->guFormat == GU_PSM_5551)? "5551" :
             (t->guFormat == GU_PSM_5650)? "5650" : "8888", bytesPerTexel(t->guFormat));
#endif
    applyTexture(t);

    return 1;
}

void pspguInitTextures(void)
{
    memset(textures, 0, sizeof(textures));
    currentTexture = 0;

    pspgu.residencyEvictions = 0;
    pspgu.residencyReloads = 0;
    pspgu.residencyFailed = 0;
    pspgu.residencyCoalesced = 0;
    pspgu.shadowBytes = 0;

    // A 1x1 white texel, so bind(0) can never leave the GE sampling an undefined address -
    // which is what blacked the whole screen when GL_TEXTURE_2D was first enabled.
    {
        unsigned int offset = pspguVramAlloc(4);
        unsigned int *px = (unsigned int *)((unsigned char *)sceGeEdramGetAddr() + offset);

        if (offset != 0)
        {
            *px = 0xFFFFFFFFu;
            pspguWriteback(px, 4);

            defaultTexture = 1;
            textures[1].used = 1;
            textures[1].offset = offset;
            textures[1].requestedBytes = 4;
            textures[1].resident = 1;
            textures[1].priority = 1.0f;
            textures[1].lastUsed = pspgu.frames;
            textures[1].width = textures[1].height = 1;
            textures[1].tbw = 1;
            textures[1].padW = textures[1].padH = 1;
            textures[1].scaleU = textures[1].scaleV = 1.0f;
            textures[1].guFormat = GU_PSM_8888;
            textures[1].filter = GU_NEAREST;
            textures[1].wrap = GU_CLAMP;
        }
    }
}

void glGenTextures(GLsizei n, GLuint *ids)
{
    if (ids == NULL) return;

    for (GLsizei i = 0; i < n; i++)
    {
        unsigned int id = defaultTexture + 1;

        while ((id < PSPGU_MAX_TEXTURES) && textures[id].used) id++;
        if (id >= PSPGU_MAX_TEXTURES) { ids[i] = 0; continue; }

        PspGuTexture *t = &textures[id];

        if (t->shadow != NULL)
        {
            if (pspgu.shadowBytes >= t->shadowBytes) pspgu.shadowBytes -= t->shadowBytes;
            else pspgu.shadowBytes = 0;
            free(t->shadow);
        }
        if (t->paletteRam != NULL) { free(t->paletteRam); t->paletteRam = NULL; }

        memset(t, 0, sizeof(*t));
        t->used = 2;                // reserved; dimensions unknown until glTexImage2D
        t->priority = 1.0f;
        t->lastUsed = pspgu.frames;
        ids[i] = id;
    }
}

void glDeleteTextures(GLsizei n, const GLuint *ids)
{
    if (ids == NULL) return;

    for (GLsizei i = 0; i < n; i++)
    {
        PspGuTexture *t = lookup(ids[i]);

        if (t == NULL) continue;
        if (ids[i] == defaultTexture) continue;     // bind(0) must always have a texel

        if (t->resident && (t->offset != 0))
        {
            pspguVramFree(t->offset);
            t->offset = 0;
            t->resident = 0;
            t->requestedBytes = 0;
        }

        if (t->shadow != NULL)
        {
            if (pspgu.shadowBytes >= t->shadowBytes) pspgu.shadowBytes -= t->shadowBytes;
            else pspgu.shadowBytes = 0;
            free(t->shadow);
            t->shadow = NULL;
            t->shadowBytes = 0;
        }

        t->used = 0;
    }
}

void glBindTexture(GLenum target, GLuint id)
{
    PspGuTexture *t;

    (void)target;
    if (!pspgu.current) return;

    // P10-S47: the backend-independent bind count. The userland --wrap counter cannot
    // see the native path, so both arms read this instead of glBindTexture.
    if (id == 0) pspgu.texUnbinds++;
    else pspgu.texBinds++;

    if (id == 0) { currentTexture = defaultTexture; t = lookup(defaultTexture); }
    else
    {
        currentTexture = id;
        t = lookup(id);
    }

    if (t != NULL)
    {
        t->lastUsed = pspgu.frames;

        if ((t->padW > 0) && !t->resident)
        {
            if (!residencyMakeResident(t))
            {
                // A texture that cannot be made resident must not sample freed VRAM.
                pspguLog("residency: texture %u could not be made resident", id);
                t = NULL;
            }
        }
    }

    if ((t != NULL) && (t->padW > 0) && t->resident)
    {
        pspgu.boundTexture = (id == 0)? defaultTexture : id;
        applyTexture(t);
    }
    else
    {
        // Reserved (generated, no image yet) or a failed reload: sample the white texel.
        pspgu.boundTexture = defaultTexture;
        PspGuTexture *d = lookup(defaultTexture);
        if ((d != NULL) && d->resident) applyTexture(d);
    }
}

void glTexImage2D(GLenum target, GLint level, GLint internalFormat, GLsizei width, GLsizei height,
                  GLint border, GLenum format, GLenum type, const GLvoid *pixels)
{
    PspGuTexture *t;

    (void)target; (void)internalFormat; (void)border;

    if (!pspgu.current || (width <= 0) || (height <= 0)) return;
    if (level != 0) return;             // mipmaps: raylib uploads level 0 only

    t = lookup(currentTexture);
    if (t == NULL) { currentTexture = defaultTexture; return; }

#if PSPGU_UPLOAD_STATS
    unsigned int tStart = sceKernelGetSystemTimeLow();
#endif

    // One format decision per texture; the default build is 8888.
    t->guFormat = chooseFormat(format, type, (const unsigned char *)pixels, width, height);
    t->width = width;
    t->height = height;
    t->tbw = nextPow2(width);
    t->padW = t->tbw;
    t->padH = nextPow2(height);
    if (t->padH < 8) t->padH = 8;
    t->scaleU = (float)width / (float)t->padW;
    t->scaleV = (float)height / (float)t->padH;

    // The GE buffer width/height is at most 1024 (width/height arguments to
    // sceGuTexImage are still <=512 windows). A larger allocation cannot be sampled.
    if ((t->padW > 1024) || (t->padH > 1024))
    {
        pspguLog("texture %u: %dx%d exceeds the GE 1024-pixel buffer limit (%d x %d)",
                 currentTexture, width, height, t->padW, t->padH);
        if (t->shadow != NULL)
        {
            if (pspgu.shadowBytes >= t->shadowBytes) pspgu.shadowBytes -= t->shadowBytes;
            else pspgu.shadowBytes = 0;
            free(t->shadow);
            t->shadow = NULL;
            t->shadowBytes = 0;
        }
        t->used = 0;
        return;
    }

    unsigned int bytes = texBytes(t);

    if (textureLogEnabled)
        pspguLog("texture %u: %dx%d src=0x%x -> PSM 0x%x (%u B)",
                 currentTexture, width, height, format, t->guFormat, bytes);

    // Main-RAM shadow: the reload source, not VRAM.
    if ((t->shadow == NULL) || (t->shadowBytes != bytes))
    {
        if (t->shadow != NULL)
        {
            if (pspgu.shadowBytes >= t->shadowBytes) pspgu.shadowBytes -= t->shadowBytes;
            else pspgu.shadowBytes = 0;
            free(t->shadow);
            t->shadow = NULL;
            t->shadowBytes = 0;
        }

        // P10-S42 T2b: malloc, not calloc — uploadTexels zeroes the shadow once (and the
        // no-pixels path memsets below). calloc here was a second 256 KB zeroing pass.
        t->shadow = (unsigned char *)malloc(bytes);
        if (t->shadow == NULL)
        {
            pspguLog("texture %u: shadow allocation failed (%u B)", currentTexture, bytes);
            t->used = 0;
            return;
        }
        t->shadowBytes = bytes;
        pspgu.shadowBytes += bytes;
    }

    int reused = (t->resident && (t->requestedBytes == bytes));

    if (!reused)
    {
        if (t->resident && (t->offset != 0))
        {
            pspguVramFree(t->offset);
            t->offset = 0;
            t->resident = 0;
            t->requestedBytes = 0;
        }

        if (!residencyAlloc(t, bytes))
        {
            PspGuVramStats st;
            pspguVramStats(&st);
            pspguLog("texture %u: out of VRAM for %dx%d (%u bytes; used=%u free=%u largest=%u)",
                     currentTexture, width, height, bytes, st.used, st.free, st.largest);
            if (t->shadow != NULL)
            {
                if (pspgu.shadowBytes >= t->shadowBytes) pspgu.shadowBytes -= t->shadowBytes;
                else pspgu.shadowBytes = 0;
                free(t->shadow);
                t->shadow = NULL;
                t->shadowBytes = 0;
            }
            t->used = 0;
            return;
        }
    }

#if PSPGU_UPLOAD_STATS
    unsigned int tAlloc = sceKernelGetSystemTimeLow();
#endif

    if (pixels != NULL) uploadTexels(t, (const unsigned char *)pixels, format, type);
    else
    {
        memset(t->shadow, 0, bytes);
        uploadShadowToVram(t);
    }

#if PSPGU_UPLOAD_STATS
    unsigned int tUp = sceKernelGetSystemTimeLow();
#endif

    t->used = 1;
    t->resident = 1;
    t->lastUsed = pspgu.frames;
    applyTexture(t);

#if PSPGU_UPLOAD_STATS
    {
        unsigned int tEnd = sceKernelGetSystemTimeLow();
        pspguLog("UPLOADALL %ux%u prep=%u upload=%u apply=%u total=%u us", width, height,
                 tAlloc - tStart, tUp - tAlloc, tEnd - tUp, tEnd - tStart);
    }
#endif
}

void glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width,
                     GLsizei height, GLenum format, GLenum type, const GLvoid *pixels)
{
    PspGuTexture *t;
    unsigned char *dst;
    int bpp, bytes, resident;

    (void)target;

    if (!pspgu.current || (pixels == NULL) || (level != 0)) return;

    t = lookup(currentTexture);
    if ((t == NULL) || (t->shadow == NULL)) return;

    if (t->cooked)
    {
        // 109: a cooked texture has no RGBA shadow to re-quantise from; a partial index
        // write against a fixed palette would be a silent correctness bug. Refuse once.
        static int warned = 0;
        if (!warned)
        {
            pspguLog("glTexSubImage2D: cooked texture %u is immutable; update ignored",
                     (unsigned int)currentTexture);
            warned = 1;
        }
        return;
    }

    bpp = bytesPerTexel(t->guFormat);
    bytes = sourceBytesPerPixel(format, type);
    resident = (t->resident && (t->offset != 0));

    // P10-S33: a full-texture update in the texture's own layout does not need the
    // per-pixel pack. Fill the shadow row by row (it is the reload source), then reuse
    // the band/block uploader the creation path already uses: 16-byte swizzled block
    // copies and one exact writeback, instead of 64,000 uncached per-texel stores.
    int srcRGBA8 = (bytes == 4) && (format == GL_RGBA) && (type == GL_UNSIGNED_BYTE);
    int srcPacked = (bytes == 2) && (
        ((t->guFormat == GU_PSM_5650) && (type == GL_UNSIGNED_SHORT_5_6_5)) ||
        ((t->guFormat == GU_PSM_5551) && (type == GL_UNSIGNED_SHORT_5_5_5_1)) ||
        ((t->guFormat == GU_PSM_4444) && (type == GL_UNSIGNED_SHORT_4_4_4_4)));

    if ((xoffset == 0) && (yoffset == 0) && (width == t->width) && (height == t->height) &&
        (srcRGBA8 || srcPacked))
    {
        if ((bpp == 4) || srcPacked)
        {
            // The source already has the destination layout: a plain row copy. When the
            // width equals the padded stride the rows are contiguous, so copy once.
            unsigned int srcRow = (unsigned int)width*(unsigned int)bpp;
            if ((bpp == 4) && ((unsigned int)width == (unsigned int)t->tbw))
            {
                memcpy(t->shadow, pixels, (size_t)srcRow*(size_t)height);
            }
            else
            {
                for (int y = 0; y < height; y++)
                    memcpy(t->shadow + (size_t)y*t->tbw*bpp,
                           (const unsigned char *)pixels + (size_t)y*srcRow, srcRow);
            }
        }
        else
        {
            // RGBA8 source into a 16-bit destination: one tight loop per format (the
            // branch is hoisted out of the 64,000-pixel body), still row by row.
            unsigned short *dst16 = (unsigned short *)t->shadow;

            for (int y = 0; y < height; y++)
            {
                const unsigned char *src = (const unsigned char *)pixels + (size_t)y*width*4;
                unsigned short *row = dst16 + (size_t)y*t->tbw;

                if (t->guFormat == GU_PSM_5650)
                {
                    for (int x = 0; x < width; x++)
                        row[x] = (unsigned short)(((src[x*4 + 0] >> 3) << 11) | ((src[x*4 + 1] >> 2) << 5) | (src[x*4 + 2] >> 3));
                }
                else if (t->guFormat == GU_PSM_5551)
                {
                    for (int x = 0; x < width; x++)
                        row[x] = (unsigned short)(((src[x*4 + 0] >> 3) << 11) | ((src[x*4 + 1] >> 3) << 6) | ((src[x*4 + 2] >> 3) << 1) | (src[x*4 + 3] >> 7));
                }
                else
                {
                    for (int x = 0; x < width; x++)
                        row[x] = (unsigned short)(((src[x*4 + 3] >> 4) << 12) | ((src[x*4 + 0] >> 4) << 8) | ((src[x*4 + 1] >> 4) << 4) | (src[x*4 + 2] >> 4));
                }
            }
        }

        if (resident)
        {
            uploadShadowToVram(t);
            pspguBeginFrame();
            sceGuTexFlush();
        }
        return;
    }
    dst = resident? ((unsigned char *)sceGeEdramGetAddr() + t->offset) : NULL;

    // A sub-rectangle updates the shadow always and VRAM only when resident. A
    // non-resident texture picks the change up on its next reload.
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            int r, g, b, a;
            unsigned int texel;
            size_t index = (size_t)(yoffset + y)*t->tbw + (xoffset + x);

            readSourceRGBA((const unsigned char *)pixels + ((size_t)y*width + x)*bytes,
                           format, type, &r, &g, &b, &a);
            texel = packRGBA(r, g, b, a, t->guFormat);

            if (bpp == 4) *(unsigned int *)(t->shadow + index*4) = texel;
            else *(unsigned short *)(t->shadow + index*2) = (unsigned short)texel;

            if (resident)
            {
                unsigned int off = t->swizzled
                    ? swizzledOffset(xoffset + x, yoffset + y, t->tbw, bpp)
                    : (unsigned int)(index*bpp);

                if (bpp == 4) *(unsigned int *)(dst + off) = texel;
                else *(unsigned short *)(dst + off) = (unsigned short)texel;
            }
        }
    }

    if (resident)
    {
        pspguWriteback(dst, (unsigned int)(t->tbw * t->padH * bpp));
        pspguBeginFrame();
        sceGuTexFlush();
    }
}

void glTexParameteri(GLenum target, GLenum pname, GLint param)
{
    PspGuTexture *t;

    (void)target;

    if (!pspgu.current) return;
    t = lookup(currentTexture);
    if (t == NULL) return;

    switch (pname)
    {
        case GL_TEXTURE_MIN_FILTER:
        {
            // 109: mip filters select a level from the chain; a texture without levels
            // falls back to the non-mip equivalent so sampling stays defined.
            int f;
            switch (param)
            {
                case 0x2700: f = GU_NEAREST_MIPMAP_NEAREST; break;   // GL_NEAREST_MIPMAP_NEAREST
                case 0x2701: f = GU_LINEAR_MIPMAP_NEAREST;  break;   // GL_LINEAR_MIPMAP_NEAREST
                case 0x2702: f = GU_NEAREST_MIPMAP_LINEAR;  break;   // GL_NEAREST_MIPMAP_LINEAR
                case 0x2703: f = GU_LINEAR_MIPMAP_LINEAR;   break;   // GL_LINEAR_MIPMAP_LINEAR
                case GL_NEAREST: f = GU_NEAREST; break;
                default: f = GU_LINEAR; break;
            }
            if ((t->levels <= 1) && (f >= GU_NEAREST_MIPMAP_NEAREST))
                f = (f == GU_NEAREST_MIPMAP_NEAREST || f == GU_NEAREST_MIPMAP_LINEAR)? GU_NEAREST : GU_LINEAR;
            t->minFilter = f;
            break;
        }
        case GL_TEXTURE_MAG_FILTER:
            t->filter = (param == GL_NEAREST)? GU_NEAREST : GU_LINEAR;
            break;
        case GL_TEXTURE_WRAP_S:
        case GL_TEXTURE_WRAP_T:
            t->wrap = (param == GL_CLAMP_TO_EDGE)? GU_CLAMP : GU_REPEAT;
            break;
        default: return;
    }

    if (t->resident && (t->padW > 0) && (t->padH > 0)) applyTexture(t);
}

// GL 1.1 application priority: higher is kept. The default is 1.0; the residency victim
// rule uses this first and age second.
void glPrioritizeTextures(GLsizei n, const GLuint *ids, const GLclampf *priorities)
{
    if ((ids == NULL) || (priorities == NULL)) return;

    for (GLsizei i = 0; i < n; i++)
    {
        PspGuTexture *t = lookup(ids[i]);
        if (t == NULL) continue;

        float p = priorities[i];
        if (p < 0.0f) p = 0.0f;
        if (p > 1.0f) p = 1.0f;
        t->priority = p;
    }
}

// The probe asks whether a texture is resident; GL_TEXTURE_RESIDENT is the standard query.
void glGetTexParameteriv(GLenum target, GLenum pname, GLint *params)
{
    PspGuTexture *t;

    (void)target;
    if (params == NULL) return;

    t = lookup(currentTexture);

    switch (pname)
    {
        case GL_TEXTURE_RESIDENT:
            *params = (t != NULL && t->resident)? 1 : 0;
            break;
        case GL_TEXTURE_PRIORITY:
            *params = (t != NULL)? (GLint)(t->priority*1000.0f) : 0;
            break;
        default:
            *params = 0;
            break;
    }
}

// Standard GL 1.1 query: report residency without binding, so the prioritisation probe
// can inspect the victim without reloading it.
GLboolean glAreTexturesResident(GLsizei n, const GLuint *ids, GLboolean *residences)
{
    GLboolean all = GL_TRUE;

    if ((ids == NULL) || (residences == NULL)) return GL_FALSE;

    for (GLsizei i = 0; i < n; i++)
    {
        PspGuTexture *t = lookup(ids[i]);
        residences[i] = (t != NULL && t->resident)? GL_TRUE : GL_FALSE;
        if (!residences[i]) all = GL_FALSE;
    }

    return all;
}

// 109: parse a PSPTCK1 blob and create a resident texture. The blob is the whole
// texture (header + palette + pre-swizzled levels); the shadow keeps it for reloads.
typedef struct __attribute__((packed)) {
    unsigned char magic[8];
    unsigned char format;
    unsigned char levels;
    unsigned short entries;
    unsigned short width;
    unsigned short height;
    unsigned short tbw;
    unsigned int levelBytes[8];
} PspCookedHeader;

static unsigned short rd16(const unsigned char *p) { return (unsigned short)(p[0] | (p[1] << 8)); }
static unsigned int rd32(const unsigned char *p)
{ return (unsigned int)p[0] | ((unsigned int)p[1]<<8) | ((unsigned int)p[2]<<16) | ((unsigned int)p[3]<<24); }

// P15-S1: PSPA1 v1 kind 1 texture (pre-swizzled levels + optional CLUT palette).
static GLuint pspguLoadPspa1Texture(const unsigned char *p, unsigned int bytes)
{
    if (bytes < 32 + 64) return 0;
    if ((p[8] != 1) || (p[9] != 0) || (p[10] != 1) || (p[11] != 0)) return 0;
    unsigned int payload = rd32(p + 12);
    if ((payload % 16) || (bytes != 32 + payload)) return 0;
    for (int i = 16; i < 32; i++) if (p[i]) return 0;
    const unsigned char *q = p + 32;
    unsigned int w = rd16(q), h = rd16(q+2), tbw = rd16(q+4);
    unsigned int fmt = q[6], levels = q[7], entries = rd16(q+8);
    if ((rd16(q+10) != 0) || (w < 8) || (h < 8) || (w > 512) || (h > 512) || (w & (w-1)) || (h & (h-1)) || (tbw != w)) return 0;
    if ((w < 4) || (h < 4)) return 0;
    if (fmt > 5) return 0;
    if ((fmt >= 4) && ((levels < 1) || (levels > 8) || (entries != ((fmt == 4)? 16u : 256u)))) return 0;
    if ((fmt < 4) && ((levels != 1) || (entries != 0))) return 0;
    for (int i = 0; i < 12; i++) if (q[44+i]) return 0;
    unsigned int total = 0;
    for (unsigned int i = 0; i < levels; i++) {
        unsigned int lb = rd32(q + 12 + i*4);
        if (lb == 0 || (lb % 16)) return 0;
        total += lb;
    }
    for (unsigned int i = levels; i < 8; i++) if (rd32(q + 12 + i*4)) return 0;
    unsigned int paletteBytes = entries * 4;
    unsigned int need = paletteBytes + total;
    if (64 + need > payload) return 0;
    unsigned int id = defaultTexture + 1;
    while ((id < PSPGU_MAX_TEXTURES) && textures[id].used) id++;
    if (id >= PSPGU_MAX_TEXTURES) return 0;
    PspGuTexture *t = &textures[id];
    unsigned char *shadow = (unsigned char *)malloc(need);
    if (shadow == NULL) return 0;
    memcpy(shadow, q + 64, need);
    memset(t, 0, sizeof(*t));
    t->used = 1; t->cooked = 1; t->levels = (int)levels; t->paletteBytes = (int)paletteBytes;
    t->guFormat = fmt; t->width = (int)w; t->height = (int)h; t->tbw = (int)tbw;
    t->padW = (int)w; t->padH = (int)h; t->scaleU = 1.0f; t->scaleV = 1.0f; t->swizzled = 1;
    t->filter = GU_NEAREST; t->minFilter = GU_NEAREST; t->wrap = GU_REPEAT; t->priority = 1.0f;
    t->lastUsed = pspgu.frames; t->shadow = shadow; t->shadowBytes = need;
    pspgu.shadowBytes += need;
    if (paletteBytes) {
        t->paletteRam = (unsigned char *)malloc(paletteBytes);
        if (t->paletteRam != NULL) memcpy(t->paletteRam, shadow, paletteBytes);
    }
    {
        unsigned int at = paletteBytes;
        for (unsigned int i = 0; i < levels; i++) {
            t->levelOffset[i] = at; t->levelBytes[i] = (int)rd32(q + 12 + i*4); at += t->levelBytes[i];
        }
    }
    if (!residencyAlloc(t, need)) {
        free(shadow); if (t->paletteRam) free(t->paletteRam);
        pspgu.shadowBytes -= need; memset(t, 0, sizeof(*t)); return 0;
    }
    uploadShadowToVram(t); pspguBeginFrame(); sceGuTexFlush();
    pspguLog("pspa1 texture %u: %ux%u fmt=%u levels=%u palette=%uB total=%uB", id, w, h, fmt, levels, paletteBytes, need);
    return id;
}

GLuint pspguLoadCookedTexture(const void *blob, unsigned int bytes)
{
    const unsigned char *p = (const unsigned char *)blob;
    PspCookedHeader h;
    unsigned int off;
    unsigned int total = 0;

    if ((p == NULL) || (bytes < sizeof(PspCookedHeader))) return 0;
    memcpy(&h, p, sizeof(h));
    if (memcmp(p, "PSPA1\0\0\0", 8) == 0)
        return pspguLoadPspa1Texture(p, bytes);
    if (memcmp(h.magic, "PSPTCK1\0", 8) != 0)
    {
        pspguLog("cooked texture: bad magic %02x%02x%02x%02x", p[0], p[1], p[2], p[3]);
        return 0;
    }
    if ((h.format != GU_PSM_T8) && (h.format != GU_PSM_T4)) return 0;
    if ((h.levels < 1) || (h.levels > 8)) return 0;
    if ((h.entries != 256) && (h.entries != 16)) return 0;
    if ((h.width == 0) || (h.height == 0) || (h.width > 512) || (h.height > 512)) return 0;

    off = sizeof(PspCookedHeader) + (unsigned int)h.entries * 4;
    for (int i = 0; i < h.levels; i++) total += h.levelBytes[i];
    if (bytes < off + total) return 0;

    unsigned int id = defaultTexture + 1;
    while ((id < PSPGU_MAX_TEXTURES) && textures[id].used) id++;
    if (id >= PSPGU_MAX_TEXTURES) return 0;

    PspGuTexture *t = &textures[id];
    unsigned int paletteBytes = (unsigned int)h.entries * 4;
    unsigned int need = paletteBytes + total;
    unsigned char *shadow = (unsigned char *)malloc(need);

    if (shadow == NULL) return 0;

    memset(t, 0, sizeof(*t));
    t->used = 1;                 // lookup() and glBindTexture() key on this
    t->cooked = 1;
    t->levels = h.levels;
    t->paletteBytes = (int)paletteBytes;
    t->guFormat = h.format;
    t->width = h.width;
    t->height = h.height;
    t->tbw = h.tbw;
    t->padW = h.width;
    t->padH = h.height;
    t->scaleU = 1.0f;
    t->scaleV = 1.0f;
    t->swizzled = 1;
    // Same filter a normal upload ends up with. rlLoadTexture asks for GL_NEAREST and the
    // mipmap branch that would ask for linear is OpenGL 3.3 only, so a texture loaded through
    // LoadTextureFromImage samples nearest here. The cooked loader used to force GU_LINEAR,
    // which made the CLUT arm bilinear and the 5650 control nearest: the T5 capture differed
    // by a blended half-texel at every checker edge. Apps override with rlTextureParameters.
    t->filter = GU_NEAREST;
    t->minFilter = GU_NEAREST;
    t->wrap = GU_REPEAT;
    t->priority = 1.0f;
    t->lastUsed = pspgu.frames;
    t->shadow = shadow;
    t->shadowBytes = need;
    pspgu.shadowBytes += need;

    memcpy(shadow, p + sizeof(PspCookedHeader), need);
    t->paletteRam = (unsigned char *)malloc(paletteBytes);
    if (t->paletteRam != NULL) memcpy(t->paletteRam, shadow, paletteBytes);
    {
        unsigned int at = paletteBytes;
        for (int i = 0; i < h.levels; i++)
        {
            t->levelOffset[i] = at;
            t->levelBytes[i] = (int)h.levelBytes[i];
            at += h.levelBytes[i];
        }
    }

    if (!residencyAlloc(t, need))
    {
        free(shadow);
        if (t->paletteRam != NULL) { free(t->paletteRam); t->paletteRam = NULL; }
        t->shadow = NULL;
        pspgu.shadowBytes -= need;
        memset(t, 0, sizeof(*t));
        return 0;
    }

    uploadShadowToVram(t);
    pspguBeginFrame();
    sceGuTexFlush();
    pspguLog("cooked texture %u: %ux%u %s levels=%d palette=%uB total=%uB",
             id, h.width, h.height,
             (h.format == GU_PSM_T8)? "T8" : "T4", h.levels, paletteBytes, need);
    return id;
}

void pspguResidencyStats(PspGuResidencyStats *out)
{
    if (out == NULL) return;

    memset(out, 0, sizeof(*out));
    out->shadowBytes = pspgu.shadowBytes;
    out->evictions = pspgu.residencyEvictions;
    out->reloads = pspgu.residencyReloads;
    out->failed = pspgu.residencyFailed;
    out->coalesced = pspgu.residencyCoalesced;

    for (unsigned int i = 1; i < PSPGU_MAX_TEXTURES; i++)
    {
        if (textures[i].used && textures[i].resident) out->resident++;
    }
}

// P10-S47 (T4): driver-level bind count, visible in both arms.
void pspguTextureBindStats(unsigned int *binds, unsigned int *unbinds)
{
    if (binds != NULL) *binds = pspgu.texBinds;
    if (unbinds != NULL) *unbinds = pspgu.texUnbinds;
}

void pspguTextureBindReset(void)
{
    pspgu.texBinds = 0;
    pspgu.texUnbinds = 0;
}

void pspguSetTextureLog(int on)
{
    textureLogEnabled = on? 1 : 0;
}

int pspguBoundTextureInfo(int *width, int *height, int *padW, int *padH, int *tbw,
                          int *bpp, int *swizzled, unsigned int *offset)
{
    PspGuTexture *t = lookup(pspgu.boundTexture);

    if ((t == NULL) || (t->padW <= 0) || (t->padH <= 0)) return 0;
    if (t->padW > 512 || t->padH > 512)
    {
        if (width != NULL) *width = t->width;
        if (height != NULL) *height = t->height;
        if (padW != NULL) *padW = t->padW;
        if (padH != NULL) *padH = t->padH;
        if (tbw != NULL) *tbw = t->tbw;
        if (bpp != NULL) *bpp = bytesPerTexel(t->guFormat);
        if (swizzled != NULL) *swizzled = t->swizzled;
        if (offset != NULL) *offset = t->offset;
        return 1;
    }

    return 0;
}

void pspguTextureReport(const char *when)
{
    PspGuResidencyStats st;

    pspguResidencyStats(&st);
    pspguLog("RESIDENCY [%s]: resident=%u shadow=%u evictions=%u reloads=%u failed=%u coalesced=%u (bytes/events)",
             when, st.resident, st.shadowBytes, st.evictions, st.reloads, st.failed, st.coalesced);
}

//------------------------------------------------------------------------------------
// Texture environment (sprint 062). MODULATE is the default and the 2D path's mode.
//------------------------------------------------------------------------------------

void glTexEnvi(GLenum target, GLenum pname, GLint param)
{
    if (!pspgu.current) return;

    if (target != GL_TEXTURE_ENV) return;

    if (pname == GL_TEXTURE_ENV_MODE)
    {
        int mode;
        switch (param)
        {
            case GL_MODULATE: mode = GU_TFX_MODULATE; break;
            case GL_REPLACE:  mode = GU_TFX_REPLACE;  break;
            case GL_DECAL:    mode = GU_TFX_DECAL;    break;
            case GL_ADD:      mode = GU_TFX_ADD;      break;
            case GL_BLEND:    mode = GU_TFX_BLEND;    break;
            default:
            {
                static int logged = 0;
                if (!logged) { pspguLog("glTexEnv: unsupported mode 0x%x (COMBINE?); keeping 0x%x", (unsigned)param, pspgu.texEnvMode); logged = 1; }
            } return;
        }
        pspgu.texEnvMode = mode;
        return;
    }

    {
        static int logged = 0;
        if (!logged) { pspguLog("glTexEnvi: unsupported pname 0x%x; ignored", (unsigned)pname); logged = 1; }
    }
}

void glTexEnvfv(GLenum target, GLenum pname, const GLfloat *params)
{
    if (!pspgu.current || (params == NULL) || (target != GL_TEXTURE_ENV)) return;

    if (pname == GL_TEXTURE_ENV_MODE) { glTexEnvi(target, pname, (GLint)params[0]); return; }

    if (pname == GL_TEXTURE_ENV_COLOR)
    {
        unsigned int r = (unsigned int)(params[0]*255.0f + 0.5f);
        unsigned int g = (unsigned int)(params[1]*255.0f + 0.5f);
        unsigned int b = (unsigned int)(params[2]*255.0f + 0.5f);
        unsigned int a = (unsigned int)(params[3]*255.0f + 0.5f);
        pspgu.texEnvColor = (a << 24) | (b << 16) | (g << 8) | r;
        return;
    }

    {
        static int logged = 0;
        if (!logged) { pspguLog("glTexEnvfv: unsupported pname 0x%x; ignored", (unsigned)pname); logged = 1; }
    }
}

void glTexEnvf(GLenum target, GLenum pname, GLfloat param)
{
    if (pname == GL_TEXTURE_ENV_MODE) glTexEnvi(target, pname, (GLint)param);
}

//------------------------------------------------------------------------------------
// Render-target support (sprint 065)
//------------------------------------------------------------------------------------

int pspguTextureRenderTarget(unsigned int id, unsigned int *offset, int *w, int *h,
                             int *stride, int *psm)
{
    PspGuTexture *t = lookup(id);

    if ((t == NULL) || !t->used || !t->resident || (t->padW < 1) || (t->padH < 1)) return 0;

    int bpp = (t->guFormat == GU_PSM_8888)? 4 : 2;
    // P7-S7 T7b: a logical width below 64 still needs a legal GE stride (fbw >= 64 and a
    // multiple of 64). Promote tbw/padW and copy the logical rows into the new stride.
    int newPadW = t->padW;
    if (newPadW < 64) newPadW = 64;
    unsigned int bytes = (unsigned int)newPadW*(unsigned int)t->padH*(unsigned int)bpp;

    // GU draw buffers need an 8192-byte-aligned base. Textures are 64-aligned, so a fresh
    // target is promoted here; attach happens before the first draw, so a copy is rare.
    if ((newPadW != t->padW) || ((t->offset & 8191u) != 0) || (t->requestedBytes != bytes))
    {
        unsigned int off = pspguVramAllocAligned(bytes, 8192);

        if (off == PSPGU_VRAM_INVALID)
        {
            pspguLog("render target %u: no 8192-aligned %u-byte block", id, bytes);
            return 0;
        }

        unsigned char *base = (unsigned char *)sceGeEdramGetAddr();
        memset(base + off, 0, bytes);

        if (t->resident && (t->offset != 0))
        {
            int oldBpp = bpp;
            int copyBytes = t->width*oldBpp;
            if (copyBytes > t->padW*oldBpp) copyBytes = t->padW*oldBpp;
            for (int y = 0; (y < t->height) && (y < t->padH); y++)
                memcpy(base + off + (size_t)y*newPadW*oldBpp,
                       base + t->offset + (size_t)y*t->padW*oldBpp, (size_t)copyBytes);
            pspguVramFree(t->offset);
        }

        t->offset = off;
        t->requestedBytes = bytes;
        t->padW = newPadW;
        t->tbw = newPadW;
        t->scaleU = (float)t->width/(float)t->padW;
        t->scaleV = (float)t->height/(float)t->padH;
    }

    if (t->shadow != NULL)
    {
        if (pspgu.shadowBytes >= t->shadowBytes) pspgu.shadowBytes -= t->shadowBytes;
        else pspgu.shadowBytes = 0;
        free(t->shadow);
        t->shadow = NULL;
        t->shadowBytes = 0;
    }

    t->renderTarget = 1;
    t->pinned = 1;
    t->dirty = 1;
    t->swizzled = 0;        // the GE writes the draw buffer linearly

    if (offset != NULL) *offset = t->offset;
    if (w != NULL) *w = t->width;
    if (h != NULL) *h = t->height;
    if (stride != NULL) *stride = t->padW;
    if (psm != NULL) *psm = (int)t->guFormat;
    return 1;
}

void pspguTextureMarkDirty(unsigned int id)
{
    PspGuTexture *t = lookup(id);
    if (t != NULL) t->dirty = 1;
}

int pspguTextureIsRenderTarget(unsigned int id)
{
    PspGuTexture *t = lookup(id);
    return (t != NULL) && t->renderTarget;
}
