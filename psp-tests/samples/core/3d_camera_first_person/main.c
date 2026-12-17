/*******************************************************************************************
*
*   raylib [core] example - 3d camera first person
*
*   Example complexity rating: [★★☆☆] 2/4
*
*   Example originally created with raylib 1.3, last time updated with raylib 1.3
*
*   Example licensed under an unmodified zlib/libpng license, which is an OSI-certified,
*   BSD-like license that allows static linking with closed source software
*
*   Copyright (c) 2015-2025 Ramon Santamaria (@raysan5)
*
********************************************************************************************/

#include <pspkernel.h>
#include <stdlib.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("core_3d_camera_first_person", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
#include "rcamera.h"

#define MAX_COLUMNS 20

//------------------------------------------------------------------------------------
// Procedural pixel-art textures and textured primitive meshes
//------------------------------------------------------------------------------------
static unsigned int texHash(unsigned int x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}

static Color colShade(Color c, float f)
{
    int r = (int)(c.r*f), g = (int)(c.g*f), b = (int)(c.b*f);
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, 255 };
}

static Color colMix(Color a, Color b, float t)
{
    return (Color){ (unsigned char)(a.r + (b.r - a.r)*t),
                    (unsigned char)(a.g + (b.g - a.g)*t),
                    (unsigned char)(a.b + (b.b - a.b)*t), 255 };
}

static void imgPut(Image *im, int x, int y, Color c)
{
    unsigned char *d = (unsigned char *)im->data;
    unsigned char *p = d + ((size_t)y*im->width + (size_t)x)*4;
    p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = 255;
}

static Image genGroundImage(void)
{
    const int S = 64;
    Image im = GenImageColor(S, S, BLACK);
    for (int y = 0; y < S; y++)
    {
        for (int x = 0; x < S; x++)
        {
            int tx = x >> 4, ty = y >> 4, lx = x & 15, ly = y & 15;
            unsigned st = texHash((unsigned)(tx*73 + ty*151 + 11));
            int base = 108 + (int)(st % 20);
            unsigned nz = texHash((unsigned)(x*7349 + y*9151 + 3));
            Color c;
            if (lx == 0 || ly == 0)
                c = (Color){ 46, 58, 50, 255 };
            else if (lx == 1 || ly == 1)
                c = (Color){ (unsigned char)(base + 26), (unsigned char)(base + 42), (unsigned char)(base + 28), 255 };
            else if (lx == 15 || ly == 15)
                c = (Color){ (unsigned char)(base - 34), (unsigned char)(base - 22), (unsigned char)(base - 30), 255 };
            else
            {
                int n = (int)(nz & 7) - 3;
                c = (Color){ (unsigned char)(base - 14 + n), (unsigned char)(base + n),
                             (unsigned char)(base - 10 + n), 255 };
                if (((st >> 8) & 3) == 1 && ((texHash((unsigned)(x + y*S + 91)) & 31) < 7))
                    c = (Color){ 54, 98, 60, 255 };
                else if (((st >> 12) & 7) == 2 && ((texHash((unsigned)(x*3 + y*5 + 17)) & 63) < 10))
                    c = (Color){ 34, 72, 46, 255 };
            }
            imgPut(&im, x, y, c);
        }
    }
    return im;
}

static Image genBrickImage(Color base, Color mortar, Color hi, Color lo, unsigned seed)
{
    const int S = 64;
    Image im = GenImageColor(S, S, BLACK);
    for (int y = 0; y < S; y++)
    {
        for (int x = 0; x < S; x++)
        {
            int row = y >> 3;
            int off = (row & 1)? 8 : 0;
            int bx = (x + off) & 15;
            int by = y & 7;
            int brick = ((x + off) >> 4) & 3;
            unsigned bh = texHash((unsigned)(row*37 + brick*17) + seed);
            Color c;
            if (by == 0 || bx == 0)
                c = mortar;
            else
            {
                float var = 0.86f + (float)(bh & 15)/15.0f*0.24f;
                c = colShade(base, var);
                if (by == 1 || bx == 1) c = colMix(c, hi, 0.38f);
                else if (by == 7 || bx == 15) c = colMix(c, lo, 0.40f);
                if ((bh & 63) == 7 && bx > 3 && bx < 12 && by > 2 && by < 6)
                    c = colMix(c, hi, 0.42f);
                int n = (int)(texHash((unsigned)(x*6151 + y*3571 + seed)) & 7) - 3;
                int r = c.r + n, g = c.g + n, b = c.b + n;
                if (r < 0) r = 0;
                if (r > 255) r = 255;
                if (g < 0) g = 0;
                if (g > 255) g = 255;
                if (b < 0) b = 0;
                if (b > 255) b = 255;
                c = (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, 255 };
            }
            imgPut(&im, x, y, c);
        }
    }
    return im;
}

static Image genStoneImage(void)
{
    const int S = 64;
    Image im = GenImageColor(S, S, BLACK);
    for (int y = 0; y < S; y++)
    {
        for (int x = 0; x < S; x++)
        {
            int bx = x & 31, by = y & 31;
            int block = (x >> 5) + (y >> 5)*2;
            unsigned bh = texHash((unsigned)(block*97 + 7));
            int v;
            if (bx == 0 || by == 0) v = 118;
            else if (bx == 1 || by == 1) v = 238;
            else if (bx == 31 || by == 31) v = 160;
            else
            {
                v = 202 + (int)(bh & 15) + ((int)(texHash((unsigned)(x*5171 + y*7919 + 5)) & 7) - 3);
                int crack = 7 + (int)(bh & 7);
                if (((bh >> 4) & 15) == 3 && (((bx + by) & 31) == crack)) v -= 58;
                else if (((bh >> 4) & 15) == 9 && (bx == 10 || bx == 11) && by > 5 && by < 20) v -= 26;
            }
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            imgPut(&im, x, y, (Color){ (unsigned char)v, (unsigned char)v, (unsigned char)v, 255 });
        }
    }
    return im;
}

static Texture2D makeSceneTexture(Image im)
{
    ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    Texture2D t = LoadTextureFromImage(im);
    SetTextureFilter(t, TEXTURE_FILTER_POINT);
    SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    UnloadImage(im);
    return t;
}

static Material makeTexturedMat(Texture2D tex, Color tint)
{
    Material m = LoadMaterialDefault();
    m.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    m.maps[MATERIAL_MAP_DIFFUSE].color = tint;
    return m;
}

// Textured box centred at the origin with world-scaled UVs (tile = world units per repeat)
static Mesh makeTextBox(float w, float h, float l, float tile)
{
    Mesh mesh = { 0 };
    float hx = w*0.5f, hy = h*0.5f, hz = l*0.5f;
    const float pos[24*3] = {
        -hx,-hy, hz,  hx,-hy, hz,  hx, hy, hz, -hx, hy, hz,
        -hx,-hy,-hz, -hx, hy,-hz,  hx, hy,-hz,  hx,-hy,-hz,
        -hx, hy,-hz, -hx, hy, hz,  hx, hy, hz,  hx, hy,-hz,
        -hx,-hy,-hz,  hx,-hy,-hz,  hx,-hy, hz, -hx,-hy, hz,
         hx,-hy,-hz,  hx, hy,-hz,  hx, hy, hz,  hx,-hy, hz,
        -hx,-hy,-hz, -hx,-hy, hz, -hx, hy, hz, -hx, hy,-hz
    };
    const float nrm[6*3] = {
        0,0,1,  0,0,-1,  0,1,0,  0,-1,0,  1,0,0,  -1,0,0
    };
    const float du[6] = { w/tile, w/tile, w/tile, w/tile, l/tile, l/tile };
    const float dv[6] = { h/tile, h/tile, l/tile, l/tile, h/tile, h/tile };
    static const float cu[6][4] = {
        {0,1,1,0}, {0,0,1,1}, {0,0,1,1}, {0,1,1,0}, {0,0,1,1}, {0,0,1,1}
    };
    static const float cv[6][4] = {
        {0,0,1,1}, {0,1,1,0}, {0,1,1,0}, {0,0,1,1}, {0,1,1,0}, {0,1,1,0}
    };
    mesh.vertexCount = 24;
    mesh.triangleCount = 12;
    mesh.vertices = (float *)RL_CALLOC(24*3, sizeof(float));
    mesh.normals = (float *)RL_CALLOC(24*3, sizeof(float));
    mesh.texcoords = (float *)RL_CALLOC(24*2, sizeof(float));
    mesh.indices = (unsigned short *)RL_CALLOC(36, sizeof(unsigned short));
    for (int f = 0; f < 6; f++)
    {
        for (int v = 0; v < 4; v++)
        {
            int i = f*4 + v;
            for (int k = 0; k < 3; k++)
            {
                mesh.vertices[i*3 + k] = pos[i*3 + k];
                mesh.normals[i*3 + k] = nrm[f*3 + k];
            }
            mesh.texcoords[i*2 + 0] = cu[f][v]*du[f];
            mesh.texcoords[i*2 + 1] = cv[f][v]*dv[f];
        }
        int o = f*4;
        mesh.indices[f*6 + 0] = (unsigned short)(o + 0);
        mesh.indices[f*6 + 1] = (unsigned short)(o + 1);
        mesh.indices[f*6 + 2] = (unsigned short)(o + 2);
        mesh.indices[f*6 + 3] = (unsigned short)(o + 0);
        mesh.indices[f*6 + 4] = (unsigned short)(o + 2);
        mesh.indices[f*6 + 5] = (unsigned short)(o + 3);
    }
    UploadMesh(&mesh, false);
    return mesh;
}

static Mesh makeTexturedPlane(float w, float l, float tile)
{
    Mesh mesh = { 0 };
    float hx = w*0.5f, hz = l*0.5f;
    const float pos[4*3] = {
        -hx, 0, -hz,  -hx, 0, hz,   hx, 0, hz,   hx, 0, -hz
    };
    mesh.vertexCount = 4;
    mesh.triangleCount = 2;
    mesh.vertices = (float *)RL_CALLOC(4*3, sizeof(float));
    mesh.normals = (float *)RL_CALLOC(4*3, sizeof(float));
    mesh.texcoords = (float *)RL_CALLOC(4*2, sizeof(float));
    mesh.indices = (unsigned short *)RL_CALLOC(6, sizeof(unsigned short));
    for (int i = 0; i < 4; i++)
    {
        for (int k = 0; k < 3; k++) mesh.vertices[i*3 + k] = pos[i*3 + k];
        mesh.normals[i*3 + 0] = 0.0f; mesh.normals[i*3 + 1] = 1.0f; mesh.normals[i*3 + 2] = 0.0f;
        mesh.texcoords[i*2 + 0] = (pos[i*3 + 0] + hx)/tile;
        mesh.texcoords[i*2 + 1] = (pos[i*3 + 2] + hz)/tile;
    }
    mesh.indices[0] = 0; mesh.indices[1] = 1; mesh.indices[2] = 2;
    mesh.indices[3] = 0; mesh.indices[4] = 2; mesh.indices[5] = 3;
    UploadMesh(&mesh, false);
    return mesh;
}

static void drawTextured(Mesh *mesh, Material *mat, Vector3 pos)
{
    Matrix tf = MatrixTranslate(pos.x, pos.y, pos.z);
    DrawMeshInstanced(*mesh, *mat, &tf, 1);
}


//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [core] example - 3d camera first person");

    // Define the camera to look into our 3d world (position, target, up vector)
    Camera camera = { 0 };
    camera.position = (Vector3){ 0.0f, 2.0f, 4.0f };    // Camera position
    camera.target = (Vector3){ 0.0f, 2.0f, 0.0f };      // Camera looking at point
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };          // Camera up vector (rotation towards target)
    camera.fovy = 60.0f;                                // Camera field-of-view Y
    camera.projection = CAMERA_PERSPECTIVE;             // Camera projection type

    int cameraMode = CAMERA_FIRST_PERSON;

    // Build the dressed scene textures and textured primitive meshes
    Texture2D texGround = makeSceneTexture(genGroundImage());
    Texture2D texBlue   = makeSceneTexture(genBrickImage((Color){ 54, 100, 188, 255 },
                                                         (Color){ 18, 34, 68, 255 },
                                                         (Color){ 104, 156, 232, 255 },
                                                         (Color){ 30, 62, 124, 255 }, 101));
    Texture2D texGreen  = makeSceneTexture(genBrickImage((Color){ 70, 160, 64, 255 },
                                                         (Color){ 18, 58, 22, 255 },
                                                         (Color){ 122, 208, 108, 255 },
                                                         (Color){ 34, 104, 38, 255 }, 202));
    Texture2D texGold   = makeSceneTexture(genBrickImage((Color){ 206, 164, 54, 255 },
                                                         (Color){ 92, 66, 20, 255 },
                                                         (Color){ 246, 214, 112, 255 },
                                                         (Color){ 148, 112, 30, 255 }, 303));
    Texture2D texStone  = makeSceneTexture(genStoneImage());

    Material matGround = makeTexturedMat(texGround, WHITE);
    Material matBlue   = makeTexturedMat(texBlue, WHITE);
    Material matGreen  = makeTexturedMat(texGreen, WHITE);
    Material matGold   = makeTexturedMat(texGold, WHITE);

    Mesh meshGround = makeTexturedPlane(32.0f, 32.0f, 4.0f);
    Mesh meshBlueWall = makeTextBox(1.0f, 5.0f, 32.0f, 2.0f);
    Mesh meshGreenWall = makeTextBox(1.0f, 5.0f, 32.0f, 2.0f);
    Mesh meshGoldWall = makeTextBox(32.0f, 5.0f, 1.0f, 2.0f);
    Mesh meshPlayerCube = makeTextBox(0.5f, 0.5f, 0.5f, 1.0f);
    Material matPlayerCube = makeTexturedMat(texStone, PURPLE);

    // Generates some random columns
    float heights[MAX_COLUMNS] = { 0 };
    Vector3 positions[MAX_COLUMNS] = { 0 };
    Color colors[MAX_COLUMNS] = { 0 };
    Mesh columnMeshes[MAX_COLUMNS] = { 0 };
    Material columnMats[MAX_COLUMNS] = { 0 };

    for (int i = 0; i < MAX_COLUMNS; i++)
    {
        heights[i] = (float)GetRandomValue(1, 12);
        positions[i] = (Vector3){ (float)GetRandomValue(-15, 15), heights[i]/2.0f, (float)GetRandomValue(-15, 15) };
        colors[i] = (Color){ GetRandomValue(20, 255), GetRandomValue(10, 55), 30, 255 };
        columnMeshes[i] = makeTextBox(2.0f, heights[i], 2.0f, 2.0f);
        columnMats[i] = makeTexturedMat(texStone, colors[i]);
    }

    DisableCursor();                    // Limit cursor to relative movement inside the window

    SetTargetFPS(60);                   // Set our game to run at 60 frames-per-second
    //--------------------------------------------------------------------------------------

    // Main game loop
    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        // Update
        //----------------------------------------------------------------------------------
        // Switch camera mode
        if (IsKeyPressed(KEY_ONE))
        {
            cameraMode = CAMERA_FREE;
            camera.up = (Vector3){ 0.0f, 1.0f, 0.0f }; // Reset roll
        }

        if (IsKeyPressed(KEY_TWO))
        {
            cameraMode = CAMERA_FIRST_PERSON;
            camera.up = (Vector3){ 0.0f, 1.0f, 0.0f }; // Reset roll
        }

        if (IsKeyPressed(KEY_THREE))
        {
            cameraMode = CAMERA_THIRD_PERSON;
            camera.up = (Vector3){ 0.0f, 1.0f, 0.0f }; // Reset roll
        }

        if (IsKeyPressed(KEY_FOUR))
        {
            cameraMode = CAMERA_ORBITAL;
            camera.up = (Vector3){ 0.0f, 1.0f, 0.0f }; // Reset roll
        }

        // Switch camera projection
        if (IsKeyPressed(KEY_P))
        {
            if (camera.projection == CAMERA_PERSPECTIVE)
            {
                // Create isometric view
                cameraMode = CAMERA_THIRD_PERSON;
                // Note: The target distance is related to the render distance in the orthographic projection
                camera.position = (Vector3){ 0.0f, 2.0f, -100.0f };
                camera.target = (Vector3){ 0.0f, 2.0f, 0.0f };
                camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
                camera.projection = CAMERA_ORTHOGRAPHIC;
                camera.fovy = 20.0f; // near plane width in CAMERA_ORTHOGRAPHIC
                CameraYaw(&camera, -135*DEG2RAD, true);
                CameraPitch(&camera, -45*DEG2RAD, true, true, false);
            }
            else if (camera.projection == CAMERA_ORTHOGRAPHIC)
            {
                // Reset to default view
                cameraMode = CAMERA_THIRD_PERSON;
                camera.position = (Vector3){ 0.0f, 2.0f, 10.0f };
                camera.target = (Vector3){ 0.0f, 2.0f, 0.0f };
                camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
                camera.projection = CAMERA_PERSPECTIVE;
                camera.fovy = 60.0f;
            }
        }

        // Update camera computes movement internally depending on the camera mode
        // Some default standard keyboard/mouse inputs are hardcoded to simplify use
        // For advanced camera controls, it's recommended to compute camera movement manually
        UpdateCamera(&camera, cameraMode);                  // Update camera
/*
        // Camera PRO usage example (EXPERIMENTAL)
        // This new camera function allows custom movement/rotation values to be directly provided
        // as input parameters, with this approach, rcamera module is internally independent of raylib inputs
        UpdateCameraPro(&camera,
            (Vector3){
                (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))*0.1f -      // Move forward-backward
                (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))*0.1f,
                (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT))*0.1f -   // Move right-left
                (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))*0.1f,
                0.0f                                                // Move up-down
            },
            (Vector3){
                GetMouseDelta().x*0.05f,                            // Rotation: yaw
                GetMouseDelta().y*0.05f,                            // Rotation: pitch
                0.0f                                                // Rotation: roll
            },
            GetMouseWheelMove()*2.0f);                              // Move to target (zoom)
*/
        //----------------------------------------------------------------------------------

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            ClearBackground(RAYWHITE);

            BeginMode3D(camera);

                drawTextured(&meshGround, &matGround, (Vector3){ 0.0f, 0.0f, 0.0f });
                drawTextured(&meshBlueWall, &matBlue, (Vector3){ -16.0f, 2.5f, 0.0f });
                drawTextured(&meshGreenWall, &matGreen, (Vector3){ 16.0f, 2.5f, 0.0f });
                drawTextured(&meshGoldWall, &matGold, (Vector3){ 0.0f, 2.5f, 16.0f });

                for (int i = 0; i < MAX_COLUMNS; i++)
                    drawTextured(&columnMeshes[i], &columnMats[i], positions[i]);

                if (cameraMode == CAMERA_THIRD_PERSON)
                    drawTextured(&meshPlayerCube, &matPlayerCube, camera.target);

                rlDisableTexture();
                for (int i = 0; i < MAX_COLUMNS; i++)
                    DrawCubeWires(positions[i], 2.0f, heights[i], 2.0f, MAROON);
                if (cameraMode == CAMERA_THIRD_PERSON)
                    DrawCubeWires(camera.target, 0.5f, 0.5f, 0.5f, DARKPURPLE);

            EndMode3D();

            // Draw info boxes
            DrawRectangle(5, 5, 330, 100, Fade(SKYBLUE, 0.5f));
            DrawRectangleLines(5, 5, 330, 100, BLUE);

            DrawText("Camera controls:", 15, 15, 10, BLACK);
            DrawText("- Move keys: W, A, S, D, Space, Left-Ctrl", 15, 30, 10, BLACK);
            DrawText("- Look around: arrow keys or mouse", 15, 45, 10, BLACK);
            DrawText("- Camera mode keys: 1, 2, 3, 4", 15, 60, 10, BLACK);
            DrawText("- Zoom keys: num-plus, num-minus or mouse scroll", 15, 75, 10, BLACK);
            DrawText("- Camera projection key: P", 15, 90, 10, BLACK);

            DrawRectangle(600, 5, 195, 100, Fade(SKYBLUE, 0.5f));
            DrawRectangleLines(600, 5, 195, 100, BLUE);

            DrawText("Camera status:", 610, 15, 10, BLACK);
            DrawText(TextFormat("- Mode: %s", (cameraMode == CAMERA_FREE) ? "FREE" :
                                              (cameraMode == CAMERA_FIRST_PERSON) ? "FIRST_PERSON" :
                                              (cameraMode == CAMERA_THIRD_PERSON) ? "THIRD_PERSON" :
                                              (cameraMode == CAMERA_ORBITAL) ? "ORBITAL" : "CUSTOM"), 610, 30, 10, BLACK);
            DrawText(TextFormat("- Projection: %s", (camera.projection == CAMERA_PERSPECTIVE) ? "PERSPECTIVE" :
                                                    (camera.projection == CAMERA_ORTHOGRAPHIC) ? "ORTHOGRAPHIC" : "CUSTOM"), 610, 45, 10, BLACK);
            DrawText(TextFormat("- Position: (%06.3f, %06.3f, %06.3f)", camera.position.x, camera.position.y, camera.position.z), 610, 60, 10, BLACK);
            DrawText(TextFormat("- Target: (%06.3f, %06.3f, %06.3f)", camera.target.x, camera.target.y, camera.target.z), 610, 75, 10, BLACK);
            DrawText(TextFormat("- Up: (%06.3f, %06.3f, %06.3f)", camera.up.x, camera.up.y, camera.up.z), 610, 90, 10, BLACK);

            DrawText("core_3d_camera_first_person", 8, 8, 10, DARKGRAY);
        EndDrawing();
        //----------------------------------------------------------------------------------
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();        // Close window and OpenGL context
    //--------------------------------------------------------------------------------------

    return 0;
}
