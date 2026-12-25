/*******************************************************************************************
*
*   raylib [textures] example - fog of war (PSP port, P13-S10)
*
*   Ported from examples/textures/textures_fog_of_war.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The 25x15 fog texture cannot be a render target: PSP targets sample as opaque
*   RGB (the GE retains no alpha), so ClearBackground(BLANK) would yield opaque
*   black. The fog grid is composed on the CPU each frame (fog=0 -> black,
*   alpha 255; partial fog (Fade(BLACK,0.8)) -> alpha 204; visible -> alpha 0),
*   uploaded with UpdateTexture into a 25x15 RGBA texture, and sampled with
*   bilinear filtering and CLAMP wrap at the map's 800x480 size (positive
*   source height; upstream's negative-height flip is dropped).
*   Tile ids are seeded; arrow movement has a deterministic frame schedule;
*   bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <string.h>
#include "raylib.h"
#include "psp_input.h"

#define MAP_TILE_SIZE    32         // Tiles size 32x32 pixels
#define PLAYER_SIZE      16         // Player size
#define PLAYER_TILE_VISIBILITY  2   // Player can see 2 tiles around its position

PSP_MODULE_INFO("fog_of_war", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

//----------------------------------------------------------------------------------
// Types and Structures Definition
//----------------------------------------------------------------------------------
typedef struct Map {
    unsigned int tilesX;            // Number of tiles in X axis
    unsigned int tilesY;            // Number of tiles in Y axis
    unsigned char *tileIds;         // Tile ids (tilesX*tilesY), defines type of tile to draw
    unsigned char *tileFog;         // Tile fog state (tilesX*tilesY), defines if a tile has fog or half-fog
} Map;

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    const int screenHeight = 450;   // upstream virtual frame

    InitWindow(480, 272, "raylib [textures] example - fog of war");

    Map map = { 0 };
    map.tilesX = 25;
    map.tilesY = 15;

    map.tileIds = (unsigned char *)RL_CALLOC(map.tilesX*map.tilesY, sizeof(unsigned char));
    map.tileFog = (unsigned char *)RL_CALLOC(map.tilesX*map.tilesY, sizeof(unsigned char));

    // Seeded so the random tile ids are identical across captures
    SetRandomSeed(0x5EED);
    for (unsigned int i = 0; i < map.tilesY*map.tilesX; i++) map.tileIds[i] = GetRandomValue(0, 1);

    // Player position on the screen (pixel coordinates, not tile coordinates)
    Vector2 playerPosition = { 180, 130 };
    int playerTileX = 0;
    int playerTileY = 0;

    // Fog image/texture (25x15, RGBA 8888): one pixel per tile
    Image fogImage = GenImageColor((int)map.tilesX, (int)map.tilesY, BLANK);
    unsigned char *fogPixels = (unsigned char *)fogImage.data;
    Texture2D fogTexture = LoadTextureFromImage(fogImage);
    SetTextureFilter(fogTexture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(fogTexture, TEXTURE_WRAP_CLAMP);
    TraceLog(LOG_INFO, "FOGTEX %ix%i tex id=%u format=8888 (CPU image, UpdateTexture)",
             fogTexture.width, fogTexture.height, fogTexture.id);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Move player around: pad keys plus a deterministic frame schedule
        bool rightDown = IsKeyDown(KEY_RIGHT) || ((frame >= 30) && (frame < 90));
        bool downDown  = IsKeyDown(KEY_DOWN)  || ((frame >= 120) && (frame < 150));
        bool leftDown  = IsKeyDown(KEY_LEFT)  || ((frame >= 180) && (frame < 240));
        bool upDown    = IsKeyDown(KEY_UP)    || ((frame >= 300) && (frame < 330));

        if (rightDown) playerPosition.x += 5;
        if (leftDown) playerPosition.x -= 5;
        if (downDown) playerPosition.y += 5;
        if (upDown) playerPosition.y -= 5;

        // Check player position to avoid moving outside tilemap limits
        if (playerPosition.x < 0) playerPosition.x = 0;
        else if ((playerPosition.x + PLAYER_SIZE) > (map.tilesX*MAP_TILE_SIZE)) playerPosition.x = (float)map.tilesX*MAP_TILE_SIZE - PLAYER_SIZE;
        if (playerPosition.y < 0) playerPosition.y = 0;
        else if ((playerPosition.y + PLAYER_SIZE) > (map.tilesY*MAP_TILE_SIZE)) playerPosition.y = (float)map.tilesY*MAP_TILE_SIZE - PLAYER_SIZE;

        // Previous visited tiles are set to partial fog
        for (unsigned int i = 0; i < map.tilesX*map.tilesY; i++) if (map.tileFog[i] == 1) map.tileFog[i] = 2;

        // Get current tile position from player pixel position
        playerTileX = (int)((playerPosition.x + (float)MAP_TILE_SIZE/2)/MAP_TILE_SIZE);
        playerTileY = (int)((playerPosition.y + (float)MAP_TILE_SIZE/2)/MAP_TILE_SIZE);

        // Check visibility and update fog
        for (int y = (playerTileY - PLAYER_TILE_VISIBILITY); y < (playerTileY + PLAYER_TILE_VISIBILITY); y++)
            for (int x = (playerTileX - PLAYER_TILE_VISIBILITY); x < (playerTileX + PLAYER_TILE_VISIBILITY); x++)
                if ((x >= 0) && (x < (int)map.tilesX) && (y >= 0) && (y < (int)map.tilesY)) map.tileFog[y*map.tilesX + x] = 1;

        // Compose the fog image on the CPU (upstream drew it into a render texture)
        for (unsigned int y = 0; y < map.tilesY; y++)
        {
            for (unsigned int x = 0; x < map.tilesX; x++)
            {
                unsigned char state = map.tileFog[y*map.tilesX + x];
                unsigned char *p = fogPixels + (y*map.tilesX + x)*4;
                p[0] = 0;
                p[1] = 0;
                p[2] = 0;
                p[3] = (state == 0)? 255 : ((state == 2)? 204 : 0);   // Fade(BLACK, 0.8) -> alpha 204
            }
        }
        UpdateTexture(fogTexture, fogPixels);

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                // Filled tiles first, then all tile borders: the upstream interleaves
                // fill (quads) and border (lines) per tile, which alternates the GE
                // primitive class 750 times per frame and drops the native batch to
                // 30 fps. Two passes keep the batch at 2 alternations (60 fps).
                for (unsigned int y = 0; y < map.tilesY; y++)
                {
                    for (unsigned int x = 0; x < map.tilesX; x++)
                    {
                        DrawRectangle(x*MAP_TILE_SIZE, y*MAP_TILE_SIZE, MAP_TILE_SIZE, MAP_TILE_SIZE,
                                      (map.tileIds[y*map.tilesX + x] == 0)? BLUE : Fade(BLUE, 0.9f));
                    }
                }
                for (unsigned int y = 0; y < map.tilesY; y++)
                {
                    for (unsigned int x = 0; x < map.tilesX; x++)
                    {
                        DrawRectangleLines(x*MAP_TILE_SIZE, y*MAP_TILE_SIZE, MAP_TILE_SIZE, MAP_TILE_SIZE, Fade(DARKBLUE, 0.5f));
                    }
                }

                // Draw player
                DrawRectangleV(playerPosition, (Vector2){ PLAYER_SIZE, PLAYER_SIZE }, RED);

                // Draw fog of war (scaled to full map, bilinear filtering, positive source height)
                DrawTexturePro(fogTexture, (Rectangle){ 0, 0, (float)map.tilesX, (float)map.tilesY },
                               (Rectangle){ 0, 0, (float)map.tilesX*MAP_TILE_SIZE, (float)map.tilesY*MAP_TILE_SIZE },
                               (Vector2){ 0, 0 }, 0.0f, WHITE);

                // Draw player current tile
                DrawText(TextFormat("Current tile: [%i,%i]", playerTileX, playerTileY), 10, 10, 20, RAYWHITE);
                DrawText("ARROW KEYS to move", 10, screenHeight - 25, 20, RAYWHITE);
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i player %.0f,%.0f tile %i,%i fps %i",
                                            frame + 1, playerPosition.x, playerPosition.y, playerTileX, playerTileY, GetFPS());
    }

    UnloadTexture(fogTexture);
    UnloadImage(fogImage);
    RL_FREE(map.tileIds);
    RL_FREE(map.tileFog);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
