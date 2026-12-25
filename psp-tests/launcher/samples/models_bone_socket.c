/*******************************************************************************************
*
*   raylib [models] example - bone socket (PSP port, P13-S15)
*
*   Ported from examples/models/models_bone_socket.c.
*   The four GLBs are repacked by gen_assets.py (greenman body 512->256, accessories
*   256->128) so 4 textures = 327,680 B at 8888 fit free VRAM. CPU skinning needs the
*   sample-local UpdateMeshBuffer workaround (model_helpers.h). CAMERA_THIRD_PERSON ->
*   fixed camera; scripted T/G/1/2/3/F/H schedule; 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#include "model_helpers.h"

#define BONE_SOCKETS        3
#define BONE_SOCKET_HAT     0
#define BONE_SOCKET_HAND_R  1
#define BONE_SOCKET_HAND_L  2

void sample_models_bone_socket(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

Camera camera = { 0 };
    camera.position = (Vector3){ 5.0f, 5.0f, 5.0f };
    camera.target = (Vector3){ 0.0f, 2.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Model characterModel = LoadModel("resources/models/gltf/greenman.glb");
    Model equipModel[BONE_SOCKETS] = {
        LoadModel("resources/models/gltf/greenman_hat.glb"),
        LoadModel("resources/models/gltf/greenman_sword.glb"),
        LoadModel("resources/models/gltf/greenman_shield.glb")
    };

    bool showEquip[3] = { true, true, true };
    int animsCount = 0;
    unsigned int animIndex = 0;
    unsigned int animCurrentFrame = 0;
    ModelAnimation *modelAnimations = LoadModelAnimations("resources/models/gltf/greenman.glb", &animsCount);
    TraceLog(LOG_INFO, "MODEL bone_socket mesh=%i bones=%u anims=%i equip=%i,%i,%i",
             characterModel.meshCount, characterModel.skeleton.boneCount, animsCount,
             equipModel[0].meshCount, equipModel[1].meshCount, equipModel[2].meshCount);

    int boneSocketIndex[BONE_SOCKETS] = { -1, -1, -1 };
    for (unsigned int i = 0; i < characterModel.skeleton.boneCount; i++)
    {
        if (TextIsEqual(characterModel.skeleton.bones[i].name, "socket_hat")) boneSocketIndex[BONE_SOCKET_HAT] = i;
        else if (TextIsEqual(characterModel.skeleton.bones[i].name, "socket_hand_R")) boneSocketIndex[BONE_SOCKET_HAND_R] = i;
        else if (TextIsEqual(characterModel.skeleton.bones[i].name, "socket_hand_L")) boneSocketIndex[BONE_SOCKET_HAND_L] = i;
    }
    TraceLog(LOG_INFO, "MODEL bone_socket sockets=%i,%i,%i", boneSocketIndex[0], boneSocketIndex[1], boneSocketIndex[2]);

    Vector3 position = { 0.0f, 0.0f, 0.0f };
    unsigned short angle = 0;
    SetTargetFPS(60);

    for (int frame = 0; !IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) && !WindowShouldClose(); frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);

        // Scripted key schedule (T/G select animation, F/H rotate, 1/2/3 toggle equip).
        if (frame == 120) animIndex = (animIndex + 1)%animsCount;          // T -> 1_idle
        if (frame == 360) animIndex = (animIndex + 1)%animsCount;          // T
        if (frame == 420) animIndex = (animIndex + animsCount - 1)%animsCount; // G
        if (frame >= 60 && frame < 120) angle = (angle + 1)%360;           // F
        if (frame >= 180 && frame < 240) angle = (360 + angle - 1)%360;    // H
        if (frame == 300) showEquip[BONE_SOCKET_HAT] = !showEquip[BONE_SOCKET_HAT];
        if (frame == 320) showEquip[BONE_SOCKET_HAND_R] = !showEquip[BONE_SOCKET_HAND_R];
        if (frame == 340) showEquip[BONE_SOCKET_HAND_L] = !showEquip[BONE_SOCKET_HAND_L];
        if (frame == 480) { showEquip[BONE_SOCKET_HAT] = true; showEquip[BONE_SOCKET_HAND_R] = true; showEquip[BONE_SOCKET_HAND_L] = true; }

        ModelAnimation anim = modelAnimations[animIndex];
        animCurrentFrame = (animCurrentFrame + 1)%anim.keyframeCount;
        PspUpdateAnimation(characterModel, anim, (float)animCurrentFrame);

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                Quaternion characterRotate = QuaternionFromAxisAngle((Vector3){ 0.0f, 1.0f, 0.0f }, angle*DEG2RAD);
                characterModel.transform = MatrixMultiply(QuaternionToMatrix(characterRotate), MatrixTranslate(position.x, position.y, position.z));
                DrawMesh(characterModel.meshes[0], characterModel.materials[1], characterModel.transform);

                for (int i = 0; i < BONE_SOCKETS; i++)
                {
                    if (!showEquip[i]) continue;
                    Transform *transform = &anim.keyframePoses[animCurrentFrame][boneSocketIndex[i]];
                    Quaternion inRotation = characterModel.skeleton.bindPose[boneSocketIndex[i]].rotation;
                    Quaternion outRotation = transform->rotation;
                    Quaternion rotate = QuaternionMultiply(outRotation, QuaternionInvert(inRotation));
                    Matrix matrixTransform = QuaternionToMatrix(rotate);
                    matrixTransform = MatrixMultiply(matrixTransform, MatrixTranslate(transform->translation.x, transform->translation.y, transform->translation.z));
                    matrixTransform = MatrixMultiply(matrixTransform, characterModel.transform);
                    DrawMesh(equipModel[i].meshes[0], equipModel[i].materials[1], matrixTransform);
                }

                DrawGrid(10, 1.0f);
            EndMode3D();

            DrawText("T/G: animation  F/H: rotate  1,2,3: equip", 10, 10, 12, GRAY);
            DrawText(TextFormat("anim: %s  frame: %u", anim.name, animCurrentFrame), 10, 28, 12, MAROON);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }
    ;
        UnloadModel(characterModel);
    for (int i = 0; i < BONE_SOCKETS; i++) UnloadModel(equipModel[i]);
    if (modelAnimations != NULL) UnloadModelAnimations(modelAnimations, animsCount);
return;
}
