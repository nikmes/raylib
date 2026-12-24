/*
 * rl_native.c - P10-S47 (N1): the rl* surface raylib core calls.
 *
 * The GL build's rl* bodies live in rlgl.h behind RLGL_IMPLEMENTATION. Under RLPSP_NATIVE
 * that block is compiled out (rcore.c guards the define) and this file supplies every
 * function core references, so a missing one is a link error rather than a silent fallback.
 *
 * N1 implements the 2D path: matrices on the GE (rl_native_math.c), the batcher's flush
 * through the driver (pspguDrawArraysGU), clear and the texture upload/bind/parameter calls
 * the two 2D gates use. The 3D, shader, FBO and instancing entries are explicit stubs that
 * log once; N2 and N4 own their bodies. The texture path reuses the driver's tables and
 * residency exactly as T1 recorded.
 *
 * The driver is reached through pspgu_native.h (libpspgu.a). No GL entry point is linked.
 */
#include "rlpsp_native_gl.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <GL/gl.h>
#include <pspgum.h>

#include "raylib.h"
#include "rlgl.h"

#include "pspgu_native.h"
#include "rl_native_math.h"

// The bind cache lives in the batch when the batcher is compiled in; record raw binds from
// the native texture entry points so the shared skip test (P10-S51 T2) never goes stale.
#if defined(RLPSP_BATCH_ENABLED)
    #define RLN_BOUND_TEX(id) (rlpsp.boundTex = (unsigned int)(id))
#else
    #define RLN_BOUND_TEX(id)
#endif

// The PSP GL headers predate FBO enums; the driver defines the same values in gl_fbo.c.
#ifndef GL_FRAMEBUFFER
    #define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_COLOR_ATTACHMENT0
    #define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_DEPTH_ATTACHMENT
    #define GL_DEPTH_ATTACHMENT 0x8D00
#endif
#ifndef GL_RENDERBUFFER
    #define GL_RENDERBUFFER 0x8D41
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
    #define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT
    #define GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT 0x8CD7
#endif
#ifndef GL_DEPTH_COMPONENT16
    #define GL_DEPTH_COMPONENT16 0x81A5
#endif

static int rlNativeWarned = 0;
static void rlNativeUnimplemented(const char *name)
{
    if (rlNativeWarned) return;
    rlNativeWarned = 1;
    TraceLog(LOG_WARNING, "rl-native: %s is not implemented yet (N1 skeleton)", name);
}

// D3: the batch-object API is provided as one-diagnostic no-ops. Each name logs once; the
// internals (rlglData/rlRenderBatch) are not contract on the native backend.
static unsigned int rlNativeBatchWarned = 0;
static void rlNativeBatchNoop(const char *name, unsigned int bit)
{
    if (rlNativeBatchWarned & bit) return;
    rlNativeBatchWarned |= bit;
    TraceLog(LOG_WARNING, "rl-native: %s is a no-op (batch objects are not contract; D3)", name);
}

static int rlNativeFramebufferWidth = 0;
static int rlNativeFramebufferHeight = 0;
unsigned int rlpspActiveFbo = 0;     // shared with rtextures.c cull; 0 = screen

// The 3D scoping flags live in rlpsp_native_gl.c on this build; the GL build keeps them
// inside rlgl's implementation block. rlpspEnableLighting/Fog must read the same ones.
extern int rln3DActive;
extern int rlnLightingRequested;
extern int rlnFogRequested;

// Declared inside rlgl's implementation block in the GL build; the native build includes
// rlgl.h for declarations only, so the merge flush needs its own extern here. With
// PSP_MERGE_DRAWS=0 the function is not compiled at all.
#if defined(PSP_MERGE_DRAWS) && (PSP_MERGE_DRAWS == 1)
void rlpspMergeFlush(void);
#define RLN_MERGE_FLUSH() rlpspMergeFlush()
#else
#define RLN_MERGE_FLUSH()
#endif

//----------------------------------------------------------------------------------
// Textures
//----------------------------------------------------------------------------------

// GL11's mapping of raylib formats; copied from rlGetGlTextureFormats() so the driver is
// asked for exactly the format/type the GL build asks for.
static void rlNativeTextureFormats(int format, unsigned int *glInternalFormat,
                                   unsigned int *glFormat, unsigned int *glType)
{
    *glInternalFormat = 0;
    *glFormat = 0;
    *glType = 0;

    switch (format)
    {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:
            *glInternalFormat = GL_LUMINANCE; *glFormat = GL_LUMINANCE; *glType = GL_UNSIGNED_BYTE;
            break;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:
            *glInternalFormat = GL_LUMINANCE_ALPHA; *glFormat = GL_LUMINANCE_ALPHA; *glType = GL_UNSIGNED_BYTE;
            break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:
            *glInternalFormat = GL_RGB; *glFormat = GL_RGB; *glType = GL_UNSIGNED_SHORT_5_6_5;
            break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8:
            *glInternalFormat = GL_RGB; *glFormat = GL_RGB; *glType = GL_UNSIGNED_BYTE;
            break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:
            *glInternalFormat = GL_RGBA; *glFormat = GL_RGBA; *glType = GL_UNSIGNED_SHORT_5_5_5_1;
            break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4:
            *glInternalFormat = GL_RGBA; *glFormat = GL_RGBA; *glType = GL_UNSIGNED_SHORT_4_4_4_4;
            break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:
            *glInternalFormat = GL_RGBA; *glFormat = GL_RGBA; *glType = GL_UNSIGNED_BYTE;
            break;
        default:
            TRACELOG(LOG_WARNING, "TEXTURE: Current format not supported (%i)", format);
            break;
    }
}

int rlGetPixelDataSize(int width, int height, int format)
{
    int dataSize = 0;
    int bpp = 0;

    if ((width <= 0) || (height <= 0)) return 0;

    switch (format)
    {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: bpp = 8; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4: bpp = 16; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: bpp = 32; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8: bpp = 24; break;
        default: break;
    }

    if (bpp > 0) dataSize = (width*height*bpp) >> 3;

    return dataSize;
}

const char *rlGetPixelFormatName(unsigned int format)
{
    switch (format)
    {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: return "GRAYSCALE";
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA: return "GRAY_ALPHA";
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5: return "R5G6B5";
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8: return "R8G8B8";
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1: return "R5G5B5A1";
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4: return "R4G4B4A4";
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: return "R8G8B8A8";
        default: return "UNKNOWN";
    }
}

unsigned int rlLoadTexture(const void *data, int width, int height, int format, int mipmapCount)
{
    rlnStateInvalidate();
    unsigned int id = 0;
    int mipWidth = width;
    int mipHeight = height;
    const unsigned char *dataPtr = (const unsigned char *)data;

    pspguNativeBindTexture(GL_TEXTURE_2D, 0);

    if (format >= RL_PIXELFORMAT_COMPRESSED_DXT1_RGB)
    {
        TRACELOG(LOG_WARNING, "GL: OpenGL 1.1 does not support GPU compressed texture formats");
        return 0;
    }

    pspguNativePixelStorei(GL_UNPACK_ALIGNMENT, 1);
    pspguNativeGenTextures(1, &id);
    pspguNativeBindTexture(GL_TEXTURE_2D, id);

    for (int i = 0; i < mipmapCount; i++)
    {
        unsigned int mipSize = (unsigned int)rlGetPixelDataSize(mipWidth, mipHeight, format);
        unsigned int glInternalFormat, glFormat, glType;

        rlNativeTextureFormats(format, &glInternalFormat, &glFormat, &glType);
        if (glInternalFormat != 0)
            pspguNativeTexImage2D(GL_TEXTURE_2D, i, glInternalFormat, mipWidth, mipHeight, 0,
                                  glFormat, glType, dataPtr);

        mipWidth /= 2;
        mipHeight /= 2;
        if (dataPtr != NULL) dataPtr += mipSize;
        if (mipWidth < 1) mipWidth = 1;
        if (mipHeight < 1) mipHeight = 1;
    }

    pspguNativeTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    pspguNativeTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    pspguNativeTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    pspguNativeTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

    pspguNativeBindTexture(GL_TEXTURE_2D, 0);
    RLN_BOUND_TEX(0);

    if (id > 0) TRACELOG(LOG_INFO, "TEXTURE: [ID %i] Texture loaded successfully (%ix%i | %s | %i mipmaps)",
                         id, width, height, rlGetPixelFormatName(format), mipmapCount);
    else TRACELOG(LOG_WARNING, "TEXTURE: Failed to load texture");

    return id;
}

void rlUpdateTexture(unsigned int id, int offsetX, int offsetY, int width, int height, int format, const void *data)
{
    rlnStateInvalidate();
    unsigned int glInternalFormat, glFormat, glType;

    rlNativeTextureFormats(format, &glInternalFormat, &glFormat, &glType);
    if (glInternalFormat == 0) return;

    pspguNativeBindTexture(GL_TEXTURE_2D, id);
    pspguNativeTexSubImage2D(GL_TEXTURE_2D, 0, offsetX, offsetY, width, height, glFormat, glType, data);
    pspguNativeBindTexture(GL_TEXTURE_2D, 0);
    RLN_BOUND_TEX(0);
}

void rlUnloadTexture(unsigned int id)
{
    rlnStateInvalidate();
    pspguNativeDeleteTextures(1, &id);
    RLN_BOUND_TEX(0xFFFFFFFFu);   // The deleted id may have been bound; binding now unknown
}

void rlGenTextureMipmaps(unsigned int id, int width, int height, int format, int *mipmaps)
{
    (void)id; (void)width; (void)height; (void)format;
    if (mipmaps != NULL) *mipmaps = 1;
}

void *rlReadTexturePixels(unsigned int id, int width, int height, int format)
{
    rlnStateInvalidate();
    void *pixels = NULL;
    unsigned int glInternalFormat, glFormat, glType;

    pspguNativeBindTexture(GL_TEXTURE_2D, id);
    pspguNativePixelStorei(GL_PACK_ALIGNMENT, 1);

    rlNativeTextureFormats(format, &glInternalFormat, &glFormat, &glType);

    if ((glInternalFormat != 0) && (format < RL_PIXELFORMAT_COMPRESSED_DXT1_RGB))
    {
        // GL11 parity: pspGL/pspgu have no glGetTexImage, so the buffer is allocated and
        // left zeroed with a warning. Callers stay callable instead of failing at link.
        pixels = RL_CALLOC((size_t)rlGetPixelDataSize(width, height, format), 1);
        TRACELOG(LOG_WARNING, "TEXTURE: [ID %i] Texture data readback not available on this platform, buffer left blank", id);
    }
    else TRACELOG(LOG_WARNING, "TEXTURE: [ID %i] Data retrieval not suported for pixel format (%i)", id, format);

    pspguNativeBindTexture(GL_TEXTURE_2D, 0);
    RLN_BOUND_TEX(0);

    return pixels;
}

unsigned char *rlReadScreenPixels(int width, int height)
{
    unsigned char *imgData = (unsigned char *)RL_CALLOC((size_t)width*height*4, sizeof(unsigned char));

    // Same GL convention as the GL11 body: (0,0) is bottom-left, so the rows are flipped
    // and alpha is forced opaque (the framebuffer already applied it to RGB).
    pspguNativeReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, imgData);

    for (int y = height - 1; y >= height/2; y--)
    {
        for (int x = 0; x < (width*4); x += 4)
        {
            unsigned int s = ((height - 1) - y)*width*4 + x;
            unsigned int e = y*width*4 + x;

            unsigned char r = imgData[s];
            unsigned char g = imgData[s + 1];
            unsigned char b = imgData[s + 2];

            imgData[s] = imgData[e];
            imgData[s + 1] = imgData[e + 1];
            imgData[s + 2] = imgData[e + 2];
            imgData[s + 3] = 255;

            imgData[e] = r;
            imgData[e + 1] = g;
            imgData[e + 2] = b;
            imgData[e + 3] = 255;
        }
    }

    return imgData;
}

void rlTextureParameters(unsigned int id, int param, int value)
{
    rlnStateInvalidate();
    pspguNativeBindTexture(GL_TEXTURE_2D, id);

    switch (param)
    {
        case RL_TEXTURE_WRAP_S:
        case RL_TEXTURE_WRAP_T:
        case RL_TEXTURE_MAG_FILTER:
        case RL_TEXTURE_MIN_FILTER:
            pspguNativeTexParameteri(GL_TEXTURE_2D, param, value);
            break;
        default: break;
    }

    pspguNativeBindTexture(GL_TEXTURE_2D, 0);
    RLN_BOUND_TEX(0);
}

void rlEnableTexture(unsigned int id)
{
    rlnStateInvalidate();
#if defined(RLPSP_BATCH_ENABLED)
    // Same contract as the GL body: settle what is buffered, then record what is bound, or
    // the shared bind cache (P10-S51 T2) compares against a stale id and skips a real bind.
    rlPspBatchFlush();
    rlpsp.pendTex = id;
    rlpsp.boundTex = id;
#endif
    pspguNativeEnable(GL_TEXTURE_2D);
    pspguNativeBindTexture(GL_TEXTURE_2D, id);
}

void rlDisableTexture(void)
{
    rlnStateInvalidate();
#if defined(RLPSP_BATCH_ENABLED)
    rlPspBatchFlush();
    rlpsp.pendTex = 0;
    rlpsp.boundTex = 0;
#endif
    pspguNativeDisable(GL_TEXTURE_2D);
    pspguNativeBindTexture(GL_TEXTURE_2D, 0);
}

void rlActiveTextureSlot(int slot)
{
    (void)slot;
}

void rlEnableTextureCubemap(unsigned int id) { (void)id; rlNativeUnimplemented("rlEnableTextureCubemap"); }
void rlDisableTextureCubemap(void) { rlNativeUnimplemented("rlDisableTextureCubemap"); }
unsigned int rlLoadTextureCubemap(const void *data, int size, int format, int mipmapCount)
{ (void)data; (void)size; (void)format; (void)mipmapCount; rlNativeUnimplemented("rlLoadTextureCubemap"); return 0; }
unsigned int rlLoadTextureDepth(int width, int height, bool useRenderBuffer)
{
    unsigned int id = 0;

    (void)useRenderBuffer;      // the GE depth is always a renderbuffer

    pspguNativeGenRenderbuffers(1, &id);
    pspguNativeBindRenderbuffer(GL_RENDERBUFFER, id);
    pspguNativeRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, width, height);
    pspguNativeBindRenderbuffer(GL_RENDERBUFFER, 0);

    TRACELOG(LOG_INFO, "TEXTURE: [ID %i] Depth renderbuffer loaded (16-bit)", id);

    return id;
}

//----------------------------------------------------------------------------------
// PSP fixed-function lighting, fog and texture environment (N2/T1)
//----------------------------------------------------------------------------------

static void rlNativeToFloats(unsigned int c, GLfloat *f)
{
    f[0] = (GLfloat)(c & 0xFF)/255.0f;
    f[1] = (GLfloat)((c >> 8) & 0xFF)/255.0f;
    f[2] = (GLfloat)((c >> 16) & 0xFF)/255.0f;
    f[3] = (GLfloat)((c >> 24) & 0xFF)/255.0f;
}

void rlpspEnableLighting(int enable)
{
    rlnLightingRequested = (enable != 0)? 1 : 0;

    if (rln3DActive)
    {
        if (enable) pspguNativeEnable(GL_LIGHTING);
        else pspguNativeDisable(GL_LIGHTING);
    }
}

void rlpspLight(int index, int directional, float x, float y, float z,
                unsigned int diffuse, unsigned int specular,
                float att0, float att1, float att2)
{
    GLfloat pos[4] = { x, y, z, (directional != 0)? 0.0f : 1.0f };
    GLfloat col[4];

    if ((index < 0) || (index > 3)) return;

    rlNativeToFloats(diffuse, col);
    pspguNativeLightfv(GL_LIGHT0 + index, GL_DIFFUSE, col);
    rlNativeToFloats(specular, col);
    pspguNativeLightfv(GL_LIGHT0 + index, GL_SPECULAR, col);
    pspguNativeLightfv(GL_LIGHT0 + index, GL_POSITION, pos);
    pspguNativeLightf(GL_LIGHT0 + index, GL_CONSTANT_ATTENUATION, att0);
    pspguNativeLightf(GL_LIGHT0 + index, GL_LINEAR_ATTENUATION, att1);
    pspguNativeLightf(GL_LIGHT0 + index, GL_QUADRATIC_ATTENUATION, att2);

    if (directional == 0) pspguNativeLightf(GL_LIGHT0 + index, GL_SPOT_CUTOFF, 180.0f);
    pspguNativeEnable(GL_LIGHT0 + index);
}

void rlpspLightSpot(int index, float x, float y, float z, float exponent, float cutoff)
{
    GLfloat dir[3] = { x, y, z };

    if ((index < 0) || (index > 3)) return;

    pspguNativeLightfv(GL_LIGHT0 + index, GL_SPOT_DIRECTION, dir);
    pspguNativeLightf(GL_LIGHT0 + index, GL_SPOT_EXPONENT, exponent);
    pspguNativeLightf(GL_LIGHT0 + index, GL_SPOT_CUTOFF, cutoff);
}

void rlpspLightAmbient(unsigned int color)
{
    GLfloat f[4];

    rlNativeToFloats(color, f);
    pspguNativeLightModelfv(GL_LIGHT_MODEL_AMBIENT, f);
}

void rlpspMaterial(unsigned int ambient, unsigned int diffuse, unsigned int specular,
                   unsigned int emissive, float shininess)
{
    GLfloat f[4];

    rlNativeToFloats(ambient, f);  pspguNativeMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, f);
    rlNativeToFloats(diffuse, f);  pspguNativeMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, f);
    rlNativeToFloats(specular, f); pspguNativeMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, f);
    rlNativeToFloats(emissive, f); pspguNativeMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, f);
    pspguNativeMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shininess);
}

void rlpspEnableFog(int enable)
{
    rlnFogRequested = (enable != 0)? 1 : 0;

    if (rln3DActive)
    {
        if (enable) pspguNativeEnable(GL_FOG);
        else pspguNativeDisable(GL_FOG);
    }
}

void rlpspFog(float start, float end, unsigned int color)
{
    GLfloat f[4];

    pspguNativeFogf(GL_FOG_START, start);
    pspguNativeFogf(GL_FOG_END, end);
    rlNativeToFloats(color, f);
    pspguNativeFogfv(GL_FOG_COLOR, f);
}

void rlpspTexEnv(int mode, unsigned int color)
{
    GLfloat f[4];

    pspguNativeTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, mode);

    if ((color >> 24) != 0)
    {
        rlNativeToFloats(color, f);
        pspguNativeTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, f);
    }
}

//----------------------------------------------------------------------------------
// Clear, state and submission
//----------------------------------------------------------------------------------

void rlClearColor(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    pspguNativeClearColor(r/255.0f, g/255.0f, b/255.0f, a/255.0f);
}

void rlClearScreenBuffers(void)
{
    pspguNativeClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void rlEnableDepthTest(void) { rlnStateInvalidate(); RLN_MERGE_FLUSH(); pspguNativeEnable(GL_DEPTH_TEST); }
void rlDisableDepthTest(void) { rlnStateInvalidate(); RLN_MERGE_FLUSH(); pspguNativeDisable(GL_DEPTH_TEST); }
void rlEnableScissorTest(void) { rlnStateInvalidate(); pspguNativeEnable(GL_SCISSOR_TEST); }
void rlDisableScissorTest(void) { rlnStateInvalidate(); pspguNativeDisable(GL_SCISSOR_TEST); }
void rlScissor(int x, int y, int width, int height) { pspguNativeScissor(x, y, width, height); }

void rlDrawRenderBatchActive(void)
{
    // Same contract as the GL11 build: emit the batch, reset the per-frame budget, then
    // emit any merged 3D run that is still buffered. EndMode3D and EndDrawing both come
    // through here, and the merge flush is what keeps a single-cube scene from vanishing.
    rlPspBatchFrameEnd();
    RLN_MERGE_FLUSH();
}

rlRenderBatch rlLoadRenderBatch(int numBuffers, int bufferElements)
{
    (void)numBuffers; (void)bufferElements;
    rlNativeBatchNoop("rlLoadRenderBatch", 1u);
    return (rlRenderBatch){ 0 };
}

void rlUnloadRenderBatch(rlRenderBatch batch)
{
    (void)batch;
    rlNativeBatchNoop("rlUnloadRenderBatch", 2u);
}

void rlDrawRenderBatch(rlRenderBatch *batch)
{
    (void)batch;
    rlNativeBatchNoop("rlDrawRenderBatch", 4u);
}

void rlSetRenderBatchActive(rlRenderBatch *batch)
{
    (void)batch;
    rlNativeBatchNoop("rlSetRenderBatchActive", 8u);
}

void rlDrawVertexArray(int offset, int count)
{
    float mvp[16];

    rlPspBatchFlush();
    rlpspNativeGetMVP(mvp);
    sceGumUpdateMatrix();
    pspguDrawArraysGU(GL_TRIANGLES, offset, count, mvp);
}

void rlDrawVertexArrayElements(int offset, int count, const void *buffer)
{
    const unsigned short *bufferPtr = (const unsigned short *)buffer;

    if (offset > 0) bufferPtr += offset;

    float mvp[16];

    rlPspBatchFlush();
    rlpspNativeGetMVP(mvp);
    sceGumUpdateMatrix();
    pspguDrawElementsGU(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, bufferPtr, mvp);
}

void rlDrawVertexArrayInstanced(int offset, int count, int instances)
{ (void)offset; (void)count; (void)instances; rlNativeUnimplemented("rlDrawVertexArrayInstanced"); }

void rlDrawVertexArrayElementsInstanced(int offset, int count, const void *buffer, int instances)
{ (void)offset; (void)count; (void)buffer; (void)instances; rlNativeUnimplemented("rlDrawVertexArrayElementsInstanced"); }

void rlEnableFramebuffer(unsigned int id)
{
    rlnStateInvalidate();
    pspguNativeBindFramebuffer(GL_FRAMEBUFFER, id);
    rlpspActiveFbo = id;
}

void rlDisableFramebuffer(void)
{
    rlnStateInvalidate();
    pspguNativeBindFramebuffer(GL_FRAMEBUFFER, 0);
    rlpspActiveFbo = 0;
}

unsigned int rlGetActiveFramebuffer(void) { return rlpspActiveFbo; }

void rlEnableWireMode(void) { rlNativeUnimplemented("rlEnableWireMode"); }
void rlDisableWireMode(void) { rlNativeUnimplemented("rlDisableWireMode"); }

void rlSetBlendMode(int mode)
{
    rlnStateInvalidate();
    static int blendWarned = 0;

    // Emit anything buffered under the old blend state before changing the factors.
#if defined(RLPSP_BATCH_ENABLED)
    rlPspBatchFlush();
#endif
    RLN_MERGE_FLUSH();

    switch (mode)
    {
        case RL_BLEND_ALPHA:
            pspguNativeBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            break;
        case RL_BLEND_ADDITIVE:
            pspguNativeBlendFunc(GL_SRC_ALPHA, GL_ONE);
            break;
        case RL_BLEND_ADD_COLORS:
            pspguNativeBlendFunc(GL_ONE, GL_ONE);
            break;
        case RL_BLEND_ALPHA_PREMULTIPLY:
            pspguNativeBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            break;
        default:
            if (!blendWarned)
            {
                blendWarned = 1;
                TraceLog(LOG_WARNING, "rl-native: blend mode %d is not supported on PSP; keeping current factors", mode);
            }
            break;
    }
}

void rlSetFramebufferWidth(int width) { rlNativeFramebufferWidth = width; }
void rlSetFramebufferHeight(int height) { rlNativeFramebufferHeight = height; }
int rlGetFramebufferWidth(void) { return rlNativeFramebufferWidth; }
int rlGetFramebufferHeight(void) { return rlNativeFramebufferHeight; }

int rlGetVersion(void) { return RL_OPENGL_11; }

unsigned int rlGetTextureIdDefault(void) { return 0; }   // GL11 parity: shapes sample texture 0

//----------------------------------------------------------------------------------
// Matrices
//----------------------------------------------------------------------------------

void rlMatrixMode(int mode) { rlpspNativeMatrixMode(mode); }
void rlLoadIdentity(void) { rlpspNativeLoadIdentity(); }
void rlPushMatrix(void) { rlpspNativePushMatrix(); }
void rlPopMatrix(void) { rlpspNativePopMatrix(); }
void rlOrtho(float left, float right, float bottom, float top, float znear, float zfar)
{ rlpspNativeOrtho(left, right, bottom, top, znear, zfar); }
void rlFrustum(float left, float right, float bottom, float top, float znear, float zfar)
{ rlpspNativeFrustum(left, right, bottom, top, znear, zfar); }
void rlTranslatef(float x, float y, float z) { rlpspNativeTranslatef(x, y, z); }
void rlRotatef(float angle, float x, float y, float z) { rlpspNativeRotatef(angle, x, y, z); }
void rlScalef(float x, float y, float z) { rlpspNativeScalef(x, y, z); }
void rlMultMatrixf(const float *matf) { rlpspNativeMultMatrixf(matf); }
void rlViewport(int x, int y, int width, int height) { rlpspNativeViewport(x, y, width, height); }

Matrix rlGetMatrixModelview(void) { return rlpspNativeGetMatrixModelview(); }
Matrix rlGetMatrixProjection(void) { return rlpspNativeGetMatrixProjection(); }
Matrix rlGetMatrixTransform(void) { return (Matrix){ .m0 = 1.0f, .m5 = 1.0f, .m10 = 1.0f, .m15 = 1.0f }; }
Matrix rlGetMatrixProjectionStereo(int eye) { (void)eye; return rlGetMatrixTransform(); }
Matrix rlGetMatrixViewOffsetStereo(int eye) { (void)eye; return rlGetMatrixTransform(); }

void rlSetMatrixModelview(Matrix view)
{
    rlpspNativeSetMatrix(RL_MODELVIEW, &view);
}

void rlSetMatrixProjection(Matrix proj)
{
    rlpspNativeSetMatrix(RL_PROJECTION, &proj);
}

void rlSetMatrixProjectionStereo(Matrix right, Matrix left) { (void)right; (void)left; rlNativeUnimplemented("rlSetMatrixProjectionStereo"); }
void rlSetMatrixViewOffsetStereo(Matrix right, Matrix left) { (void)right; (void)left; rlNativeUnimplemented("rlSetMatrixViewOffsetStereo"); }

//----------------------------------------------------------------------------------
// Shaders, framebuffers, state pointers: N2/N4
//----------------------------------------------------------------------------------

void rlDisableShader(void) { rlNativeUnimplemented("rlDisableShader"); }
void rlEnableShader(unsigned int id) { (void)id; rlNativeUnimplemented("rlEnableShader"); }
void rlSetShader(unsigned int id, int *locs) { (void)id; (void)locs; rlNativeUnimplemented("rlSetShader"); }
unsigned int rlLoadShaderProgram(const char *vsCode, const char *fsCode)
{ (void)vsCode; (void)fsCode; rlNativeUnimplemented("rlLoadShaderProgram"); return 0; }
void rlUnloadShaderProgram(unsigned int id) { (void)id; rlNativeUnimplemented("rlUnloadShaderProgram"); }
int rlGetLocationUniform(unsigned int id, const char *uniformName)
{ (void)id; (void)uniformName; return -1; }
int rlGetLocationAttrib(unsigned int id, const char *attribName)
{ (void)id; (void)attribName; return -1; }
void rlSetUniform(int locIndex, const void *value, int uniformType, int count)
{ (void)locIndex; (void)value; (void)uniformType; (void)count; }
void rlSetUniformMatrix(int locIndex, Matrix mat) { (void)locIndex; (void)mat; }
void rlSetUniformMatrices(int locIndex, const Matrix *mat, int count) { (void)locIndex; (void)mat; (void)count; }
void rlSetUniformSampler(int locIndex, unsigned int textureId) { (void)locIndex; (void)textureId; }
unsigned int rlGetShaderIdDefault(void) { return 0; }
int *rlGetShaderLocsDefault(void) { return NULL; }

unsigned int rlLoadFramebuffer(void)
{
    rlnStateInvalidate();
    unsigned int id = 0;

    pspguNativeGenFramebuffers(1, &id);
    pspguNativeBindFramebuffer(GL_FRAMEBUFFER, 0);

    return id;
}

void rlFramebufferAttach(unsigned int id, unsigned int texId, int attachType, int texType, int mipLevel)
{
    rlnStateInvalidate();
    pspguNativeBindFramebuffer(GL_FRAMEBUFFER, id);

    if ((attachType == RL_ATTACHMENT_COLOR_CHANNEL0) && (texType == RL_ATTACHMENT_TEXTURE2D))
        pspguNativeFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texId, mipLevel);
    else if ((attachType == RL_ATTACHMENT_DEPTH) && (texType == RL_ATTACHMENT_RENDERBUFFER))
        pspguNativeFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, texId);
    else
    {
        static int logged = 0;
        if (!logged) { TRACELOG(LOG_WARNING, "FBO: PSP supports one colour texture and one depth renderbuffer only"); logged = 1; }
    }

    pspguNativeBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool rlFramebufferComplete(unsigned int id)
{
    rlnStateInvalidate();
    GLenum status;

    pspguNativeBindFramebuffer(GL_FRAMEBUFFER, id);
    status = pspguNativeCheckFramebufferStatus(GL_FRAMEBUFFER);
    pspguNativeBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        switch (status)
        {
            case GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT:
                TRACELOG(LOG_WARNING, "FBO: [ID %i] Framebuffer has a missing attachment", id);
                break;
            default: break;
        }
    }

    return (status == GL_FRAMEBUFFER_COMPLETE);
}

void rlUnloadFramebuffer(unsigned int id)
{
    rlnStateInvalidate();
    // GL11 parity: the depth renderbuffer's VRAM is not freed here in either build; the
    // framebuffer object is deleted and the tracker is cleared if it pointed at this id.
    if (rlpspActiveFbo == id)
    {
        pspguNativeBindFramebuffer(GL_FRAMEBUFFER, 0);
        rlpspActiveFbo = 0;
    }

    pspguNativeDeleteFramebuffers(1, &id);
}

void rlEnableStatePointer(int vertexAttribType, void *buffer)
{
    // Mirrors the GL11 body exactly: sizes and types are what the driver's converter and
    // the baked 20-byte layout expect.
    if (buffer != NULL) pspguNativeEnableClientState(vertexAttribType);

    switch (vertexAttribType)
    {
        case GL_VERTEX_ARRAY: pspguNativeVertexPointer(3, GL_FLOAT, 0, buffer); break;
        case GL_TEXTURE_COORD_ARRAY: pspguNativeTexCoordPointer(2, GL_FLOAT, 0, buffer); break;
        case GL_NORMAL_ARRAY: if (buffer != NULL) pspguNativeNormalPointer(GL_FLOAT, 0, buffer); break;
        case GL_COLOR_ARRAY: if (buffer != NULL) pspguNativeColorPointer(4, GL_UNSIGNED_BYTE, 0, buffer); break;
        default: break;
    }
}

void rlDisableStatePointer(int vertexAttribType)
{
    pspguNativeDisableClientState(vertexAttribType);
}

bool rlEnableVertexArray(unsigned int vaoId) { (void)vaoId; return false; }
void rlDisableVertexArray(void) { }
void rlEnableVertexAttribute(unsigned int index) { (void)index; }
void rlDisableVertexAttribute(unsigned int index) { (void)index; }
void rlEnableVertexBuffer(unsigned int id) { (void)id; }
void rlDisableVertexBuffer(void) { }
void rlEnableVertexBufferElement(unsigned int id) { (void)id; }
void rlDisableVertexBufferElement(void) { }
unsigned int rlLoadVertexArray(void) { return 0; }
unsigned int rlLoadVertexBuffer(const void *buffer, int size, bool dynamic)
{ (void)buffer; (void)size; (void)dynamic; return 0; }
unsigned int rlLoadVertexBufferElement(const void *buffer, int size, bool dynamic)
{ (void)buffer; (void)size; (void)dynamic; return 0; }
void rlUpdateVertexBuffer(unsigned int bufferId, const void *data, int dataSize, int offset)
{ (void)bufferId; (void)data; (void)dataSize; (void)offset; }
void rlUnloadVertexArray(unsigned int vaoId) { (void)vaoId; }
void rlUnloadVertexBuffer(unsigned int vboId) { (void)vboId; }
void rlSetVertexAttribute(unsigned int index, int compSize, int type, bool normalized, int stride, int offset)
{ (void)index; (void)compSize; (void)type; (void)normalized; (void)stride; (void)offset; }
void rlSetVertexAttributeDivisor(unsigned int index, int divisor) { (void)index; (void)divisor; }
void rlSetVertexAttributeDefault(int locIndex, const void *value, int attribType, int count)
{ (void)locIndex; (void)value; (void)attribType; (void)count; }

void rlEnableStereoRender(void) { rlNativeUnimplemented("rlEnableStereoRender"); }
void rlDisableStereoRender(void) { }
bool rlIsStereoRenderEnabled(void) { return false; }

float rlGetCullDistanceNear(void) { return RL_CULL_DISTANCE_NEAR; }
float rlGetCullDistanceFar(void) { return RL_CULL_DISTANCE_FAR; }

void rlEnableBackfaceCulling(void) { rlnStateInvalidate(); pspguNativeEnable(GL_CULL_FACE); }
void rlDisableBackfaceCulling(void) { rlnStateInvalidate(); pspguNativeDisable(GL_CULL_FACE); }

void rlSetCullFace(int mode)
{
    switch (mode)
    {
        case RL_CULL_FACE_BACK: pspguNativeCullFace(GL_BACK); break;
        case RL_CULL_FACE_FRONT: pspguNativeCullFace(GL_FRONT); break;
        default: break;
    }
}

//----------------------------------------------------------------------------------
// rlgl lifecycle
//----------------------------------------------------------------------------------

void rlglInit(int width, int height)
{
    rlnStateInvalidate();
    (void)width; (void)height;

    rlpspNativeMathReset();

    pspguNativeDepthFunc(GL_LEQUAL);
    pspguNativeDisable(GL_DEPTH_TEST);

    pspguNativeBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    pspguNativeEnable(GL_BLEND);

    pspguNativeCullFace(GL_BACK);
    pspguNativeFrontFace(GL_CCW);
    pspguNativeEnable(GL_CULL_FACE);

    pspguNativeShadeModel(GL_SMOOTH);

    pspguNativeClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    pspguNativeClearDepth(1.0);
    pspguNativeClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    TRACELOG(LOG_INFO, "RLGL: rl-native default state initialized");
}

void rlglClose(void)
{
    rlnStateInvalidate();
    // The driver owns the display and exits with the process.
}
