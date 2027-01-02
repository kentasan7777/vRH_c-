// El valle del Rey Hueco - etapa 20: efectos de sonido y texturas mucho mas ligeras
// datos.bin contiene geometria, texturas, luces y shaders sacados del juego en marcha.
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <map>
#include <initializer_list>
#include <string>
#include <vector>

struct Lector {
    const unsigned char *p;
    int i() { int v; memcpy(&v, p, 4); p += 4; return v; }
    void f(float *d, int n) { memcpy(d, p, n * 4); p += n * 4; }
    const unsigned char *bytes(int *n) { *n = i(); const unsigned char *r = p; p += *n; return r; }
    std::string texto() { int n; const unsigned char *b = bytes(&n); return std::string((const char *)b, n); }
};
struct Grupo {
    int art, tex, tipo;
    Mesh malla;
    float cx = 0, cy = 0, cz = 0, radio = 0;   // esfera para saber si se ve (0 = siempre)
};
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
    int clase;               // 0 esqueleto, 1 mago, 2 fatuo, 3 baba, 4 arana, 5 liche
    Vector2 nido;
};
struct Especie {
    std::vector<Grupo> mallas;
    std::vector<Art> arts;
    float vida, dano, vel, alcance, escala;
    int huesos;
};
struct Nido { int clase; Vector2 p; };
struct Disparo { Vector3 p, v; float t, dano; bool mio; };

struct Partida {
    int version = 1, zona = 0, nivel = 1, xp = 0, mov = 0, pendientes = 0, pociones = 3, bajas = 0;
    float x = 0, z = 0, yaw = 0, vida = 100, vidaMax = 100, fuerza = 0;
    int oro = 0, cofres = 0;   // cofres abiertos, un bit cada uno
    int nbolsa = 0;
    int bolsa[24] = {0};
    int puesto[4] = {0, -1, -1, -1};   // arma, casco, pecho, escudo
    int cervezas = 0;
    int llave = 0, fallos = 0, altar = 0;
};
struct Botin { Vector3 pos; int objeto; };

// los 14 objetos de la primera zona, en el orden en que vienen en datos.bin
static const char *NOMBRE[14] = {"Espada oxidada", "Espada de hierro", "Daga oxidada", "Daga de hierro",
    "Hacha oxidada", "Hacha de hierro", "Mazo oxidado", "Mazo de hierro", "Casco oxidado", "Casco de hierro",
    "Pecho oxidado", "Pecho de hierro", "Escudo oxidado", "Escudo de hierro"};
static int Hueco(int i) { return i < 8 ? 0 : (i - 8) / 2 + 1; }
static int Arma(int i) { return i / 2; }   // 0 espada, 1 daga, 2 hacha, 3 mazo
struct Ajustes { int musica = 5, sonidos = 7, res = 3, fps = 1, estilo = 2; };
struct Almas { int almas = 0, nivel[6] = {0, 0, 0, 0, 0, 0}; };   // mejoras permanentes

// filtro "PS2" del original: color separado, brillo, tono, lineas y vineta
static const char *FILTRO = R"(#version 100
precision highp float;
varying vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 r;
uniform float estilo;
void main() {
    vec2 v = fragTexCoord, c = v - 0.5, p = 1.0 / r;
    float d = dot(c, c);
    if (estilo < 1.5) {   // PS1: pocos tonos de color
        vec3 k = texture2D(texture0, v).rgb;
        float t = mod(floor(gl_FragCoord.x) + floor(gl_FragCoord.y) * 2.0, 4.0) / 4.0;
        gl_FragColor = vec4(floor(k * 31.0 + t) / 31.0, 1.0);
        return;
    }
    vec2 o = vec2(0.0009, 0.0) + c * d * 0.008;
    vec3 k = vec3(texture2D(texture0, v + o).r, texture2D(texture0, v).g, texture2D(texture0, v - o).b);
    vec3 g = max(texture2D(texture0, v + vec2(p.x, 0.0) * 2.5).rgb - 0.55, 0.0)
           + max(texture2D(texture0, v - vec2(p.x, 0.0) * 2.5).rgb - 0.55, 0.0)
           + max(texture2D(texture0, v + vec2(0.0, p.y) * 2.5).rgb - 0.55, 0.0)
           + max(texture2D(texture0, v - vec2(0.0, p.y) * 2.5).rgb - 0.55, 0.0);
    k += g * 0.22;
    float l = dot(k, vec3(0.3, 0.59, 0.11));
    k *= mix(vec3(0.86, 0.9, 1.14), vec3(1.16, 1.07, 0.94), smoothstep(0.08, 0.6, l));
    k = mix(k, k * k * (3.0 - 2.0 * k), 0.25) * 1.07;
    k *= (0.93 + 0.07 * sin(v.y * r.y * 6.2832)) * (1.0 - d * 0.55);
    gl_FragColor = vec4(k, 1.0);
})";
struct Pieza { Vector3 centro, p, v, w, a; Matrix base; };
struct Polvo { Vector3 p, v; float t; Color c; };

static float Lim(float v) { return Clamp(v, 0, 1); }
static float Suave(float v) { return v * v * (3 - 2 * v); }

// ---- sonidos del original: ondas y ruido filtrado, generados al arrancar ----
// forma: 0 seno, 1 cuadrada, 2 triangulo, 3 sierra, 4 ruido grave, 5 ruido agudo, 6 ruido de banda
struct Capa { int forma; float f, dura, vol, fin; };
static Sound Sintetizar(std::initializer_list<Capa> capas) {
    const int sr = 22050;
    float largo = 0;
    for (const Capa &c : capas) largo = fmaxf(largo, c.dura);
    std::vector<float> mezcla((int)(largo * sr) + 1, 0.0f);
    for (const Capa &c : capas) {
        float fase = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        int n = (int)(c.dura * sr);
        for (int i = 0; i < n; i++) {
            float k = (float)i / n;
            float f = c.fin > 0 ? c.f * std::pow(c.fin / c.f, k) : c.f;
            float env = c.vol * std::pow(0.001f / c.vol, k), v;
            if (c.forma <= 3) {
                fase += f / sr;
                fase -= std::floor(fase);
                v = c.forma == 0 ? std::sin(fase * 6.2832f) : c.forma == 1 ? (fase < 0.5f ? 1.0f : -1.0f)
                    : c.forma == 2 ? 4 * fabsf(fase - 0.5f) - 1 : 2 * fase - 1;
            } else {   // ruido por un filtro de segundo orden, como BiquadFilter
                float x = GetRandomValue(-1000, 1000) / 1000.0f;
                float w = 6.2832f * fminf(f, sr * 0.45f) / sr, cw = std::cos(w), al = std::sin(w) / 2;
                float b0, b1, b2, a0 = 1 + al, a1 = -2 * cw, a2 = 1 - al;
                if (c.forma == 4) { b1 = 1 - cw; b0 = b2 = b1 / 2; }
                else if (c.forma == 5) { b1 = -(1 + cw); b0 = b2 = (1 + cw) / 2; }
                else { b0 = al; b1 = 0; b2 = -al; }
                v = (b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
                x2 = x1; x1 = x; y2 = y1; y1 = v;
            }
            mezcla[i] += v * env;
        }
    }
    std::vector<short> m(mezcla.size());
    for (size_t i = 0; i < m.size(); i++) m[i] = (short)(Clamp(mezcla[i], -1, 1) * 30000);
    Wave onda = {(unsigned int)m.size(), (unsigned int)sr, 16, 1, m.data()};
    return LoadSoundFromWave(onda);
}

static unsigned char Byte(float v) { return (unsigned char)(Clamp(v, 0, 1) * 255.0f + 0.5f); }

// true si la imagen no tiene ningun pixel transparente
static bool SinHuecos(Image im) {
    Color *px = LoadImageColors(im);
    bool llena = true;
    for (int k = 0; k < im.width * im.height && llena; k++) llena = px[k].a == 255;
    UnloadImageColors(px);
    return llena;
}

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
    std::vector<bool> texOpaca;
    for (int k = l.i(); k > 0; k--) {
        int cerca = l.i(), repite = l.i(), n = 0;
        const unsigned char *png = l.bytes(&n);
        Image im = LoadImageFromMemory(".png", png, n);
        Texture2D t = LoadTextureFromImage(im);
        texOpaca.push_back(SinHuecos(im));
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
        texOpaca.push_back(SinHuecos(im));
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
    for (int k = l.i(); k > 0; k--) {
        Grupo g;
        g.art = l.i(); g.tex = l.i(); g.tipo = l.i();
        int n = l.i();
        int textura = g.tex;            // indice dentro del valle
        if (g.tex >= 0) g.tex += base;
        int paso = g.tipo >= 4 ? 40 : 32;
        std::map<int, std::vector<unsigned char>> celdas;
        for (int t = 0; t + 2 < n; t += 3) {
            const unsigned char *p = l.p + t * paso;
            float x = 0, z = 0;
            for (int v = 0; v < 3; v++) {
                float a, b;
                memcpy(&a, p + v * paso, 4);
                memcpy(&b, p + v * paso + 8, 4);
                x += a / 3;
                z += b / 3;
            }
            // piezas sueltas de un esqueleto que se colaron en el centro al extraer
            if ((textura == -1 || (textura >= 122 && textura <= 124)) && fabsf(x) < 0.9f && fabsf(z) < 0.6f) {
                float q[3][3];
                for (int v = 0; v < 3; v++) memcpy(q[v], p + v * paso, 12);
                bool chico = true;
                for (int v = 0; v < 3; v++)
                    for (int c = 0; c < 3; c++)
                        if (fabsf(q[v][c] - q[(v + 1) % 3][c]) > 0.75f || q[v][1] > 2) chico = false;
                if (chico || textura >= 0) continue;   // incluye el cilindro largo suelto
            }
            std::vector<unsigned char> &c = celdas[(int)std::floor((x + 160) / 32) * 100 + (int)std::floor((z + 160) / 32)];
            c.insert(c.end(), p, p + paso * 3);
        }
        l.p += (size_t)n * paso;
        for (auto &celda : celdas) {
            Grupo h = g;
            Lector t = {celda.second.data()};
            int nv = (int)(celda.second.size() / paso);
            h.malla = CrearCompacta(t, nv, g.tipo >= 4);
            Vector3 mn = {1e9f, 1e9f, 1e9f}, mx = {-1e9f, -1e9f, -1e9f};
            for (int v = 0; v < nv; v++) {
                const float *q = h.malla.vertices + v * 3;
                mn.x = fminf(mn.x, q[0]); mn.y = fminf(mn.y, q[1]); mn.z = fminf(mn.z, q[2]);
                mx.x = fmaxf(mx.x, q[0]); mx.y = fmaxf(mx.y, q[1]); mx.z = fmaxf(mx.z, q[2]);
            }
            h.cx = (mn.x + mx.x) / 2; h.cy = (mn.y + mx.y) / 2; h.cz = (mn.z + mx.z) / 2;
            h.radio = std::sqrt((mx.x - mn.x) * (mx.x - mn.x) + (mx.y - mn.y) * (mx.y - mn.y) +
                                (mx.z - mn.z) * (mx.z - mn.z)) / 2 + (g.tipo == 4 ? 4.0f : 0.5f);
            valle.grupos.push_back(h);
        }
    }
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
    // ---- etapa 6: boton de pocion (una imagen por cada cantidad) ----
    float cajaPocion[4];
    l.f(cajaPocion, 4);
    Texture2D imgPocion[4];
    for (int k = 0; k < 4; k++) {
        int n = 0;
        const unsigned char *png = l.bytes(&n);
        Image img = LoadImageFromMemory(".png", png, n);
        imgPocion[k] = LoadTextureFromImage(img);
        UnloadImage(img);
        SetTextureFilter(imgPocion[k], TEXTURE_FILTER_BILINEAR);
    }
    // ---- etapa 7: panel del menu y su musica ----
    float cajaMenu[4], cajaNueva[4];
    l.f(cajaMenu, 4);
    int tamPanel = 0;
    const unsigned char *pngPanel = l.bytes(&tamPanel);
    Image imPanel = LoadImageFromMemory(".png", pngPanel, tamPanel);
    Texture2D panel = LoadTextureFromImage(imPanel);
    UnloadImage(imPanel);
    SetTextureFilter(panel, TEXTURE_FILTER_BILINEAR);
    l.f(cajaNueva, 4);
    int tamMenu = 0;
    const unsigned char *mp3Menu = l.bytes(&tamMenu);
    std::vector<unsigned char> bytesMenu(mp3Menu, mp3Menu + tamMenu);   // debe seguir en memoria
    Music musicaMenu = LoadMusicStreamFromMemory(".mp3", bytesMenu.data(), tamMenu);

    // los materiales sin huecos usan un sombreador sin "discard": mucho mas rapido en telefono
    std::string fsOpaco = litFs;
    size_t corte_ = fsOpaco.find("if (t.a < 0.5) discard;");
    if (corte_ != std::string::npos) fsOpaco.erase(corte_, strlen("if (t.a < 0.5) discard;"));
    Shader opaco = LoadShaderFromMemory(litVs.c_str(), fsOpaco.c_str());
    // ---- etapa 8: letra del menu ----
    int tamLetra = 0;
    const unsigned char *ttf = l.bytes(&tamLetra);
    int puntos[224];
    for (int k = 0; k < 224; k++) puntos[k] = 32 + k;
    Font letra = LoadFontFromMemory(".ttf", ttf, tamLetra, 64, puntos, 224);
    SetTextureFilter(letra.texture, TEXTURE_FILTER_BILINEAR);
    UnloadTexture(panel);   // el menu ahora se dibuja aqui

    // ---- etapa 12: armas y armaduras ----
    int baseObj = (int)tex.size();
    for (int k = l.i(); k > 0; k--) {
        int cerca = l.i(), repite = l.i(), n = 0;
        const unsigned char *png = l.bytes(&n);
        Image im = LoadImageFromMemory(".png", png, n);
        Texture2D t = LoadTextureFromImage(im);
        texOpaca.push_back(SinHuecos(im));
        UnloadImage(im);
        SetTextureFilter(t, cerca ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(t, repite ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
        tex.push_back(t);
    }
    std::vector<std::vector<Grupo>> objetos(l.i());
    for (auto &v : objetos) {
        for (int k = l.i(); k > 0; k--) {
            Grupo g;
            g.art = l.i(); g.tex = l.i(); g.tipo = l.i();
            int n = l.i();
            if (g.tex >= 0) g.tex += baseObj;
            g.malla = CrearMalla(l, n);
            v.push_back(g);
        }
    }
    Golpe golpeArma[4];
    golpeArma[0] = golpes[0];
    for (int a = 1; a < 4; a++) {
        l.f(&golpeArma[a].dur, 1);
        golpeArma[a].cuadros.resize(l.i(), Cuadro(66));
        for (Cuadro &c : golpeArma[a].cuadros) l.f(c.data(), 66);
    }
    // ---- etapa 13: las seis especies del valle ----
    int baseEn = (int)tex.size();
    for (int k = l.i(); k > 0; k--) {
        int cerca = l.i(), repite = l.i(), n = 0;
        const unsigned char *png = l.bytes(&n);
        Image im = LoadImageFromMemory(".png", png, n);
        Texture2D t = LoadTextureFromImage(im);
        texOpaca.push_back(SinHuecos(im));
        UnloadImage(im);
        SetTextureFilter(t, cerca ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(t, repite ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
        tex.push_back(t);
    }
    std::vector<Especie> especies(l.i());
    for (Especie &es : especies) {
        for (int k = l.i(); k > 0; k--) {
            Grupo g;
            g.art = l.i(); g.tex = l.i(); g.tipo = l.i();
            int n = l.i();
            if (g.tex >= 0) g.tex += baseEn;
            g.malla = CrearMalla(l, n);
            es.mallas.push_back(g);
        }
        es.arts.resize(11);
        for (Art &a : es.arts) { a.padre = l.i(); l.f(a.pos, 3); l.f(a.rot, 3); }
        l.f(&es.vida, 5);
        es.huesos = l.i();
    }
    std::vector<Nido> cuevas(l.i());
    for (Nido &n : cuevas) { n.clase = l.i(); l.f(&n.p.x, 2); }
    // ---- etapa 15: sentarse, beber y golpe borracho (grabados del original) ----
    int baseJ = (int)tex.size();
    for (int k = l.i(); k > 0; k--) {
        int cerca = l.i(), repite = l.i(), n = 0;
        const unsigned char *png = l.bytes(&n);
        Image im = LoadImageFromMemory(".png", png, n);
        Texture2D t = LoadTextureFromImage(im);
        texOpaca.push_back(SinHuecos(im));
        UnloadImage(im);
        SetTextureFilter(t, cerca ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(t, repite ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
        tex.push_back(t);
    }
    std::vector<Grupo> jarra;
    for (int k = l.i(); k > 0; k--) {
        Grupo g;
        g.art = l.i(); g.tex = l.i(); g.tipo = l.i();
        int n = l.i();
        if (g.tex >= 0) g.tex += baseJ;
        g.malla = CrearMalla(l, n);
        jarra.push_back(g);
    }
    Cuadro asiento(72);   // 66 de articulaciones + cuerpo (2) + posicion (3) + giro
    l.f(asiento.data(), 72);
    Golpe beber_, ebrio;
    for (Golpe *g : {&beber_, &ebrio}) {
        l.f(&g->dur, 1);
        g->cuadros.resize(l.i(), Cuadro(72));
        for (Cuadro &c : g->cuadros) l.f(c.data(), 72);
    }
    // ---- etapa 16: los iconos originales ----
    Texture2D icono[21];
    for (int k = 0; k < 21; k++) {
        int n = 0;
        const unsigned char *png = l.bytes(&n);
        Image im = LoadImageFromMemory(".png", png, n);
        icono[k] = LoadTextureFromImage(im);
        UnloadImage(im);
        SetTextureFilter(icono[k], TEXTURE_FILTER_POINT);
    }
    RenderTexture2D retrato = LoadRenderTexture(360, 460);   // tu personaje en la mochila
    int cartas[3] = {0, 1, 2}, rareza[3] = {1, 1, 1};
    int surtido[3] = {10, 4, 8}, renovadas = 0;
    Rectangle marcaGato = {0, 0, 0, 0}, marcaTronco = {0, 0, 0, 0}, marcaPie = {0, 0, 0, 0};
    UnloadFileData(datos);   // ya se leyo todo
    int cervezas = 0;
    bool sentado = false;
    float trago = 0, borracho = 0;
    int claveGolpe = 0;
    bool llave = false, altarUsado = false, cercaAltar = false;
    int fallos = 0;
    int pociones = 3;

    // golpe sordo al caer de la tumba
    static short muestras[11025];
    float previo = 0;
    for (int k = 0; k < 11025; k++) {
        previo += 0.12f * (GetRandomValue(-1000, 1000) / 1000.0f - previo);
        muestras[k] = (short)(previo * 30000 * std::exp(-k / 2200.0f));
    }
    Wave ondaGolpe = {11025, 22050, 16, 1, muestras};
    Sound golpeSuelo = LoadSoundFromWave(ondaGolpe);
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
    std::vector<Material> matsOpaco;
    for (size_t k = 0; k <= tex.size(); k++) {
        Material m = LoadMaterialDefault();
        m.shader = opaco;
        if (k < tex.size()) m.maps[MATERIAL_MAP_DIFFUSE].texture = tex[k];
        matsOpaco.push_back(m);
    }
    Material matCielo = LoadMaterialDefault();
    matCielo.shader = cielo;
    Material matFuego = LoadMaterialDefault();
    matFuego.shader = fuego;
    Mesh esfera = GenMeshSphere(400, 16, 24);

    float rodar = 0, parry = 0, salto = 0, subida = 0, rdx = 0, rdz = 0;
    bool bloquea = false;

    float vida = 100, energia = 100, atk = 0;
    Golpe golpe = golpes[0];   // cambia con el arma que se lleve puesta
    Camera3D cam = {};
    cam.up = {0, 1, 0};
    cam.fovy = 60;
    cam.projection = CAMERA_PERSPECTIVE;

    int locUnlit = GetShaderLocation(lit, "unlit");
    int locUnlitOpaco = GetShaderLocation(opaco, "unlit");
    auto VecL = [&](const char *nombre, const float *v, int tipo) {
        Vec(lit, nombre, v, tipo);
        Vec(opaco, nombre, v, tipo);
    };
    int zona = 0;
    auto ponerZona = [&](int z) {
        zona = z;
        const float *v = zonas[z].e;
        VecL("hemiSky", v + 8, SHADER_UNIFORM_VEC3);
        VecL("hemiGround", v + 11, SHADER_UNIFORM_VEC3);
        VecL("sunCol", v + 14, SHADER_UNIFORM_VEC3);
        VecL("sunDir", v + 17, SHADER_UNIFORM_VEC3);
        VecL("rimCol", v + 20, SHADER_UNIFORM_VEC3);
        VecL("rimDir", v + 23, SHADER_UNIFORM_VEC3);
        VecL("fogColor", v + 3, SHADER_UNIFORM_VEC3);
        VecL("fogRange", v + 6, SHADER_UNIFORM_VEC2);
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
    std::vector<Disparo> disparos;
    auto nacer = [&](Enemigo &en, const Nido &n) {
        en = {{n.p.x, 0, n.p.y}, especies[n.clase].vida, 1, 0, 0, 0, 0, false, false, n.clase, n.p};
    };
    auto poblar = [&]() {
        disparos.clear();
        enemigos.resize(cuevas.size());
        for (size_t k = 0; k < cuevas.size(); k++) nacer(enemigos[k], cuevas[k]);
    };
    poblar();
    float invencible = 0, inicioParry = -9, aviso = 0;
    bool pego = true;
    bool enMenu = true;
    int sw0 = GetScreenWidth(), sh0 = GetScreenHeight();
    int altoRT = sh0 > 720 ? 720 : sh0;   // el original dibuja a 720 lineas
    int anchoRT = sw0 * altoRT / sh0;
    RenderTexture2D lienzo = LoadRenderTexture(anchoRT, altoRT);
    RenderTexture2D lienzoMenu = LoadRenderTexture(anchoRT / 2, altoRT);
    SetTextureFilter(lienzo.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(lienzoMenu.texture, TEXTURE_FILTER_BILINEAR);
    rlSetClipPlanes(0.3, 450.0);
    ponerZona(1);
    PlayMusicStream(musicaMenu);
    enum { S_ESPADA, S_DAGA, S_HACHA, S_MAZO, S_DOLOR, S_BLOQUEO, S_PARRY, S_DEVUELTO, S_MUERE, S_SALTO,
           S_TRAGO, S_ORO, S_ACIERTO, S_PASO1, S_PASO2, S_BOTON, NSON };
    Sound son[NSON] = {
        Sintetizar({{6, 900, 0.18f, 0.6f, 3500}}),
        Sintetizar({{5, 3000, 0.08f, 0.5f, 0}}),
        Sintetizar({{6, 400, 0.28f, 0.8f, 1500}}),
        Sintetizar({{4, 200, 0.35f, 0.9f, 700}, {0, 90, 0.3f, 0.4f, 45}}),
        Sintetizar({{1, 140, 0.2f, 0.35f, 50}}),
        Sintetizar({{6, 1400, 0.12f, 0.8f, 0}}),
        Sintetizar({{6, 600, 0.2f, 0.4f, 2200}}),
        Sintetizar({{2, 1700, 0.3f, 0.3f, 0}}),
        Sintetizar({{6, 500, 0.3f, 0.7f, 2000}}),
        Sintetizar({{1, 220, 0.12f, 0.25f, 90}}),
        Sintetizar({{0, 190, 0.13f, 0.35f, 80}}),
        Sintetizar({{1, 880, 0.15f, 0.2f, 0}}),
        Sintetizar({{6, 2500, 0.1f, 0.7f, 0}}),
        Sintetizar({{0, 96, 0.08f, 0.45f, 40}, {6, 1600, 0.04f, 0.25f, 0}}),
        Sintetizar({{0, 78, 0.08f, 0.45f, 40}, {6, 1100, 0.04f, 0.25f, 0}}),
        Sintetizar({{1, 440, 0.15f, 0.3f, 0}})};
    int pisada = 0;
    Ajustes aj;
    {
        int n = 0;
        unsigned char *d = LoadFileData("ajustes.bin", &n);
        if (d && n >= (int)sizeof(Ajustes) - 4 && n <= (int)sizeof(Ajustes)) memcpy(&aj, d, n);
        if (d) UnloadFileData(d);
    }
    Shader filtro = LoadShaderFromMemory(0, FILTRO);
    Almas al;
    {
        int n = 0;
        unsigned char *d = LoadFileData("almas.bin", &n);
        if (d && n >= (int)sizeof(Almas) - 4 && n <= (int)sizeof(Almas)) memcpy(&al, d, n);
        if (d) UnloadFileData(d);
    }
    auto guardarAlmas = [&]() { SaveFileData("almas.bin", &al, (int)sizeof(Almas)); };
    bool primera = false;   // vista en primera persona
    auto aplicar = [&]() {
        SetMusicVolume(musicaMenu, aj.musica * 0.05f);   // mismas ganancias que el original
        if (mp3) SetMusicVolume(musica, aj.musica * 0.05f);
        for (Sound *x : {&tajo, &voltereta, &golpeSuelo}) SetSoundVolume(*x, aj.sonidos * 0.07f);
        for (int k = 0; k < NSON; k++) SetSoundVolume(son[k], aj.sonidos * 0.07f);
        int lineas = aj.res == 1 ? 1080 : aj.res == 2 ? 900 : aj.res == 5 ? 480 : 720;
        if (aj.estilo == 1) lineas = 360;
        int alto = sh0 < lineas ? sh0 : lineas;
        if (alto != altoRT) {
            altoRT = alto;
            anchoRT = sw0 * altoRT / sh0;
            UnloadRenderTexture(lienzo);
            UnloadRenderTexture(lienzoMenu);
            lienzo = LoadRenderTexture(anchoRT, altoRT);
            lienzoMenu = LoadRenderTexture(anchoRT / 2, altoRT);
            SetTextureFilter(lienzo.texture, TEXTURE_FILTER_BILINEAR);
            SetTextureFilter(lienzoMenu.texture, TEXTURE_FILTER_BILINEAR);
        }
        SetTextureFilter(lienzo.texture, aj.estilo == 1 ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
    };
    aplicar();
    auto guardar = [&]() {
        aplicar();
        SaveFileData("ajustes.bin", &aj, (int)sizeof(Ajustes));
    };

    int capa = 0;          // 0 nada, 1 opciones, 2 graficos, 3 game over, 4 subir de nivel
    int nivel = 1, xp = 0, mov = 0, pendientes = 0;
    int oro = 0, cofres = 0, frase = 0, elegido = -1;
    std::vector<int> mochila;
    int puesto[4] = {0, -1, -1, -1};
    std::vector<Botin> suelo;
    const float DANO[4] = {1.0f, 0.75f, 1.3f, 1.7f};   // espada, daga, hacha, mazo
    const float NIEGA[2] = {0.35f, 0.47f};
    float letras = 0, cartel = 0;
    const char *aviso2 = "";
    float vidaMax = 100, fuerza = 0, guardado = 0;
    Partida salvada;
    bool hayPartida = false;
    {
        int n = 0;
        unsigned char *d = LoadFileData("partida.bin", &n);
        // tambien valen las partidas de etapas anteriores, que eran mas cortas
        if (d && n >= (int)sizeof(Partida) - (8 + 33 * 4) && n <= (int)sizeof(Partida)) {
            memcpy(&salvada, d, n);
            hayPartida = salvada.version == 1;
        }
        if (d) UnloadFileData(d);
    }
    int bajas = 0;
    float intro = 99;      // animacion de salir de la tumba (dura 3.4 s)
    float muerte = -1;     // el esqueleto desarmandose
    bool romper = false, sono = false, apretado = false, vale = false;
    Vector2 donde = {0, 0};
    std::vector<Polvo> polvo;
    std::vector<Pieza> piezas(11);
    {   // centro de cada pieza del cuerpo, para hacerla girar al desarmarse
        std::vector<Vector3> mn(11, {1e9f, 1e9f, 1e9f}), mx(11, {-1e9f, -1e9f, -1e9f});
        for (const Grupo &g : zonas[0].grupos) {
            if (g.art < 0 || g.art > 10) continue;
            for (int v = 0; v < g.malla.vertexCount; v++) {
                const float *q = g.malla.vertices + v * 3;
                Vector3 &a = mn[g.art], &b = mx[g.art];
                a.x = fminf(a.x, q[0]); a.y = fminf(a.y, q[1]); a.z = fminf(a.z, q[2]);
                b.x = fmaxf(b.x, q[0]); b.y = fmaxf(b.y, q[1]); b.z = fmaxf(b.z, q[2]);
            }
        }
        for (int k = 0; k < 11; k++)
            piezas[k].centro = mn[k].x > mx[k].x ? Vector3{0, 0, 0}
                              : Vector3{(mn[k].x + mx[k].x) / 2, (mn[k].y + mx[k].y) / 2, (mn[k].z + mx[k].z) / 2};
    }
    auto soltar = [&](Vector3 en, int n, unsigned char r, unsigned char g, unsigned char b, float fuerza) {
        for (int k = 0; k < n; k++) {
            float a = GetRandomValue(0, 628) / 100.0f, h = GetRandomValue(30, 100) / 100.0f * fuerza;
            polvo.push_back({en, {std::cos(a) * h, GetRandomValue(100, 320) / 100.0f, std::sin(a) * h}, 1.4f, {r, g, b, 255}});
        }
    };
    auto empezar = [&]() {
        enMenu = false;
        capa = 0;
        ponerZona(0);
        pj = {e[26], 0, e[28]};
        yaw = cara = e[29];
        pitch = e[30];
        vida = energia = 100;
        pociones = 3;
        atk = rodar = parry = salto = subida = 0;
        bajas = 0;
        nivel = 1;
        xp = mov = pendientes = 0;
        oro = cofres = 0;
        cervezas = 0;
        llave = altarUsado = false;
        fallos = 0;
        sentado = false;
        trago = borracho = 0;
        claveGolpe = -9;
        mochila.clear();
        suelo.clear();
        puesto[0] = 0;
        puesto[1] = puesto[2] = puesto[3] = -1;
        golpe = golpeArma[0];
        vidaMax = 100 + 15 * al.nivel[0];
        vida = vidaMax;
        fuerza = 4.0f * al.nivel[1];
        pociones = 3 + al.nivel[3];
        intro = 0;
        muerte = -1;
        sono = false;
        polvo.clear();
        poblar();
        StopMusicStream(musicaMenu);
        if (mp3) PlayMusicStream(musica);
    };
    auto continuar = [&]() {
        const Partida &p = salvada;
        empezar();
        intro = 99;   // sin la animacion de la tumba
        ponerZona(p.zona == 1 ? 1 : 0);
        pj = {p.x, 0, p.z};
        yaw = cara = p.yaw;
        nivel = p.nivel; xp = p.xp; mov = p.mov; pendientes = p.pendientes;
        pociones = p.pociones; bajas = p.bajas;
        vidaMax = p.vidaMax; vida = p.vida; fuerza = p.fuerza;
        oro = p.oro; cofres = p.cofres;
        cervezas = p.cervezas;
        llave = p.llave != 0; fallos = p.fallos; altarUsado = p.altar != 0;
        for (int k = 0; k < p.nbolsa && k < 24; k++)
            if (p.bolsa[k] >= 0 && p.bolsa[k] < 14) mochila.push_back(p.bolsa[k]);
        for (int k = 0; k < 4; k++) puesto[k] = p.puesto[k] < 14 ? p.puesto[k] : -1;
        if (puesto[0] < 0) puesto[0] = 0;
        golpe = golpeArma[Arma(puesto[0])];
        claveGolpe = -9;
    };
    auto guardarPartida = [&]() {
        salvada = Partida{1, zona, nivel, xp, mov, pendientes, pociones, bajas, pj.x, pj.z, yaw, vida, vidaMax, fuerza, oro, cofres};
        salvada.nbolsa = (int)mochila.size();
        salvada.cervezas = cervezas;
        salvada.llave = llave; salvada.fallos = fallos; salvada.altar = altarUsado;
        for (int k = 0; k < salvada.nbolsa && k < 24; k++) salvada.bolsa[k] = mochila[k];
        for (int k = 0; k < 4; k++) salvada.puesto[k] = puesto[k];
        hayPartida = SaveFileData("partida.bin", &salvada, (int)sizeof(Partida));
        guardado = 2;
    };
    auto alMenu = [&]() {
        enMenu = true;
        capa = 0;
        intro = 99;
        muerte = -1;
        ponerZona(1);
        if (mp3) StopMusicStream(musica);
        PlayMusicStream(musicaMenu);
    };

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

    const Color ORO = {200, 170, 110, 255}, CREMA = {240, 230, 210, 255}, AMARILLO = {255, 221, 90, 255};
    while (!WindowShouldClose()) {
        if (enMenu) UpdateMusicStream(musicaMenu);
        else if (mp3) UpdateMusicStream(musica);
        float dt = fminf(GetFrameTime(), 0.05f);
        T += dt;

        float u = GetScreenHeight() / 393.0f;
        if (capa == 1 || capa == 2 || capa == 4 || capa == 5 || capa == 6) dt = 0;   // en pausa
        if (enMenu) {   // el esqueleto espera en el camino
            pj = {0, 0, 0};
            cara = 0;
            yaw = PI;
            pitch = 0.12f;
        }
        // toque completo (apretar y soltar) para menus
        bool toco = false;
        if (GetTouchPointCount() > 0) {
            if (!apretado) { apretado = true; vale = enMenu || capa != 0 || intro < 3.4f; }
            Vector2 p = GetTouchPosition(0);
            donde = {p.x / u, p.y / u};
        } else if (apretado) {
            apretado = false;
            toco = vale;
        }
        bool enCine = intro < 3.4f || muerte >= 0;

        // ---- dedos: mitad izquierda camina, mitad derecha mira ----
        std::vector<Dedo> ahora;
        jx = jy = 0;
        bool atacando = false, pide[5] = {false, false, false, false, false};
        bloquea = false;
        float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
        Vector2 centro[5];
        for (int b = 0; b < 5; b++)
            centro[b] = {sw - (800 - botones[b].x - botones[b].w / 2) * u,
                         sh - (400 - botones[b].y - botones[b].h / 2) * u};
        Vector2 centroPocion = {sw - (800 - cajaPocion[0] - cajaPocion[2] / 2) * u,
                                sh - (400 - cajaPocion[1] - cajaPocion[3] / 2) * u};
        bool beber = false;
        for (int k = 0; !enMenu && capa == 0 && !enCine && k < GetTouchPointCount(); k++) {
            int id = GetTouchPointId(k);
            Vector2 p = GetTouchPosition(k);
            int zona = p.x < sw / 2 ? 0 : 1;
            for (int b = 0; b < 5; b++)
                if (std::hypot(p.x - centro[b].x, p.y - centro[b].y) < botones[b].w / 2 * u) zona = 2 + b;
            if (std::hypot(p.x - centroPocion.x, p.y - centroPocion.y) < 27 * u) zona = 7;
            if (p.x > sw - 108 * u && p.y < 46 * u) zona = 8;   // boton Opciones
            else if (p.x > sw - 206 * u && p.x <= sw - 108 * u && p.y < 46 * u) zona = 9;   // Guardar
            if (p.x > sw - 304 * u && p.x <= sw - 206 * u && p.y < 46 * u) zona = 11;   // Mochila
            if (p.x > sw - 402 * u && p.x <= sw - 304 * u && p.y < 46 * u) zona = 12;   // Vista
            // botones flotantes sobre el gato y el tronco
            if (CheckCollisionPointRec(p, marcaGato)) zona = 10;
            if (CheckCollisionPointRec(p, marcaTronco)) zona = 13;
            if (CheckCollisionPointRec(p, marcaPie)) zona = 14;
            // barra rapida de 6 huecos, abajo al centro
            for (int h = 0; h < 6; h++) {
                Rectangle hueco = {sw / 2 + (-153 + h * 51) * u, 339 * u, 46 * u, 46 * u};
                if (CheckCollisionPointRec(p, hueco)) zona = 20 + h;
            }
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
            else if (d.zona == 7) beber = beber || nuevo;
            else if (d.zona == 8) { if (nuevo) { capa = 1; vale = false; } }
            else if (d.zona == 9) { if (nuevo) guardarPartida(); }
            else if (d.zona == 12) { if (nuevo) primera = !primera; }
            else if (d.zona == 11) { if (nuevo) { capa = 6; vale = false; elegido = -1; } }
            else if (d.zona == 13) {
                if (nuevo && !sentado) { sentado = true; atk = 0; primera = false; }
                else if (nuevo && trago <= 0) {
                    if (cervezas > 0) { cervezas--; trago = beber_.dur; aviso2 = "Salud, huesitos..."; }
                    else aviso2 = "Cómprale una cerveza al gato";
                    cartel = 2.5f;
                }
            } else if (d.zona == 14) { if (nuevo) { sentado = false; trago = 0; } }
            else if (d.zona >= 20) {
                if (nuevo) {   // el hueco 0 es el arma puesta; los demas, las armas guardadas
                    int cual = d.zona - 20, visto = 0;
                    for (size_t m = 0; cual > 0 && m < mochila.size(); m++)
                        if (Hueco(mochila[m]) == 0 && ++visto == cual) {
                            std::swap(mochila[m], puesto[0]);
                            claveGolpe = -9;
                            break;
                        }
                }
            }
            else if (d.zona == 10) { if (nuevo) { capa = 5; vale = false; frase = GetRandomValue(0, 7); letras = 0; } }
            else if (nuevo) pide[d.zona - 2] = true;
            ahora.push_back(d);
        }
        dedos = ahora;

        // ---- pocion: cura 50, como en el original ----
        if (beber && pociones > 0 && vida < vidaMax) {
            pociones--;
            vida = fminf(vidaMax, vida + 50);
            PlaySound(son[S_TRAGO]);
        }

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
            PlaySound(son[S_SALTO]);
        }
        if (pide[3] && parry <= 0 && atk <= 0 && rodar <= 0 && energia >= 12) {
            energia -= 12;
            parry = movs[2].dur;
            inicioParry = T + 0.1f;
            PlaySound(son[S_PARRY]);
        }
        if (parry > 0) bloquea = false;
        if (atacando && atk <= 0 && parry <= 0 && rodar <= 0 && energia >= 12) {
            energia -= 12;
            atk = golpe.dur;
            PlaySound(son[S_ESPADA + Arma(puesto[0])]);
            pego = false;
            if (zona == 1)   // se encara al enemigo cercano
                for (const Enemigo &en : enemigos)
                    if (en.estado != 3 && Vector3Distance(en.pos, pj) < 4) {
                        cara = std::atan2(en.pos.x - pj.x, en.pos.z - pj.z);
                        break;
                    }
        }
        if (atk <= 0 && !bloquea) energia = fminf(100, energia + (28 + 5 * al.nivel[2]) * dt);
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
            pj.x += mx / n * velocidad * (1 + mov * 0.06f + al.nivel[5] * 0.04f) * dt;
            pj.z += mz / n * velocidad * (1 + mov * 0.06f + al.nivel[5] * 0.04f) * dt;
        }

        if (anda && salto <= 0 && rodar <= 0 && !sentado) {   // un paso por cada pisada de la animacion
            int paso = (int)std::floor(T * 10 / PI);
            if (paso != pisada) {
                pisada = paso;
                PlaySound(son[paso % 2 ? S_PASO1 : S_PASO2]);
            }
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

        // ---- cofres: se abren al acercarse y dan 25 de oro ----
        {
            const Vector2 sitios[6] = {{-55, -47}, {55, -72}, {-70, 48}, {65, 53}, {10, 83}, {-400, -7}};
            for (int k = 0; k < 6 && !enMenu && !enCine && capa == 0; k++) {
                if ((cofres >> k) & 1) continue;
                if (std::hypot(pj.x - sitios[k].x, pj.z - sitios[k].y) >= 1.8f) continue;
                if (k == 3) { aviso2 = "Este cofre necesita una llave"; cartel = 1; continue; }
                cofres |= 1 << k;
                oro += 25;
                aviso2 = "Cofre: +25 de oro";
                {
                    bool esArma = GetRandomValue(0, 1) == 0;
                    int tipo = esArma ? GetRandomValue(0, 3) * 2 : 8 + GetRandomValue(0, 2) * 2;
                    Vector3 donde_ = {sitios[k].x, 0, sitios[k].y + 2};
                    suelo.push_back({donde_, tipo + 1});
                }
                cartel = 2.5f;
                soltar({sitios[k].x, 0.8f, sitios[k].y}, 30, 255, 205, 70, 2.0f);
                PlaySound(son[S_ORO]);
            }
        }

        // ---- recoger lo que hay en el suelo ----
        for (size_t k = 0; k < suelo.size() && !enMenu && !enCine && capa == 0;) {
            const Botin &b = suelo[k];
            bool enEstaZona = (b.pos.x < -300) == (zona == 0);
            if (enEstaZona && std::hypot(pj.x - b.pos.x, pj.z - b.pos.z) < 1.4f && mochila.size() < 24) {
                mochila.push_back(b.objeto);
                PlaySound(son[S_ORO]);
                aviso2 = NOMBRE[b.objeto];
                cartel = 2.5f;
                suelo.erase(suelo.begin() + k);
            } else k++;
        }

        // ---- altar y portal, al norte del valle ----
        if (zona == 1 && !enMenu && capa == 0) {
            float d = std::hypot(pj.x, pj.z + 108);
            if (d > 3.5f) cercaAltar = false;
            else if (!altarUsado && !cercaAltar) {
                cercaAltar = true;
                if (!llave) aviso2 = "El altar pide la llave. La tiene algún enemigo";
                else {
                    llave = false;
                    altarUsado = true;
                    aviso2 = "El portal se abre";
                    soltar({0, 1.7f, -113}, 40, 96, 255, 144, 3.0f);
                    PlaySound(golpeSuelo);
                }
                cartel = 3.5f;
            }
            if (altarUsado && std::hypot(pj.x, pj.z + 113) < 1.2f) {
                aviso2 = "El Bosque frondoso llegará en una próxima etapa";
                cartel = 2;
            }
        }

        // ---- tronco y cerveza ----
        if (borracho > 0) {
            borracho -= dt;
            if (borracho <= 0) { aviso2 = "Se te pasó la borrachera"; cartel = 2.5f; }
        }
        if (sentado) {
            if (jx != 0 || jy != 0) { sentado = false; trago = 0; }   // moverse levanta
            else {
                pj = {Clamp(pj.x, -8.6f, -7.4f), 0, -2.3f};
                cara = PI;
                if (trago > 0) {
                    trago -= dt;
                    if (trago <= 0) {
                        borracho = 60;
                        vida = fminf(vidaMax, vida + 25);
                        aviso2 = "¡Estilo borracho! Tu espada ahora gira";
                        cartel = 3;
                    }
                }
            }
        }
        if (enMenu || zona != 1) { sentado = false; trago = 0; }
        bool ebrioAhora = borracho > 0 && Arma(puesto[0]) == 0;
        {   // solo se copia la animacion cuando cambia el arma o la borrachera
            int clave = ebrioAhora ? -1 : Arma(puesto[0]);
            if (clave != claveGolpe) {
                claveGolpe = clave;
                golpe = ebrioAhora ? ebrio : golpeArma[Arma(puesto[0])];
            }
        }

        // ---- enemigos: perseguir, preparar y golpear ----
        invencible -= dt;
        aviso -= dt;
        bool golpeAhora = atk > 0 && !pego && 1 - atk / golpe.dur > 0.45f;
        if (golpeAhora) pego = true;
        bool muerto = false;
        auto herir = [&](float bruto, bool deFrente) {
            int defensa = (puesto[1] >= 0 ? puesto[1] % 2 + 1 : 0) + (puesto[2] >= 0 ? puesto[2] % 2 + 1 : 0);
            float dano = bruto * (1 - fminf(0.7f, defensa * 0.04f));
            if (deFrente && bloquea && energia > 0) {
                dano *= 1 - (puesto[3] >= 0 ? NIEGA[puesto[3] % 2] : 0.25f);
                energia = fmaxf(0, energia - 20);
                PlaySound(son[S_BLOQUEO]);
            }
            vida -= dano;
            PlaySound(son[S_DOLOR]);
            invencible = 0.5f;
            sentado = false;
            trago = 0;
        };
        for (Enemigo &en : enemigos) {
            if (zona != 1 || enMenu || capa != 0 || enCine) break;
            en.t -= dt;
            en.golpe -= dt;
            if (en.estado == 3) {
                en.muerte -= dt;
                // reaparece en su sitio cuando el jugador esta lejos; el liche no vuelve
                if (en.muerte < 0 && en.clase != 5 && std::hypot(en.nido.x - pj.x, en.nido.y - pj.z) > 30)
                    nacer(en, Nido{en.clase, en.nido});
                continue;
            }
            const Especie &es = especies[en.clase];
            bool dispara = es.alcance > 10;
            float ex = pj.x - en.pos.x, ez = pj.z - en.pos.z, d = std::hypot(ex, ez);
            float fx2 = std::sin(cara), fz2 = std::cos(cara);
            float delante = d > 0.01f ? (-ex * fx2 - ez * fz2) / d : 1;
            if (golpeAhora && d < 3.2f && delante > 0) {
                float dano = (14 + (puesto[0] % 2 + 1) * 7 + fuerza) * DANO[Arma(puesto[0])] * (en.estado == 2 ? 2 : 1);
                if (en.critico && en.estado == 2) { dano *= 3; en.critico = false; }
                en.hp -= dano;
                PlaySound(son[S_ACIERTO]);
                if (d > 0.01f) { en.pos.x -= ex / d * 0.4f; en.pos.z -= ez / d * 0.4f; }
                en.t = fmaxf(0.35f, en.estado == 2 ? en.t : 0);
                en.estado = 2;
            }
            if (en.hp <= 0) {
                en.estado = 3; en.muerte = 1.4f;
                bajas++;
                PlaySound(son[S_MUERE]);
                oro += 8;
                int premio = en.clase == 5 ? 80 : es.vida >= 140 ? 40 : es.vida >= 60 ? 20 : 10;
                int suerte = (premio == 80 ? 100 : premio == 40 ? 75 : premio == 20 ? 40 : 20) + 5 * al.nivel[4];
                al.almas += premio == 80 ? 30 : 2;
                guardarAlmas();
                if (en.clase == 5) oro += 50;
                if (GetRandomValue(1, 100) <= suerte) {   // probabilidades del original
                    bool esArma = GetRandomValue(0, 1) == 0;
                    int tipo = esArma ? GetRandomValue(0, 3) * 2 : 8 + GetRandomValue(0, 2) * 2;
                    suelo.push_back({en.pos, tipo + GetRandomValue(0, 1)});
                }
                // experiencia y niveles como en el original
                xp += premio;
                if (!llave && !altarUsado) {
                    int fuerzaEn = premio == 80 ? 4 : premio == 40 ? 3 : premio == 20 ? 2 : 1;
                    fallos++;
                    if (GetRandomValue(0, 999) < (int)((fuerzaEn * 0.03f + fallos * 0.012f) * 1000)) {
                        llave = true;
                        fallos = 0;
                        aviso2 = "¡Un enemigo soltó la llave! Llévala al altar";
                        cartel = 4;
                    }
                }
                while (xp >= 30 + nivel * 30) {
                    xp -= 30 + nivel * 30;
                    nivel++;
                    vidaMax += 8;
                    vida = vidaMax;
                    fuerza += 1;
                    pendientes++;
                }
                continue;
            }
            if (d > 35) continue;
            if (en.estado == 2) {
                if (en.t <= 0) { en.estado = 0; en.t = 1; en.parado = false; }
                continue;
            }
            en.giro = std::atan2(ex, ez);
            if (en.estado == 0) {
                if (d > es.alcance) {
                    en.pos.x += ex / d * es.vel * dt;
                    en.pos.z += ez / d * es.vel * dt;
                } else if (en.t <= 0) { en.estado = 1; en.t = 0.7f; }
            } else if (en.t <= 0) {
                en.estado = 0;
                en.golpe = 0.3f;
                en.t = dispara ? 2.2f : 1.2f;
                if (dispara) {   // orbe morado hacia el jugador
                    Vector3 desde = {en.pos.x, 1.3f, en.pos.z};
                    float n = d > 0.01f ? d : 1;
                    disparos.push_back({desde, {ex / n * 16, 0, ez / n * 16}, 2, es.dano, false});
                } else if (d < es.alcance + 0.6f && invencible <= 0) {
                    bool deFrente = delante > 0.2f;
                    if (deFrente && T >= inicioParry && T - inicioParry < 0.3f) {
                        en.estado = 2; en.t = 2.4f;
                        en.parado = en.critico = true;
                        PlaySound(son[S_DEVUELTO]);
                    } else {
                        herir(es.dano, deFrente);
                        if (vida <= 0) muerto = true;
                    }
                }
            }
            if (en.pos.x < -106 && fabsf(en.pos.z) < 14) en.pos.x = -106;
        }
        // ---- orbes: un parry a tiempo los devuelve ----
        for (size_t k = 0; zona == 1 && !enMenu && capa == 0 && !enCine && k < disparos.size();) {
            Disparo &q = disparos[k];
            q.t -= dt;
            q.p = Vector3Add(q.p, Vector3Scale(q.v, dt));
            bool fuera = q.t <= 0;
            if (!q.mio) {
                if (std::hypot(q.p.x - pj.x, q.p.z - pj.z) < 0.7f && pj.y < 1.6f && invencible <= 0) {
                    if (T >= inicioParry && T - inicioParry < 0.3f) {
                        q.mio = true;
                        PlaySound(son[S_DEVUELTO]);
                        q.v = Vector3Scale(q.v, -1);
                        q.t = 2;
                    } else {
                        float n = std::hypot(q.v.x, q.v.z);
                        herir(q.dano, n > 0 && (-q.v.x * std::sin(cara) - q.v.z * std::cos(cara)) / n > 0.2f);
                        if (vida <= 0) muerto = true;
                        fuera = true;
                    }
                }
            } else {
                for (Enemigo &en : enemigos)
                    if (en.estado != 3 && std::hypot(q.p.x - en.pos.x, q.p.z - en.pos.z) < 0.9f) {
                        en.hp -= 30;
                        en.estado = 2;
                        en.t = 2.4f;
                        fuera = true;
                        break;
                    }
            }
            if (fuera) { disparos.erase(disparos.begin() + k); } else k++;
        }

        if (muerto && muerte < 0) {   // como en el original: se desarma y sale GAME OVER
            muerte = 0;
            romper = true;
            vida = 0;
            atk = rodar = parry = salto = subida = 0;
            pj.y = 0;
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
        float giroExtra = 0;
        if (sentado || (atk > 0 && ebrioAhora && rodar <= 0 && salto <= 0 && parry <= 0)) {
            const Cuadro *c = &asiento;
            if (sentado && trago > 0 && !beber_.cuadros.empty()) {
                int n = (int)beber_.cuadros.size(), k = (int)((1 - trago / beber_.dur) * n);
                c = &beber_.cuadros[k < 0 ? 0 : (k >= n ? n - 1 : k)];
            } else if (!sentado && !ebrio.cuadros.empty()) {
                int n = (int)ebrio.cuadros.size(), k = (int)((1 - atk / ebrio.dur) * n);
                c = &ebrio.cuadros[k < 0 ? 0 : (k >= n ? n - 1 : k)];
                giroExtra = (*c)[71] - ebrio.cuadros[0][71];
            }
            for (int j = 0; j < 11 && pose.size() == 11; j++) {
                memcpy(pose[j].pos, &(*c)[j * 6], 12);
                memcpy(pose[j].rot, &(*c)[j * 6 + 3], 12);
            }
            giroCuerpo = (*c)[66];
            altoCuerpo = (*c)[67];
        }
        float ex_ = 1, ey_ = 1;
        if (intro < 3.4f) {
            float antes = intro;
            intro += dt;
            if (toco) intro = 9;   // un toque la salta
            float TX = e[26], TZ = e[28] + 0.6f, t = intro;
            cara = PI;
            if (t < 1.7f) {   // asoma de la tierra temblando
                float k = Lim((t - 0.4f) / 1.3f);
                pj = {TX + std::sin(t * 30) * 0.04f * (1 - k), -1.9f + 1.45f * Suave(k), TZ};
                if (pose.size() == 11) {
                    pose[7].rot[0] = -2.9f;
                    pose[7].rot[1] = pose[7].rot[2] = 0;
                    pose[6].rot[2] = std::sin(t * 14) * 0.2f;
                }
                if (GetRandomValue(0, 1000) < dt * 36000 * (0.4f + k * 0.6f) / 2)
                    soltar({TX + GetRandomValue(-35, 35) / 100.0f, 0.12f, TZ + GetRandomValue(-35, 35) / 100.0f}, 1, 90, 64, 40, 1.1f);
            } else {          // salta fuera y cae
                float k = Lim((t - 1.7f) / 0.55f);
                for (int j = 1; j < 9 && pose.size() == 11; j++)
                    for (int c = 0; c < 3; c++) pose[j].rot[c] = 0;
                pj = {TX, -0.45f * (1 - k) + std::sin(k * PI) * 1.1f, TZ - 0.6f * k};
                ex_ = 1 - std::sin(k * PI) * 0.15f;
                ey_ = 1 + std::sin(k * PI) * 0.25f;
                if (antes <= 1.7f) soltar({TX, 0.15f, TZ}, 16, 138, 120, 88, 2.2f);
                if (k >= 1) {   // aplastarse al aterrizar
                    float d = t - 2.25f, q = d <= 0 ? 0 : std::exp(-d * 5) * std::cos(d * 18) * 0.4f;
                    ex_ = 1 + q * 0.7f;
                    ey_ = 1 - q;
                    if (!sono) {
                        sono = true;
                        PlaySound(golpeSuelo);
                        soltar({TX, 0.1f, TZ - 0.6f}, 12, 90, 64, 40, 1.8f);
                    }
                }
            }
            if (intro >= 3.4f) { pj = {TX, 0, TZ - 0.6f}; yaw = cara = e[29]; ex_ = ey_ = 1; }
        }
        for (size_t k = 0; k < polvo.size();) {
            Polvo &p = polvo[k];
            p.t -= dt;
            if (p.t <= 0) { p = polvo.back(); polvo.pop_back(); continue; }
            p.v.y -= 9 * dt;
            p.p = Vector3Add(p.p, Vector3Scale(p.v, dt));
            if (p.p.y < 0.05f) { p.p.y = 0.05f; p.v = {0, 0, 0}; }
            k++;
        }
        Matrix cuerpo = MatrixMultiply(MatrixTranslate(0, -0.7f, 0), MatrixRotateX(giroCuerpo));
        cuerpo = MatrixMultiply(cuerpo, MatrixTranslate(0, altoCuerpo, 0));
        Matrix raiz = MatrixMultiply(cuerpo, MatrixMultiply(MatrixRotateY(cara), MatrixTranslate(pj.x, pj.y, pj.z)));
        if (sentado || giroExtra != 0) {   // se rehace la raiz con la pose de sentado o el giro
            cuerpo = MatrixMultiply(MatrixTranslate(0, -0.7f, 0), MatrixRotateX(giroCuerpo));
            cuerpo = MatrixMultiply(cuerpo, MatrixTranslate(0, altoCuerpo, 0));
            raiz = MatrixMultiply(cuerpo, MatrixMultiply(MatrixRotateY(cara + giroExtra), MatrixTranslate(pj.x, pj.y, pj.z)));
        }
        raiz = MatrixMultiply(MatrixScale(ex_, ey_, ex_), raiz);
        std::vector<Matrix> mundo(pose.size());
        for (size_t k = 0; k < pose.size(); k++) {
            Matrix base = pose[k].padre < 0 ? raiz : mundo[pose[k].padre];
            mundo[k] = MatrixMultiply(Local(pose[k].pos, pose[k].rot), base);
        }

        // ---- muerte: cada pieza sale volando y rebota ----
        if (muerte >= 0 && mundo.size() == 11) {
            if (romper) {
                romper = false;
                for (int k = 0; k < 11; k++) {
                    Pieza &q = piezas[k];
                    q.base = mundo[k];
                    q.base.m12 = q.base.m13 = q.base.m14 = 0;
                    q.p = Vector3Transform(q.centro, mundo[k]);
                    q.v = {GetRandomValue(-220, 220) / 100.0f, GetRandomValue(150, 500) / 100.0f, GetRandomValue(-220, 220) / 100.0f};
                    q.w = {GetRandomValue(-900, 900) / 100.0f, GetRandomValue(-900, 900) / 100.0f, GetRandomValue(-900, 900) / 100.0f};
                    q.a = {0, 0, 0};
                }
                soltar({pj.x, 1, pj.z}, 24, 232, 220, 192, 2.5f);
                PlaySound(golpeSuelo);
            }
            muerte += dt;
            for (int k = 0; k < 11; k++) {
                Pieza &q = piezas[k];
                if (q.p.y > 0.08f || q.v.y > 0.6f) {
                    q.v.y -= 14 * dt;
                    q.p = Vector3Add(q.p, Vector3Scale(q.v, dt));
                    q.a = Vector3Add(q.a, Vector3Scale(q.w, dt));
                } else {
                    q.p.y = 0.08f;
                }
                if (q.p.y < 0.08f && q.v.y < 0) {
                    q.p.y = 0.08f;
                    q.v.y *= -0.35f;
                    q.v.x *= 0.6f;
                    q.v.z *= 0.6f;
                    q.w = Vector3Scale(q.w, 0.6f);
                }
                Matrix m = MatrixMultiply(MatrixTranslate(-q.centro.x, -q.centro.y, -q.centro.z), q.base);
                m = MatrixMultiply(m, MatrixRotateXYZ(q.a));
                mundo[k] = MatrixMultiply(m, MatrixTranslate(q.p.x, q.p.y, q.p.z));
            }
            if (muerte > 2.4f && capa == 0) { capa = 3; apretado = false; }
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

        if (enMenu) {
            cam.position = {0, 2.26f, 3.38f};
            cam.target = {0, 2.14f, 2.387f};
        }

        if (intro < 3.4f) {
            float TX = e[26], TZ = e[28] + 0.6f, k = Suave(Lim(intro / 3));
            cam.position = {TX + 2.6f - 1.2f * k, 1.9f - 0.3f * k, TZ - 4.6f + 0.6f * k};
            cam.target = {TX - 0.2f, 0.8f, TZ};
            camX = cam.position.x; camY = cam.position.y; camZ = cam.position.z;
        } else if (muerte >= 0) {
            float a = muerte * 0.5f + 0.6f;
            cam.position = {pj.x + std::sin(a) * 3.6f, 2.3f, pj.z + std::cos(a) * 3.6f};
            cam.target = {pj.x, 0.5f, pj.z};
            camX = cam.position.x; camY = cam.position.y; camZ = cam.position.z;
        }

        {
            float niebla[2] = {enMenu ? 30.0f : zonas[zona].e[6], enMenu ? 220.0f : zonas[zona].e[7]};
            VecL("fogRange", niebla, SHADER_UNIFORM_VEC2);
            Vec(hoja, "fogRange", niebla, SHADER_UNIFORM_VEC2);
        }

        if (primera && !enMenu && intro >= 3.4f && muerte < 0) {
            camX = pj.x; camY = pj.y + 1.75f; camZ = pj.z;
            cam.position = {camX, camY, camZ};
            cam.target = {camX + cx * cp * 4, camY - sp * 4, camZ + cz * cp * 4};
        }

        // que celdas quedan delante de la camara y dentro de la niebla
        std::vector<std::pair<float, const Grupo *>> visibles;
        {
            float anchoV = enMenu ? anchoRT / 2.0f : (float)anchoRT;
            Vector3 f = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
            Vector3 r = Vector3Normalize(Vector3CrossProduct(f, cam.up));
            Vector3 a = Vector3CrossProduct(r, f);
            float tv = std::tan(cam.fovy * DEG2RAD / 2), th = tv * anchoV / altoRT;
            float kh = std::sqrt(1 + th * th), kv = std::sqrt(1 + tv * tv);
            for (const Grupo &g : zonas[zona].grupos) {
                if (g.radio <= 0) continue;
                Vector3 d = Vector3Subtract({g.cx, g.cy, g.cz}, cam.position);
                float hondo = Vector3DotProduct(d, f);
                // las montanas rodean el valle: nunca se recortan por distancia
                bool montana = false;
                if (zona == 1) {
                    int i = (int)std::floor((std::atan2(g.cz, g.cx) + PI) * RAD2DEG + 0.5f) % 360;
                    montana = std::hypot(g.cx, g.cz) + g.radio * 0.5f > bordes[i];
                }
                if (hondo < -g.radio || (!montana && hondo - g.radio > (enMenu ? 220.0f : zonas[zona].e[7]))) continue;
                if (fabsf(Vector3DotProduct(d, r)) > hondo * th + g.radio * kh) continue;
                if (fabsf(Vector3DotProduct(d, a)) > hondo * tv + g.radio * kv) continue;
                visibles.push_back({hondo, &g});
            }
            // primero lo cercano: el telefono descarta antes lo que queda tapado
            std::sort(visibles.begin(), visibles.end(),
                      [](const std::pair<float, const Grupo *> &x, const std::pair<float, const Grupo *> &y) {
                          return x.first < y.first;
                      });
        }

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
            VecL("lp0", a, SHADER_UNIFORM_VEC3);
            VecL("lc0", a + 3, SHADER_UNIFORM_VEC3);
            VecL("ld0", a + 6, SHADER_UNIFORM_VEC2);
            VecL("lp1", b, SHADER_UNIFORM_VEC3);
            VecL("lc1", b + 3, SHADER_UNIFORM_VEC3);
            VecL("ld1", b + 6, SHADER_UNIFORM_VEC2);
        }

        // ---- dibujo ----
        SetShaderValue(cielo, GetShaderLocation(cielo, "t"), &T, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fuego, GetShaderLocation(fuego, "t"), &T, SHADER_UNIFORM_FLOAT);
        RenderTexture2D &destino = enMenu ? lienzoMenu : lienzo;
        BeginTextureMode(destino);
        ClearBackground(BLACK);
        BeginMode3D(cam);

        auto una = [&](const Grupo &g, const Matrix &m) {
            if (g.tipo == 4) {
                rlDisableBackfaceCulling();
                DrawMesh(g.malla, matsHoja[g.tex], m);
                rlEnableBackfaceCulling();
                return;
            }
            float sinLuz = g.tipo == 0 ? 0.0f : 1.0f;
            int t = g.tex < 0 ? (int)tex.size() : g.tex;
            bool sinHuecos = g.tipo <= 1 && (g.tex < 0 || texOpaca[g.tex]);
            if (g.tipo == 5) DrawMesh(g.malla, matFuego, m);
            else if (sinHuecos) {
                SetShaderValue(opaco, locUnlitOpaco, &sinLuz, SHADER_UNIFORM_FLOAT);
                DrawMesh(g.malla, matsOpaco[t], m);
            } else {
                SetShaderValue(lit, locUnlit, &sinLuz, SHADER_UNIFORM_FLOAT);
                DrawMesh(g.malla, mats[t], m);
            }
        };
        auto dibujar = [&](int desde, int hasta) {
            for (const Grupo &g : zonas[zona].grupos) {   // lo que no tiene celdas
                if (g.radio > 0 || g.tipo < desde || g.tipo > hasta) continue;
                bool delPersonaje = zona == 0 && g.art >= 0;
                if (!delPersonaje) una(g, MatrixIdentity());
            }
            for (const auto &v : visibles)
                if (v.second->tipo >= desde && v.second->tipo <= hasta) una(*v.second, MatrixIdentity());
            // el personaje viaja con los datos del cementerio
            bool sinCuerpo = primera && !enMenu && intro >= 3.4f && muerte < 0;
            for (const Grupo &g : zonas[0].grupos)
                if (!sinCuerpo && g.art >= 0 && g.tipo >= desde && g.tipo <= hasta) una(g, mundo[g.art]);
            if (trago > 0)
                for (const Grupo &g : jarra)
                    if (g.art >= 0 && g.art < (int)mundo.size() && g.tipo >= desde && g.tipo <= hasta) una(g, mundo[g.art]);
            for (int h = 0; h < 4; h++) {
                if (sinCuerpo && h != 0) continue;
                if (puesto[h] < 0 || puesto[h] >= (int)objetos.size()) continue;
                for (const Grupo &g : objetos[puesto[h]])
                    if (g.art >= 0 && g.art < (int)mundo.size() && g.tipo >= desde && g.tipo <= hasta) una(g, mundo[g.art]);
            }
        };
        dibujar(0, 1);          // solido
        dibujar(4, 4);          // hojas

        // ---- enemigos ----
        for (size_t i = 0; zona == 1 && i < enemigos.size(); i++) {
            const Enemigo &en = enemigos[i];
            if (enMenu || Vector3Distance(en.pos, pj) > 45) continue;
            if (Vector3DotProduct(Vector3Subtract(en.pos, cam.position), Vector3Subtract(cam.target, cam.position)) < -2) continue;
            if (en.estado == 3 && en.muerte <= 0) continue;
            const Especie &es = especies[en.clase];
            std::vector<Art> p = es.arts;
            bool cae = en.estado == 3;
            bool va = en.estado == 0 && std::hypot(pj.x - en.pos.x, pj.z - en.pos.z) > es.alcance &&
                      std::hypot(pj.x - en.pos.x, pj.z - en.pos.z) <= 35;
            if (es.huesos) {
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
            }
            float tumbo = cae ? -fminf(1.5f, (1.4f - en.muerte) * 4) : 0;
            float hunde = cae && en.muerte < 0.6f ? 0.6f - en.muerte : 0;
            float vaiven = en.estado == 2 && en.parado ? std::sin(T * 9) * 0.16f : 0;
            // los que no tienen huesos se mueven enteros: la baba salta, el fatuo flota
            float ancho_ = es.escala, alto_ = es.escala, sube = 0;
            if (en.clase == 3) {
                float k = std::sin(T * 6 + i);
                alto_ *= 1 + 0.18f * k;
                ancho_ *= 1 - 0.1f * k;
                if (va) sube = fabsf(std::sin(T * 5 + i)) * 0.45f;
            } else if (en.clase == 2) sube = 1.25f + std::sin(T * 3 + i) * 0.18f;   // flota
            else if (en.clase == 4 && va) sube = fabsf(std::sin(T * 14 + i)) * 0.08f;
            Matrix r = MatrixMultiply(MatrixScale(ancho_, alto_, ancho_), MatrixRotateZ(vaiven));
            r = MatrixMultiply(r, MatrixRotateX(tumbo));
            r = MatrixMultiply(r, MatrixRotateY(en.giro));
            r = MatrixMultiply(r, MatrixTranslate(en.pos.x, sube - hunde, en.pos.z));
            std::vector<Matrix> m(p.size());
            for (size_t k = 0; k < p.size(); k++)
                m[k] = MatrixMultiply(Local(p[k].pos, p[k].rot), p[k].padre < 0 ? r : m[p[k].padre]);
            for (const Grupo &g : es.mallas)
                if (g.tipo <= 2) una(g, m[g.art]);
            if (es.mallas.size() && en.clase == 2) {
                BeginBlendMode(BLEND_ADDITIVE);
                DrawSphere({en.pos.x, sube, en.pos.z}, 0.45f, {90, 60, 160, 90});
                EndBlendMode();
            }
        }
        for (const Botin &b : suelo) {   // brillo sobre cada objeto caido
            Color c = b.objeto % 2 ? Color{200, 210, 230, 255} : Color{190, 120, 70, 255};
            float alto = 0.45f + std::sin(T * 3) * 0.08f;
            DrawCube({b.pos.x, alto, b.pos.z}, 0.28f, 0.28f, 0.28f, c);
            DrawCube({b.pos.x, 0.03f, b.pos.z}, 0.6f, 0.04f, 0.6f, c);
        }
        if (zona == 1 && altarUsado) {
            rlDrawRenderBatchActive();
            rlDisableBackfaceCulling();
            for (int i = 0; i < 4; i++) {
                float R = 1.5f - i * 0.33f, giro = T * (i % 2 ? -1.6f : 1.1f) * (1 + i * 0.4f);
                float arco = i ? 4.8f : 6.29f;
                rlBegin(RL_TRIANGLES);
                rlColor4ub(96, 255, 144, 255);
                for (int k = 0; k < 28; k++) {
                    float a = giro + arco * k / 28, b = giro + arco * (k + 1) / 28;
                    Vector3 p1 = {std::cos(a) * (R - 0.09f), 1.7f + std::sin(a) * (R - 0.09f), -113};
                    Vector3 p2 = {std::cos(a) * (R + 0.09f), 1.7f + std::sin(a) * (R + 0.09f), -113};
                    Vector3 p3 = {std::cos(b) * (R + 0.09f), 1.7f + std::sin(b) * (R + 0.09f), -113};
                    Vector3 p4 = {std::cos(b) * (R - 0.09f), 1.7f + std::sin(b) * (R - 0.09f), -113};
                    for (const Vector3 &v : {p1, p2, p3, p1, p3, p4}) rlVertex3f(v.x, v.y, v.z);
                }
                rlEnd();
            }
            rlDrawRenderBatchActive();
            rlEnableBackfaceCulling();
            for (int i = 0; i < 10; i++)
                DrawCube({std::cos(i * 0.349f) * 1.8f, 1.7f + std::sin(i * 0.349f) * 1.8f, -113}, 0.45f, 0.4f, 0.5f, {72, 72, 96, 255});
        }
        for (const Disparo &q : disparos) {
            if (zona != 1) break;
            Color c = q.mio ? Color{120, 220, 255, 255} : Color{176, 80, 255, 255};
            DrawSphere(q.p, 0.17f, c);
            BeginBlendMode(BLEND_ADDITIVE);
            DrawSphere(q.p, 0.34f, {c.r, c.g, c.b, 80});
            EndBlendMode();
        }
        for (const Polvo &p : polvo) {
            float lado = p.t > 0.3f ? 0.1f : 0.1f * p.t / 0.3f;
            DrawCube(p.p, lado, lado, lado, p.c);
        }
        rlDrawRenderBatchActive();
        // el cielo al final: solo se calcula donde de verdad se ve
        rlDisableBackfaceCulling();
        rlDisableDepthMask();
        DrawMesh(esfera, matCielo, MatrixTranslate(camX, camY, camZ));
        rlEnableDepthMask();
        rlEnableBackfaceCulling();

        rlDisableDepthMask();
        dibujar(2, 2);          // transparente
        BeginBlendMode(BLEND_ADDITIVE);
        dibujar(5, 5);          // llamas
        EndBlendMode();
        for (const Halo &h : zonas[zona].halos) {
            const float *v = h.v;
            int t = (int)v[9];
            if (t < 0 || std::hypot(v[0] - cam.position.x, v[2] - cam.position.z) > 60) continue;
            BeginBlendMode(v[10] > 0.5f ? BLEND_ADDITIVE : BLEND_ALPHA);
            Rectangle r = {0, 0, (float)tex[t].width, (float)tex[t].height};
            DrawBillboardRec(cam, tex[t], r, {v[0], v[1], v[2]}, {v[3], v[4]},
                             {Byte(v[5]), Byte(v[6]), Byte(v[7]), Byte(v[8])});
            EndBlendMode();
        }

        // ---- estela de la espada: el mismo arco del original ----
        if (atk > 0) {
            float k = 1 - atk / golpe.dur;
            if (k > 0.38f && k < 0.75f) {
                // anillo de radio 1 a 1.9, giro YXZ como en three.js
                Matrix m = MatrixMultiply(MatrixRotateZ(PI - (k - 0.52f) * 4), MatrixRotateX(1.5708f));
                m = MatrixMultiply(m, MatrixRotateY(cara));
                m = MatrixMultiply(m, MatrixTranslate(pj.x, pj.y + 1.15f, pj.z));
                unsigned char alfa = Byte(0.8f - k);
                rlDrawRenderBatchActive();
                rlDisableBackfaceCulling();
                rlBegin(RL_TRIANGLES);
                rlColor4ub(144, 200, 255, alfa);
                for (int i = 0; i < 10; i++) {
                    float a = -2.6f + 2.1f * i / 10, b = -2.6f + 2.1f * (i + 1) / 10;
                    Vector3 p1 = Vector3Transform({std::cos(a), std::sin(a), 0}, m);
                    Vector3 p2 = Vector3Transform({std::cos(a) * 1.9f, std::sin(a) * 1.9f, 0}, m);
                    Vector3 p3 = Vector3Transform({std::cos(b) * 1.9f, std::sin(b) * 1.9f, 0}, m);
                    Vector3 p4 = Vector3Transform({std::cos(b), std::sin(b), 0}, m);
                    for (const Vector3 &v : {p1, p2, p3, p1, p3, p4}) rlVertex3f(v.x, v.y, v.z);
                }
                rlEnd();
                rlDrawRenderBatchActive();
                rlEnableBackfaceCulling();
            }
        }
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        EndMode3D();
        EndTextureMode();

        if (capa == 6) {   // el personaje, de frente, en su propio lienzo
            Camera3D c = cam;
            c.position = {pj.x + std::sin(cara + 0.35f) * 3.1f, pj.y + 1.25f, pj.z + std::cos(cara + 0.35f) * 3.1f};
            c.target = {pj.x, pj.y + 0.9f, pj.z};
            c.fovy = 40;
            BeginTextureMode(retrato);
            ClearBackground({0, 0, 0, 0});
            BeginMode3D(c);
            for (int tipo = 0; tipo <= 1; tipo++) {
                for (const Grupo &g : zonas[0].grupos)
                    if (g.art >= 0 && g.tipo == tipo) una(g, mundo[g.art]);
                for (int h = 0; h < 4; h++) {
                    if (puesto[h] < 0) continue;
                    for (const Grupo &g : objetos[puesto[h]])
                        if (g.art >= 0 && g.art < (int)mundo.size() && g.tipo == tipo) una(g, mundo[g.art]);
                }
            }
            EndMode3D();
            EndTextureMode();
        }

        BeginDrawing();
        ClearBackground(BLACK);
        {
            float ancho = (float)destino.texture.width, altoT = (float)destino.texture.height;
            Rectangle de = {0, 0, ancho, -altoT};
            Rectangle a = enMenu ? Rectangle{sw / 2, 0, sw / 2, sh} : Rectangle{0, 0, sw, sh};
            rlDrawRenderBatchActive();
            rlDisableColorBlend();
            {
                float r[2] = {ancho, altoT}, estilo = (float)aj.estilo;
                SetShaderValue(filtro, GetShaderLocation(filtro, "r"), r, SHADER_UNIFORM_VEC2);
                SetShaderValue(filtro, GetShaderLocation(filtro, "estilo"), &estilo, SHADER_UNIFORM_FLOAT);
                if (aj.estilo > 0) BeginShaderMode(filtro);
                DrawTexturePro(destino.texture, de, a, {0, 0}, 0, WHITE);
                if (aj.estilo > 0) EndShaderMode();
            }
            rlDrawRenderBatchActive();
            rlEnableColorBlend();
        }
        auto texto = [&](const char *t, float cx, float cy, float tam, Color c) {
            Vector2 m = MeasureTextEx(letra, t, tam * u, 0);
            DrawTextEx(letra, t, {cx * u - m.x / 2, cy * u - m.y / 2}, tam * u, 0, c);
        };
        auto boton = [&](float x, float y, float ancho, float alto, const char *t, bool activo, bool marcado) {
            Rectangle r = {x * u, y * u, ancho * u, alto * u};
            Color fondo = marcado ? Color{58, 42, 16, 255} : Color{22, 29, 45, 255};
            Color borde = !activo ? Color{92, 82, 66, 255} : marcado ? AMARILLO : ORO;
            DrawRectangleRounded(r, 0.3f, 6, fondo);
            DrawRectangleRoundedLinesEx(r, 0.3f, 6, 1.2f * u, borde);
            texto(t, x + ancho / 2, y + alto / 2, marcado ? 17 : 15, activo ? CREMA : Color{122, 116, 106, 255});
            return toco && activo && CheckCollisionPointRec(donde, {x, y, ancho, alto});
        };
        float W = sw / u;
        auto dibIcono = [&](int i, float x, float y, float lado, unsigned char alfa) {
            Rectangle de = {0, 0, (float)icono[i].width, (float)icono[i].height};
            DrawTexturePro(icono[i], de, {x * u, y * u, lado * u, lado * u}, {0, 0}, 0, {255, 255, 255, alfa});
        };
        // un hueco con icono, con el borde segun la rareza (gris oxidado, blanco hierro)
        auto hueco = [&](float x, float y, float lado, int obj, bool marcado) {
            Rectangle q = {x * u, y * u, lado * u, lado * u};
            Color borde = obj < 0 ? Color{52, 60, 78, 255} : obj % 2 ? Color{255, 255, 255, 255} : Color{154, 154, 154, 255};
            if (marcado) borde = {80, 160, 255, 255};
            DrawRectangleRounded(q, 0.18f, 4, {22, 29, 45, 235});
            DrawRectangleRoundedLinesEx(q, 0.18f, 4, (marcado ? 2.4f : 1.5f) * u, borde);
            if (obj >= 0) dibIcono(obj, x + lado * 0.1f, y + lado * 0.1f, lado * 0.8f, 255);
            return toco && CheckCollisionPointRec(donde, {x, y, lado, lado});
        };
        // opciones, graficos y game over (se dibujan encima de todo)
        auto capas = [&]() {
            float x = W / 2 - 150;
            if (capa == 1) {
                DrawRectangle(0, 0, (int)sw, (int)sh, {6, 9, 20, 232});
                texto("Opciones", W / 2, 30, 28, ORO);
                if (boton(x, 58, 300, 40, "Gráficos", true, false)) { capa = 2; toco = false; }
                texto(TextFormat("Música: %d%%", aj.musica * 10), W / 2, 116, 14, CREMA);
                if (boton(W / 2 - 50, 130, 44, 32, "-", true, false) && aj.musica > 0) { aj.musica--; guardar(); }
                if (boton(W / 2 + 6, 130, 44, 32, "+", true, false) && aj.musica < 10) { aj.musica++; guardar(); }
                texto(TextFormat("Sonidos: %d%%", aj.sonidos * 10), W / 2, 180, 14, CREMA);
                if (boton(W / 2 - 50, 194, 44, 32, "-", true, false) && aj.sonidos > 0) { aj.sonidos--; guardar(); PlaySound(son[S_BOTON]); }
                if (boton(W / 2 + 6, 194, 44, 32, "+", true, false) && aj.sonidos < 10) { aj.sonidos++; guardar(); PlaySound(son[S_BOTON]); }
                if (!enMenu && boton(x, 250, 300, 40, "Menú principal", true, false)) { alMenu(); toco = false; }
                if (boton(x, 300, 300, 40, "Volver", true, false)) capa = 0;
            } else if (capa == 2) {
                DrawRectangle(0, 0, (int)sw, (int)sh, {6, 9, 20, 232});
                texto("Gráficos", W / 2, 34, 28, ORO);
                texto("Resolución", W / 2, 86, 14, CREMA);
                const char *nombres[4] = {"Muy retro", "Original", "Nítida", "Alta"};
                const int valores[4] = {5, 3, 2, 1};
                for (int k = 0; k < 4; k++)
                    if (boton(W / 2 - 226 + k * 114, 102, 108, 38, nombres[k], true, aj.res == valores[k])) { aj.res = valores[k]; guardar(); }
                texto("Contador de FPS", W / 2, 176, 14, CREMA);
                if (boton(W / 2 - 112, 192, 108, 38, "Sí", true, aj.fps == 1)) { aj.fps = 1; guardar(); }
                if (boton(W / 2 + 4, 192, 108, 38, "No", true, aj.fps == 0)) { aj.fps = 0; guardar(); }
                texto("Estilo gráfico", W / 2, 248, 14, CREMA);
                if (boton(W / 2 - 170, 262, 108, 36, "PS1 retro", true, aj.estilo == 1)) { aj.estilo = 1; guardar(); }
                if (boton(W / 2 - 54, 262, 108, 36, "PS2", true, aj.estilo == 2)) { aj.estilo = 2; guardar(); }
                if (boton(W / 2 + 62, 262, 108, 36, "Sin filtro", true, aj.estilo == 0)) { aj.estilo = 0; guardar(); }
                if (boton(x, 320, 300, 42, "Volver", true, false)) capa = 1;
            } else if (capa == 7) {
                const char *nombres[6] = {"Vida +15", "Fuerza +4", "Recuperar aguante +5", "Poción inicial +1", "Más botín",
                                          "Movimiento +4%"};
                DrawRectangle(0, 0, (int)sw, (int)sh, {6, 9, 20, 240});
                texto("Altar de almas", W / 2, 30, 28, ORO);
                texto(TextFormat("Tienes %d almas. Las mejoras son permanentes.", al.almas), W / 2, 66, 14, CREMA);
                for (int k = 0; k < 6; k++) {
                    int precio = (al.nivel[k] + 1) * 20;
                    bool tope = al.nivel[k] >= 5;
                    const char *t = tope ? TextFormat("%s (máximo)", nombres[k])
                                         : TextFormat("%s, nivel %d: %d almas", nombres[k], al.nivel[k], precio);
                    if (boton(W / 2 - 190, 84 + k * 41, 380, 36, t, !tope && al.almas >= precio, false)) {
                        al.almas -= precio;
                        al.nivel[k]++;
                        guardarAlmas();
                        toco = false;
                    }
                }
                if (boton(W / 2 - 150, 330, 300, 42, "Volver", true, false)) capa = 0;
            } else if (capa == 6) {
                DrawRectangle(0, 0, (int)sw, (int)sh, {8, 11, 22, 244});
                int defensa = (puesto[1] >= 0 ? puesto[1] % 2 + 1 : 0) + (puesto[2] >= 0 ? puesto[2] % 2 + 1 : 0);
                float dano = (14 + (puesto[0] % 2 + 1) * 7 + fuerza) * DANO[Arma(puesto[0])];
                texto("Inventario", 46, 24, 16, CREMA);
                texto(TextFormat("Daño %d · Armadura %d%%", (int)dano, defensa * 4), W * 0.35f, 24, 15, CREMA);
                texto(TextFormat("Oro %d · Polvo 0", oro), W * 0.68f, 24, 15, CREMA);
                if (boton(W - 78, 8, 68, 32, "Cerrar", true, false)) capa = 0;
                // ranuras puestas: casco, pecho, arma, escudo
                const int cual[4] = {1, 2, 0, 3}, vacio[4] = {8, 10, 0, 12};
                for (int k = 0; k < 4; k++) {
                    float y = 50 + k * 45;
                    hueco(10, y, 41, puesto[cual[k]], false);
                    if (puesto[cual[k]] < 0) dibIcono(vacio[k], 15, y + 5, 31, 60);
                }
                {
                    Rectangle de = {0, 0, (float)retrato.texture.width, -(float)retrato.texture.height};
                    DrawTexturePro(retrato.texture, de, {56 * u, 60 * u, 180 * u, 230 * u}, {0, 0}, 0, WHITE);
                }
                float gx = W / 2 - 150;
                for (int k = 0; k < 24; k++) {
                    int obj = k < (int)mochila.size() ? mochila[k] : -1;
                    if (hueco(gx + (k % 6) * 44.5f, 50 + (k / 6) * 44.5f, 41, obj, obj >= 0 && k == elegido) && obj >= 0)
                        elegido = k;
                }
                float dx = gx + 6 * 44.5f + 70;
                if (elegido >= 0 && elegido < (int)mochila.size()) {
                    int obj = mochila[elegido], h = Hueco(obj);
                    texto(NOMBRE[obj], dx, 60, 14, obj % 2 ? WHITE : Color{180, 180, 180, 255});
                    dibIcono(obj, dx - 24, 76, 48, 255);
                    if (h == 0) texto(TextFormat("Daño %d", (int)((14 + (obj % 2 + 1) * 7 + fuerza) * DANO[Arma(obj)])), dx, 140, 14, CREMA);
                    else if (h == 3) texto(TextFormat("Bloquea %d%%", (int)(NIEGA[obj % 2] * 100)), dx, 140, 14, CREMA);
                    else texto(TextFormat("Armadura +%d%%", (obj % 2 + 1) * 4), dx, 140, 14, CREMA);
                    if (boton(dx - 55, 160, 110, 36, "Equipar", true, false)) {
                        int antes = puesto[h];
                        puesto[h] = obj;
                        if (antes >= 0) mochila[elegido] = antes;
                        else { mochila.erase(mochila.begin() + elegido); elegido = -1; }
                        claveGolpe = -9;
                    }
                } else texto("Toca un objeto para verlo.", dx, 60, 12, CREMA);
                texto("Barra rápida:", 52, 359, 12, CREMA);
                {
                    int visto = 0;
                    for (int k = 0; k < 6; k++) {
                        int obj = k == 0 ? puesto[0] : -1;
                        for (size_t m = 0, v = 0; k > 0 && m < mochila.size(); m++)
                            if (Hueco(mochila[m]) == 0 && (int)++v == k) obj = mochila[m];
                        (void)visto;
                        hueco(100 + k * 52, 336, 41, obj, k == 0);
                        if (obj < 0) texto(TextFormat("%d", k + 1), 120 + k * 52, 357, 20, {110, 112, 120, 255});
                    }
                }
            } else if (capa == 5) {
                const char *frases[8] = {
                    "¿Qué se te ofrece hoy, huesitos?",
                    "Fiado no hay. El último que me debía oro ahora es un perchero.",
                    "Miau... digo, buenas noches. Muy profesional todo.",
                    "Estás en los huesos. Deberías comer algo. Ah, cierto.",
                    "No me mires así, no tienes ni párpados.",
                    "Ese caballo no está en venta. Es mi contador.",
                    "¡Vendido! No acepto devoluciones.",
                    "Eso no alcanza, huesitos. ¿Buscaste entre tus costillas?"};
                float ancho = W / 2;
                DrawRectangle(0, 0, (int)(ancho * u), (int)sh, {11, 15, 28, 250});
                DrawRectangle((int)(ancho * u), 0, (int)(2 * u), (int)sh, ORO);
                texto("El gato mercader", ancho / 2, 36, 28, ORO);
                DrawRectangle((int)(8 * u), (int)(60 * u), (int)((ancho - 16) * u), (int)u, {92, 82, 66, 255});
                Rectangle globo = {8 * u, 68 * u, (ancho - 16) * u, 38 * u};
                DrawRectangleRounded(globo, 0.4f, 6, {18, 26, 46, 255});
                DrawRectangleRoundedLinesEx(globo, 0.4f, 6, 1.5f * u, ORO);
                letras += GetFrameTime() * 26;
                {
                    const char *f = frases[frase];
                    int total = (int)strlen(f), n = (int)letras < total ? (int)letras : total;
                    while (n < total && (f[n] & 0xC0) == 0x80) n++;
                    std::string parte(f, n);
                    float tam = total > 52 ? 10.5f : 13;
                    texto(parte.c_str(), ancho / 2, 87, tam, CREMA);
                }
                texto(TextFormat("Oro: %d", oro), ancho / 2, 122, 18, AMARILLO);
                float paso = (ancho - 16) / 6;
                auto ficha = [&](int col, int fila, int icn, int precio, bool activo) {
                    float x = 8 + col * paso, y = 139 + fila * 67;
                    Rectangle q = {x * u, y * u, (paso - 5) * u, 62 * u};
                    DrawRectangleRounded(q, 0.15f, 4, {12, 17, 30, 255});
                    DrawRectangleRoundedLinesEx(q, 0.15f, 4, u, activo ? ORO : Color{92, 82, 66, 255});
                    dibIcono(icn, x + (paso - 5) / 2 - 17, y + 5, 34, activo ? 255 : 100);
                    texto(TextFormat("%d", precio), x + (paso - 5) / 2, y + 50, 12, activo ? AMARILLO : Color{150, 90, 80, 255});
                    return activo && toco && CheckCollisionPointRec(donde, {x, y, paso - 5, 62});
                };
                auto pagar = [&](int precio) {
                    letras = 0;
                    if (oro < precio) { frase = 7; return false; }
                    oro -= precio;
                    frase = 6;
                    return true;
                };
                if (ficha(0, 0, 17, 20, true) && pagar(20)) pociones++;
                ficha(1, 0, 18, 40, false);
                if (ficha(2, 0, 19, 15, true) && pagar(15)) cervezas++;
                ficha(3, 0, 9, 250, false);
                ficha(4, 0, 11, 350, false);
                ficha(5, 0, 20, 5000, false);
                for (int k = 0; k < 3; k++) {
                    if (surtido[k] < 0) continue;
                    int precio = Hueco(surtido[k]) == 0 ? 70 : 40;
                    if (ficha(k, 1, surtido[k], precio, true) && mochila.size() < 24 && pagar(precio)) {
                        mochila.push_back(surtido[k]);
                        surtido[k] = -1;
                    }
                }
                float tercio = (ancho - 16) / 3;
                int costo = 25 + renovadas * 15;
                if (boton(8, 274, tercio - 5, 30, TextFormat("Renovar (%d)", costo), true, false) && pagar(costo)) {
                    renovadas++;
                    for (int k = 0; k < 3; k++) surtido[k] = GetRandomValue(0, 13);
                }
                if (boton(8 + tercio, 274, tercio - 5, 30, "Chisme", true, false)) { frase = GetRandomValue(0, 5); letras = 0; }
                if (boton(8 + 2 * tercio, 274, tercio - 5, 30, "Adiós, michi", true, false)) capa = 0;
                texto(TextFormat("Pociones %d · Cervezas %d", pociones, cervezas), ancho / 2, 326, 12, CREMA);
            } else if (capa == 4) {
                DrawRectangle(0, 0, (int)sw, (int)sh, {8, 11, 22, 238});
                texto(TextFormat("¡Nivel %d!", nivel), W / 2, 36, 28, ORO);
                texto("Elige una mejora.", W / 2, 72, 12, CREMA);
                const char *titulo[4] = {"Fuerza", "Vitalidad", "Movimiento", "Alquimia"};
                const char *detalle[4] = {"+%d de daño", "+%d de vida", "+%d de velocidad", "+%d poción"};
                const int base_[4] = {3, 20, 1, 1}, dibujo[4] = {14, 15, 16, 17};
                int elegida = -1;
                for (int k = 0; k < 3; k++) {
                    float x = W / 2 - 215 + k * 147, y = 85;
                    int m = rareza[k], t = cartas[k];
                    Color c = m == 3 ? Color{192, 96, 255, 255} : m == 2 ? Color{64, 168, 255, 255} : Color{200, 200, 200, 255};
                    Rectangle q = {x * u, y * u, 136 * u, 168 * u};
                    DrawRectangleRoundedLinesEx(q, 0.14f, 6, 7 * u, {c.r, c.g, c.b, 60});   // resplandor
                    DrawRectangleRounded(q, 0.14f, 6, {16, 21, 44, 255});
                    DrawRectangleRoundedLinesEx(q, 0.14f, 6, 2.5f * u, c);
                    texto(m == 3 ? "ÉPICO" : m == 2 ? "RARO" : "COMÚN", x + 68, y + 46, 11, c);
                    dibIcono(dibujo[t], x + 47, y + 58, 42, 255);
                    texto(titulo[t], x + 68, y + 108, 13, WHITE);
                    texto(TextFormat(detalle[t], base_[t] * m), x + 68, y + 124, 12, WHITE);
                    if (toco && CheckCollisionPointRec(donde, {x, y, 136, 168})) elegida = k;
                }
                if (elegida >= 0) {
                    int t = cartas[elegida], v = base_[t] * rareza[elegida];
                    if (t == 0) fuerza += v;
                    if (t == 1) { vidaMax += v; vida = vidaMax; }
                    if (t == 2) mov += v;
                    if (t == 3) pociones += v;
                    pendientes--;
                    capa = 0;
                    toco = false;
                }
            } else if (capa == 3) {
                DrawRectangle(0, 0, (int)sw, (int)sh, {24, 2, 4, 205});
                texto("GAME OVER", W / 2, 110, 46, {210, 50, 45, 255});
                texto("Jugador ha caído.", W / 2, 170, 16, CREMA);
                texto(TextFormat("Nivel %d, enemigos derrotados: %d.", nivel, bajas), W / 2, 194, 16, CREMA);
                if (boton(W / 2 - 150, 250, 300, 46, "Volver a levantarse", true, true)) { empezar(); toco = false; }
                if (boton(W / 2 - 150, 304, 300, 40, "Menú principal", true, false)) alMenu();
            }
        };
        if (enMenu) {
            float m = W / 2;
            DrawRectangle(0, 0, (int)(sw / 2), (int)sh, {7, 10, 25, 255});
            DrawRectangle((int)(sw / 2) - (int)u, 0, (int)u, (int)sh, ORO);
            if (capa == 0) {
                texto("El valle del Rey Hueco", m / 2, 24, 25, AMARILLO);
                texto("Jugar", 34, 52, 16, AMARILLO);
                bool seguir = boton(10, 64, m - 20, 38,
                                    hayPartida ? TextFormat("Continuar (nivel %d)", salvada.nivel) : "Continuar (sin partidas guardadas)",
                                    hayPartida, false);
                bool nueva = boton(10, 106, m - 20, 38, "Nueva partida", true, true);
                boton(10, 148, m - 20, 38, "Partida + (termina el juego)", false, false);
                boton(10, 190, m - 20, 38, "Multijugador", false, false);
                texto("Más", 28, 242, 16, AMARILLO);
                boton(10, 254, m - 20, 38, "Personaje y clase", false, false);
                if (boton(10, 296, m - 20, 38, TextFormat("Mejoras (%d almas)", al.almas), true, false)) { capa = 7; toco = false; }
                if (boton(10, 338, m - 20, 38, "Opciones", true, false)) { capa = 1; toco = false; }
                if (nueva) { empezar(); toco = false; }
                if (seguir) { continuar(); toco = false; }
            }
            if (aj.fps) DrawFPS((int)sw - 120, GetScreenHeight() - 40);
            capas();
            EndDrawing();
            continue;
        }
        if (intro < 3.4f || muerte >= 0) {   // durante las animaciones no hay botones
            if (intro < 3.4f) texto("Toca para saltar", W / 2, 372, 13, CREMA);
            capas();
            EndDrawing();
            continue;
        }
        for (const Enemigo &en : enemigos) {
            if (zona != 1) break;
            if (en.estado == 3 || Vector3Distance(en.pos, pj) > 16) continue;
            const Especie &es = especies[en.clase];
            Vector3 alto = {en.pos.x, es.huesos ? 2.3f * es.escala : 1.8f, en.pos.z};
            Vector3 hacia = Vector3Subtract(alto, cam.position);
            if (Vector3DotProduct(hacia, Vector3Subtract(cam.target, cam.position)) <= 0) continue;
            Vector2 p = GetWorldToScreen(alto, cam);
            int ancho = (int)(56 * u), grueso = (int)(5 * u);
            DrawRectangle((int)p.x - ancho / 2, (int)p.y, ancho, grueso, BLACK);
            DrawRectangle((int)p.x - ancho / 2, (int)p.y, (int)(ancho * fmaxf(0, en.hp / es.vida)), grueso, RED);
        }
        auto pegar = [&](const Imagen &im, float x, float y, float parte) {
            Rectangle de = {0, 0, im.t.width * parte, (float)im.t.height};
            Rectangle a = {x, y, im.w * u * parte, im.h * u};
            DrawTexturePro(im.t, de, a, {0, 0}, 0, WHITE);
        };
        pegar(ui[1], ui[1].x * u, ui[1].y * u, 1);
        pegar(ui[2], ui[2].x * u, ui[2].y * u, vida / vidaMax);
        pegar(ui[3], ui[3].x * u, ui[3].y * u, 1);
        pegar(ui[4], ui[4].x * u, ui[4].y * u, energia / 100);
        for (int b = 0; b < 5; b++)
            pegar(botones[b], centro[b].x - botones[b].w * u / 2, centro[b].y - botones[b].h * u / 2, 1);
        {
            Texture2D t = imgPocion[0];
            Rectangle de = {0, 0, (float)t.width, (float)t.height};
            Rectangle a = {centroPocion.x - cajaPocion[2] * u / 2, centroPocion.y - cajaPocion[3] * u / 2,
                           cajaPocion[2] * u, cajaPocion[3] * u};
            DrawTexturePro(t, de, a, {0, 0}, 0, WHITE);
            Vector2 c = {centroPocion.x + a.width * 0.21f, centroPocion.y - a.height * 0.21f};
            DrawCircleV(c, a.width * 0.16f, CREMA);
            DrawCircleV(c, a.width * 0.14f, {176, 22, 34, 255});
            texto(TextFormat("%d", pociones), c.x / u, c.y / u, 13, CREMA);
        }
        boton(W - 100, 8, 90, 32, "Opciones", true, false);
        boton(W - 198, 8, 90, 32, "Guardar", true, false);
        boton(W - 296, 8, 90, 32, "Mochila", true, false);
        boton(W - 394, 8, 90, 32, "Vista", true, primera);
        {   // minimapa del original: 130 px, gira con la camara
            Vector2 c = {75 * u, 117 * u};
            float radio = 63.4f * u, esc = 130.0f / 160.0f, E = 80.0f / 60.0f;
            float gc = -std::cos(yaw), gs = -std::sin(yaw);
            DrawCircleV(c, radio, {7, 11, 28, 153});
            DrawRing(c, radio - 2.4f * u, radio, 0, 360, 64, {200, 168, 106, 255});
            for (const Enemigo &en : enemigos) {
                if (zona != 1) break;
                if (en.estado == 3 || en.hp <= 0) continue;
                float dx = (en.pos.x - pj.x) * E, dz = (en.pos.z - pj.z) * E;
                float a = dx * gc - dz * gs, b = dx * gs + dz * gc;
                if (std::hypot(a, b) > 73) continue;
                DrawCircleV({c.x + a * esc * u, c.y + b * esc * u}, 3.5f * esc * u, {255, 56, 48, 255});
            }
            {   // estrella: el porton en el cementerio, el altar en el valle
                float ox = zona == 0 ? cemX + 21 : 0, oz = zona == 0 ? cemZ : -108;
                float dx = (ox - pj.x) * E, dz = (oz - pj.z) * E;
                float a = dx * gc - dz * gs, b = dx * gs + dz * gc, d = std::hypot(a, b);
                if (d > 66) { a *= 66 / d; b *= 66 / d; }
                texto("*", (c.x + a * esc * u) / u, (c.y + b * esc * u) / u + 3, 22, AMARILLO);
            }
            float k = esc * u;
            DrawTriangle({c.x, c.y - 9 * k}, {c.x - 6 * k, c.y + 7 * k}, {c.x + 6 * k, c.y + 7 * k}, WHITE);
        }
        {   // barra de experiencia con el nivel
            float cx = W / 2, y = 325, ancho = 312;
            float parte = Clamp(xp / (30.0f + nivel * 30), 0, 1);
            DrawRectangleRounded({(cx - ancho / 2) * u, y * u, ancho * u, 6 * u}, 1, 6, {10, 12, 24, 200});
            if (parte > 0) DrawRectangleRounded({(cx - ancho / 2) * u, y * u, ancho * parte * u, 6 * u}, 1, 6, ORO);
            DrawCircleV({cx * u, (y + 1) * u}, 11 * u, {22, 29, 45, 255});
            DrawRing({cx * u, (y + 1) * u}, 9.8f * u, 11 * u, 0, 360, 32, ORO);
            texto(TextFormat("%d", nivel), cx, y + 1, 13, CREMA);
        }
        texto(TextFormat("Oro: %d", oro), 75, 192, 14, AMARILLO);
        if (llave) texto("Llave", 75, 210, 14, AMARILLO);
        if (capa == 0) {
            texto("Bosque encantado: derrota enemigos hasta conseguir la llave", W / 2, 56, 14, CREMA);
            // mira en el centro de la pantalla
            Vector2 c = {sw / 2, sh / 2};
            DrawRing(c, 6.5f * u, 8 * u, 0, 360, 32, WHITE);
            DrawCircleV(c, 1.8f * u, WHITE);
            for (int k = 0; k < 4; k++) {
                float dx = k == 0 ? 1.0f : k == 1 ? -1.0f : 0.0f, dy = k == 2 ? 1.0f : k == 3 ? -1.0f : 0.0f;
                DrawLineEx({c.x + dx * 8 * u, c.y + dy * 8 * u}, {c.x + dx * 13 * u, c.y + dy * 13 * u}, 2 * u, WHITE);
            }
            if (!primera) {   // nombre sobre el personaje
                Vector3 alto = {pj.x, pj.y + 2.25f, pj.z};
                if (Vector3DotProduct(Vector3Subtract(alto, cam.position), Vector3Subtract(cam.target, cam.position)) > 0) {
                    Vector2 p = GetWorldToScreen(alto, cam);
                    if (p.y / u > 70) {
                        DrawRectangleRounded({p.x - 32 * u, p.y - 10 * u, 64 * u, 20 * u}, 0.6f, 4, {7, 11, 28, 150});
                        texto("Jugador", p.x / u, p.y / u, 12, AMARILLO);
                    }
                }
            }
        }
        cartel -= GetFrameTime();
        if (cartel > 0) texto(aviso2, W / 2, 80, 16, AMARILLO);
        {   // botones flotantes sobre el objeto, como las etiquetas del original
            marcaGato = marcaTronco = marcaPie = {0, 0, 0, 0};
            auto etiqueta = [&](Vector3 sitio, const char *t, float subir) {
                Vector3 hacia = Vector3Subtract(sitio, cam.position);
                if (Vector3DotProduct(hacia, Vector3Subtract(cam.target, cam.position)) <= 0) return Rectangle{0, 0, 0, 0};
                Vector2 p = GetWorldToScreen(sitio, cam);
                float ancho = MeasureTextEx(letra, t, 15 * u, 0).x / u + 26;
                float x = Clamp(p.x / u - ancho / 2, 6, W - ancho - 6), y = Clamp(p.y / u - 36 - subir, 50, 300);
                boton(x, y, ancho, 34, t, true, false);
                return Rectangle{x * u, y * u, ancho * u, 34 * u};
            };
            if (zona == 1 && capa == 0) {
                if (!sentado && std::hypot(pj.x + 9.6f, pj.z + 3.7f) < 3.5f)
                    marcaGato = etiqueta({-9.6f, 1.9f, -3.7f}, "Hablar con el gato", 0);
                bool junto = std::hypot(fmaxf(0, fabsf(pj.x + 8) - 1), pj.z + 2.3f) < 1.3f;
                if (sentado) {
                    if (trago <= 0) marcaTronco = etiqueta({pj.x, 2.1f, pj.z}, TextFormat("Beber cerveza (%d)", cervezas), 0);
                    marcaPie = etiqueta({pj.x, 2.1f, pj.z}, "Levantarse", 40);
                } else if (junto)
                    marcaTronco = etiqueta({-8, 0.9f, -2.3f}, "Sentarse en el tronco", 0);
            }
            if (capa == 0) {   // barra rapida de 6 huecos
                for (int h = 0; h < 6; h++) {
                    int obj = h == 0 ? puesto[0] : -1;
                    for (size_t m = 0, v = 0; h > 0 && m < mochila.size(); m++)
                        if (Hueco(mochila[m]) == 0 && (int)++v == h) obj = mochila[m];
                    hueco(W / 2 - 153 + h * 51, 339, 46, obj, h == 0);
                }
            }
        }
        guardado -= GetFrameTime();
        if (guardado > 0) texto("Partida guardada", W / 2, 102, 15, AMARILLO);
        if (pendientes > 0 && capa == 0 && atk <= 0) {
            capa = 4;
            apretado = false;
            int fuera = GetRandomValue(0, 3), n = 0;
            for (int t = 0; t < 4; t++)
                if (t != fuera) cartas[n++] = t;
            std::swap(cartas[0], cartas[GetRandomValue(0, 2)]);
            for (int k = 0; k < 3; k++) {
                int q = GetRandomValue(0, 99);
                rareza[k] = q < 8 ? 3 : q < 30 ? 2 : 1;
            }
        }
        if (aj.fps) DrawFPS(40, GetScreenHeight() - 40);
        capas();
        EndDrawing();
    }

    UnloadRenderTexture(lienzo);
    UnloadRenderTexture(lienzoMenu);
    UnloadMusicStream(musicaMenu);
    UnloadSound(golpeSuelo);
    UnloadRenderTexture(retrato);
    UnloadFont(letra);
    for (Sound &x : son) UnloadSound(x);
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
