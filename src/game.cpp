#include "game.h"
#include "sound.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <thread>

static constexpr int BW = 224, BH = 192, SW = 112, SH = 96;  // cuadro grande y chico; se apoyan en (mitad, alto*11/12)
static constexpr int FEET = 186, NEAR_FEET = 203, PANEL = 222;
static constexpr u32 CREAM = 0xFFF6EFD5, GOLDC = 0xFFFFD76A, DIM = 0xFF9C93B8, INK = 0xFF120D1C, REDC = 0xFFFF6A5A, GREEN = 0xFF8BE08A;
enum Frame { IDLE = 0, WALK = 6, ATTACK = 6, HURT = 13, DODGE = 15, DEATH = 18, DEAD = 22 };  // WALK solo en las hojas chicas
static const char* ARMOR[4] = {"cloth tunic", "leather armor", "chain and steel", "royal plate"};

static const char* INTRO[3] = {
    "In the quiet twilight, a figure emerges from the depths of the ancient forest, his youthful face illuminated by the gentle glow of the setting sun. As he steps onto the outskirts of Camelot, the air thickens with an eerie stillness, contrasting sharply with the vibrant tales of this once-thriving kingdom.",
    "The young warrior's armor, adorned with symbols of valor and heritage, catches the fading light, hinting at the lineage of knights and heroes that came before him. Ahead, the silhouette of Camelot rises against the darkening sky, its majestic spires now casting long shadows over the quiet town below.",
    "You arrive in a town called Camelot, where you can only see a small store, ruined houses, and a huge castle. You can feel an evil energy emanating from it. You start investigating and find out that King Arthur has gone mad. He killed his closest friend Merlin and has the entire population terrified."};

Game::Game(const std::string& dir, const std::string& save, unsigned seed) : savePath(save), rng(seed), fx(seed + 1) {
    const std::pair<const char*, Image*> flat[] = {{"sky", &sky}, {"hills", &hills}, {"icons", &icons}, {"logo", &logo}};
    for (auto& [name, img] : flat) if (!loadPng(dir + "/" + name + ".png", *img)) error += std::string(name) + " ";
    const std::pair<const char*, Texture*> lit[] = {
        {"town", &town}, {"store", &store}, {"counter", &counter}, {"dungeon", &dungeon}, {"battle_dungeon", &battleDungeon},
        {"battle_throne", &battleThrone}, {"shopkeeper", &shopkeeper}, {"hero_rod", &heroes[0]}, {"hero_dagger", &heroes[1]},
        {"hero_axe", &heroes[2]}, {"hero_sword", &heroes[3]}, {"skeleton", &enemies[0]}, {"soldier", &enemies[1]}, {"king", &enemies[2]},
        {"hero_rod_small", &heroesSmall[0]}, {"hero_dagger_small", &heroesSmall[1]}, {"hero_axe_small", &heroesSmall[2]},
        {"hero_sword_small", &heroesSmall[3]}, {"skeleton_small", &enemiesSmall[0]}, {"soldier_small", &enemiesSmall[1]}};
    for (auto& [name, tex] : lit) if (!tex->load(dir, name, tex == &town)) error += std::string(name) + " ";
    if (!error.empty()) return;
    // Los pisos se generan con ruido; en paralelo para que el juego abra rapido.
    std::thread a([&] { street.bake(Ground::Cobble, town.w); }), b([&] { crypt.bake(Ground::Dungeon, dungeon.w); }),
        d([&] { marbleNear.bake(Ground::Marble, battleThrone.w, 2); }), e([&] { cryptNear.bake(Ground::Dungeon, battleDungeon.w, 2); });
    boards.bake(Ground::Wood, store.w, 1.6f);
    a.join(); b.join(); d.join(); e.join();
    saves = readSaves(savePath);
}

// ------------------------------------------------------------ flujo general
void Game::go(Scene s) {
    if (fadeDir) return;
    next = s;
    fadeDir = 1;
}

void Game::newGame() {
    std::string n = st.name;
    st = State{};
    st.name = n;
    hpShown = st.hp;
}

void Game::enter(Scene s) {
    from = scene;
    scene = s;
    sel = 0; page = 0; walkTo = -1; walkAction = -1; walking = false; shake = 0;
    parts.clear(); popups.clear();
    if (s != Scene::Lose && s != Scene::Win) hpShown = st.hp;
    switch (s) {
    case Scene::Name: nameBuf.clear(); nameError.clear(); break;
    case Scene::Town:
        introTown = from == Scene::Intro || from == Scene::Win || from == Scene::Lose;
        hx = from == Scene::Store ? 267 : from == Scene::Intro || from == Scene::Win || from == Scene::Lose ? 120 : from == Scene::Battle && enemyId == KING_ID ? 1000 : 745;
        left = false;
        say(introTown ? "The path from the forest ends here. The store may have something better than your rod."
                      : "You are in the town entrance. You see a sign that says \"Store.\"");
        break;
    case Scene::Store: upgraded = 0; say("You enter the store."); break;
    case Scene::Dungeon: hx = 80; left = false; say("You enter the dungeon. You see some enemies."); break;
    case Scene::Battle:
        fight = startFight(enemyId);
        enemyShown = fight.enemyHp;
        setPhase(Phase::Menu);
        say("You are fighting an enemy.");
        break;
    case Scene::Egg:
        reveal = -1; eggDone = false;
        say("Pick a number.");
        break;
    case Scene::Lose: play(Sfx::Lose); break;
    case Scene::Win: play(Sfx::Win); break;
    default: break;
    }
}

Track Game::zoneMusic() const {
    switch (scene) {
    case Scene::Town: return Track::Town;
    case Scene::Store: return Track::Store;
    case Scene::Dungeon: return Track::Dungeon;
    case Scene::Battle:
        if (phase == Phase::HeroDies || (phase == Phase::EnemyDies && enemyId == KING_ID)) return Track::None;
        if (phase == Phase::Victory) return enemyId == KING_ID ? Track::None : Track::Dungeon;
        return enemyId == KING_ID ? Track::King : Track::Battle;
    case Scene::Egg: return Track::Secret;
    case Scene::Win: return Track::Win;
    case Scene::Lose: return Track::Lose;
    default: return Track::Title;  // titulo, nombre e historia
    }
}

void Game::tick(const Input& input, Canvas& canvas) {
    static const Input none;
    in = fadeDir ? &none : &input;
    c = &canvas;
    time++; msgT++;
    if (shake) shake--;
    if (input.hit['M'] && scene != Scene::Name) notify(cycleSound());

    if (input.hit[VK_F2]) { renderer.view = (renderer.view + 1) % Renderer::VIEWS; notify(Renderer::viewName(renderer.view)); }

    // Con un menu encima, la escena se sigue dibujando pero no recibe teclas.
    Overlay shown = overlay;
    const Input* real = in;
    if (shown != Overlay::None) in = &none;
    int keepSel = sel;
    switch (scene) {
    case Scene::Title: titleScene(); break;
    case Scene::Name: nameScene(); break;
    case Scene::Intro: introScene(); break;
    case Scene::Town: townScene(); break;
    case Scene::Store: storeScene(); break;
    case Scene::Dungeon: dungeonScene(); break;
    case Scene::Battle: battleScene(); break;
    case Scene::Egg: eggScene(); break;
    case Scene::Lose: loseScene(); break;
    case Scene::Win: winScene(); break;
    }
    in = real;
    if (shown != Overlay::None) {
        sel = keepSel;
        c->rect(0, 0, Canvas::W, Canvas::H, INK, 150);
        if (shown == Overlay::Pause) pauseOverlay(); else slotsOverlay();
    }

    if (toastT) {
        toastT--;
        int w = c->textWidth(toast, Canvas::Bold) + 24, y = std::min(0, toastT - 14) + std::min(0, 14 - (150 - toastT)) + 46;
        c->frame((Canvas::W - w) / 2, y, w, 20, 0xFF2A1C40, GOLDC);
        c->text(Canvas::W / 2, y + 4, toast, CREAM, Canvas::Bold, 1);
    }
    if (fadeDir) {
        fade += fadeDir;
        if (fade >= 16) { enter(next); fadeDir = -1; }
        if (fade <= 0) fadeDir = 0;
    }
    music(zoneMusic(), overlay != Overlay::None);
    if (fade > 0) c->rect(0, 0, Canvas::W, Canvas::H, INK, std::min(255, fade * 16));
}

// ------------------------------------------------------------ piezas de interfaz
int Game::menu(const std::vector<std::string>& o, int x, int y, int w, int h, int gap, bool vertical, bool enabled) {
    int n = int(o.size()), chosen = -1;
    sel = std::clamp(sel, 0, n - 1);
    if (enabled) {
        int d = (key(vertical ? VK_DOWN : VK_RIGHT) || key(vertical ? 'S' : 'D')) - (key(vertical ? VK_UP : VK_LEFT) || key(vertical ? 'W' : 'A'));
        if (d) { sel = (sel + d + n) % n; play(Sfx::Select); }
        if (accept()) chosen = sel;
        for (int i = 0; i < n && i < 9; i++) if (key('1' + i)) chosen = sel = i;
    }
    for (int i = 0; i < n; i++) {
        int bx = vertical ? x : x + i * (w + gap), by = vertical ? y + i * (h + gap) : y;
        if (enabled && over(bx, by, w, h)) {
            if (in->moved) sel = i;
            if (in->click) chosen = sel = i;
        }
        bool on = enabled && i == sel;
        c->frame(bx, by, w, h, on ? 0xFF7A2156 : 0xFF2A2145, on ? GOLDC : 0xFF5C4F80);
        c->rect(bx + 1, by + 1, w - 2, 1, on ? 0xFFAA3A6B : 0xFF3D3260);
        c->text(bx + w / 2, by + (h - 13) / 2, o[i], enabled ? (on ? 0xFFFFFFFF : CREAM) : DIM, Canvas::Small, 1);
    }
    return chosen;
}

void Game::panel() {
    c->rect(0, PANEL, Canvas::W, Canvas::H - PANEL, 0xFF17112A);
    c->rect(0, PANEL, Canvas::W, 1, INK);
    c->rect(0, PANEL + 1, Canvas::W, 1, 0xFFB58A45);
    c->rect(0, PANEL + 2, Canvas::W, 1, 0xFF5E4030);
    c->paragraph(10, PANEL + 7, 460, msg, CREAM, size_t(msgT) * 2);
}

void Game::hud() {
    c->frame(4, 4, 222, 36, 0xFF17112A, 0xFFB58A45, 225);
    c->rect(6, 6, 33, 32, 0xFF2F2650);
    c->sprite(icons, st.weapon * 32, 0, 32, 32, 6, 6);
    c->text(44, 7, st.name, CREAM, Canvas::Bold);
    c->sprite(icons, 4 * 32 + 10, 10, 13, 12, 44, 23);
    int full = std::max(100, hpShown), fill = std::max(0, hpShown) * 72 / full;
    c->frame(60, 23, 74, 13, 0xFF3A1020, INK);
    c->rect(61, 24, fill, 11, hpShown < 20 && time / 12 % 2 ? 0xFFFF8A6A : 0xFFB92E37);
    c->rect(61, 24, fill, 3, 0xFFE65D4E);
    c->text(97, 23, std::to_string(std::max(0, hpShown)), CREAM, Canvas::Small, 1);
    c->sprite(icons, 5 * 32 + 10, 10, 12, 12, 146, 23);
    c->text(161, 23, std::to_string(st.gold), GOLDC);
    c->sprite(icons, 6 * 32 + 9, 9, 13, 12, 187, 22);
    c->text(202, 23, std::to_string(st.xp), 0xFF9CC8FF);
}

void Game::pauseOverlay() {
    c->frame(165, 62, 150, 142, 0xFF1D1533, 0xFFB58A45);
    c->text(240, 68, "Paused", GOLDC, Canvas::Title, 1);
    int k = menu({"Continue", "Save Game", "Load Game", "Main Menu"}, 180, 102, 120, 19, 5, true);
    if (key(VK_ESCAPE) || k == 0) { overlay = Overlay::None; sel = 0; }
    else if (k == 1 || k == 2) { overlay = k == 1 ? Overlay::Save : Overlay::Load; sel = 0; confirmSlot = -1; play(Sfx::Select); }
    else if (k == 3) { overlay = Overlay::None; go(Scene::Title); }
}

void Game::slotsOverlay() {
    bool saving = overlay == Overlay::Save;
    int before = sel;
    c->frame(90, 14, 300, 242, 0xFF1D1533, 0xFFB58A45);
    c->text(240, 18, saving ? "Save Game" : "Load Game", GOLDC, Canvas::Title, 1);
    std::vector<std::string> o;
    for (int i = 0; i < int(saves.size()); i++) {
        const State& s = saves[i].state;
        o.push_back(i == confirmSlot ? "Overwrite " + s.name + "? Choose again to confirm"
                                     : std::to_string(i + 1) + ": " + s.name + "  -  hp " + std::to_string(s.hp) + ", " + WEAPONS[s.weapon].name + "  -  " + saves[i].when);
    }
    if (saving && int(o.size()) < MAX_SAVES) o.push_back("+ New slot");
    int k = -1;
    if (o.empty()) c->text(240, 110, "No saved games found!", CREAM, Canvas::Small, 1);
    else k = menu(o, 100, 50, 280, 18, 2, true);
    c->text(240, 237, "Esc: back", DIM, Canvas::Small, 1);
    if (sel != before && k < 0) confirmSlot = -1;
    if (key(VK_ESCAPE) || (in->click && !over(90, 14, 300, 242)) || (in->click && over(200, 234, 80, 20))) {
        overlay = scene == Scene::Title || scene == Scene::Lose ? Overlay::None : Overlay::Pause;
        sel = 0;
        return;
    }
    if (k < 0) return;
    if (saving) {
        if (k < int(saves.size()) && confirmSlot != k) { confirmSlot = k; return; }
        char when[32];
        std::time_t now = std::time(nullptr);
        std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", std::localtime(&now));
        auto updated = saves;
        if (k < int(updated.size())) updated[k] = {st, when}; else updated.push_back({st, when});
        if (writeSaves(savePath, updated)) {
            notify(k < int(saves.size()) ? "Slot overwritten!" : "New slot created!");
            saves = updated;
            play(Sfx::Buy);
        } else { notify("Could not write the save file"); play(Sfx::Deny); }
        overlay = Overlay::None;
        sel = 0;
    } else {
        st = saves[k].state;
        overlay = Overlay::None;
        notify("Game loaded!");
        play(Sfx::Buy);
        go(Scene::Store);
    }
}

// ------------------------------------------------------------ dibujo de escenas
void Game::walker(const Texture& s, bool moving, double x, bool flip) {
    int f = moving ? WALK + time / 5 % 8 : IDLE + time / 11 % 6;
    cast.push_back({&s, f % 7 * SW, f / 7 * SH, SW, SH, int(std::floor(x)) - SW / 2, FEET - 88, FEET, flip, 0, 16});
}
void Game::fighter(const Texture& s, int f, double x, bool flip, int flash) {
    cast.push_back({&s, f % 6 * BW, f / 6 * BH, BW, BH, int(std::floor(x)) - BW / 2, NEAR_FEET - 176, NEAR_FEET, flip, flash, f >= DEAD - 1 ? 48 : 30});
}

static const Vec FIRE{1.9f, .82f, .27f};

void Game::drawTown(double camX, int bottom) {
    Mood m;
    m.outdoors = true;
    m.skyAmbient = {.47f, .39f, .68f}; m.groundAmbient = {.34f, .20f, .28f};
    m.sunDir = {-.62f, .50f, .605f}; m.sunColor = {2.5f, 1.25f, .58f};       // atardecer, desde la izquierda
    m.rimColor = {2.1f, .95f, .42f};
    m.mistColor = {.42f, .17f, .24f}; m.mist = .55f;
    m.shadowSkew = .85f; m.shadowLength = 1.2f;
    int k = int(camX);
    for (int x : {718, 772}) m.torches.push_back({float(x - k), 144, 85, 1.f, FIRE, true});
    for (int x : {1000, 1080}) m.torches.push_back({float(x - k), 138, 95, 1.f, FIRE, true});
    m.torches.push_back({float(307 - k), 140, 75, .8f, {1.7f, .95f, .35f}, false});     // ventana de la tienda
    m.torches.push_back({float(1040 - k), 150, 80, .9f, {1.9f, .28f, .12f}, false});    // porton del castillo
    std::erase_if(m.torches, [](const Torch& t) { return t.x < -100 || t.x > 580; });
    renderer.render(*c, m, {{&sky, 0}, {&hills, int(camX * .35)}}, town, street, float(camX), cast, time, bottom);
    cast.clear();
}
void Game::drawInside(const Texture& wall, const Floor& floor, const Mood& m, double camX) {
    renderer.render(*c, m, {}, wall, floor, float(camX), cast, time, PANEL);
    cast.clear();
}
Mood Game::dungeonMood(double camX) const {
    Mood m;
    m.skyAmbient = {.25f, .28f, .46f}; m.groundAmbient = {.10f, .09f, .15f};
    m.sunDir = {-.45f, .72f, .53f}; m.sunColor = {.14f, .19f, .34f};          // claridad fria desde arriba
    m.rimColor = {.55f, .62f, 1.05f};
    m.mistColor = {.09f, .11f, .19f}; m.mist = .5f;
    for (int x : {190, 350, 510}) m.torches.push_back({float(x - camX), 82, 165, 2.1f, FIRE, true});
    m.torches.push_back({float(40 - camX), 135, 95, .9f, {1.8f, .8f, .5f}, false});
    std::erase_if(m.torches, [](const Torch& t) { return t.x < -150 || t.x > 630; });
    return m;
}
void Game::burst(double x, double y, u32 color, int n, double power) {
    for (int i = 0; i < n; i++) {
        double a = fx.unit() * 6.283, p = power * (.3 + fx.unit());
        parts.push_back({x, y, std::cos(a) * p, std::sin(a) * p - power * .4, .09, 16 + fx.below(18), color});
    }
}
void Game::drawParticles() {
    for (auto& p : parts) {
        p.x += p.vx; p.y += p.vy; p.vy += p.g; p.life--;
        c->pixel(int(p.x), int(p.y), p.color);
        if (p.life > 10) c->pixel(int(p.x) + 1, int(p.y), p.color);
    }
    std::erase_if(parts, [](const Particle& p) { return p.life <= 0; });
}
void Game::drawPopups() {
    for (auto& p : popups) {
        double rise = std::clamp(p.t, 0, 18) * 1.1;
        c->text(int(p.x), int(p.y - rise), p.s, p.color, Canvas::Title, 1);
        p.t++;
    }
    std::erase_if(popups, [](const Popup& p) { return p.t > 55; });
}

// ------------------------------------------------------------ menus iniciales
void Game::titleScene() {
    double cam_ = 700 + std::sin(time * .003) * 18;
    walker(heroesSmall[3], false, 840 - int(cam_), false);
    drawTown(cam_, 270);
    if (time % 5 == 0) parts.push_back({fx.unit() * 480, 215, fx.unit() * .4 - .2, -.4 - fx.unit() * .4, 0, 200, 0xFFFFA34A});
    drawParticles();
    c->rect(0, 0, Canvas::W, 92, INK, 80);
    c->sprite(logo, 0, 0, 400, 74, 40, 14);
    int k = menu({"New Game", "Load Game", "Quit"}, 180, 98, 120, 19, 5, true, overlay == Overlay::None);
    c->rect(0, 252, Canvas::W, 18, INK, 190);
    c->text(240, 254, "By Leandro Garcia Tosi   -   F11: full screen   -   F2: light maps   -   M: sound", DIM, Canvas::Small, 1);
    if (k == 0) { play(Sfx::Select); go(Scene::Name); }
    if (k == 1) { overlay = Overlay::Load; sel = 0; confirmSlot = -1; play(Sfx::Select); }
    if (k == 2) quit = true;
}

void Game::nameScene() {
    drawTown(0, 270);
    if (!in->text.empty() && in->text != "\r") nameError.clear();
    for (char ch : in->text) {
        if (ch == '\b') { if (!nameBuf.empty()) nameBuf.pop_back(); }
        else if (static_cast<unsigned char>(ch) >= 32 && ch != 127 && nameBuf.size() < 12) nameBuf += ch;
    }
    c->rect(0, 0, Canvas::W, Canvas::H, INK, 110);
    c->frame(130, 82, 220, 104, 0xFF1D1533, 0xFFB58A45);
    c->text(240, 88, "Enter your name", GOLDC, Canvas::Title, 1);
    c->frame(160, 120, 160, 20, 0xFF0E0A18, 0xFF8D7CB0);
    c->text(166, 124, nameBuf + (time / 30 % 2 ? "" : "_"), CREAM, Canvas::Bold);
    c->text(240, 143, nameError, REDC, Canvas::Small, 1);
    bool start = over(190, 160, 100, 18);
    c->frame(190, 160, 100, 18, start ? 0xFF7A2156 : 0xFF2A2145, GOLDC);
    c->text(240, 162, "Start [Enter]", CREAM, Canvas::Small, 1);
    if (key(VK_ESCAPE)) go(Scene::Title);
    if (key(VK_RETURN) || (start && in->click)) {
        size_t a = nameBuf.find_first_not_of(' '), b = nameBuf.find_last_not_of(' ');
        if (a == std::string::npos) { nameError = "Please enter your name."; play(Sfx::Deny); }
        else { st.name = nameBuf.substr(a, b - a + 1); newGame(); play(Sfx::Buy); go(Scene::Intro); }
    }
}

void Game::introScene() {
    static const int cams[3] = {0, 330, 720};
    if (page == 0) walker(heroesSmall[0], msgT * .6 < 220, std::min(240.0, 20 + msgT * .6), false);
    else walker(heroesSmall[0], false, 110, false);
    drawTown(cams[page], 270);
    c->rect(0, 0, Canvas::W, 112, INK, 185);
    c->rect(0, 112, Canvas::W, 1, 0xFFB58A45);
    std::string t = INTRO[page];
    c->paragraph(40, 14, 400, t, CREAM, size_t(msgT) * 2);
    c->text(440, 94, "Enter / click: continue      Esc: skip", GOLDC, Canvas::Small, 2);
    if (key(VK_ESCAPE)) go(Scene::Town);
    else if (accept() || in->click) {
        if (size_t(msgT) * 2 < t.size()) msgT = 1000;
        else if (page < 2) { page++; msgT = 0; play(Sfx::Select); }
        else go(Scene::Town);
    }
}

// ------------------------------------------------------------ caminar por el mundo
int Game::walk(double maxX, const std::vector<Spot>& spots) {
    const Spot* spot = nullptr;
    for (auto& s : spots) if (std::abs(s.x - hx) < 26 && (!spot || std::abs(s.x - hx) < std::abs(spot->x - hx))) spot = &s;
    int action = -1;
    bool menuButton = over(414, 4, 62, 18);
    c->frame(414, 4, 62, 18, menuButton ? 0xFF7A2156 : 0xFF17112A, 0xFFB58A45, 225);
    c->text(445, 6, "Menu [Esc]", CREAM, Canvas::Small, 1);
    if (key(VK_ESCAPE) || (menuButton && in->click)) { overlay = Overlay::Pause; sel = 0; walkTo = -1; return -1; }

    int d = (in->down[VK_RIGHT] || in->down['D']) - (in->down[VK_LEFT] || in->down['A']);
    if (d) walkTo = -1;
    else if (in->click && in->my < PANEL) {
        walkTo = in->mx + cam;
        walkAction = -1;
        for (auto& s : spots) if (std::abs(s.x - walkTo) < 26) { walkTo = s.x; walkAction = s.action; }
    }
    if (!d && walkTo >= 0) {
        if (std::abs(walkTo - hx) < 2) { action = walkAction; walkTo = -1; }
        else d = walkTo > hx ? 1 : -1;
    }
    walking = d != 0;
    if (d) { hx = std::clamp(hx + d * 1.7, 14.0, maxX - 14); left = d < 0; }
    if (spot && (accept() || key(VK_UP) || key('W'))) action = spot->action;
    if (spot) {
        std::string s = "[E] " + spot->label;
        int w = c->textWidth(s) + 14, x = std::clamp(int(spot->x - cam) - w / 2, 4, Canvas::W - w - 4), y = 108 + int(std::sin(time * .08) * 2);
        c->frame(x, y, w, 18, 0xFF17112A, GOLDC, 235);
        c->text(x + 7, y + 2, s, CREAM);
    }
    if (action >= 0) play(Sfx::Select);
    return action;
}

void Game::townScene() {
    cam = std::clamp(hx - 240, 0.0, double(town.w - 480));
    int k = int(cam);
    walker(heroesSmall[st.weapon], walking, hx - k, left);
    drawTown(cam, PANEL);
    if (time % 9 == 0) parts.push_back({307.0 - k, 44, .15, -.35, 0, 70, 0xFF6A4F80});
    drawParticles();
    panel();
    c->text(240, 253, "A / D or arrows: walk    E: enter    or click where you want to go", DIM, Canvas::Small, 1);
    hud();
    int a = walk(town.w, {{267, "Go to store", 0}, {745, "Go to dungeon", 1}, {1040, "Fight King", 2}});
    if (a == 0) go(Scene::Store);
    if (a == 1) go(Scene::Dungeon);
    if (a == 2) { enemyId = KING_ID; go(Scene::Battle); }
}

void Game::dungeonScene() {
    cam = std::clamp(hx - 200, 0.0, double(dungeon.w - 480));
    int k = int(cam);
    walker(enemiesSmall[0], false, 300 - k, hx < 300);
    walker(enemiesSmall[1], false, 480 - k, hx < 480);
    walker(heroesSmall[st.weapon], walking, hx - k, left);
    drawInside(dungeon, crypt, dungeonMood(k), k);
    panel();
    c->text(240, 253, "A / D or arrows: walk    E: fight    or click where you want to go", DIM, Canvas::Small, 1);
    hud();
    int a = walk(dungeon.w, {{40, "Go to town entrance", 0}, {300, "Fight Skeleton", 1}, {480, "Fight Camelot Soldier", 2}});
    if (a == 0) go(Scene::Town);
    if (a > 0) { enemyId = a - 1; go(Scene::Battle); }
}

void Game::storeScene() {
    Mood m;
    m.skyAmbient = {.52f, .42f, .38f}; m.groundAmbient = {.30f, .20f, .15f};
    m.sunDir = {-.74f, .38f, .55f}; m.sunColor = {.75f, .46f, .22f};          // sol que entra por la ventana
    m.rimColor = {1.7f, .95f, .4f};
    m.torches = {{49, 74, 210, 1.f, {1.7f, .95f, .4f}, false}, {300, 30, 230, .85f, {1.5f, .95f, .5f}, false}};
    int sf = time / 12 % 6;
    cast.push_back({&shopkeeper, sf * BW, 0, BW, BH, 318 - BW / 2, 166 - 176, 174, true, 0, 0});
    cast.push_back({&counter, 0, 0, counter.w, counter.h, 212, 192 - counter.h, 192, false, 0, 0});
    fighter(heroes[st.weapon], IDLE + time / 11 % 6, 120, false, upgraded > 60 ? (upgraded - 60) * 8 : 0);
    if (upgraded > 0) {  // luz y chispas al estrenar armadura
        upgraded--;
        m.torches.push_back({120, 110, 130, upgraded / 45.f, {1.5f, 1.2f, .6f}, false});
        if (upgraded > 25) for (int i = 0; i < 2; i++) parts.push_back({120 + fx.unit() * 56 - 28, 198 - fx.unit() * 20, 0, -.8 - fx.unit() * 1.1, 0, 45, fx.below(2) ? GOLDC : 0xFFFFFFFF});
    }
    drawInside(store, boards, m, 0);
    drawParticles();
    bool more = st.weapon + 1 < int(WEAPONS.size());
    panel();
    drawPopups();
    hud();
    c->frame(236, 4, 240, 36, 0xFF17112A, 0xFFB58A45, 225);
    c->text(244, 8, std::string("You: ") + WEAPONS[st.weapon].name + " (power " + std::to_string(WEAPONS[st.weapon].power) + "), " + ARMOR[st.weapon], CREAM);
    c->text(244, 22, more ? std::string("Next: ") + WEAPONS[st.weapon + 1].name + " (power " + std::to_string(WEAPONS[st.weapon + 1].power) + "), " + ARMOR[st.weapon + 1] : "Nothing better to buy", more ? GREEN : DIM);
    if (key(VK_ESCAPE)) { overlay = Overlay::Pause; sel = 0; return; }
    int k = row({"Buy 10 hp (10 gold)", more ? "Buy weapon (" + std::to_string(WEAPONS[st.weapon + 1].cost) + " gold)" : "Buy weapon (No gold)", "Go to town entrance"});
    if (k == 0) {
        if (buyHp(st) == Buy::Ok) { hpShown = st.hp; popups.push_back({120, 100, "+10", GREEN, 0}); play(Sfx::Coin); say("You drink a potion. You have " + std::to_string(st.hp) + " hp."); }
        else { play(Sfx::Deny); say("You do not have enough gold to buy hp."); }
    } else if (k == 1) {
        Buy b = buyWeapon(st);
        if (b == Buy::Ok) { play(Sfx::Buy); upgraded = 90; popups.push_back({120, 92, ARMOR[st.weapon], GOLDC, 0}); say(std::string("You now have a ") + WEAPONS[st.weapon].name + ". In your inventory you have: " + inventory(st) + "."); }
        else { play(Sfx::Deny); say(b == Buy::NoGold ? "You do not have enough gold to buy a weapon." : "You already have the most powerful weapon!"); }
    } else if (k == 2) go(Scene::Town);
}

// ------------------------------------------------------------ combate
static constexpr double HERO_X = 156, ENEMY_X = 326;
static constexpr int IMPACT = 18, SWING_END = 48;

static int swingFrame(int t) {
    static const int until[7] = {5, 14, IMPACT - 1, IMPACT + 5, IMPACT + 13, IMPACT + 20, 999};
    int f = 0;
    while (t >= until[f]) f++;
    return ATTACK + f;
}
static double lunge(int t) {
    double k = t < 8 ? 0 : t < IMPACT ? (t - 8) / double(IMPACT - 8) : t < 32 ? 1 : std::max(0.0, 1 - (t - 32) / 14.0);
    return k * k * (3 - 2 * k) * 74;
}

void Game::battleStage(int hf, double hX, int hFlash, int ef, double eX, int eFlash) {
    bool king = enemyId == KING_ID;
    int s = shake ? (time % 2 ? 1 : -1) * (1 + shake / 5) : 0;
    Mood m;
    if (king) {
        m.skyAmbient = {.46f, .34f, .58f}; m.groundAmbient = {.26f, .11f, .15f};
        m.sunDir = {-.30f, .62f, .72f}; m.sunColor = {.50f, .28f, .46f};      // luz del vitral
        m.rimColor = {1.7f, .7f, .75f};
        m.mistColor = {.20f, .07f, .16f}; m.mist = .3f;
        m.torches.push_back({240, 50, 150, .7f, {1.2f, .5f, 1.1f}, false});
    } else {
        m = dungeonMood(5000);  // solo el ambiente: las antorchas son las de este fondo
        m.rimColor = {.8f, .85f, 1.35f};
    }
    for (int x : {142, 338}) m.torches.push_back({float(x - s), king ? 87.f : 79.f, 190, king ? 1.25f : 1.9f, FIRE, true});
    auto drawEnemy = [&] { fighter(enemies[enemyId], ef, eX - s, true, eFlash); };
    bool enemyFront = phase == Phase::EnemyAttack || phase == Phase::Dodge;
    if (!enemyFront) drawEnemy();
    fighter(heroes[st.weapon], hf, hX - s, false, hFlash);
    if (enemyFront) drawEnemy();
    drawInside(king ? battleThrone : battleDungeon, king ? marbleNear : cryptNear, m, 8 + s);
    drawParticles();
}

void Game::battleScene() {
    const EnemyDef& e = ENEMIES[enemyId];
    pt++;
    int hr = IDLE + time / 10 % 6, er = IDLE + time / 11 % 6, hf = 0, ef = 0;
    double hX = HERO_X, eX = ENEMY_X;
    int sinceHit = pt - IMPACT;
    bool recoil = sinceHit >= 0 && sinceHit < 20;
    int flash = sinceHit >= 0 && sinceHit < 5 ? 125 : 0;

    if (phase == Phase::EnemyAttack) {
        er = swingFrame(pt); eX -= lunge(pt);
        if (pt == 9) play(Sfx::Swing);
        if (pt == IMPACT) {
            hpShown = st.hp;
            if (round.playerHit && round.damageTaken) {
                popups.push_back({150, 96, "-" + std::to_string(round.damageTaken), REDC, 0});
                burst(HERO_X + 6, 150, 0xFFE0412F, 22, 1.8); shake = 14; play(Sfx::Hurt);
            } else { popups.push_back({150, 96, round.playerHit ? "Blocked" : "Miss", 0xFFBFE6FF, 0}); play(Sfx::Dodge); }
        }
        if (recoil) {
            bool hurt = round.playerHit && round.damageTaken;
            hr = hurt ? HURT + sinceHit / 10 : DODGE + std::min(2, sinceHit / 5); hf = hurt ? flash : 0; hX -= std::sin(sinceHit / 20.0 * 3.14) * 18;
        }
        if (pt >= SWING_END) setPhase(round.outcome == Outcome::PlayerDead ? Phase::HeroDies : Phase::HeroAttack);
    } else if (phase == Phase::HeroAttack) {
        hr = swingFrame(pt); hX += lunge(pt);
        if (pt == 9) play(Sfx::Swing);
        if (pt == IMPACT) {
            enemyShown = std::max(0, fight.enemyHp);
            popups.push_back({338, 88, (round.wasCounter ? "Counter! -" : "-") + std::to_string(round.damageDealt), round.wasCounter ? GOLDC : 0xFFFFFFFF, 0});
            burst(ENEMY_X - 8, 146, enemyId == 0 ? 0xFFF6EFD5 : 0xFFFFC04A, round.wasCounter ? 40 : 24, round.wasCounter ? 2.6 : 1.9);
            shake = round.wasCounter ? 18 : 10; play(Sfx::Hit);
        }
        if (recoil) { er = HURT + sinceHit / 10; ef = flash; eX += std::sin(sinceHit / 20.0 * 3.14) * 16; }
        if (pt >= SWING_END) {
            bool over_ = round.outcome != Outcome::Continue;
            setPhase(over_ ? Phase::EnemyDies : Phase::Menu);
            if (over_) play(Sfx::Die);
        }
    } else if (phase == Phase::Dodge) {
        er = swingFrame(pt); eX -= lunge(pt);
        if (pt == 9) play(Sfx::Swing);
        if (pt == IMPACT - 4) { play(Sfx::Dodge); popups.push_back({130, 96, "Dodge!", 0xFFBFE6FF, 0}); }
        int d = pt - (IMPACT - 6);
        if (d >= 0 && d < 30) { hr = DODGE + (d < 5 ? 0 : d < 22 ? 1 : 2); hX -= std::sin(d / 30.0 * 3.14) * 50; }
        if (pt >= SWING_END) setPhase(Phase::Menu);
    } else if (phase == Phase::EnemyDies) {
        er = DEATH + std::min(4, pt / 9);
        if (pt == 33) { burst(ENEMY_X + 10, 200, 0xFF9C8D9C, 20, 1.2); shake = 8; }
        if (pt >= 75) {
            if (round.outcome == Outcome::KingDead) { go(Scene::Win); pt = 74; }
            else {
                collectReward(st, enemyId);
                popups.push_back({240, 80, "+" + std::to_string(goldReward(enemyId)) + " gold   +" + std::to_string(e.level) + " xp", GOLDC, -60});
                say("The enemy screams \"Arg!\" as it dies. You gain experience points and find gold.");
                play(Sfx::Coin);
                setPhase(Phase::Victory);
            }
        }
    } else if (phase == Phase::Victory) { er = DEAD; }
    else if (phase == Phase::HeroDies) {
        hr = DEATH + std::min(4, pt / 10);
        if (pt == 1) play(Sfx::Die);
        if (pt >= 80) { go(Scene::Lose); pt = 79; }
    }

    battleStage(hr, hX, hf, er, eX, ef);
    drawPopups();
    panel();
    hud();
    c->frame(306, 4, 170, 36, 0xFF17112A, 0xFFB58A45, 225);
    c->text(314, 7, e.name, CREAM, Canvas::Bold);
    c->text(468, 7, "Lv " + std::to_string(e.level), DIM, Canvas::Small, 2);
    c->frame(314, 23, 154, 13, 0xFF3A1020, INK);
    int fill = std::max(0, enemyShown) * 152 / e.hp;
    c->rect(315, 24, fill, 11, 0xFFB92E37); c->rect(315, 24, fill, 3, 0xFFE65D4E);
    c->text(391, 23, std::to_string(enemyShown), CREAM, Canvas::Small, 1);
    if (fight.counter && phase == Phase::Menu) c->text(156, 88 + int(std::sin(time * .1) * 2), "Counter ready!", GOLDC, Canvas::Bold, 1);

    if (phase == Phase::Victory) {
        // El tercer boton repite el texto del primero a proposito: ahi esta el secreto del juego original.
        int k = row({"Go to town entrance", "Go to dungeon", "Go to town entrance"});
        if (k == 0) go(Scene::Town);
        if (k == 1) go(Scene::Dungeon);
        if (k == 2) go(Scene::Egg);
        return;
    }
    int k = row({"Attack", "Dodge", "Run"}, phase == Phase::Menu);
    if (phase != Phase::Menu) return;
    if (k == 0) {
        round = attack(st, fight, rng);
        say(std::string("The ") + e.name + " attacks." + (round.playerHit ? "" : " It misses.") + " You attack it with your " + WEAPONS[st.weapon].name + ".");
        setPhase(Phase::EnemyAttack);
    } else if (k == 1) {
        dodge(fight);
        say(std::string("You dodge the attack from the ") + e.name + ". Your next attack will hit harder.");
        setPhase(Phase::Dodge);
        sel = 0;
    } else if (k == 2) go(Scene::Town);
}

// ------------------------------------------------------------ minijuego secreto y finales
void Game::eggScene() {
    Mood dark = dungeonMood(150);
    dark.skyAmbient = {.18f, .19f, .30f};
    drawInside(dungeon, crypt, dark, 150);
    c->frame(40, 46, 400, 47, 0xFF17112A, 0xFFB58A45, 225);
    c->paragraph(48, 50, 386, "You find a secret game. Pick a number below. Ten numbers will be randomly chosen between 0 and 10. If the number you choose matches one of the random numbers, you win!", CREAM);
    if (reveal >= 0 && !eggDone) {
        reveal++;
        if (reveal % 9 == 0 && reveal / 9 <= 10) play(Sfx::Select);
        if (reveal >= 100) {
            eggDone = true;
            eggWin = applyPick(st, numbers, guess);
            hpShown = st.hp;
            say("You picked " + std::to_string(guess) + ". " + (eggWin ? "Right! You win 20 gold!" : "Wrong! You lose 20 hp!"));
            play(eggWin ? Sfx::Coin : Sfx::Hurt);
            if (!eggWin) shake = 12;
            popups.push_back({240, 176, eggWin ? "+20 gold" : "-20 hp", eggWin ? GOLDC : REDC, 0});
            if (st.hp <= 0) { enemyId = 0; go(Scene::Lose); }
        }
    }
    for (int i = 0; i < 10; i++) {
        int x = 47 + i * 39, y = 104;
        bool open = reveal >= (i + 1) * 9, match = open && numbers[i] == guess;
        c->frame(x, y, 35, 40, open ? (match ? 0xFF22663A : 0xFFD2C6A6) : 0xFF2A2145, match ? GREEN : open ? CREAM : 0xFF5C4F80);
        c->text(x + 17, y + 7, open ? std::to_string(numbers[i]) : "?", open && !match ? 0xFF7E1B2C : CREAM, Canvas::Title, 1);
    }
    panel();
    drawPopups();
    hud();
    bool rolling = reveal >= 0 && !eggDone;
    int k = row({"2", "8", "Go to town entrance?"}, !rolling);
    if (k == 0 || k == 1) {
        guess = k ? 8 : 2;
        numbers = rollNumbers(rng);
        reveal = 0; eggDone = false;
        say("You picked " + std::to_string(guess) + ". Here are the random numbers:");
    } else if (k == 2) go(Scene::Town);
}

void Game::loseScene() {
    phase = Phase::HeroDies;
    battleStage(DEAD, HERO_X, 0, IDLE + time / 11 % 6, ENEMY_X, 0);
    c->rect(0, 0, Canvas::W, PANEL, 0xFF3A0818, 130);
    c->text(240, 60, "You die.", REDC, Canvas::Title, 1);
    msg = "Camelot remains under the mad king's shadow...";
    panel();
    int k = row({"REPLAY?", "Load Game", "Main Menu"}, overlay == Overlay::None);
    if (k == 0) { newGame(); go(Scene::Town); }
    if (k == 1) { overlay = Overlay::Load; sel = 0; confirmSlot = -1; }
    if (k == 2) go(Scene::Title);
}

void Game::winScene() {
    phase = Phase::Victory;
    static const u32 conf[5] = {0xFFFFD76A, 0xFFE65D4E, 0xFF63A0EE, 0xFF8BE08A, 0xFFF6EFD5};
    if (time % 2 == 0) parts.push_back({fx.unit() * 480, 22, fx.unit() * .6 - .3, .4 + fx.unit() * .4, .002, 150, conf[fx.below(5)]});
    battleStage(IDLE + time / 11 % 6, HERO_X, 0, DEAD, ENEMY_X, 0);
    c->text(240, 38, "You defeat the King!", CREAM, Canvas::Title, 1);
    c->text(240, 62, "YOU WIN THE GAME!", GOLDC, Canvas::Title, 1);
    msg = st.name + ", the King Slayer. Camelot is free.   Final hp: " + std::to_string(st.hp) + "   Gold: " + std::to_string(st.gold) + "   XP: " + std::to_string(st.xp);
    panel();
    int k = row({"REPLAY?", "Main Menu", "Quit"});
    if (k == 0) { newGame(); go(Scene::Town); }
    if (k == 1) go(Scene::Title);
    if (k == 2) quit = true;
}
