// El valle del Rey Hueco - etapa 1: escena 3D, cámara, esqueleto y música
#include "raylib.h"
#include "rlgl.h"
#include <cmath>

static const Color HUESO = {214, 204, 176, 255};

// Extremidad que gira desde su parte de arriba (cadera u hombro)
static void Extremidad(float x, float y, float largo, float angulo) {
    rlPushMatrix();
    rlTranslatef(x, y, 0);
    rlRotatef(angulo, 1, 0, 0);
    DrawCube({0, -largo / 2, 0}, 0.13f, largo, 0.13f, HUESO);
    rlPopMatrix();
}

static void Esqueleto(float t) {
    float paso = std::sin(t * 5.0f) * 30.0f;
    Extremidad(-0.18f, 0.9f, 0.9f, paso);
    Extremidad(0.18f, 0.9f, 0.9f, -paso);
    Extremidad(-0.42f, 1.6f, 0.75f, -paso);
    Extremidad(0.42f, 1.6f, 0.75f, paso);
    DrawCube({0, 1.25f, 0}, 0.1f, 0.75f, 0.1f, HUESO);      // columna
    for (int i = 0; i < 4; i++)                             // costillas
        DrawCube({0, 1.2f + i * 0.13f, 0}, 0.5f, 0.06f, 0.25f, HUESO);
    DrawCube({0, 0.92f, 0}, 0.45f, 0.14f, 0.2f, HUESO);     // cadera
    DrawCube({0, 1.95f, 0}, 0.4f, 0.4f, 0.38f, HUESO);      // cráneo
    DrawCube({-0.09f, 1.98f, 0.2f}, 0.09f, 0.09f, 0.02f, BLACK);
    DrawCube({0.09f, 1.98f, 0.2f}, 0.09f, 0.09f, 0.02f, BLACK);
}

static void Mundo(float t) {
    DrawPlane({0, 0, 0}, {60, 60}, {24, 42, 56, 255});
    for (int i = -14; i <= 14; i++)                         // camino
        DrawCube({0, 0.02f, i * 2.0f}, 3.0f, 0.04f, 1.85f, {92, 88, 120, 255});
    for (int i = -5; i <= 5; i++) {                         // árboles
        for (int lado = -1; lado <= 1; lado += 2) {
            float x = lado * (6.0f + (i * i % 4)), z = i * 5.0f;
            DrawCylinder({x, 0, z}, 0.2f, 0.4f, 3.0f, 6, {30, 22, 30, 255});
            DrawCylinder({x, 2.2f, z}, 0.0f, 1.5f, 2.8f, 7, {20, 70, 74, 255});
        }
    }
    for (int lado = -1; lado <= 1; lado += 2) {             // antorchas
        DrawCube({lado * 2.0f, 0.7f, -6}, 0.2f, 1.4f, 0.2f, {60, 40, 30, 255});
        DrawSphere({lado * 2.0f, 1.55f, -6}, 0.18f + 0.03f * std::sin(t * 11 + lado), ORANGE);
    }
    DrawCube({-2.2f, 2, -16}, 1.2f, 4, 1.2f, {70, 68, 90, 255});   // portal en ruinas
    DrawCube({2.2f, 2, -16}, 1.2f, 4, 1.2f, {70, 68, 90, 255});
    DrawCube({0, 4.4f, -16}, 5.8f, 0.8f, 1.3f, {80, 78, 100, 255});
}

int main() {
    InitWindow(0, 0, "Rey Hueco");
    SetTargetFPS(60);
    InitAudioDevice();

    // Se carga en memoria porque dentro del APK no es un archivo normal
    int tam = 0;
    unsigned char *datos = LoadFileData("menu.mp3", &tam);
    Music musica = {};
    if (datos) {
        musica = LoadMusicStreamFromMemory(".mp3", datos, tam);
        PlayMusicStream(musica);
    }

    Camera3D cam = {};
    cam.up = {0, 1, 0};
    cam.fovy = 55;
    cam.projection = CAMERA_PERSPECTIVE;
    float giro = 0, antes = 0;
    bool tocando = false;

    while (!WindowShouldClose()) {
        if (datos) UpdateMusicStream(musica);
        float t = (float)GetTime();

        // Arrastra el dedo para girar la cámara
        if (GetTouchPointCount() > 0) {
            float x = GetTouchPosition(0).x;
            if (tocando) giro += (x - antes) * 0.005f;
            antes = x;
            tocando = true;
        } else tocando = false;

        cam.position = {std::sin(giro) * 6.0f, 3.2f, std::cos(giro) * 6.0f};
        cam.target = {0, 1.2f, 0};

        BeginDrawing();
        ClearBackground({7, 11, 28, 255});
        BeginMode3D(cam);
        Mundo(t);
        Esqueleto(t);
        EndMode3D();
        DrawText("El valle del Rey Hueco", 40, 30, GetScreenHeight() / 18, GOLD);
        DrawFPS(40, GetScreenHeight() - 40);
        EndDrawing();
    }

    if (datos) {
        UnloadMusicStream(musica);
        UnloadFileData(datos);
    }
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
