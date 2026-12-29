#ifndef CAVE_RENDER3D_TITLE3D_H
#define CAVE_RENDER3D_TITLE3D_H

#if CAVE_RENDER3D
int  title3d_init(void);
void title3d_shutdown(void);
int  title3d_render(float t, int frame);
int  title3d_project(float t, float lx, float ly, float z, float *ox, float *oy, float *scale);
int  title3d_mesh_count(void);
int  title3d_vert_count(void);
int  title3d_texture_count(void);
#endif
#endif
