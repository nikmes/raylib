#ifndef CAVE_RENDER3D_MODEL3D_H
#define CAVE_RENDER3D_MODEL3D_H

#include "core.h"
#include "hal/hal3d.h"

#if CAVE_RENDER3D

typedef struct {
    Hal3DVertex *verts;
    int count;
    int cap;
} R3DBuf;

enum {
    R3D_MAT_ROCK = 0,
    R3D_MAT_CLIFF,
    R3D_MAT_WOOD,
    R3D_MAT_METAL,
    R3D_MAT_CLOTH,
    R3D_MAT_FLAME,
    R3D_MAT_SKIN,
    R3D_MAT_DARK
};

void r3d_buf_init(R3DBuf *b);
void r3d_buf_free(R3DBuf *b);
void r3d_box_m(R3DBuf *b, float x, float y, float z, float w, float h, float d,
               float rotRad, int mat, Color base, float shade);
void r3d_box_screen_m(R3DBuf *b, float sx, float sy, float z, float w, float h, float d,
                      float rotDeg, int mat, Color base, float shade);
void r3d_box_vis_m(R3DBuf *b, float x, float y, float z, float w, float h, float d,
                   float rotRad, int mat, Color base, float shade);
void r3d_box_screen_vis_m(R3DBuf *b, float sx, float sy, float z, float w, float h, float d,
                          float rotDeg, int mat, Color base, float shade);
void r3d_box(R3DBuf *b, float x, float y, float z, float w, float h, float d,
             float rotRad, Color base, float shade);
void r3d_box_screen(R3DBuf *b, float sx, float sy, float z, float w, float h, float d,
                    float rotDeg, Color base, float shade);
void r3d_box_vis(R3DBuf *b, float x, float y, float z, float w, float h, float d,
                 float rotRad, Color base, float shade);
void r3d_box_screen_vis(R3DBuf *b, float sx, float sy, float z, float w, float h, float d,
                        float rotDeg, Color base, float shade);
int  r3d_buf_mesh(R3DBuf *b, int tex);

Matrix r3d_mat_identity(void);
Matrix r3d_mat_translate(float x, float y, float z);
Matrix r3d_mat_scale(float x, float y, float z);
Matrix r3d_mat_rot_z(float rad);
Matrix r3d_mat_mul(Matrix a, Matrix b);

#endif /* CAVE_RENDER3D */
#endif
