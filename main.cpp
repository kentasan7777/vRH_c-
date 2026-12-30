// El valle del Rey Hueco - etapa 5: el valle, los portones y los primeros enemigos
// datos.bin contiene geometria, texturas, luces y shaders sacados del juego en marcha.
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

struct Lector {
    const unsigned char *p;
    int i() { int v; memcpy(&v, p, 4); p += 4; return v; }
    void f(float *d, int n) { memcpy(d, p, n * 4); p += n * 4; }
    const unsigned char *bytes(int *n) { *n = i(); const unsigned char *r = p; p += *n; return r; }
    std::string texto() { int n; const unsigned char *b = bytes(&n); return std::string((const char *)b, n); }
};
struct Grupo { int art, tex, tipo; Mesh malla; };
struct Art { int padre; float pos[3], rot[3]; };
struct Pared { float x, z, hw, hd, bajo, alto; };
struct Luz { float v[8]; };
struct Halo { float v[11]; };
struct Dedo { int id; int zona; Vector2 ini; };   // zona: 0 caminar, 1 mirar, 2+ botones (atacar, saltar, rodar, parry, bloquear)
typedef std::vector<float> Cuadro;                 // 11 articulaciones x (posicion, giro)
struct Golpe { float dur; std::vector<Cuadro> cuadros; };
struct Imagen { float x, y, w, h; Texture2D t; };

struct Zona {
    std::vector<Grupo> grupos;
    std::vector<Pared> paredes;
    std::vector<Luz> luces;
    std::vector<Halo> halos;
    float e[46];
};
struct Enemigo {
    Vector3 pos;
    float hp, t, giro, golpe, muerte;
    int estado;              // 0 persigue, 1 prepara, 2 aturdido, 3 cae
    bool parado, critico;
};

static unsigned char Byte(float v) { return (unsigned char)(Clamp(v, 0, 1) * 255.0f + 0.5f); }

static Mesh CrearMalla(Lector &l, int n) {
    Mesh m = {};
    m.vertexCount = n;
    m.triangleCount = n / 3;
    m.vertices = (float *)MemAlloc(n * 3 * sizeof(float));
    m.texcoords = (float *)MemAlloc(n * 2 * sizeof(float));
    m.normals = (float *)MemAlloc(n * 3 * sizeof(float));
    m.colors = (unsigned char *)MemAlloc(n * 4);
    m.tangents = (float *)MemAlloc(n * 4 * sizeof(float));   // aqui viaja la luz propia
    m.texcoords2 = (float *)MemAlloc(n * 2 * sizeof(float)); // aqui viaja el fuego
    for (int k = 0; k < n; k++) {
        float v[17];
        l.f(v, 17);
        memcpy(m.vertices + k * 3, v, 12);
        memcpy(m.texcoords + k * 2, v + 3, 8);
        memcpy(m.normals + k * 3, v + 5, 12);
        for (int c = 0; c < 4; c++) m.colors[k * 4 + c] = Byte(v[8 + c]);
        memcpy(m.tangents + k * 4, v + 12, 12);
        m.tangents[k * 4 + 3] = 1;
        memcpy(m.texcoords2 + k * 2, v + 15, 8);
    }
    UploadMesh(&m, false);
    return m;
}

// formato compacto del valle: 32 bytes por vertice (40 en las hojas y el fuego)
static Mesh CrearCompacta(Lector &l, int n, bool extra) {
    Mesh m = {};
    m.vertexCount = n;
    m.triangleCount = n / 3;
    m.vertices = (float *)MemAlloc(n * 3 * sizeof(float));
    m.texcoords = (float *)MemAlloc(n * 2 * sizeof(float));
    m.normals = (float *)MemAlloc(n * 3 * sizeof(float));
    m.colors = (unsigned char *)MemAlloc(n * 4);
    m.tangents = (float *)MemAlloc(n * 4 * sizeof(float));
    m.texcoords2 = (float *)MemAlloc(n * 2 * sizeof(float));
    for (int k = 0; k < n; k++) {
        const unsigned char *p = l.p;
        memcpy(m.vertices + k * 3, p, 12);
        memcpy(m.texcoords + k * 2, p + 12, 8);
        for (int c = 0; c < 3; c++) m.normals[k * 3 + c] = (signed char)p[20 + c] / 127.0f;
        memcpy(m.colors + k * 4, p + 24, 4);
        for (int c = 0; c < 3; c++) m.tangents[k * 4 + c] = p[28 + c] / 255.0f;
        m.tangents[k * 4 + 3] = 1;
        m.texcoords2[k * 2] = m.texcoords2[k * 2 + 1] = 0;
        if (extra) memcpy(m.texcoords2 + k * 2, p + 32, 8);
        l.p += extra ? 40 : 32;
    }
    UploadMesh(&m, false);
    return m;
}

static Matrix Local(const float *pos, const float *rot) {
    // mismo orden de giro XYZ que usa three.js
    Matrix m = MatrixMultiply(MatrixRotateZ(rot[2]), MatrixRotateY(rot[1]));
    m = MatrixMultiply(m, MatrixRotateX(rot[0]));
    return MatrixMultiply(m, MatrixTranslate(pos[0], pos[1], pos[2]));
}

static void Vec(Shader s, const char *nombre, const float *v, int tipo) {
    SetShaderValue(s, GetShaderLocation(s, nombre), v, tipo);
}

int main() {
    InitWindow(0, 0, "Rey Hueco");
    SetTargetFPS(60);
    InitAudioDevice();
    rlSetClipPlanes(0.1, 600.0);

    int tam = 0;
    unsigned char *datos = LoadFileData("datos.bin", &tam);
    if (!datos) {
        while (!WindowShouldClose()) {
            BeginDrawing();
            ClearBackground(BLACK);
            DrawText("Falta datos.bin", 60, 60, 40, RED);
            EndDrawing();
        }
        CloseWindow();
        return 0;
    }
    Lector l = {datos};

    std::vector<Texture2D> tex;
    for (int k = l.i(); k > 0; k--) {
        int cerca = l.i(), repite = l.i(), n = 0;
        const unsigned char *png = l.bytes(&n);
        Image im = LoadImageFromMemory(".png", png, n);
        Texture2D t = LoadTextureFromImage(im);
        UnloadImage(im);
        if (cerca) SetTextureFilter(t, TEXTURE_FILTER_POINT);
        else {
            GenTextureMipmaps(&t);
            SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
        }
        SetTextureWrap(t, repite ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
        tex.push_back(t);
    }

    std::vector<Grupo> grupos;
    for (int k = l.i(); k > 0; k--) {
        Grupo g;
        g.art = l.i(); g.tex = l.i(); g.tipo = l.i();
        int n = l.i();
        g.malla = CrearMalla(l, n);
        grupos.push_back(g);
    }

    std::vector<Art> arts(l.i());
    for (Art &a : arts) { a.padre = l.i(); l.f(a.pos, 3); l.f(a.rot, 3); }
    std::vector<Pared> paredes(l.i());
    for (Pared &w : paredes) l.f(&w.x, 6);
    float e[46];
    l.f(e, 46);
    std::vector<Luz> luces(l.i());
    for (Luz &u : luces) l.f(u.v, 8);
    std::vector<Halo> halos(l.i());
    for (Halo &h : halos) l.f(h.v, 11);
    std::string cieloFs = l.texto(), fuegoFs = l.texto();
    std::string litVs = l.texto(), litFs = l.texto(), cieloVs = l.texto(), fuegoVs = l.texto();

    // ---- etapa 3: golpe de espada, boton, barras y sonido ----
    Cuadro reposo(66);
    l.f(reposo.data(), 66);
    Golpe golpes[3];
    for (Golpe &g : golpes) {
        l.f(&g.dur, 1);
        g.cuadros.resize(l.i(), Cuadro(66));
        for (Cuadro &c : g.cuadros) l.f(c.data(), 66);
    }
    Imagen ui[5];   // boton, vida vacia, vida llena, energia vacia, energia llena
    for (Imagen &im : ui) {
        l.f(&im.x, 4);
        int n = 0;
        const unsigned char *png = l.bytes(&n);
        Image img = LoadImageFromMemory(".png", png, n);
        im.t = LoadTextureFromImage(img);
        UnloadImage(img);
        SetTextureFilter(im.t, TEXTURE_FILTER_BILINEAR);
    }
    int tamWav = 0;
    const unsigned char *wav = l.bytes(&tamWav);
    Wave onda = LoadWaveFromMemory(".wav", wav, tamWav);
    Sound tajo = LoadSoundFromWave(onda);
    UnloadWave(onda);
    cieloFs = "#version 100\nprecision highp float;\n" + cieloFs;
    fuegoFs = "#version 100\nprecision highp float;\n" + fuegoFs;

    Shader lit = LoadShaderFromMemory(litVs.c_str(), litFs.c_str());
    Shader cielo = LoadShaderFromMemory(cieloVs.c_str(), cieloFs.c_str());
    Shader fuego = LoadShaderFromMemory(fuegoVs.c_str(), fuegoFs.c_str());

    Music musica = {};
    int tamMusica = 0;
    unsigned char *mp3 = LoadFileData("z0.mp3", &tamMusica);
    if (mp3) {
        musica = LoadMusicStreamFromMemory(".mp3", mp3, tamMusica);
        PlayMusicStream(musica);
    }

    Vector3 pj = {e[26], e[27], e[28]};
    float yaw = e[29], pitch = e[30], velocidad = e[31], cara = e[29];
    float cemX = e[32], cemZ = e[33], cemR = e[34];
    float jx = 0, jy = 0, T = 0;
    std::vector<Dedo> dedos;
    // ---- etapa 4: movimientos grabados del original (saltar, rodar, parry, bloquear) ----
    Golpe movs[4];
    for (Golpe &g : movs) {
        l.f(&g.dur, 1);
        g.cuadros.resize(l.i(), Cuadro(69));
        for (Cuadro &c : g.cuadros) l.f(c.data(), 69);
    }
    Imagen botones[5];
    botones[0] = ui[0];
    for (int k = 1; k < 5; k++) {
        l.f(&botones[k].x, 4);
        int n = 0;
        const unsigned char *png = l.bytes(&n);
        Image img = LoadImageFromMemory(".png", png, n);
        botones[k].t = LoadTextureFromImage(img);
        UnloadImage(img);
        SetTextureFilter(botones[k].t, TEXTURE_FILTER_BILINEAR);
    }
    int tamRodar = 0;
    const unsigned char *wavRodar = l.bytes(&tamRodar);
    Wave ondaRodar = LoadWaveFromMemory(".wav", wavRodar, tamRodar);
    Sound voltereta = LoadSoundFromWave(ondaRodar);
    UnloadWave(ondaRodar);

    // ---- etapa 5: el valle y el esqueleto enemigo ----
    Zona zonas[2];
    int base = (int)tex.size();
    for (int k = l.i(); k > 0; k--) {
        int cerca = l.i(), repite = l.i(), n = 0;
        const unsigned char *png = l.bytes(&n);
        Image im = LoadImageFromMemory(".png", png, n);
        Texture2D t = LoadTextureFromImage(im);
        UnloadImage(im);
        if (cerca) SetTextureFilter(t, TEXTURE_FILTER_POINT);
        else {
            GenTextureMipmaps(&t);
            SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
        }
        SetTextureWrap(t, repite ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
        tex.push_back(t);
    }
    auto leerGrupos = [&](std::vector<Grupo> &v) {
        for (int k = l.i(); k > 0; k--) {
            Grupo g;
            g.art = l.i(); g.tex = l.i(); g.tipo = l.i();
            int n = l.i();
            if (g.tex >= 0) g.tex += base;
            g.malla = CrearCompacta(l, n, g.tipo >= 4);
            v.push_back(g);
        }
    };
    Zona &valle = zonas[1];
    leerGrupos(valle.grupos);
    valle.paredes.resize(l.i());
    for (Pared &w : valle.paredes) l.f(&w.x, 6);
    l.f(valle.e, 46);
    valle.luces.resize(l.i());
    for (Luz &u : valle.luces) l.f(u.v, 8);
    valle.halos.resize(l.i());
    for (Halo &h : valle.halos) { l.f(h.v, 11); if (h.v[9] >= 0) h.v[9] += base; }
    float bordes[360];
    l.f(bordes, 360);
    std::vector<Grupo> mallasEnemigo;
    leerGrupos(mallasEnemigo);
    std::vector<Art> artsEnemigo(11);
    for (Art &a : artsEnemigo) { a.padre = l.i(); l.f(a.pos, 3); l.f(a.rot, 3); }
    float ene[8];   // vida, dano, velocidad, alcance, escala, golpe propio, bloqueo, armadura
    l.f(ene, 8);
    std::vector<Vector2> nidos(l.i());
    for (Vector2 &n : nidos) l.f(&n.x, 2);
    std::string hojaVs = l.texto(), hojaFs = l.texto();
    UnloadFileData(datos);   // ya se leyo todo
    zonas[0].grupos = grupos;
    zonas[0].paredes = paredes;
    zonas[0].luces = luces;
    zonas[0].halos = halos;
    memcpy(zonas[0].e, e, sizeof(e));
    Shader hoja = LoadShaderFromMemory(hojaVs.c_str(), hojaFs.c_str());
    std::vector<Material> mats;
    for (size_t k = 0; k <= tex.size(); k++) {
        Material m = LoadMaterialDefault();
        m.shader = lit;
        if (k < tex.size()) m.maps[MATERIAL_MAP_DIFFUSE].texture = tex[k];
        mats.push_back(m);   // el ultimo queda blanco, para piezas sin textura
    }
    std::vector<Material> matsHoja;
    for (size_t k = 0; k < tex.size(); k++) {
        Material m = LoadMaterialDefault();
        m.shader = hoja;
        m.maps[MATERIAL_MAP_DIFFUSE].texture = tex[k];
        matsHoja.push_back(m);
    }
    Material matCielo = LoadMaterialDefault();
    matCielo.shader = cielo;
    Material matFuego = LoadMaterialDefault();
    matFuego.shader = fuego;
    Mesh esfera = GenMeshSphere(400, 16, 24);

    float rodar = 0, parry = 0, salto = 0, subida = 0, rdx = 0, rdz = 0;
    bool bloquea = false;

    float vida = 100, energia = 100, atk = 0;
    const Golpe &golpe = golpes[0];   // el original solo llega a usar el primero
    Camera3D cam = {};
    cam.up = {0, 1, 0};
    cam.fovy = 60;
    cam.projection = CAMERA_PERSPECTIVE;

    int locUnlit = GetShaderLocation(lit, "unlit");
    int zona = 0;
    auto ponerZona = [&](int z) {
        zona = z;
        const float *v = zonas[z].e;
        Vec(lit, "hemiSky", v + 8, SHADER_UNIFORM_VEC3);
        Vec(lit, "hemiGround", v + 11, SHADER_UNIFORM_VEC3);
        Vec(lit, "sunCol", v + 14, SHADER_UNIFORM_VEC3);
        Vec(lit, "sunDir", v + 17, SHADER_UNIFORM_VEC3);
        Vec(lit, "rimCol", v + 20, SHADER_UNIFORM_VEC3);
        Vec(lit, "rimDir", v + 23, SHADER_UNIFORM_VEC3);
        Vec(lit, "fogColor", v + 3, SHADER_UNIFORM_VEC3);
        Vec(lit, "fogRange", v + 6, SHADER_UNIFORM_VEC2);
        Vec(hoja, "fogColor", v + 3, SHADER_UNIFORM_VEC3);
        Vec(hoja, "fogRange", v + 6, SHADER_UNIFORM_VEC2);
        Vec(cielo, "a", v + 35, SHADER_UNIFORM_VEC3);
        Vec(cielo, "b", v + 38, SHADER_UNIFORM_VEC3);
        Vec(cielo, "n", v + 41, SHADER_UNIFORM_VEC3);
        Vec(cielo, "st", v + 44, SHADER_UNIFORM_FLOAT);
        Vec(cielo, "w", v + 45, SHADER_UNIFORM_FLOAT);
    };
    ponerZona(0);

    std::vector<Enemigo> enemigos;
    auto nacer = [&](Enemigo &en, Vector2 n) {
        en = {{n.x, 0, n.y}, ene[0], 1, 0, 0, 0, 0, false, false};
    };
    auto poblar = [&]() {
        enemigos.resize(nidos.size());
        for (size_t k = 0; k < nidos.size(); k++) nacer(enemigos[k], nidos[k]);
    };
    poblar();
    float invencible = 0, inicioParry = -9, aviso = 0;
    bool pego = true;

    auto limitar = [&](float &x, float &z, float extra) {
        if (zona == 1) {   // el borde de las montanas del valle
            int i = (int)std::floor((std::atan2(z, x) + PI) * RAD2DEG + 0.5f) % 360;
            float r = std::hypot(x, z), R = bordes[i] - 0.9f + extra;
            if (r > R) { x *= R / r; z *= R / r; }
            return;
        }
        float dx = x - cemX, dz = z - cemZ, r = std::hypot(dx, dz), R = cemR + extra;
        if (r > R) { x = cemX + dx * R / r; z = cemZ + dz * R / r; }
    };

    while (!WindowShouldClose()) {
        if (mp3) UpdateMusicStream(musica);
        float dt = fminf(GetFrameTime(), 0.05f);
        T += dt;

        // ---- dedos: mitad izquierda camina, mitad derecha mira ----
        float u = GetScreenHeight() / 393.0f;
        std::vector<Dedo> ahora;
        jx = jy = 0;
        bool atacando = false, pide[5] = {false, false, false, false, false};
        bloquea = false;
        float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
        Vector2 centro[5];
        for (int b = 0; b < 5; b++)
            centro[b] = {sw - (800 - botones[b].x - botones[b].w / 2) * u,
                         sh - (400 - botones[b].y - botones[b].h / 2) * u};
        for (int k = 0; k < GetTouchPointCount(); k++) {
            int id = GetTouchPointId(k);
            Vector2 p = GetTouchPosition(k);
            int zona = p.x < sw / 2 ? 0 : 1;
            for (int b = 0; b < 5; b++)
                if (std::hypot(p.x - centro[b].x, p.y - centro[b].y) < botones[b].w / 2 * u) zona = 2 + b;
            Dedo d = {id, zona, p};
            bool nuevo = true;
            for (const Dedo &v : dedos) if (v.id == id) { d = v; nuevo = false; }
            if (d.zona == 0) {
                jx = (p.x - d.ini.x) / (45 * u);
                jy = (p.y - d.ini.y) / (45 * u);
                float largo = std::hypot(jx, jy);
                if (largo > 1) { jx /= largo; jy /= largo; }
            } else if (d.zona == 1) {
                yaw -= (p.x - d.ini.x) / u * 0.008f;
                pitch = Clamp(pitch + (p.y - d.ini.y) / u * 0.006f, -0.5f, 1.2f);
                d.ini = p;
            } else if (d.zona == 2) atacando = true;
            else if (d.zona == 6) bloquea = true;
            else if (nuevo) pide[d.zona - 2] = true;
            ahora.push_back(d);
        }
        dedos = ahora;

        // ---- acciones: mismos costes y tiempos que en el original ----
        atk -= dt;
        rodar -= dt;
        parry -= dt;
        float fx = -jy * std::sin(yaw) - jx * std::cos(yaw), fz = -jy * std::cos(yaw) + jx * std::sin(yaw);
        if (pide[2] && rodar <= 0 && energia >= 25) {
            energia -= 25;
            rodar = movs[0].dur;
            float n = std::hypot(fx, fz);
            rdx = n > 0.1f ? fx / n : std::sin(cara);
            rdz = n > 0.1f ? fz / n : std::cos(cara);
            PlaySound(voltereta);
            invencible = 0.35f;
        }
        if (pide[1] && salto <= 0 && rodar <= 0 && energia >= 10) {
            energia -= 10;
            subida = 8;
            salto = 0.01f;
        }
        if (pide[3] && parry <= 0 && atk <= 0 && rodar <= 0 && energia >= 12) {
            energia -= 12;
            parry = movs[2].dur;
            inicioParry = T + 0.1f;
        }
        if (parry > 0) bloquea = false;
        if (atacando && atk <= 0 && parry <= 0 && rodar <= 0 && energia >= 12) {
            energia -= 12;
            atk = golpe.dur;
            PlaySound(tajo);
            pego = false;
            if (zona == 1)   // se encara al enemigo cercano
                for (const Enemigo &en : enemigos)
                    if (en.estado != 3 && Vector3Distance(en.pos, pj) < 4) {
                        cara = std::atan2(en.pos.x - pj.x, en.pos.z - pj.z);
                        break;
                    }
        }
        if (atk <= 0 && !bloquea) energia = fminf(100, energia + 28 * dt);
        if (salto > 0) {
            subida -= 18 * dt;
            salto += subida * dt;
            if (salto <= 0) salto = subida = 0;
        }
        pj.y = salto;

        // ---- movimiento y colisiones, igual que en el juego original ----
        float cx = std::sin(yaw), cz = std::cos(yaw);
        float mx = cx * -jy + -cz * jx, mz = cz * -jy + cx * jx;
        float ml = std::hypot(mx, mz);
        if (ml > 1) { mx /= ml; mz /= ml; }
        bool anda = mx * mx + mz * mz > 0.01f;
        for (const Pared &w : zonas[zona].paredes) {
            if (w.alto <= salto + 0.2f) continue;   // saltando se pasa por encima
            float dx = pj.x - w.x, dz = pj.z - w.z;
            float ox = w.hw - fabsf(dx), oz = w.hd - fabsf(dz);
            if (ox > 0 && oz > 0) {
                if (ox < oz) pj.x += (dx < 0 ? -ox : ox);
                else pj.z += (dz < 0 ? -oz : oz);
            }
        }
        limitar(pj.x, pj.z, 0);
        if (rodar > 0) {
            pj.x += rdx * 11 * dt;
            pj.z += rdz * 11 * dt;
        } else if (anda) {
            float n = std::hypot(mx, mz);
            if (atk <= 0) cara = std::atan2(mx, mz);
            pj.x += mx / n * velocidad * dt;
            pj.z += mz / n * velocidad * dt;
        }

        // ---- portones entre el cementerio y el valle ----
        if (zona == 0 && pj.x > cemX + 19 && fabsf(pj.z - cemZ) < 2.5f) {
            ponerZona(1);
            pj.x = -105; pj.z = 0;
            yaw = cara = PI / 2;
        } else if (zona == 1 && pj.x < -109 && fabsf(pj.z) < 2.5f) {
            ponerZona(0);
            pj.x = cemX + 16; pj.z = 0;
            yaw = cara = -PI / 2;
        }

        // ---- enemigos: perseguir, preparar y golpear ----
        invencible -= dt;
        aviso -= dt;
        bool golpeAhora = atk > 0 && !pego && 1 - atk / golpe.dur > 0.45f;
        if (golpeAhora) pego = true;
        bool muerto = false;
        for (Enemigo &en : enemigos) {
            if (zona != 1) break;
            en.t -= dt;
            en.golpe -= dt;
            if (en.estado == 3) {
                en.muerte -= dt;
                if (en.muerte < 0) {   // reaparece en el nido mas lejano
                    Vector2 lejos = nidos[0];
                    for (const Vector2 &n : nidos)
                        if (std::hypot(n.x - pj.x, n.y - pj.z) > std::hypot(lejos.x - pj.x, lejos.y - pj.z)) lejos = n;
                    nacer(en, lejos);
                }
                continue;
            }
            float ex = pj.x - en.pos.x, ez = pj.z - en.pos.z, d = std::hypot(ex, ez);
            float fx2 = std::sin(cara), fz2 = std::cos(cara);
            float delante = d > 0.01f ? (-ex * fx2 - ez * fz2) / d : 1;
            if (golpeAhora && d < 3.2f && delante > 0) {
                float dano = ene[5] * (en.estado == 2 ? 2 : 1);
                if (en.critico && en.estado == 2) { dano *= 3; en.critico = false; }
                en.hp -= dano;
                if (d > 0.01f) { en.pos.x -= ex / d * 0.4f; en.pos.z -= ez / d * 0.4f; }
                en.t = fmaxf(0.35f, en.estado == 2 ? en.t : 0);
                en.estado = 2;
            }
            if (en.hp <= 0) { en.estado = 3; en.muerte = 1.4f; continue; }
            if (d > 35) continue;
            if (en.estado == 2) {
                if (en.t <= 0) { en.estado = 0; en.t = 1; en.parado = false; }
                continue;
            }
            en.giro = std::atan2(ex, ez);
            if (en.estado == 0) {
                if (d > ene[3]) {
                    en.pos.x += ex / d * ene[2] * dt;
                    en.pos.z += ez / d * ene[2] * dt;
                } else if (en.t <= 0) { en.estado = 1; en.t = 0.7f; }
            } else if (en.t <= 0) {
                en.estado = 0;
                en.golpe = 0.3f;
                en.t = 1.2f;
                if (d < ene[3] + 0.6f && invencible <= 0) {
                    bool deFrente = delante > 0.2f;
                    if (deFrente && T >= inicioParry && T - inicioParry < 0.3f) {
                        en.estado = 2; en.t = 2.4f;
                        en.parado = en.critico = true;
                    } else {
                        float dano = ene[1] * (1 - ene[7]);
                        if (deFrente && bloquea && energia > 0) {
                            dano *= 1 - ene[6];
                            energia = fmaxf(0, energia - 20);
                        }
                        vida -= dano;
                        invencible = 0.5f;
                        if (vida <= 0) muerto = true;
                    }
                }
            }
            if (en.pos.x < -106 && fabsf(en.pos.z) < 14) en.pos.x = -106;
        }
        if (muerto) {   // vuelve a su tumba con la vida llena
            ponerZona(0);
            pj = {e[26], 0, e[28]};
            yaw = cara = e[29];
            vida = energia = 100;
            atk = rodar = parry = salto = subida = 0;
            aviso = 3;
            poblar();
        }

        // ---- animacion de caminar (funcion walk del original) ----
        std::vector<Art> pose = arts;
        if (pose.size() >= 7) {   // 0 cadera, 1-2 piernas, 3-4 rodillas, 5 torso, 6 cabeza
            float a = anda ? 0.75f : 0.0f, ph = T * 10, w = std::sin(ph) * a;
            float bob = fabsf(std::cos(ph)) * a * 0.09f + std::sin(T * 2) * 0.012f;
            float alto = 0.8f + bob - fabsf(w) * 0.02f;
            pose[1].rot[0] = w;
            pose[2].rot[0] = -w;
            pose[3].rot[0] = fmaxf(0, -std::cos(ph)) * a * 1.6f;
            pose[4].rot[0] = fmaxf(0, std::cos(ph)) * a * 1.6f;
            pose[5].pos[1] = alto;
            pose[5].rot[0] = a * 0.2f;
            pose[5].rot[1] = -w * 0.18f;
            pose[5].rot[2] = std::cos(ph) * a * 0.07f;
            pose[0].pos[1] = alto;
            pose[0].rot[0] = a * 0.08f;
            pose[0].rot[1] = w * 0.14f;
            pose[0].rot[2] = -std::cos(ph) * a * 0.055f;
            pose[6].rot[0] = 0;
            pose[6].rot[1] = std::sin(T * 0.8f) * 0.25f * (1 - a);
        }
        const Golpe *accion = nullptr;
        float resta = 0;
        if (rodar > 0) { accion = &movs[0]; resta = rodar; }
        else if (salto > 0) { accion = &movs[1]; resta = movs[1].dur * (subida + 8) / 16; }
        else if (parry > 0) { accion = &movs[2]; resta = parry; }
        else if (atk > 0) { accion = &golpe; resta = atk; }
        else if (bloquea) { accion = &movs[3]; resta = movs[3].dur; }
        float giroCuerpo = 0, altoCuerpo = 0.7f;
        if (accion && !accion->cuadros.empty() && pose.size() == 11) {
            int n = (int)accion->cuadros.size();
            int k = (int)((1 - resta / accion->dur) * n);
            const Cuadro &c = accion->cuadros[k < 0 ? 0 : (k >= n ? n - 1 : k)];
            for (int j = 0; j < 11; j++) {
                // al caminar las piernas siguen andando, salvo al rodar o saltar
                if (anda && rodar <= 0 && salto <= 0 && j >= 1 && j <= 4) continue;
                memcpy(pose[j].pos, &c[j * 6], 12);
                memcpy(pose[j].rot, &c[j * 6 + 3], 12);
            }
            if (c.size() == 69) { giroCuerpo = c[66]; altoCuerpo = c[67]; }
        }
        // el cuerpo entero gira sobre su centro (voltereta)
        Matrix cuerpo = MatrixMultiply(MatrixTranslate(0, -0.7f, 0), MatrixRotateX(giroCuerpo));
        cuerpo = MatrixMultiply(cuerpo, MatrixTranslate(0, altoCuerpo, 0));
        Matrix raiz = MatrixMultiply(cuerpo, MatrixMultiply(MatrixRotateY(cara), MatrixTranslate(pj.x, pj.y, pj.z)));
        std::vector<Matrix> mundo(pose.size());
        for (size_t k = 0; k < pose.size(); k++) {
            Matrix base = pose[k].padre < 0 ? raiz : mundo[pose[k].padre];
            mundo[k] = MatrixMultiply(Local(pose[k].pos, pose[k].rot), base);
        }

        // ---- camara al hombro, sin atravesar muros ----
        float cp = std::cos(pitch), sp = std::sin(pitch), y0 = pj.y + 1.85f;
        float camX = pj.x - cz * 0.8f - cx * cp * 3.4f;
        float camY = fmaxf(0.4f, y0 + sp * 3.4f);
        float camZ = pj.z + cx * 0.8f - cz * cp * 3.4f;
        float dX = camX - pj.x, dZ = camZ - pj.z, corte = 1;
        for (const Pared &w : zonas[zona].paredes) {
            if (w.bajo > 0.5f || fmaxf(w.hw, w.hd) < 0.9f) continue;
            float a = 0, b = 1;
            const float ejes[2][4] = {{pj.x, dX, w.x, w.hw - 0.1f}, {pj.z, dZ, w.z, w.hd - 0.1f}};
            for (const float *q : ejes) {
                if (fabsf(q[1]) < 1e-6f) { if (fabsf(q[0] - q[2]) > q[3]) b = -1; continue; }
                float t1 = (q[2] - q[3] - q[0]) / q[1], t2 = (q[2] + q[3] - q[0]) / q[1];
                a = fmaxf(a, fminf(t1, t2));
                b = fminf(b, fmaxf(t1, t2));
            }
            if (a <= b && a > 0 && a < corte) corte = a;
        }
        if (corte < 1) {
            corte = fmaxf(0.05f, corte - 0.04f);
            camX = pj.x + dX * corte;
            camZ = pj.z + dZ * corte;
            camY = y0 + (camY - y0) * corte;
        }
        limitar(camX, camZ, 1.2f);
        cam.position = {camX, camY, camZ};
        cam.target = {camX + cx * cp, camY - sp, camZ + cz * cp};

        // las dos luces puntuales mas cercanas
        {
            int m1 = -1, m2 = -1;
            float d1 = 1e9f, d2 = 1e9f;
            const std::vector<Luz> &ls = zonas[zona].luces;
            for (int k = 0; k < (int)ls.size(); k++) {
                float d = std::hypot(ls[k].v[0] - pj.x, ls[k].v[2] - pj.z);
                if (d < d1) { m2 = m1; d2 = d1; m1 = k; d1 = d; }
                else if (d < d2) { m2 = k; d2 = d; }
            }
            const float nada[8] = {0, -100, 0, 0, 0, 0, 1, 1};
            const float *a = m1 < 0 ? nada : ls[m1].v, *b = m2 < 0 ? nada : ls[m2].v;
            Vec(lit, "lp0", a, SHADER_UNIFORM_VEC3);
            Vec(lit, "lc0", a + 3, SHADER_UNIFORM_VEC3);
            Vec(lit, "ld0", a + 6, SHADER_UNIFORM_VEC2);
            Vec(lit, "lp1", b, SHADER_UNIFORM_VEC3);
            Vec(lit, "lc1", b + 3, SHADER_UNIFORM_VEC3);
            Vec(lit, "ld1", b + 6, SHADER_UNIFORM_VEC2);
        }

        // ---- dibujo ----
        SetShaderValue(cielo, GetShaderLocation(cielo, "t"), &T, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fuego, GetShaderLocation(fuego, "t"), &T, SHADER_UNIFORM_FLOAT);
        BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(cam);

        rlDisableBackfaceCulling();
        rlDisableDepthMask();
        DrawMesh(esfera, matCielo, MatrixTranslate(camX, camY, camZ));
        rlEnableDepthMask();
        rlEnableBackfaceCulling();

        auto una = [&](const Grupo &g, const Matrix &m) {
            if (g.tipo == 4) {
                rlDisableBackfaceCulling();
                DrawMesh(g.malla, matsHoja[g.tex], m);
                rlEnableBackfaceCulling();
                return;
            }
            float sinLuz = g.tipo == 0 ? 0.0f : 1.0f;
            SetShaderValue(lit, locUnlit, &sinLuz, SHADER_UNIFORM_FLOAT);
            DrawMesh(g.malla, g.tipo == 5 ? matFuego : mats[g.tex < 0 ? tex.size() : g.tex], m);
        };
        auto dibujar = [&](int desde, int hasta) {
            for (const Grupo &g : zonas[zona].grupos) {
                if (g.tipo < desde || g.tipo > hasta) continue;
                bool delPersonaje = zona == 0 && g.art >= 0;
                if (!delPersonaje) una(g, MatrixIdentity());
            }
            // el personaje viaja con los datos del cementerio
            for (const Grupo &g : zonas[0].grupos)
                if (g.art >= 0 && g.tipo >= desde && g.tipo <= hasta) una(g, mundo[g.art]);
        };
        dibujar(0, 1);          // solido
        dibujar(4, 4);          // hojas

        // ---- enemigos ----
        for (size_t i = 0; zona == 1 && i < enemigos.size(); i++) {
            const Enemigo &en = enemigos[i];
            if (Vector3Distance(en.pos, pj) > 70) continue;
            std::vector<Art> p = artsEnemigo;
            bool cae = en.estado == 3;
            bool va = en.estado == 0 && std::hypot(pj.x - en.pos.x, pj.z - en.pos.z) > ene[3] &&
                      std::hypot(pj.x - en.pos.x, pj.z - en.pos.z) <= 35;
            float a = va ? 0.6f : 0.0f, ph = T * 8 + i, w = std::sin(ph) * a;
            float alto = 0.8f + fabsf(std::cos(ph)) * a * 0.09f - fabsf(w) * 0.02f;
            p[1].rot[0] = w;
            p[2].rot[0] = -w;
            p[3].rot[0] = fmaxf(0, -std::cos(ph)) * a * 1.6f;
            p[4].rot[0] = fmaxf(0, std::cos(ph)) * a * 1.6f;
            p[0].pos[1] = p[5].pos[1] = alto;
            float alza = en.estado == 1 ? fminf(1, 1 - en.t / 0.7f) : 0;
            float tajada = en.golpe > 0 ? en.golpe / 0.3f : 0;
            p[5].rot[0] = a * 0.2f - 0.35f * alza + 0.6f * tajada + (en.estado == 2 ? -0.45f : 0);
            p[5].rot[1] = -0.6f * alza + 0.6f * tajada;
            p[6].rot[0] = en.estado == 2 ? 0.4f : 0;
            p[7].rot[0] = -2.6f * alza + 0.7f * tajada;
            p[8].rot[0] = -0.35f - alza;
            float tumbo = cae ? -fminf(1.5f, (1.4f - en.muerte) * 4) : 0;
            float hunde = cae && en.muerte < 0.6f ? 0.6f - en.muerte : 0;
            float vaiven = en.estado == 2 && en.parado ? std::sin(T * 9) * 0.16f : 0;
            Matrix r = MatrixMultiply(MatrixScale(ene[4], ene[4], ene[4]), MatrixRotateZ(vaiven));
            r = MatrixMultiply(r, MatrixRotateX(tumbo));
            r = MatrixMultiply(r, MatrixRotateY(en.giro));
            r = MatrixMultiply(r, MatrixTranslate(en.pos.x, -hunde, en.pos.z));
            std::vector<Matrix> m(p.size());
            for (size_t k = 0; k < p.size(); k++)
                m[k] = MatrixMultiply(Local(p[k].pos, p[k].rot), p[k].padre < 0 ? r : m[p[k].padre]);
            for (const Grupo &g : mallasEnemigo)
                if (g.tipo <= 1) una(g, m[g.art]);
        }
        rlDisableDepthMask();
        dibujar(2, 2);          // transparente
        BeginBlendMode(BLEND_ADDITIVE);
        dibujar(5, 5);          // llamas
        EndBlendMode();
        for (const Halo &h : zonas[zona].halos) {
            const float *v = h.v;
            int t = (int)v[9];
            if (t < 0) continue;
            BeginBlendMode(v[10] > 0.5f ? BLEND_ADDITIVE : BLEND_ALPHA);
            Rectangle r = {0, 0, (float)tex[t].width, (float)tex[t].height};
            DrawBillboardRec(cam, tex[t], r, {v[0], v[1], v[2]}, {v[3], v[4]},
                             {Byte(v[5]), Byte(v[6]), Byte(v[7]), Byte(v[8])});
            EndBlendMode();
        }
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        EndMode3D();
        for (const Enemigo &en : enemigos) {
            if (zona != 1) break;
            if (en.estado == 3 || Vector3Distance(en.pos, pj) > 16) continue;
            Vector3 alto = {en.pos.x, 2.3f * ene[4], en.pos.z};
            Vector3 hacia = Vector3Subtract(alto, cam.position);
            if (Vector3DotProduct(hacia, Vector3Subtract(cam.target, cam.position)) <= 0) continue;
            Vector2 p = GetWorldToScreen(alto, cam);
            int ancho = (int)(56 * u), grueso = (int)(5 * u);
            DrawRectangle((int)p.x - ancho / 2, (int)p.y, ancho, grueso, BLACK);
            DrawRectangle((int)p.x - ancho / 2, (int)p.y, (int)(ancho * fmaxf(0, en.hp / ene[0])), grueso, RED);
        }
        if (aviso > 0) {
            int letra = (int)(30 * u);
            DrawText("Has caido", (GetScreenWidth() - MeasureText("Has caido", letra)) / 2, (int)(120 * u), letra, RED);
        }
        auto pegar = [&](const Imagen &im, float x, float y, float parte) {
            Rectangle de = {0, 0, im.t.width * parte, (float)im.t.height};
            Rectangle a = {x, y, im.w * u * parte, im.h * u};
            DrawTexturePro(im.t, de, a, {0, 0}, 0, WHITE);
        };
        pegar(ui[1], ui[1].x * u, ui[1].y * u, 1);
        pegar(ui[2], ui[2].x * u, ui[2].y * u, vida / 100);
        pegar(ui[3], ui[3].x * u, ui[3].y * u, 1);
        pegar(ui[4], ui[4].x * u, ui[4].y * u, energia / 100);
        for (int b = 0; b < 5; b++)
            pegar(botones[b], centro[b].x - botones[b].w * u / 2, centro[b].y - botones[b].h * u / 2, 1);
        DrawFPS(40, GetScreenHeight() - 40);
        EndDrawing();
    }

    UnloadSound(tajo);
    UnloadSound(voltereta);
    if (mp3) {
        UnloadMusicStream(musica);
        UnloadFileData(mp3);
    }
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
