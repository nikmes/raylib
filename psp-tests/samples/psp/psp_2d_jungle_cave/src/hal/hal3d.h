#ifndef CAVE_HAL3D_H
#define CAVE_HAL3D_H

#include "core.h"

/* Platform-neutral 3D service contract (sprint-015 foundation).
 * All orthographic side-view rendering in src/render3d/ goes through these calls;
 * platform backends (platform/<target>/hal3d_*.c) own the raylib 3D / GE / SceGxm state. */

typedef struct {
    float cx, cy, cz;   /* world-space view centre (camera target) */
    float fovy;         /* ortho: visible world height; perspective: vertical FOV in degrees */
    float aspect;       /* width / height (480 / 272) */
    float yaw, pitch;   /* camera orbit angles in radians around target (0 = straight side view) */
    float dist;         /* camera distance from target along the view axis */
    int perspective;    /* 0 = orthographic side view, 1 = perspective diorama (fovy in degrees) */
} Hal3DCamera;

typedef struct {
    float x, y, z;      /* position */
    float nx, ny, nz;   /* normal */
    float u, v;         /* texture coordinates */
    Color color;        /* vertex tint/colour */
} Hal3DVertex;

typedef struct {
    const Hal3DVertex *verts;
    int vertexCount;
    const unsigned short *indices;
    int indexCount;     /* 0 = non-indexed (use vertex order) */
    int texture;        /* 0 = untextured/white */
    int lit;            /* 1 = affected by hal3d lights/ambient */
} Hal3DMeshDesc;

typedef struct {
    float x, y, z;
    float radius;
    Color color;
} Hal3DLight;

enum {
    HAL3D_DRAW_LIT       = 1 << 0,
    HAL3D_DRAW_ALPHA     = 1 << 1,
    HAL3D_DRAW_ADDITIVE  = 1 << 2,
    HAL3D_DRAW_NO_DEPTH  = 1 << 3
};

typedef enum {
    HAL3D_BLEND_OPAQUE = 0,
    HAL3D_BLEND_ALPHA = 1,
    HAL3D_BLEND_ADDITIVE = 2
} Hal3DBlend;

int  hal3d_available(void);
int  hal3d_init(void);
void hal3d_shutdown(void);

void hal3d_begin(const Hal3DCamera *cam);
void hal3d_end(void);

int  hal3d_mesh_create(const Hal3DMeshDesc *desc);
void hal3d_mesh_draw(int mesh, const float *m4, Color tint, int flags);
void hal3d_mesh_destroy(int mesh);

int  hal3d_texture_create(int w, int h, const unsigned char *rgba, int filter_point);
int  hal3d_texture_existing(unsigned int raylibTexId);
void hal3d_texture_destroy(int tex);

void hal3d_depth_test(int enable);
void hal3d_depth_write(int enable);
void hal3d_blend(int mode);
void hal3d_clear_depth(void);

void hal3d_lighting(int enable);
void hal3d_set_ambient(Color c);
void hal3d_set_light(int slot, const Hal3DLight *l);
void hal3d_set_fog(int enable, Color c, float near, float far);

#endif /* CAVE_HAL3D_H */
