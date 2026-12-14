/*
 * rl_native.c - P10-S47 (N1): the rl* surface raylib core calls.
 *
 * Generated skeleton: every function core references exists so the native build links,
 * and each logs once when called. The 2D bodies land in T2/T3; the 3D ones in N2. The
 * list is generated from the calls in core and the declarations in rlgl.h; regenerate
 * with the same grep after an upstream merge.
 */
#include <stddef.h>
#include "raylib.h"
#include "rlgl.h"

static int rlNativeWarned = 0;
static void rlNativeUnimplemented(const char *name)
{
    if (rlNativeWarned) return;
    rlNativeWarned = 1;
    TraceLog(LOG_WARNING, "rl-native: %s is not implemented yet (N1 skeleton)", name);
}

void rlActiveTextureSlot(int slot)
{
    rlNativeUnimplemented("rlActiveTextureSlot");
}

void rlClearColor(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    rlNativeUnimplemented("rlClearColor");
}

void rlClearScreenBuffers(void)
{
    rlNativeUnimplemented("rlClearScreenBuffers");
}

void rlDisableDepthTest(void)
{
    rlNativeUnimplemented("rlDisableDepthTest");
}

void rlDisableFramebuffer(void)
{
    rlNativeUnimplemented("rlDisableFramebuffer");
}

void rlDisableScissorTest(void)
{
    rlNativeUnimplemented("rlDisableScissorTest");
}

void rlDisableShader(void)
{
    rlNativeUnimplemented("rlDisableShader");
}

void rlDisableStatePointer(int vertexAttribType)
{
    rlNativeUnimplemented("rlDisableStatePointer");
}

void rlDisableStereoRender(void)
{
    rlNativeUnimplemented("rlDisableStereoRender");
}

void rlDisableTexture(void)
{
    rlNativeUnimplemented("rlDisableTexture");
}

void rlDisableTextureCubemap(void)
{
    rlNativeUnimplemented("rlDisableTextureCubemap");
}

void rlDisableVertexArray(void)
{
    rlNativeUnimplemented("rlDisableVertexArray");
}

void rlDisableVertexAttribute(unsigned int index)
{
    rlNativeUnimplemented("rlDisableVertexAttribute");
}

void rlDisableVertexBuffer(void)
{
    rlNativeUnimplemented("rlDisableVertexBuffer");
}

void rlDisableVertexBufferElement(void)
{
    rlNativeUnimplemented("rlDisableVertexBufferElement");
}

void rlDisableWireMode(void)
{
    rlNativeUnimplemented("rlDisableWireMode");
}

void rlDrawRenderBatchActive(void)
{
    rlNativeUnimplemented("rlDrawRenderBatchActive");
}

void rlDrawVertexArray(int offset, int count)
{
    rlNativeUnimplemented("rlDrawVertexArray");
}

void rlDrawVertexArrayElements(int offset, int count, const void *buffer)
{
    rlNativeUnimplemented("rlDrawVertexArrayElements");
}

void rlDrawVertexArrayElementsInstanced(int offset, int count, const void *buffer, int instances)
{
    rlNativeUnimplemented("rlDrawVertexArrayElementsInstanced");
}

void rlDrawVertexArrayInstanced(int offset, int count, int instances)
{
    rlNativeUnimplemented("rlDrawVertexArrayInstanced");
}

void rlEnableDepthTest(void)
{
    rlNativeUnimplemented("rlEnableDepthTest");
}

void rlEnableFramebuffer(unsigned int id)
{
    rlNativeUnimplemented("rlEnableFramebuffer");
}

void rlEnableScissorTest(void)
{
    rlNativeUnimplemented("rlEnableScissorTest");
}

void rlEnableShader(unsigned int id)
{
    rlNativeUnimplemented("rlEnableShader");
}

void rlEnableStatePointer(int vertexAttribType, void *buffer)
{
    rlNativeUnimplemented("rlEnableStatePointer");
}

void rlEnableStereoRender(void)
{
    rlNativeUnimplemented("rlEnableStereoRender");
}

void rlEnableTexture(unsigned int id)
{
    rlNativeUnimplemented("rlEnableTexture");
}

void rlEnableTextureCubemap(unsigned int id)
{
    rlNativeUnimplemented("rlEnableTextureCubemap");
}

bool rlEnableVertexArray(unsigned int vaoId)
{
    rlNativeUnimplemented("rlEnableVertexArray");
    return false;
}

void rlEnableVertexAttribute(unsigned int index)
{
    rlNativeUnimplemented("rlEnableVertexAttribute");
}

void rlEnableVertexBuffer(unsigned int id)
{
    rlNativeUnimplemented("rlEnableVertexBuffer");
}

void rlEnableVertexBufferElement(unsigned int id)
{
    rlNativeUnimplemented("rlEnableVertexBufferElement");
}

void rlEnableWireMode(void)
{
    rlNativeUnimplemented("rlEnableWireMode");
}

void rlFramebufferAttach(unsigned int id, unsigned int texId, int attachType, int texType, int mipLevel)
{
    rlNativeUnimplemented("rlFramebufferAttach");
}

bool rlFramebufferComplete(unsigned int id)
{
    rlNativeUnimplemented("rlFramebufferComplete");
    return false;
}

void rlFrustum(float left, float right, float bottom, float top, float znear, float zfar)
{
    rlNativeUnimplemented("rlFrustum");
}

void rlGenTextureMipmaps(unsigned int id, int width, int height, int format, int *mipmaps)
{
    rlNativeUnimplemented("rlGenTextureMipmaps");
}

unsigned int rlGetActiveFramebuffer(void)
{
    rlNativeUnimplemented("rlGetActiveFramebuffer");
    return 0;
}

float rlGetCullDistanceFar(void)
{
    rlNativeUnimplemented("rlGetCullDistanceFar");
    return 0.0f;
}

float rlGetCullDistanceNear(void)
{
    rlNativeUnimplemented("rlGetCullDistanceNear");
    return 0.0f;
}

int rlGetFramebufferHeight(void)
{
    rlNativeUnimplemented("rlGetFramebufferHeight");
    return 0;
}

int rlGetFramebufferWidth(void)
{
    rlNativeUnimplemented("rlGetFramebufferWidth");
    return 0;
}

int rlGetLocationAttrib(unsigned int id, const char *attribName)
{
    rlNativeUnimplemented("rlGetLocationAttrib");
    return 0;
}

int rlGetLocationUniform(unsigned int id, const char *uniformName)
{
    rlNativeUnimplemented("rlGetLocationUniform");
    return 0;
}

Matrix rlGetMatrixModelview(void)
{
    rlNativeUnimplemented("rlGetMatrixModelview");
    return (Matrix){0};
}

Matrix rlGetMatrixProjection(void)
{
    rlNativeUnimplemented("rlGetMatrixProjection");
    return (Matrix){0};
}

Matrix rlGetMatrixProjectionStereo(int eye)
{
    rlNativeUnimplemented("rlGetMatrixProjectionStereo");
    return (Matrix){0};
}

Matrix rlGetMatrixTransform(void)
{
    rlNativeUnimplemented("rlGetMatrixTransform");
    return (Matrix){0};
}

Matrix rlGetMatrixViewOffsetStereo(int eye)
{
    rlNativeUnimplemented("rlGetMatrixViewOffsetStereo");
    return (Matrix){0};
}

int rlGetPixelDataSize(int width, int height, int format)
{
    rlNativeUnimplemented("rlGetPixelDataSize");
    return 0;
}

unsigned int rlGetShaderIdDefault(void)
{
    rlNativeUnimplemented("rlGetShaderIdDefault");
    return 0;
}

unsigned int rlGetTextureIdDefault(void)
{
    rlNativeUnimplemented("rlGetTextureIdDefault");
    return 0;
}

int rlGetVersion(void)
{
    rlNativeUnimplemented("rlGetVersion");
    return 0;
}

bool rlIsStereoRenderEnabled(void)
{
    rlNativeUnimplemented("rlIsStereoRenderEnabled");
    return false;
}

unsigned int rlLoadFramebuffer(void)
{
    rlNativeUnimplemented("rlLoadFramebuffer");
    return 0;
}

void rlLoadIdentity(void)
{
    rlNativeUnimplemented("rlLoadIdentity");
}

unsigned int rlLoadShaderProgram(const char *vsCode, const char *fsCode)
{
    rlNativeUnimplemented("rlLoadShaderProgram");
    return 0;
}

unsigned int rlLoadTexture(const void *data, int width, int height, int format, int mipmapCount)
{
    rlNativeUnimplemented("rlLoadTexture");
    return 0;
}

unsigned int rlLoadTextureCubemap(const void *data, int size, int format, int mipmapCount)
{
    rlNativeUnimplemented("rlLoadTextureCubemap");
    return 0;
}

unsigned int rlLoadTextureDepth(int width, int height, bool useRenderBuffer)
{
    rlNativeUnimplemented("rlLoadTextureDepth");
    return 0;
}

unsigned int rlLoadVertexArray(void)
{
    rlNativeUnimplemented("rlLoadVertexArray");
    return 0;
}

unsigned int rlLoadVertexBuffer(const void *buffer, int size, bool dynamic)
{
    rlNativeUnimplemented("rlLoadVertexBuffer");
    return 0;
}

unsigned int rlLoadVertexBufferElement(const void *buffer, int size, bool dynamic)
{
    rlNativeUnimplemented("rlLoadVertexBufferElement");
    return 0;
}

void rlMatrixMode(int mode)
{
    rlNativeUnimplemented("rlMatrixMode");
}

void rlMultMatrixf(const float *matf)
{
    rlNativeUnimplemented("rlMultMatrixf");
}

void rlOrtho(float left, float right, float bottom, float top, float znear, float zfar)
{
    rlNativeUnimplemented("rlOrtho");
}

void rlPopMatrix(void)
{
    rlNativeUnimplemented("rlPopMatrix");
}

void rlPushMatrix(void)
{
    rlNativeUnimplemented("rlPushMatrix");
}

void rlRotatef(float angle, float x, float y, float z)
{
    rlNativeUnimplemented("rlRotatef");
}

void rlScalef(float x, float y, float z)
{
    rlNativeUnimplemented("rlScalef");
}

void rlScissor(int x, int y, int width, int height)
{
    rlNativeUnimplemented("rlScissor");
}

void rlSetBlendMode(int mode)
{
    rlNativeUnimplemented("rlSetBlendMode");
}

void rlSetFramebufferHeight(int height)
{
    rlNativeUnimplemented("rlSetFramebufferHeight");
}

void rlSetFramebufferWidth(int width)
{
    rlNativeUnimplemented("rlSetFramebufferWidth");
}

void rlSetMatrixModelview(Matrix view)
{
    rlNativeUnimplemented("rlSetMatrixModelview");
}

void rlSetMatrixProjection(Matrix proj)
{
    rlNativeUnimplemented("rlSetMatrixProjection");
}

void rlSetMatrixProjectionStereo(Matrix right, Matrix left)
{
    rlNativeUnimplemented("rlSetMatrixProjectionStereo");
}

void rlSetMatrixViewOffsetStereo(Matrix right, Matrix left)
{
    rlNativeUnimplemented("rlSetMatrixViewOffsetStereo");
}

void rlSetShader(unsigned int id, int *locs)
{
    rlNativeUnimplemented("rlSetShader");
}

void rlSetUniform(int locIndex, const void *value, int uniformType, int count)
{
    rlNativeUnimplemented("rlSetUniform");
}

void rlSetUniformMatrices(int locIndex, const Matrix *mat, int count)
{
    rlNativeUnimplemented("rlSetUniformMatrices");
}

void rlSetUniformMatrix(int locIndex, Matrix mat)
{
    rlNativeUnimplemented("rlSetUniformMatrix");
}

void rlSetUniformSampler(int locIndex, unsigned int textureId)
{
    rlNativeUnimplemented("rlSetUniformSampler");
}

void rlSetVertexAttribute(unsigned int index, int compSize, int type, bool normalized, int stride, int offset)
{
    rlNativeUnimplemented("rlSetVertexAttribute");
}

void rlSetVertexAttributeDefault(int locIndex, const void *value, int attribType, int count)
{
    rlNativeUnimplemented("rlSetVertexAttributeDefault");
}

void rlSetVertexAttributeDivisor(unsigned int index, int divisor)
{
    rlNativeUnimplemented("rlSetVertexAttributeDivisor");
}

void rlTextureParameters(unsigned int id, int param, int value)
{
    rlNativeUnimplemented("rlTextureParameters");
}

void rlTranslatef(float x, float y, float z)
{
    rlNativeUnimplemented("rlTranslatef");
}

void rlUnloadFramebuffer(unsigned int id)
{
    rlNativeUnimplemented("rlUnloadFramebuffer");
}

void rlUnloadShaderProgram(unsigned int id)
{
    rlNativeUnimplemented("rlUnloadShaderProgram");
}

void rlUnloadTexture(unsigned int id)
{
    rlNativeUnimplemented("rlUnloadTexture");
}

void rlUnloadVertexArray(unsigned int vaoId)
{
    rlNativeUnimplemented("rlUnloadVertexArray");
}

void rlUnloadVertexBuffer(unsigned int vboId)
{
    rlNativeUnimplemented("rlUnloadVertexBuffer");
}

void rlUpdateTexture(unsigned int id, int offsetX, int offsetY, int width, int height, int format, const void *data)
{
    rlNativeUnimplemented("rlUpdateTexture");
}

void rlUpdateVertexBuffer(unsigned int bufferId, const void *data, int dataSize, int offset)
{
    rlNativeUnimplemented("rlUpdateVertexBuffer");
}

void rlViewport(int x, int y, int width, int height)
{
    rlNativeUnimplemented("rlViewport");
}

int *rlGetShaderLocsDefault(void) { rlNativeUnimplemented("rlGetShaderLocsDefault"); return NULL; }
const char *rlGetPixelFormatName(unsigned int format) { (void)format; rlNativeUnimplemented("rlGetPixelFormatName"); return "unknown"; }
void *rlReadTexturePixels(unsigned int id, int width, int height, int format)
{ (void)id; (void)width; (void)height; (void)format; rlNativeUnimplemented("rlReadTexturePixels"); return NULL; }
unsigned char *rlReadScreenPixels(int width, int height)
{ (void)width; (void)height; rlNativeUnimplemented("rlReadScreenPixels"); return NULL; }

int rln3DActive = 0;
int rlnLightingRequested = 0;
int rlnFogRequested = 0;

/* P10-S47 T1: the driver symbols the platform layer (rcore_psp.c) calls. They are not GL
 * entry points; the native build owns the platform glue, so they live here until T2/T3 give
 * them bodies (the swap and the texture-format calls are the first two the 2D path needs). */
int eglSwapBuffers(void *dpy, void *surface)
{ (void)dpy; (void)surface; rlNativeUnimplemented("eglSwapBuffers"); return 1; }

void pspguSetTextureFormat(int format) { (void)format; rlNativeUnimplemented("pspguSetTextureFormat"); }
int pspguGetTextureFormat(void) { return -1; }
void pspguSetDepthBias(float metres, float distance) { (void)metres; (void)distance; rlNativeUnimplemented("pspguSetDepthBias"); }
unsigned int pspguLoadCookedTexture(const void *blob, unsigned int bytes)
{ (void)blob; (void)bytes; rlNativeUnimplemented("pspguLoadCookedTexture"); return 0; }

struct PspGuResidencyStats;
void pspguResidencyStats(struct PspGuResidencyStats *out) { (void)out; }
int eglSwapInterval(void *dpy, int interval) { (void)dpy; (void)interval; return 1; }

void rlglInit(int width, int height) { (void)width; (void)height; rlNativeUnimplemented("rlglInit"); }
int eglGetError(void) { return 0; }

/* P10-S47 T1: the EGL surface/context calls rcore_psp.c makes. The native backend owns the
 * window; T2/T3 give these their bodies (they must reach the driver's display path). */
void rlglClose(void) { rlNativeUnimplemented("rlglClose"); }
void *eglGetDisplay(void *native) { (void)native; return (void *)1; }
int eglInitialize(void *dpy, int *major, int *minor) { (void)dpy; if (major) *major = 1; if (minor) *minor = 1; return 1; }
int eglChooseConfig(void *dpy, const int *attribs, void **configs, int n, int *num)
{ (void)dpy; (void)attribs; if (num) *num = (n > 0)? 1 : 0; if (configs && (n > 0)) configs[0] = (void *)1; return 1; }
void *eglCreateWindowSurface(void *dpy, void *config, void *win, const int *attribs)
{ (void)dpy; (void)config; (void)win; (void)attribs; return (void *)1; }
void *eglCreateContext(void *dpy, void *config, void *share, const int *attribs)
{ (void)dpy; (void)config; (void)share; (void)attribs; return (void *)1; }
int eglMakeCurrent(void *dpy, void *draw, void *read, void *ctx) { (void)dpy; (void)draw; (void)read; (void)ctx; return 1; }
