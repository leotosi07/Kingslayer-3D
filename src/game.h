// Pantallas, animaciones e interfaz. Game::tick avanza y dibuja 1/60 de segundo.
#pragma once
#include "canvas.h"
#include "logic.h"
#include "music.h"
#include "render.h"

struct Input {
    bool hit[256] = {}, down[256] = {};
    int mx = -1, my = -1;
    bool click = false, moved = false;
    std::string text;
};

enum class Scene { Title, Name, Intro, Town, Store, Dungeon, Battle, Egg, Lose, Win, Forest };

class Game {
public:
    Game(const std::string& assetDir, const std::string& savePath, unsigned seed);
    std::string error;  // vacio si todos los sprites cargaron
    void tick(const Input& in, Canvas& c);
    bool quit = false;
    State st;
    Scene scene = Scene::Title;

private:
    enum class Overlay { None, Pause, Save, Load, Journal };
    enum class Phase { Menu, HeroDrinks, EnemyAttack, EnemyCast, HeroAttack, Poison, EnemyDies, Victory, HeroDies };
    struct Particle { double x, y, vx, vy, g; int life; u32 color; };
    struct Popup { double x, y; std::string s; u32 color; int t; };
    struct Spot { double x; std::string label; int action; };

    Image sky, hills, forestFar, icons, logo, portraits, relicIcons;
    Texture folk[3], props;  // vecinos (en el orden de Quest) y objetos del mundo
    Texture town, store, counter, dungeon, battleDungeon, battleThrone, shopkeeper, forest, battleForest, battleDen;
    Texture heroes[4], enemies[ENEMIES.size()];         // grandes: combate y tienda. Cada arma trae su armadura
    Texture heroesSmall[4], enemiesSmall[ENEMIES.size()];  // chicos: caminando por el mundo
    Floor street, crypt, boards, cryptNear, marbleNear, woods, woodsNear;
    Renderer renderer;
    std::vector<Actor> cast;  // personajes de este cuadro, de atras hacia adelante
    std::string savePath;
    Rng rng, fx;
    std::vector<Save> saves;

    const Input* in = nullptr;
    Canvas* c = nullptr;
    int time = 0, sel = 0, fade = 0, fadeDir = 0;
    Scene next = Scene::Title, from = Scene::Title;

    std::string msg, toast;
    int msgT = 0, toastT = 0, page = 0;
    Overlay overlay = Overlay::None;
    int confirmSlot = -1;
    std::string nameBuf, nameError;

    double hx = 160, cam = 0, walkTo = -1;
    int walkAction = -1;
    bool left = false, walking = false, introTown = false, woke = false;

    Fight fight;
    Round round;
    Phase phase = Phase::Menu;
    int pt = 0, hpShown = 100, enemyShown = 0, shake = 0, enemyId = 0;
    int forestSpot = -1;      // pelea del bosque en curso (-1 = mazmorra o castillo)
    bool rested = false;      // la fogata se usa una vez por viaje
    int seen = 0;             // intenciones que el jugador ya vio explicadas
    std::vector<Particle> parts;
    std::vector<Popup> popups;

    std::array<int, 10> numbers{};
    int guess = 0, reveal = -1;
    bool eggDone = false, eggWin = false;

    void go(Scene s);
    void enter(Scene s);
    void say(const std::string& s) { msg = s; msgT = 0; }
    void notify(const std::string& s) { toast = s; toastT = 150; }
    void newGame();

    bool key(int k) const { return in->hit[k]; }
    bool accept() const { return key(VK_RETURN) || key(VK_SPACE) || key('E'); }
    bool over(int x, int y, int w, int h) const { return in->mx >= x && in->my >= y && in->mx < x + w && in->my < y + h; }
    int menu(const std::vector<std::string>& o, int x, int y, int w, int h, int gap, bool vertical, bool enabled = true, int dim = 0);
    int row(const std::vector<std::string>& o, bool enabled = true) { return menu(o, 9, 249, 150, 17, 6, false, enabled); }

    void titleScene(); void nameScene(); void introScene(); void townScene(); void storeScene(); void dungeonScene();
    void battleScene(); void eggScene(); void loseScene(); void winScene(); void forestScene();
    void pauseOverlay(); void slotsOverlay(); void journalOverlay();

    int talk = -1;            // vecino con el que se habla (Quest) o -1
    bool paid = false;        // en esta charla se cobro la mision
    std::string speech;
    void startTalk(int quest);
    void talkBox();
    void prop(int frame, double x, bool flip = false);
    void bubble(int quest, double x, int y);   // ! = tiene un pedido, ? = se puede cobrar
    void takeChest(int chest);
    void chestSpot(std::vector<Spot>& spots, int chest, double x, int action);
    bool levelChoice();

    int walk(double minX, double maxX, const std::vector<Spot>& spots);
    void setPhase(Phase p) { phase = p; pt = 0; sel = 0; }
    void beginFight(int enemy, int spot) { enemyId = enemy; forestSpot = spot; go(Scene::Battle); }
    void beginRound(Act a);
    void enemyTurn();
    void heroTurn();
    void settle();
    void endRound();
    void battleInfo();
    void battleStage(int heroFrame, double heroX, int heroFlash, int enemyFrame, double enemyX, int enemyFlash);
    int upgraded = 0;  // cuadros que faltan del brillo al estrenar equipo

    Track zoneMusic() const;
    void walker(const Texture& s, bool moving, double x, bool flip);
    void fighter(const Texture& s, int frame, double x, bool flip, int flash = 0);
    void drawTown(double camX, int bottom);
    void drawInside(const Texture& wall, const Floor& floor, const Mood& m, double camX);
    void drawForest(const Texture& wall, const Floor& floor, const Mood& m, double camX, int farOff);
    Mood dungeonMood(double camX) const;
    Mood forestMood(double camX) const;
    void burst(double x, double y, u32 color, int n, double power);
    void drawParticles();
    void drawPopups();
    void panel();
    void hud();
};
