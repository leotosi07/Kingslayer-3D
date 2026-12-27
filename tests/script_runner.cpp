// Juega el juego real sin ventana, siguiendo un guion, y guarda capturas PNG.
// Uso: script_runner <assets> <guion.txt> <carpeta de salida>
#include "../src/game.h"
#include "../src/sound.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

static int code(const std::string& s) {
    if (s == "enter") return VK_RETURN;
    if (s == "esc") return VK_ESCAPE;
    if (s == "left") return VK_LEFT;
    if (s == "right") return VK_RIGHT;
    if (s == "up") return VK_UP;
    if (s == "down") return VK_DOWN;
    if (s == "f2") return VK_F2;
    return s[0];
}

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    imagingStart();
    int bad = 0;
    {
        Canvas canvas;
        std::string out = argv[3];
        std::remove((out + "/saves.txt").c_str());
        Game g(argv[1], out + "/saves.txt", 7);
        if (!g.error.empty()) { printf("faltan sprites: %s\n", g.error.c_str()); return 1; }
        std::ifstream f(argv[2]);
        LARGE_INTEGER freq, t0, t1;
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&t0);
        long ticks = 0;
        std::string line;
        auto tick = [&](const Input& in) { g.tick(in, canvas); ticks++; };
        while (std::getline(f, line)) {
            std::istringstream s(line);
            std::string op, a;
            int n = 0;
            if (!(s >> op) || op[0] == '#') continue;  // # = comentario
            Input in;
            if (op == "wait") { s >> n; while (n-- > 0) tick(in); }
            else if (op == "key") { s >> a; in.hit[code(a)] = true; tick(in); }
            else if (op == "hold") { s >> a >> n; in.down[code(a)] = true; while (n-- > 0) tick(in); }
            else if (op == "fight") {  // ataca hasta salir de la pelea; en cada nivel elige la primera mejora
                Input hit;
                hit.hit['1'] = true;
                for (n = 0; n < 60 && (g.scene == Scene::Battle || n == 0); n++) { tick(hit); for (int i = 0; i < 150; i++) tick(in); }
                if (g.scene == Scene::Battle) { printf("FALLO: la pelea no termina\n"); bad++; }
            }
            else if (op == "win") {  // ataca hasta vencer y se queda en la pantalla de victoria
                Input hit;
                hit.hit['1'] = true;
                for (int xp = g.st.xp, i = 0; g.st.xp == xp && g.scene == Scene::Battle && i < 6000; i++) tick(i % 10 ? in : hit);
                if (g.scene != Scene::Battle) { printf("FALLO: no se gano la pelea\n"); bad++; }
            }
            else if (op == "type") { s >> in.text; tick(in); }
            else if (op == "click") { s >> in.mx >> in.my; in.click = in.moved = true; tick(in); }
            else if (op == "set" && line.find(" quests ") != std::string::npos) { s >> a >> n; g.st.quests.fill(QuestState(n)); }
            else if (op == "set") { s >> a >> n; (a == "gold" ? g.st.gold : a == "xp" ? g.st.xp : a == "hp" ? g.st.hp : a == "potions" ? g.st.potions : a == "forest" ? g.st.forest : a == "strength" ? g.st.strength : a == "vitality" ? g.st.vitality : a == "chests" ? g.st.chests : a == "relics" ? g.st.relics : a == "caps" ? g.st.caps : a == "horse" ? g.st.horse : a == "soldiers" ? g.st.soldiers : g.st.weapon) = n; }
            else if (op == "shot") { s >> a; savePng(out + "/" + a + ".png", canvas.copy()); }
            else if (op == "expect") { s >> n; if (int(g.scene) != n) { printf("FALLO '%s': escena %d\n", line.c_str(), int(g.scene)); bad++; } }
            else if (op == "music") { s >> a; if (a != trackName(currentMusic())) { printf("FALLO '%s': suena %s\n", line.c_str(), trackName(currentMusic())); bad++; } }
            else if (op == "quests") {  // quests <estado de cada mision, 0 a 2> <reliquias> <cofres>
                std::string want, have; s >> want >> a >> n;
                for (QuestState q : g.st.quests) have += char('0' + int(q));
                if (want != have || std::stoi(a) != g.st.relics || n != g.st.chests) { printf("FALLO '%s': misiones %s reliquias %d cofres %d hongos %d\n", line.c_str(), have.c_str(), g.st.relics, g.st.chests, g.st.caps); bad++; }
            }
            else if (op == "state") printf("escena %d hp %d/%d oro %d xp %d nivel %d arma %d pociones %d bosque %d\n", int(g.scene), g.st.hp, g.st.maxHp(), g.st.gold, g.st.xp, g.st.level(), g.st.weapon, g.st.potions, g.st.forest);
            else { printf("orden desconocida: %s\n", op.c_str()); bad++; }
        }
        QueryPerformanceCounter(&t1);
        printf("%.2f ms por cuadro (limite para 60 fps: 16.67)\n", 1000.0 * double(t1.QuadPart - t0.QuadPart) / double(freq.QuadPart) / double(std::max(1L, ticks)));
    }
    imagingStop();
    printf(bad ? "%d errores\n" : "Guion completo sin errores\n", bad);
    return bad != 0;
}
