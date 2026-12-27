// Motor de luz por pixel (en CPU). Combina normales, rugosidad, oclusion ambiental, sombras suaves,
// dispersion subsuperficial, reflejos planos en el piso, borde de Fresnel y niebla de ruido procedural.
#pragma once
#include "canvas.h"
#include <memory>

struct Vec { float x = 0, y = 0, z = 0; };

struct Texel {  // color + material, listo para iluminar
    u32 color = 0;
    int8_t nx = 0, ny = 0, nz = 127;
    uint8_t height = 0, rough = 255, ao = 255, sss = 0, emis = 0, metal = 0, sun = 255;
};
struct Texture {
    int w = 0, h = 0;
    std::vector<Texel> px;
    std::vector<uint8_t> softNear, softFar;  // silueta desenfocada, para sombras sobre el piso
    const Texel* at(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h ? &px[size_t(y) * w + x] : nullptr; }
    bool load(const std::string& dir, const std::string& name, bool silhouette = false);
};

enum class Ground { Cobble, Dungeon, Marble, Wood, Forest };
struct Floor {
    int w = 0;
    std::vector<Texel> px;
    void bake(Ground g, int worldWidth, float zoom = 1);  // zoom 2 = visto de cerca
};

struct Torch { float x, y, radius, power; Vec color; bool flame; };
struct Mood {  // ambiente de cada escenario
    Vec skyAmbient, groundAmbient, sunDir, sunColor, rimColor, mistColor;
    float mist = 0;
    float shadowSkew = 0, shadowLength = 1.5f;  // sombra direccional en el piso
    bool outdoors = false;
    std::vector<Torch> torches;
};

struct Actor {
    const Texture* tex;
    int sx, sy, w, h, x, y;  // recorte y posicion en pantalla
    int feet;                // fila donde toca el piso
    bool flip = false;
    int flash = 0;
    int blob = 18;           // ancho de la sombra de contacto bajo los pies (0 = sin sombra)
};

class Renderer {
public:
    static constexpr int BASE = 174;                  // fila donde la pared toca el piso
    static constexpr int ROWS = Canvas::H - BASE;     // filas de piso
    static constexpr int VIEWS = 6;
    int view = 0;  // 0 normal; 1..5 muestran cada mapa por separado (F2)
    static const char* viewName(int v);

    Renderer();
    // behind: capas sin iluminar (cielo, montanas); wall: escenario; camX: camara; bottom: ultima fila a calcular
    void render(Canvas& c, const Mood& m, const std::vector<std::pair<const Image*, int>>& behind, const Texture& wall,
                const Floor& floor, float camX, const std::vector<Actor>& actors, int time, int bottom);

private:
    struct Lit { std::vector<Vec> color; std::vector<uint8_t> alpha; };
    Vec shade(const Texel& t, Vec n, Vec pos, Vec eye, float sunLight, float ambientScale, bool rim, const Mood& m) const;
    void drawTorches(const Mood& m, int time);
    float cloud(float x, float y) const;
    static float floorRate(int row) { return 1 + (row - 12) * .006f; }

    std::vector<Vec> wallLit, out;
    std::vector<float> shadow, flicker;
    std::vector<uint8_t> noiseTex;
    std::vector<Lit> lit;
    float linear[256];
};
