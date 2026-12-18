/*
 * drawmesh_batch_probe - P10-S58 (sprint 140): deterministic gate for the standard
 * DrawMesh/DrawModel GE-transform batch wrapper.
 *
 * Checks: consecutive same-key batching, material-key flush order, 2D before/after 3D,
 * a non-merge mesh drawn after a batch (modelview restore), single-mesh DrawModel, and
 * an alternating two-mesh DrawModel. The library arm is selected at build time; the
 * probe checks the MERGEBATCH counter matches the expected PSP_MERGE_GE arm.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>

#include "raylib.h"
#include "rlgl.h"
#include "raymath.h"
#include "platforms/rlpsp_mesh.h"

PSP_MODULE_INFO("drawmesh_batch_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef EXPECT_MERGE_GE
    #define EXPECT_MERGE_GE 0
#endif

#define PHASE_FRAMES 4
#define SCREEN_W 480
#define SCREEN_H 272

static int passCount;
static int failCount;

static int nearChannel(int got, int want, int tol)
{
    int d = got - want;
    if (d < 0) d = -d;
    return d <= tol;
}

static int isRed(Color c)   { return (c.r > 200) && (c.g < 45) && (c.b < 45); }
static int isGreen(Color c) { return (c.g > 200) && (c.r < 45) && (c.b < 45); }
static int isBlue(Color c)  { return (c.b > 200) && (c.r < 45) && (c.g < 45); }
static int isWhite(Color c) { return (c.r > 200) && (c.g > 200) && (c.b > 200); }
static int isBlack(Color c) { return (c.r < 16) && (c.g < 16) && (c.b < 16); }

static int report(const char *tag, int ok)
{
    if (ok) passCount++; else failCount++;
    TraceLog(LOG_INFO, "DRAWBATCH %-14s %s", tag, ok ? "PASS" : "FAIL");
    return ok;
}

static int reportColor(const char *tag, Color c, int wantR, int wantG, int wantB, int tol)
{
    int ok = nearChannel(c.r, wantR, tol) && nearChannel(c.g, wantG, tol) &&
             nearChannel(c.b, wantB, tol);
    TraceLog(LOG_INFO, "DRAWBATCH %-14s px=%d,%d,%d want=%d,%d,%d tol=%d %s",
             tag, c.r, c.g, c.b, wantR, wantG, wantB, tol, ok ? "PASS" : "FAIL");
    if (ok) passCount++; else failCount++;
    return ok;
}

/* Draw a row of cubes under the orthographic test camera for PHASE_FRAMES frames. */
static void drawRun(Camera3D cam, Mesh cube, Material mat)
{
    for (int f = 0; f < PHASE_FRAMES; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            BeginMode3D(cam);
                DrawMesh(cube, mat, MatrixTranslate(-2.0f, 0.0f, 0.0f));
                DrawMesh(cube, mat, MatrixTranslate(0.0f, 0.0f, 0.0f));
                DrawMesh(cube, mat, MatrixTranslate(2.0f, 0.0f, 0.0f));
            EndMode3D();
        EndDrawing();
    }
}

int main(void)
{
    InitWindow(SCREEN_W, SCREEN_H, "drawmesh_batch_probe");
    SetTargetFPS(0);
    rlpspEnableLighting(0);
    rlpspEnableFog(0);
    rlDisableBackfaceCulling();

    Camera3D cam = { 0 };
    cam.position = (Vector3){ 0.0f, 0.0f, 10.0f };
    cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    /* Screen centres for world x = -2, 0, +2 at z = 0, fovy 45 / distance 10. */
    const int sx[3] = { 174, 240, 306 };
    const int sy = 136;
    int frames = 0;

    Mesh cube = GenMeshCube(1.5f, 1.5f, 1.5f);

    Material red = LoadMaterialDefault();
    Material green = LoadMaterialDefault();
    Material blue = LoadMaterialDefault();
    red.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 0, 0, 255 };
    green.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 0, 255, 0, 255 };
    blue.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 0, 0, 255, 255 };

    /* 0. White material as the first global-colour draw. The driver's GE colour cache
     * starts at opaque white while GU boots black, so a white first draw used to skip
     * the colour command and rasterise black through a baked path. */
    {
        Material whiteRun = LoadMaterialDefault();
        whiteRun.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
        drawRun(cam, cube, whiteRun);
        frames += PHASE_FRAMES;
        Image img = LoadImageFromScreen();
        Color a = GetImageColor(img, sx[0], sy);
        Color b = GetImageColor(img, sx[1], sy);
        Color c = GetImageColor(img, sx[2], sy);
        UnloadImage(img);
        report("whitefirst", isWhite(a) && isWhite(b) && isWhite(c));
        reportColor("whitefirst_l", a, 255, 255, 255, 32);
    }

    /* 1. Consecutive same-key DrawMesh calls -> one merge run / GE batch. */
    drawRun(cam, cube, red);
    frames += PHASE_FRAMES;
    {
        Image img = LoadImageFromScreen();
        Color a = GetImageColor(img, sx[0], sy);
        Color b = GetImageColor(img, sx[1], sy);
        Color c = GetImageColor(img, sx[2], sy);
        UnloadImage(img);
        report("samekey", isRed(a) && isRed(b) && isRed(c));
        reportColor("samekey_l", a, 255, 0, 0, 32);
        reportColor("samekey_m", b, 255, 0, 0, 32);
        reportColor("samekey_r", c, 255, 0, 0, 32);
    }

    /* 2. Material key changes must flush in order: red, green, blue. */
    for (int f = 0; f < PHASE_FRAMES; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            BeginMode3D(cam);
                DrawMesh(cube, red, MatrixTranslate(-2.0f, 0.0f, 0.0f));
                DrawMesh(cube, green, MatrixTranslate(0.0f, 0.0f, 0.0f));
                DrawMesh(cube, blue, MatrixTranslate(2.0f, 0.0f, 0.0f));
            EndMode3D();
        EndDrawing();
    }
    frames += PHASE_FRAMES;
    {
        Image img = LoadImageFromScreen();
        Color a = GetImageColor(img, sx[0], sy);
        Color b = GetImageColor(img, sx[1], sy);
        Color c = GetImageColor(img, sx[2], sy);
        UnloadImage(img);
        report("keyorder", isRed(a) && isGreen(b) && isBlue(c));
    }

    /* 3. 2D before and after a 3D batch: ordering and no state leak. */
    for (int f = 0; f < PHASE_FRAMES; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            DrawRectangle(10, 10, 80, 30, WHITE);
            BeginMode3D(cam);
                DrawMesh(cube, red, MatrixTranslate(0.0f, 0.0f, 0.0f));
            EndMode3D();
            DrawRectangle(400, 10, 50, 30, WHITE);
        EndDrawing();
    }
    frames += PHASE_FRAMES;
    {
        Image img = LoadImageFromScreen();
        Color left = GetImageColor(img, 50, 25);
        Color right = GetImageColor(img, 425, 25);
        Color mid = GetImageColor(img, 240, 136);
        Color corner = GetImageColor(img, 20, 250);
        UnloadImage(img);
        report("2d_interleave", isWhite(left) && isWhite(right) && isRed(mid) && isBlack(corner));
    }

    /* 4. Post-batch 3D draw on a non-merge mesh verifies the restored modelview. */
    Mesh whiteMesh = GenMeshCube(1.5f, 1.5f, 1.5f);
    unsigned char *whiteColors = (unsigned char *)malloc((size_t)whiteMesh.vertexCount*4);
    if (whiteColors != NULL)
    {
        for (int i = 0; i < whiteMesh.vertexCount*4; i++) whiteColors[i] = 255;
        whiteMesh.colors = whiteColors;
    }
    Material white = LoadMaterialDefault();
    white.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    {
        unsigned int instBefore = rlpspMergeGeInstances;
        for (int f = 0; f < PHASE_FRAMES; f++)
        {
            BeginDrawing();
                ClearBackground(BLACK);
                BeginMode3D(cam);
                    DrawMesh(cube, red, MatrixTranslate(-2.0f, 0.0f, 0.0f));
                    DrawMesh(cube, red, MatrixTranslate(2.0f, 0.0f, 0.0f));
                    DrawMesh(whiteMesh, white, MatrixTranslate(0.0f, 0.0f, 0.0f));
                EndMode3D();
            EndDrawing();
        }
        frames += PHASE_FRAMES;
        unsigned int instDelta = rlpspMergeGeInstances - instBefore;
        Image img = LoadImageFromScreen();
        Color mid = GetImageColor(img, 240, 136);
        Color left = GetImageColor(img, sx[0], sy);
        UnloadImage(img);
        report("modelview", isWhite(mid) && isRed(left));
        /* Coloured/non-baked meshes share the eligibility rejection: the two red cubes
         * batch, the vertex-coloured mesh must stay on the per-object path. */
        report("nonbaked", (EXPECT_MERGE_GE == 0) || (instDelta == (unsigned int)(2*PHASE_FRAMES)));
    }

    /* 5. Single-mesh DrawModel/ModelEx through the standard merge path. */
    Model model = LoadModelFromMesh(GenMeshCube(1.5f, 1.5f, 1.5f));
    for (int f = 0; f < PHASE_FRAMES; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            BeginMode3D(cam);
                DrawModel(model, (Vector3){ -1.5f, 0.0f, 0.0f }, 1.0f, (Color){ 255, 0, 0, 255 });
                DrawModel(model, (Vector3){ 1.5f, 0.0f, 0.0f }, 1.0f, (Color){ 255, 0, 0, 255 });
            EndMode3D();
        EndDrawing();
    }
    frames += PHASE_FRAMES;
    {
        Image img = LoadImageFromScreen();
        Color a = GetImageColor(img, 191, sy);
        Color b = GetImageColor(img, 289, sy);
        UnloadImage(img);
        report("drawmodel", isRed(a) && isRed(b));
    }

    /* 6. Alternating two-mesh DrawModelEx (render sanity; no cross-mesh reordering). */
    Model multi = { 0 };
    multi.transform = MatrixIdentity();
    multi.meshCount = 2;
    multi.materialCount = 2;
    multi.meshes = (Mesh *)calloc(2, sizeof(Mesh));
    multi.materials = (Material *)calloc(2, sizeof(Material));
    multi.meshMaterial = (int *)calloc(2, sizeof(int));
    if ((multi.meshes != NULL) && (multi.materials != NULL) && (multi.meshMaterial != NULL))
    {
        multi.meshes[0] = GenMeshCube(1.0f, 1.0f, 1.0f);
        multi.meshes[1] = GenMeshCube(1.0f, 1.0f, 1.0f);
        multi.materials[0] = LoadMaterialDefault();
        multi.materials[1] = LoadMaterialDefault();
        multi.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 0, 0, 255 };
        multi.materials[1].maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 0, 255, 0, 255 };
        multi.meshMaterial[0] = 0;
        multi.meshMaterial[1] = 1;

        for (int f = 0; f < PHASE_FRAMES; f++)
        {
            BeginDrawing();
                ClearBackground(BLACK);
                BeginMode3D(cam);
                    DrawModelEx(multi, (Vector3){ -2.0f, 0.0f, 0.0f },
                                (Vector3){ 0.0f, 1.0f, 0.0f }, 0.0f,
                                (Vector3){ 1.0f, 1.0f, 1.0f }, WHITE);
                    DrawModelEx(multi, (Vector3){ 2.0f, 0.0f, 0.0f },
                                (Vector3){ 0.0f, 1.0f, 0.0f }, 0.0f,
                                (Vector3){ 1.0f, 1.0f, 1.0f }, WHITE);
                EndMode3D();
            EndDrawing();
        }
        frames += PHASE_FRAMES;
        {
            Image img = LoadImageFromScreen();
            Color a = GetImageColor(img, 174, sy);
            Color b = GetImageColor(img, 306, sy);
            UnloadImage(img);
            report("multimesh", !isBlack(a) && !isBlack(b));
        }
    }
    else report("multimesh", 0);

    /* 7. Culled offscreen instance inside a same-key run: skipped, order preserved. */
    {
        unsigned int instBefore = rlpspMergeGeInstances;
        for (int f = 0; f < PHASE_FRAMES; f++)
        {
            BeginDrawing();
                ClearBackground(BLACK);
                BeginMode3D(cam);
                    DrawMesh(cube, red, MatrixTranslate(-2.0f, 0.0f, 0.0f));
                    DrawMesh(cube, red, MatrixTranslate(1000.0f, 0.0f, 0.0f));
                    DrawMesh(cube, red, MatrixTranslate(2.0f, 0.0f, 0.0f));
                EndMode3D();
            EndDrawing();
        }
        frames += PHASE_FRAMES;
        unsigned int instDelta = rlpspMergeGeInstances - instBefore;
        Image img = LoadImageFromScreen();
        Color a = GetImageColor(img, sx[0], sy);
        Color b = GetImageColor(img, sx[1], sy);
        Color c = GetImageColor(img, sx[2], sy);
        UnloadImage(img);
        report("cullorder", isRed(a) && isBlack(b) && isRed(c));
        report("cullcount", (EXPECT_MERGE_GE == 0) || (instDelta == (unsigned int)(2*PHASE_FRAMES)));
    }

    /* 8. Bake/mesh count mismatch fallback: the baked index count no longer matches the
     * mesh, so the GE batch must decline before drawing and the merged path must draw it. */
    {
        Mesh mismatch = GenMeshCube(1.5f, 1.5f, 1.5f);
        mismatch.triangleCount = 11;
        unsigned int fbBefore = rlpspMergeGeFallbacks;
        unsigned int mbBefore = rlpspMergeGeBatches;
        for (int f = 0; f < PHASE_FRAMES; f++)
        {
            BeginDrawing();
                ClearBackground(BLACK);
                BeginMode3D(cam);
                    DrawMesh(mismatch, red, MatrixTranslate(0.0f, 0.0f, 0.0f));
                EndMode3D();
            EndDrawing();
        }
        frames += PHASE_FRAMES;
        Image img = LoadImageFromScreen();
        Color mid = GetImageColor(img, 240, 136);
        UnloadImage(img);
        report("countmismatch", isRed(mid) &&
               ((EXPECT_MERGE_GE == 0) ||
                ((rlpspMergeGeFallbacks > fbBefore) && (rlpspMergeGeBatches == mbBefore))));
    }

    /* 9. Missing-bake fallback: saturate the bake table, then a merge-eligible mesh has no
     * PspGeMesh; the GE batch must decline and draw through the CPU-expanded merged path. */
    {
        for (int i = 0; i < 260; i++)
        {
            Mesh fill = GenMeshCube(0.25f, 0.25f, 0.25f);
            (void)fill;
        }
        Mesh nobake = GenMeshCube(1.5f, 1.5f, 1.5f);
        unsigned int fbBefore = rlpspMergeGeFallbacks;
        unsigned int mbBefore = rlpspMergeGeBatches;
        for (int f = 0; f < PHASE_FRAMES; f++)
        {
            BeginDrawing();
                ClearBackground(BLACK);
                BeginMode3D(cam);
                    DrawMesh(nobake, red, MatrixTranslate(0.0f, 0.0f, 0.0f));
                EndMode3D();
            EndDrawing();
        }
        frames += PHASE_FRAMES;
        Image img = LoadImageFromScreen();
        Color mid = GetImageColor(img, 240, 136);
        UnloadImage(img);
        report("nobake", isRed(mid) &&
               ((EXPECT_MERGE_GE == 0) ||
                ((rlpspMergeGeFallbacks > fbBefore) && (rlpspMergeGeBatches == mbBefore))));
    }

    {
        int armOk = (EXPECT_MERGE_GE == 1) ? (rlpspMergeGeBatches > 0)
                                           : (rlpspMergeGeBatches == 0);
        TraceLog(LOG_INFO, "MERGEBATCH batches=%u instances=%u fallbacks=%u",
                 rlpspMergeGeBatches, rlpspMergeGeInstances, rlpspMergeGeFallbacks);
        TraceLog(LOG_INFO, "DRAWBATCH arm=%d expect=%d batches=%u fallbacks=%u %s",
                 (rlpspMergeGeBatches > 0) ? 1 : 0, EXPECT_MERGE_GE,
                 rlpspMergeGeBatches, rlpspMergeGeFallbacks,
                 armOk ? "PASS" : "FAIL");
        if (armOk) passCount++; else failCount++;
    }

    TraceLog(LOG_INFO, "DRAWBATCH %s pass=%d fail=%d",
             (failCount == 0) ? "PASS" : "FAIL", passCount, failCount);
    TraceLog(LOG_INFO, "DONE frames %d", frames);
    sceKernelSleepThread();
    return 0;
}
