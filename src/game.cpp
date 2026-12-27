#include "game.h"
#include "sound.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <thread>

static constexpr int BW = 224, BH = 192, SW = 112, SH = 96;  // cuadro grande y chico; se apoyan en (mitad, alto*11/12)
static constexpr int FEET = 186, NEAR_FEET = 203, PANEL = 222;
static constexpr u32 CREAM = 0xFFF6EFD5, GOLDC = 0xFFFFD76A, DIM = 0xFF9C93B8, INK = 0xFF120D1C, REDC = 0xFFFF6A5A, GREEN = 0xFF8BE08A;
enum Frame { IDLE = 0, WALK = 6, ATTACK = 6, HURT = 13, DODGE = 15, DEATH = 18, DEAD = 22, GUARD = 23 };  // WALK solo en las hojas chicas
static constexpr double FOREST_X[FOREST.size()] = {1380, 1190, 1000, 660, 490, 320, 112};  // donde espera cada enemigo
static constexpr double FOLK_X[3] = {180, 440, 668};                    // Elda, Tom y Bram en el pueblo
static constexpr double TOWN_CHEST[2] = {590, 1144};                    // ruinas y murallas
static constexpr double FOREST_CHEST[5] = {1335, 1140, 612, 410, 262};  // cofres 2 a 6
static constexpr double CAP_X[CAPS_TOTAL] = {1282, 1086, 950, 740, 562, 212}, HORSE_X = 458;  // cada cosa queda detras de un enemigo
enum Prop { P_CHEST, P_CHEST_OPEN, P_BOX, P_BOX_OPEN, P_CAP, P_HORSE };

struct Lines { const char *ask, *wait, *thanks, *after; };
static const Lines TALK[QUESTS] = {
    {"My herbs are running out, dear, and half the town is sick. Golden caps grow along the forest trail. Bring me five and I will teach you to brew stronger potions.",
     "Look for the golden glow at the foot of the trees. I need five caps.",
     "Beautiful! With these I can cure everyone. Take my herbs and mix them in your potions. They will heal you much more.",
     "The children are getting better thanks to you. Be careful out there, dear."},
    {"We ran away from the forest when the wolves came, and I dropped my wooden horse. My dad carved it. Could you look for it?",
     "It is brown with a red mane. We were hiding near the spiders when I dropped it...",
     "You found him! Take my lucky coin. Dad said that it always lands on the good side.",
     "Dad would have liked you. Are you going to fight the king? For real?"},
    {"I served Arthur for twenty years. Now my brothers guard that dungeon, cursed, neither alive nor dead. Give rest to five of them. I cannot do it with this leg.",
     "They were good men. Do not hate them. Just let them rest.",
     "I felt it, like a weight that goes away. Take my shield and learn to block like the old guard.",
     "Watch his shoulders. When the king lifts the sword with both hands, do not stand in front of him."},
    {"Goblins took my strongbox into the forest! All my savings are in it. If you bring it back, you will have a discount here for the rest of your life.",
     "It is a gray box with gold bands. They cannot open it, so it has to be on the trail.",
     "My strongbox! And nothing is missing! From today everything costs you ten percent less.",
     "My favorite customer! Everything is ten percent off for you."}};
static const char* ARMOR[4] = {"cloth tunic", "leather armor", "chain and steel", "royal plate"};

static const char* INTRO[3] = {
    "In the quiet twilight, a figure emerges from the depths of the ancient forest, his youthful face illuminated by the gentle glow of the setting sun. As he steps onto the outskirts of Camelot, the air thickens with an eerie stillness, contrasting sharply with the vibrant tales of this once-thriving kingdom.",
    "The young warrior's armor, adorned with symbols of valor and heritage, catches the fading light, hinting at the lineage of knights and heroes that came before him. Ahead, the silhouette of Camelot rises against the darkening sky, its majestic spires now casting long shadows over the quiet town below.",
    "You arrive in a town called Camelot, where you can only see a small store, ruined houses, and a huge castle. You can feel an evil energy emanating from it. You start investigating and find out that King Arthur has gone mad. He killed his closest friend Merlin and has the entire population terrified."};

Game::Game(const std::string& dir, const std::string& save, unsigned seed) : savePath(save), rng(seed), fx(seed + 1) {
    const std::pair<const char*, Image*> flat[] = {{"sky", &sky}, {"hills", &hills}, {"forest_far", &forestFar}, {"icons", &icons}, {"logo", &logo}, {"portraits", &portraits}, {"relics", &relicIcons}};
    for (auto& [name, img] : flat) if (!loadPng(dir + "/" + name + ".png", *img)) error += std::string(name) + " ";
    const std::pair<const char*, Texture*> lit[] = {
        {"town", &town}, {"store", &store}, {"counter", &counter}, {"dungeon", &dungeon}, {"battle_dungeon", &battleDungeon},
        {"battle_throne", &battleThrone}, {"shopkeeper", &shopkeeper}, {"hero_rod", &heroes[0]}, {"hero_dagger", &heroes[1]},
        {"hero_axe", &heroes[2]}, {"hero_sword", &heroes[3]}, {"forest", &forest}, {"battle_forest", &battleForest}, {"battle_den", &battleDen},
        {"hero_rod_small", &heroesSmall[0]}, {"hero_dagger_small", &heroesSmall[1]}, {"hero_axe_small", &heroesSmall[2]},
        {"hero_sword_small", &heroesSmall[3]}, {"elda", &folk[0]}, {"tom", &folk[1]}, {"bram", &folk[2]}, {"props", &props}};
    for (auto& [name, tex] : lit) if (!tex->load(dir, name, tex == &town || tex == &forest || tex == &battleForest || tex == &battleDen)) error += std::string(name) + " ";
    static const char* files[ENEMIES.size()] = {"skeleton", "soldier", "king", "goblin", "spider", "wolf", "great_wolf"};
    for (int i = 0; i < int(ENEMIES.size()); i++) {
        if (!enemies[i].load(dir, files[i])) error += std::string(files[i]) + " ";
        if (i != KING_ID && !enemiesSmall[i].load(dir, std::string(files[i]) + "_small")) error += std::string(files[i]) + "_small ";
    }
    if (!error.empty()) return;
    // Los pisos se generan con ruido; en paralelo para que el juego abra rapido.
    std::thread a([&] { street.bake(Ground::Cobble, town.w); }), b([&] { crypt.bake(Ground::Dungeon, dungeon.w); }),
        d([&] { marbleNear.bake(Ground::Marble, battleThrone.w, 2); }), e([&] { cryptNear.bake(Ground::Dungeon, battleDungeon.w, 2); }),
        f([&] { woods.bake(Ground::Forest, forest.w); }), g([&] { woodsNear.bake(Ground::Forest, battleForest.w, 2); });
    boards.bake(Ground::Wood, store.w, 1.6f);
    for (std::thread* t : {&a, &b, &d, &e, &f, &g}) t->join();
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
    rested = false; seen = 0;
}

void Game::enter(Scene s) {
    from = scene;
    scene = s;
    sel = 0; page = 0; walkTo = -1; walkAction = -1; walking = false; shake = 0;
    parts.clear(); popups.clear(); talk = -1;
    if (s != Scene::Lose && s != Scene::Win) hpShown = st.hp;
    switch (s) {
    case Scene::Name: nameBuf.clear(); nameError.clear(); break;
    case Scene::Town:
        introTown = from == Scene::Intro || from == Scene::Win || from == Scene::Lose;
        hx = from == Scene::Store ? 267 : introTown ? 120 : from == Scene::Forest || (from == Scene::Battle && forestSpot >= 0) ? 64 : from == Scene::Battle && enemyId == KING_ID ? 1000 : 745;
        left = false;
        rested = false;
        say(woke ? "You wake up in the town entrance. Whoever carried you here kept half of your gold."
            : introTown ? "The castle gate is locked. They say the king's great wolf carries the key, deep in the forest to the west."
            : st.hasKey() ? "You are in the town entrance. The key to the castle gate feels heavy in your hand."
                          : "You are in the town entrance. You see a sign that says \"Store.\"");
        woke = false;
        break;
    case Scene::Forest:
        hx = from == Scene::Battle && forestSpot >= 0 ? FOREST_X[forestSpot] + 46 : 1530;
        left = true;
        say(st.hasKey() ? "The forest is quiet now. The birds are back."
            : from == Scene::Battle ? "You are on the forest trail." : "You enter the forest. Something moves between the trees.");
        break;
    case Scene::Store: upgraded = 0; say("You enter the store."); break;
    case Scene::Dungeon: forestSpot = -1; hx = 80; left = false; say("You enter the dungeon. You see some enemies."); break;
    case Scene::Battle:
        fight = startFight(st, enemyId, rng);
        enemyShown = fight.enemyHp;
        say(std::string("You are fighting ") + (enemyId == KING_ID || enemyId == GREAT_WOLF_ID ? "the " : "a ") + ENEMIES[enemyId].name + ". Watch what it is about to do.");
        endRound();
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
        if (phase == Phase::Victory) return enemyId == KING_ID ? Track::None : forestSpot >= 0 ? Track::Forest : Track::Dungeon;
        return enemyId == KING_ID ? Track::King : enemyId == GREAT_WOLF_ID ? Track::Beast : Track::Battle;
    case Scene::Forest: return Track::Forest;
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
    case Scene::Forest: forestScene(); break;
    case Scene::Battle: battleScene(); break;
    case Scene::Egg: eggScene(); break;
    case Scene::Lose: loseScene(); break;
    case Scene::Win: winScene(); break;
    }
    in = real;
    if (shown != Overlay::None) {
        sel = keepSel;
        c->rect(0, 0, Canvas::W, Canvas::H, INK, 150);
        if (shown == Overlay::Pause) pauseOverlay(); else if (shown == Overlay::Journal) journalOverlay(); else slotsOverlay();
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
int Game::menu(const std::vector<std::string>& o, int x, int y, int w, int h, int gap, bool vertical, bool enabled, int dim) {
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
        c->text(bx + w / 2, by + (h - 13) / 2, o[i], enabled && !(dim >> i & 1) ? (on ? 0xFFFFFFFF : CREAM) : DIM, Canvas::Small, 1);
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
    c->text(220, 7, "Lv " + std::to_string(st.level()), DIM, Canvas::Small, 2);
    c->sprite(icons, 4 * 32 + 10, 10, 13, 12, 44, 23);
    int full = std::max(st.maxHp(), hpShown), fill = std::max(0, hpShown) * 72 / full;
    c->frame(60, 23, 74, 13, 0xFF3A1020, INK);
    c->rect(61, 24, fill, 11, hpShown < 20 && time / 12 % 2 ? 0xFFFF8A6A : 0xFFB92E37);
    c->rect(61, 24, fill, 3, 0xFFE65D4E);
    c->text(97, 23, std::to_string(std::max(0, hpShown)), CREAM, Canvas::Small, 1);
    c->sprite(icons, 5 * 32 + 10, 10, 12, 12, 146, 23);
    c->text(161, 23, std::to_string(st.gold), GOLDC);
    c->sprite(icons, 6 * 32 + 9, 9, 13, 12, 187, 22);
    c->text(202, 23, std::to_string(st.xp), 0xFF9CC8FF);
    if (st.level() < MAX_LEVEL) {  // avance hasta el proximo nivel
        int a = xpFor(st.level()), b = xpFor(st.level() + 1);
        c->rect(187, 36, 34, 2, 0xFF2F2650);
        c->rect(187, 36, std::clamp((st.xp - a) * 34 / (b - a), 0, 34), 2, 0xFF63A0EE);
    }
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
                                     : std::to_string(i + 1) + ": " + s.name + "  -  Lv " + std::to_string(s.level()) + ", " + WEAPONS[s.weapon].name + "  -  " + saves[i].when);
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

// ------------------------------------------------------------ misiones, cofres y diario
void Game::journalOverlay() {
    c->frame(24, 10, 432, 250, 0xFF1D1533, 0xFFB58A45);
    c->text(240, 14, "Journal", GOLDC, Canvas::Title, 1);
    int y = 40;
    for (int i = 0; i < QUESTS; i++, y += 20) {
        const Quest q = Quest(i);
        const QuestState s = st.quests[i];
        c->frame(34, y, 412, 18, s == QuestState::Done ? 0xFF22402F : 0xFF2A2145, 0xFF5C4F80);
        if (s == QuestState::New) { c->text(42, y + 2, i == BOX_QUEST ? "The shopkeeper looks worried" : "Somebody in town needs help", DIM); continue; }
        c->text(42, y + 2, QUEST_INFO[i].title, s == QuestState::Done ? GREEN : CREAM);
        c->text(438, y + 2, s == QuestState::Done ? "Done" : questReady(st, q) ? std::string("Go back to ") + QUEST_INFO[i].giver : std::to_string(questProgress(st, q)) + " / " + std::to_string(questGoal(q)),
                s == QuestState::Done ? GREEN : GOLDC, Canvas::Small, 2);
    }
    int found = 0;
    for (int i = 0; i < int(CHESTS.size()); i++) found += st.opened(i);
    c->text(42, 124, "Relics", GOLDC, Canvas::Bold);
    c->text(438, 124, "Chests: " + std::to_string(found) + " / " + std::to_string(CHESTS.size()), CREAM, Canvas::Small, 2);
    for (int i = 0; i < RELICS; i++) {
        int x = 34 + i % 2 * 208, by = 140 + i / 2 * 33;
        const bool own = st.has(Relic(i));
        c->frame(x, by, 204, 31, 0xFF17112A, own ? 0xFFB58A45 : 0xFF3D3260);
        if (own) c->sprite(relicIcons, i * 32, 0, 32, 32, x + 1, by); else c->text(x + 17, by + 6, "?", DIM, Canvas::Title, 1);
        c->text(x + 37, by + 2, own ? RELIC_INFO[i].name : "Not found", own ? CREAM : DIM, Canvas::Bold);
        if (own) c->text(x + 37, by + 15, RELIC_INFO[i].effect, DIM);
    }
    c->text(344, 218, "J or Esc: back", DIM, Canvas::Small, 1);
    if (key('J') || key(VK_ESCAPE) || in->click) { overlay = Overlay::None; play(Sfx::Select); }
}

void Game::prop(int f, double x, bool flip) {
    cast.push_back({&props, f * 48, 0, 48, 40, int(std::floor(x)) - 24, FEET - 39, FEET - 4, flip, 0, f == P_CAP ? 6 : 13});
}
void Game::bubble(int q, double x, int y) {
    const bool ready = questReady(st, Quest(q));
    if (st.quests[q] == QuestState::New || ready) c->text(int(x), y + int(std::sin(time * .1) * 2), ready ? "?" : "!", ready ? GREEN : GOLDC, Canvas::Title, 1);
}
void Game::chestSpot(std::vector<Spot>& spots, int i, double x, int action) {
    if (!st.opened(i)) spots.push_back({x, i == STRONGBOX ? "Take the strongbox" : i == KEY_CHEST && !st.hasKey() ? "Royal chest (locked)" : "Open the chest", action});
}
void Game::takeChest(int i) {
    const int gold = st.gold, potions = st.potions;
    if (!openChest(st, i)) { play(Sfx::Deny); say("The royal seal is locked. Maybe the key to the castle opens it too."); return; }
    const double x = hx - cam;
    burst(x, 172, GOLDC, 34, 1.8);
    if (i == STRONGBOX) { play(Sfx::Buy); say("A heavy box with the seal of the store. The shopkeeper will want to see this."); notify("You recover the strongbox"); return; }
    std::string got;
    auto add = [&](const std::string& s) { got += (got.empty() ? "" : ", ") + s; };
    if (st.gold > gold) add(std::to_string(st.gold - gold) + " gold");
    if (st.potions > potions) add(st.potions - potions == 1 ? "a potion" : std::to_string(st.potions - potions) + " potions");
    const int r = CHESTS[i].relic;
    if (r >= 0) { add(RELIC_INFO[r].name); notify(std::string("Relic: ") + RELIC_INFO[r].name); }
    play(r >= 0 ? Sfx::Level : Sfx::Coin);
    say("You open the chest and find: " + (got.empty() ? "potions, but you cannot carry more" : got) + "." + (r >= 0 ? std::string(" From now on ") + RELIC_INFO[r].effect + "." : ""));
}
void Game::startTalk(int q) {
    talk = q; paid = false; sel = 0; msgT = 0;
    if (finishQuest(st, Quest(q))) {
        paid = true;
        speech = TALK[q].thanks;
        play(Sfx::Level);
        const QuestDef& d = QUEST_INFO[q];
        msg = "Reward: " + (d.relic >= 0 ? std::string(RELIC_INFO[d.relic].name) + " (" + RELIC_INFO[d.relic].effect + "), " : "") + (d.gold ? std::to_string(d.gold) + " gold, " : "") + std::to_string(d.xp) + " xp" + (q == BOX_QUEST ? ", 10% discount" : "");
    } else {
        speech = st.quests[q] == QuestState::New ? TALK[q].ask : st.quests[q] == QuestState::Active ? TALK[q].wait : TALK[q].after;
        msg = st.quests[q] == QuestState::Done ? "" : std::string(QUEST_INFO[q].title) + (st.quests[q] == QuestState::Active ? ":  " + std::to_string(questProgress(st, Quest(q))) + " / " + std::to_string(questGoal(Quest(q))) : "");
    }
}
bool Game::levelChoice() {  // mejora al subir de nivel; falso si no hay ninguna pendiente
    if (!canLevelUp(st)) return false;
    int k = row({"Strength: +15% damage", "Vitality: +25 max hp", "Focus: +1 energy"});
    if (k >= 0) {
        levelUp(st, Upgrade(k));
        hpShown = st.hp;
        play(Sfx::Level);
        say("You are now level " + std::to_string(st.level()) + ".");
    }
    return true;
}
void Game::talkBox() {  // charla con un vecino: retrato, texto y respuestas
    const int q = talk;
    c->frame(40, 46, 400, 66, 0xFF17112A, 0xFFB58A45, 240);
    c->frame(46, 52, 54, 54, 0xFF3A2E5C, 0xFF5E4030);
    c->sprite(portraits, q * 48, 0, 48, 48, 49, 57);
    c->text(108, 50, QUEST_INFO[q].giver, GOLDC, Canvas::Bold);
    c->paragraph(108, 64, 324, speech, CREAM, size_t(msgT) * 2);
    if (levelChoice()) { c->text(240, 114, "Level up!  Choose an improvement", GOLDC, Canvas::Title, 1); return; }
    if (size_t(msgT) * 2 < speech.size() && accept()) { msgT = 1000; return; }  // primero se completa el texto
    int k;
    if (st.quests[q] == QuestState::New) {
        k = row({"I will help you", "Not now"});
        if (k == 0) {
            st.quests[q] = QuestState::Active;
            if (questReady(st, Quest(q))) { startTalk(q); return; }  // ya lo tenia
            play(Sfx::Buy);
            notify("New quest  -  J: journal");
        }
    } else k = row({paid ? "Thank you" : "Goodbye"});
    if (k >= 0 || key(VK_ESCAPE)) {
        talk = -1; sel = 0;
        if (k != 0 || st.quests[q] != QuestState::Active) play(Sfx::Select);
        say(scene == Scene::Store ? "What else do you need?" : "You are in the town entrance.");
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
Mood Game::forestMood(double camX) const {
    Mood m;
    m.outdoors = true;
    m.skyAmbient = {.36f, .40f, .60f}; m.groundAmbient = {.17f, .17f, .19f};
    m.sunDir = {-.62f, .50f, .605f}; m.sunColor = {1.9f, .95f, .50f};         // ultimo sol entre los troncos
    m.rimColor = {1.6f, .85f, .5f};
    m.mistColor = {.24f, .15f, .30f}; m.mist = .75f;
    m.shadowSkew = .85f; m.shadowLength = 1.2f;
    if (camX < -900) return m;  // pelea: las luces son las de su fondo
    if (!rested) m.torches.push_back({float(864 - camX), 160, 130, 1.7f, FIRE, true});
    for (int x : {242, 498, 640, 1036, 1206, 1424}) m.torches.push_back({float(x - camX), 156, 62, .8f, {.25f, 1.1f, .9f}, false});
    std::erase_if(m.torches, [](const Torch& t) { return t.x < -90 || t.x > 570; });
    return m;
}
void Game::drawForest(const Texture& wall, const Floor& floor, const Mood& m, double camX, int farOff) {
    renderer.render(*c, m, {{&forestFar, farOff}}, wall, floor, float(camX), cast, time, PANEL);
    cast.clear();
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
int Game::walk(double minX, double maxX, const std::vector<Spot>& spots) {
    const Spot* spot = nullptr;
    for (auto& s : spots) if (std::abs(s.x - hx) < 26 && (!spot || std::abs(s.x - hx) < std::abs(spot->x - hx))) spot = &s;
    int action = -1;
    bool menuButton = over(414, 4, 62, 18);
    c->frame(414, 4, 62, 18, menuButton ? 0xFF7A2156 : 0xFF17112A, 0xFFB58A45, 225);
    c->text(445, 6, "Menu [Esc]", CREAM, Canvas::Small, 1);
    if (key(VK_ESCAPE) || (menuButton && in->click)) { overlay = Overlay::Pause; sel = 0; walkTo = -1; return -1; }
    std::string flask = "Potions: " + std::to_string(st.potions) + "  [P]";
    int fw = c->textWidth(flask) + 12;
    bool drink = over(4, 42, fw, 17);
    c->frame(4, 42, fw, 17, drink ? 0xFF7A2156 : 0xFF17112A, 0xFF5E4030, 225);
    c->text(10, 44, flask, st.potions ? CREAM : DIM);
    if (key('P') || (drink && in->click)) {
        int before = st.hp;
        if (drinkPotion(st)) { hpShown = st.hp; play(Sfx::Heal); say("You drink a potion. You recover " + std::to_string(st.hp - before) + " hp."); }
        else { play(Sfx::Deny); say(st.potions ? "You are not hurt." : "You have no potions. The store sells them."); }
    }

    bool book = over(8 + fw, 42, 66, 17), ready = false;
    for (int i = 0; i < QUESTS; i++) ready |= questReady(st, Quest(i));
    c->frame(8 + fw, 42, 66, 17, book ? 0xFF7A2156 : 0xFF17112A, ready ? GREEN : 0xFF5E4030, 225);
    c->text(41 + fw, 44, "Journal [J]", ready ? GREEN : CREAM, Canvas::Small, 1);
    if (key('J') || (book && in->click)) { overlay = Overlay::Journal; walkTo = -1; play(Sfx::Select); return -1; }

    int d = (in->down[VK_RIGHT] || in->down['D']) - (in->down[VK_LEFT] || in->down['A']);
    if (d) walkTo = -1;
    else if (in->click && in->my < PANEL && !drink && !book) {
        walkTo = std::clamp(in->mx + cam, minX, maxX - 14);
        walkAction = -1;
        for (auto& s : spots) if (std::abs(s.x - walkTo) < 26) { walkTo = s.x; walkAction = s.action; }
    }
    if (!d && walkTo >= 0) {
        if (std::abs(walkTo - hx) < 2) { action = walkAction; walkTo = -1; }
        else d = walkTo > hx ? 1 : -1;
    }
    walking = d != 0;
    if (d) { hx = std::clamp(hx + d * 1.7, minX, maxX - 14); left = d < 0; }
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
    for (int i = 0; i < 2; i++) if (std::abs(TOWN_CHEST[i] - k - 240) < 270) prop(st.opened(i) ? P_CHEST_OPEN : P_CHEST, TOWN_CHEST[i] - k, i == 1);
    for (int i = 0; i < 3; i++) if (std::abs(FOLK_X[i] - k - 240) < 270) {
        cast.push_back({&folk[i], (time + i * 23) / 13 % 6 * SW, 0, SW, SH, int(FOLK_X[i]) - k - SW / 2, FEET - 90, FEET - 2, hx < FOLK_X[i], 0, 14});
    }
    walker(heroesSmall[st.weapon], walking && talk < 0, hx - k, left);
    drawTown(cam, PANEL);
    static const int above[3] = {122, 131, 118};
    if (talk < 0) for (int i = 0; i < 3; i++) bubble(i, FOLK_X[i] - k, above[i]);
    if (time % 9 == 0) parts.push_back({307.0 - k, 44, .15, -.35, 0, 70, 0xFF6A4F80});
    drawParticles();
    panel();
    if (talk < 0) c->text(240, 253, "A / D or arrows: walk    E: enter or talk    or click where you want to go", DIM, Canvas::Small, 1);
    hud();
    if (talk >= 0) { talkBox(); return; }
    std::vector<Spot> spots{{34, "Go to the forest", 3}, {267, "Go to store", 0}, {745, "Go to dungeon", 1}, {1040, st.hasKey() ? "Fight King" : "Castle gate (locked)", 2}};
    for (int i = 0; i < 3; i++) spots.push_back({FOLK_X[i] - 20, std::string("Talk to ") + QUEST_INFO[i].giver, 10 + i});
    for (int i = 0; i < 2; i++) chestSpot(spots, i, TOWN_CHEST[i], 20 + i);
    int a = walk(14, town.w, spots);
    if (a >= 20) takeChest(a - 20);
    else if (a >= 10) { hx = FOLK_X[a - 10] - 32; left = false; walking = false; startTalk(a - 10); }  // de frente al vecino
    if (a == 0) go(Scene::Store);
    if (a == 1) go(Scene::Dungeon);
    if (a == 2 && st.hasKey()) beginFight(KING_ID, -1);
    if (a == 2 && !st.hasKey()) { play(Sfx::Deny); say("The castle gate is locked. The king's great wolf wears the key around its neck, in the forest to the west."); }
    if (a == 3) go(Scene::Forest);
}

void Game::forestScene() {
    static constexpr double CAMP = 862;
    double stop = 14;  // el camino esta cortado por el primer enemigo que siga en pie
    int next_ = -1;
    for (int i = 0; i < int(FOREST.size()) && next_ < 0; i++) if (!st.cleared(i)) { next_ = i; stop = FOREST_X[i] + (FOREST[i] == GREAT_WOLF_ID ? 62 : 34); }
    hx = std::max(hx, stop);
    cam = std::clamp(hx - 240, 0.0, double(forest.w - 480));
    int k = int(cam);
    auto seenAt = [&](double x) { return std::abs(x - k - 240) < 270; };
    Mood m = forestMood(k);
    for (int i = 0; i < 5; i++) {
        const int id = i + 2;
        if (!seenAt(FOREST_CHEST[i])) continue;
        if (id != STRONGBOX) prop(st.opened(id) ? P_CHEST_OPEN : P_CHEST, FOREST_CHEST[i] - k, true); else if (!st.opened(id)) prop(P_BOX, FOREST_CHEST[i] - k, true);
    }
    for (int i = 0; i < CAPS_TOTAL; i++) if (!(st.caps >> i & 1) && seenAt(CAP_X[i])) {
        prop(P_CAP, CAP_X[i] - k);
        m.torches.push_back({float(CAP_X[i] - k), 172, 48, .8f, {1.6f, 1.0f, .3f}, false});
    }
    if (!st.horse && seenAt(HORSE_X)) prop(P_HORSE, HORSE_X - k);
    for (int i = 0; i < int(FOREST.size()); i++) if (!st.cleared(i) && FOREST_X[i] - k < 560) walker(enemiesSmall[FOREST[i]], false, FOREST_X[i] - k, false);
    walker(heroesSmall[st.weapon], walking, hx - k, left);
    drawForest(forest, woods, m, k, int(k * .35));
    if (time % 14 == 0) parts.push_back({fx.unit() * 480, 90 + fx.unit() * 90, fx.unit() * .5 - .25, fx.unit() * .3 - .15, 0, 90, 0xFFD8F27A});  // luciernagas
    drawParticles();
    panel();
    c->text(240, 253, "A / D or arrows: walk    E: choose    P: potion    or click where you want to go", DIM, Canvas::Small, 1);
    drawPopups();
    hud();
    std::vector<Spot> spots{{1545, "Go to town entrance", 0}};
    if (next_ < 0 || next_ > 2) spots.push_back({CAMP, rested ? "The fire has gone out" : "Rest by the fire", 1});
    if (next_ >= 0) spots.push_back({stop + 6, std::string("Fight ") + ENEMIES[FOREST[next_]].name + " (Lv " + std::to_string(ENEMIES[FOREST[next_]].level) + ")", 2});
    for (int i = 0; i < 5; i++) if (FOREST_CHEST[i] >= stop) chestSpot(spots, i + 2, FOREST_CHEST[i], 10 + i);
    for (int i = 0; i < CAPS_TOTAL; i++) if (CAP_X[i] >= stop && !(st.caps >> i & 1)) spots.push_back({CAP_X[i], "Pick the golden cap", 20 + i});
    if (HORSE_X >= stop && !st.horse) spots.push_back({HORSE_X, "Pick up the wooden horse", 30});
    int a = walk(stop, forest.w, spots);
    if (a >= 10 && a < 20) takeChest(a - 8);
    if (a >= 20 && a < 30) {
        st.caps |= 1 << (a - 20);
        burst(hx - k, 178, GOLDC, 20, 1.3);
        play(Sfx::Coin);
        notify("Golden caps: " + std::to_string(std::min(st.capCount(), CAPS_NEEDED)) + " / " + std::to_string(CAPS_NEEDED));
        say(st.quests[CAPS_QUEST] == QuestState::New ? "A golden cap, warm to the touch. Somebody in town may know what it is for."
            : questReady(st, CAPS_QUEST) ? "You have enough golden caps. Elda is waiting for them in town." : "You put the golden cap in your bag.");
    }
    if (a == 30) { st.horse = 1; play(Sfx::Coin); notify("You find a wooden horse"); say(st.quests[HORSE_QUEST] == QuestState::New ? "A small wooden horse with a red mane. Some child must be missing it." : "A wooden horse with a red mane. Tom will be happy!"); }
    if (a == 0) go(Scene::Town);
    if (a == 1) {
        if (rested) { play(Sfx::Deny); say("Only warm ashes are left. The fire will burn again after you visit the town."); }
        else {
            int before = st.hp;
            st.hp = std::max(st.hp, std::min(st.maxHp(), st.hp + st.maxHp() / 2));
            hpShown = st.hp; rested = true; play(Sfx::Heal);
            popups.push_back({hx - k, 120, "+" + std::to_string(st.hp - before), GREEN, 0});
            say("You rest by the fire and recover " + std::to_string(st.hp - before) + " hp.");
        }
    }
    if (a == 2) beginFight(FOREST[next_], next_);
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
    int a = walk(14, dungeon.w, {{40, "Go to town entrance", 0}, {300, "Fight Skeleton (Lv 2)", 1}, {480, "Fight Camelot Soldier (Lv 8)", 2}});
    if (a == 0) go(Scene::Town);
    if (a > 0) beginFight(a - 1, -1);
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
    if (talk < 0) bubble(BOX_QUEST, 318, 62);
    if (talk >= 0) { talkBox(); return; }
    int k = menu({"Heal 25 hp (" + std::to_string(price(st, HEAL_COST)) + " g)", "Potion (" + std::to_string(price(st, POTION_COST)) + " g)  " + std::to_string(st.potions) + "/" + std::to_string(MAX_POTIONS),
                  more ? "Weapon (" + std::to_string(price(st, WEAPONS[st.weapon + 1].cost)) + " g)" : "Weapon (none)", "Talk", "Go to town"}, 7, 249, 90, 17, 4, false);
    if (k == 0) {
        int before = st.hp;
        Buy b = buyHp(st);
        if (b == Buy::Ok) { hpShown = st.hp; popups.push_back({120, 100, "+" + std::to_string(st.hp - before), GREEN, 0}); play(Sfx::Coin); say("The shopkeeper treats your wounds. You have " + std::to_string(st.hp) + " hp."); }
        else { play(Sfx::Deny); say(b == Buy::Max ? "You are not hurt." : "You do not have enough gold to buy hp."); }
    } else if (k == 1) {
        Buy b = buyPotion(st);
        if (b == Buy::Ok) { popups.push_back({120, 100, "Potion", GREEN, 0}); play(Sfx::Coin); say("You buy a potion. It heals " + std::to_string(st.potionHeal()) + " hp, even in the middle of a fight."); }
        else { play(Sfx::Deny); say(b == Buy::Max ? "You cannot carry more potions." : "You do not have enough gold to buy a potion."); }
    } else if (k == 2) {
        Buy b = buyWeapon(st);
        if (b == Buy::Ok) { play(Sfx::Buy); upgraded = 90; popups.push_back({120, 92, ARMOR[st.weapon], GOLDC, 0}); say(std::string("You now have a ") + WEAPONS[st.weapon].name + ". New skill: " + WEAPONS[st.weapon].skill + ". " + WEAPONS[st.weapon].help); }
        else { play(Sfx::Deny); say(b == Buy::NoGold ? "You do not have enough gold to buy a weapon." : "You already have the most powerful weapon!"); }
    } else if (k == 3) startTalk(BOX_QUEST);
    else if (k == 4) go(Scene::Town);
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
    const bool king = enemyId == KING_ID, wild = forestSpot >= 0, den = enemyId == GREAT_WOLF_ID;
    int s = shake ? (time % 2 ? 1 : -1) * (1 + shake / 5) : 0;
    Mood m;
    if (king) {
        m.skyAmbient = {.46f, .34f, .58f}; m.groundAmbient = {.26f, .11f, .15f};
        m.sunDir = {-.30f, .62f, .72f}; m.sunColor = {.50f, .28f, .46f};      // luz del vitral
        m.rimColor = {1.7f, .7f, .75f};
        m.mistColor = {.20f, .07f, .16f}; m.mist = .3f;
        m.torches.push_back({240, 50, 150, .7f, {1.2f, .5f, 1.1f}, false});
    } else if (wild) {
        m = forestMood(-1000);
        if (den) {  // de noche, con la luna y los hongos
            m.skyAmbient = {.26f, .32f, .56f}; m.groundAmbient = {.12f, .11f, .17f};
            m.sunColor = {.62f, .76f, 1.25f}; m.rimColor = {.85f, 1.0f, 1.6f};
            m.mistColor = {.10f, .13f, .24f}; m.mist = .8f;
        }
        for (int x : {132, 376}) m.torches.push_back({float(x - s), 150, 110, 1.1f, {.25f, 1.1f, .9f}, false});
    } else {
        m = dungeonMood(5000);  // solo el ambiente: las antorchas son las de este fondo
        m.rimColor = {.8f, .85f, 1.35f};
    }
    if (!wild) for (int x : {142, 338}) m.torches.push_back({float(x - s), king ? 87.f : 79.f, 190, king ? 1.25f : 1.9f, FIRE, true});
    auto drawEnemy = [&] { fighter(enemies[enemyId], ef, eX - s, true, eFlash); };
    bool enemyFront = phase == Phase::EnemyAttack;
    if (!enemyFront) drawEnemy();
    fighter(heroes[st.weapon], hf, hX - s, false, hFlash);
    if (enemyFront) drawEnemy();
    if (wild) drawForest(den ? battleDen : battleForest, woodsNear, m, 8 + s, den ? 700 : 60 + forestSpot * 70);
    else drawInside(king ? battleThrone : battleDungeon, king ? marbleNear : cryptNear, m, 8 + s);
    drawParticles();
}

static constexpr u32 BLUEC = 0xFFBFE6FF;
struct IntentInfo { const char* name; u32 color; const char* hint; };
static const IntentInfo INTENTS[int(Intent::Count)] = {
    {"Strike", CREAM, ""},
    {"Heavy blow", REDC, "A heavy blow is coming: it hits twice as hard. Dodge it or block it!"},
    {"Guard", BLUEC, "It will guard: your blows do little. A good moment to recover."},
    {"Venom", GREEN, "Its bite is poisonous, unless you dodge it or block it."},
    {"Howl", GOLDC, "It will not attack this turn, but it will hit harder afterwards. Your chance!"},
    {"Steal", GOLDC, "It wants your gold! Dodge or block. If you win, you get it back."}};

// Un turno: ya se resolvio en logic.cpp; aca se muestra por partes.
void Game::beginRound(Act a) {
    if (!canUse(st, fight, a)) {
        play(Sfx::Deny);
        say(a != Act::Potion ? "You do not have enough energy. Attacking and blocking give you energy." : st.potions ? "You are not hurt." : "You have no potions left.");
        return;
    }
    round = playRound(st, fight, a, rng);
    std::string t = std::string("The ") + ENEMIES[enemyId].name;
    if (!round.enemyActs) t = "You stun it: " + t + " loses its turn.";
    else switch (round.intent) {
    case Intent::Guard: t += " guards."; break;
    case Intent::Howl: t += enemyId == KING_ID ? " roars with rage. He will hit harder!" : " howls. It will hit harder!"; break;
    default:
        t += round.intent == Intent::Heavy ? " throws a heavy blow." : round.intent == Intent::Venom ? " bites." : round.intent == Intent::Steal ? " reaches for your purse." : " attacks.";
        if (round.dodged) t += " You dodge it. Your next attack will hit harder!";
        else if (round.blocked) t += " You block most of it.";
        else if (!round.playerHit) t += " It misses.";
        else if (round.poisoned) t += " You are poisoned!";
        else if (round.goldLost) t += " It steals " + std::to_string(round.goldLost) + " gold!";
    }
    if (a == Act::Skill && round.damageDealt) t += std::string(" You use ") + WEAPONS[st.weapon].skill + ".";
    else if (a == Act::Attack && round.damageDealt) t += std::string(" You attack with your ") + WEAPONS[st.weapon].name + ".";
    say(t);
    if (a == Act::Potion) { setPhase(Phase::HeroDrinks); play(Sfx::Heal); }
    else if (round.enemyActs) enemyTurn();
    else heroTurn();
}
void Game::enemyTurn() {
    setPhase(isAttack(round.intent) ? Phase::EnemyAttack : Phase::EnemyCast);
    if (round.intent == Intent::Howl) play(Sfx::Howl);
}
void Game::heroTurn() {
    if (round.outcome == Outcome::PlayerDead) setPhase(Phase::HeroDies);
    else if (round.damageDealt) setPhase(Phase::HeroAttack);
    else settle();
}
void Game::settle() {
    if (!round.poisonTaken && !round.poisonDealt) { endRound(); return; }
    setPhase(Phase::Poison);
    if (round.poisonTaken) { hpShown -= round.poisonTaken; popups.push_back({HERO_X - 6, 96, "-" + std::to_string(round.poisonTaken), GREEN, 0}); burst(HERO_X, 150, 0xFF7ED957, 12, 1); }
    if (round.poisonDealt) { enemyShown -= round.poisonDealt; popups.push_back({ENEMY_X, 96, "-" + std::to_string(round.poisonDealt), GREEN, 0}); burst(ENEMY_X, 150, 0xFF7ED957, 12, 1); }
}
void Game::endRound() {
    hpShown = st.hp;
    enemyShown = std::max(0, fight.enemyHp);
    round.poisonTaken = round.poisonDealt = 0;
    bool over_ = fight.enemyHp <= 0;
    setPhase(over_ ? Phase::EnemyDies : Phase::Menu);
    if (over_) { play(Sfx::Die); return; }
    const char* hint = INTENTS[int(fight.intent)].hint;  // cada intencion se explica la primera vez
    if (!(seen >> int(fight.intent) & 1) && *hint) { seen |= 1 << int(fight.intent); say(hint); }
}

void Game::battleInfo() {  // energia, intencion y estados
    int n = st.maxEnergy(), w = 48 + n * 11;
    c->frame(4, 42, w, 17, 0xFF17112A, 0xFF5E4030, 225);
    c->text(10, 44, "Energy", CREAM);
    for (int i = 0; i < n; i++) for (int j = -3; j <= 3; j++) { int q = 3 - std::abs(j); c->rect(50 + i * 11 - q, 50 + j, 2 * q + 1, 1, i < fight.energy ? (j < 0 ? 0xFFFFE38A : 0xFFE0A63A) : 0xFF3D3260); }
    if (fight.poison) c->text(10, 61, "Poisoned (" + std::to_string(fight.poison) + ")", GREEN);
    int y = 61;
    if (fight.enemyPoison) { c->text(470, y, "Poisoned (" + std::to_string(fight.enemyPoison) + ")", GREEN, Canvas::Small, 2); y += 12; }
    if (fight.rage) c->text(470, y, "Fury x" + std::to_string(fight.rage), REDC, Canvas::Small, 2);
    if (phase != Phase::Menu) return;
    const IntentInfo& i = INTENTS[int(fight.intent)];
    bool alarm = fight.intent == Intent::Heavy;
    c->frame(306, 42, 170, 17, alarm ? 0xFF4A1426 : 0xFF17112A, alarm && time / 14 % 2 ? REDC : 0xFF5E4030, 225);
    c->text(314, 44, "Next:", DIM);
    c->text(344, 44, fight.intent == Intent::Howl && enemyId == KING_ID ? "War cry" : i.name, i.color, Canvas::Bold);
    if (int d = intentDamage(fight)) c->text(468, 44, std::to_string(d) + " dmg", i.color, Canvas::Small, 2);
}

void Game::battleScene() {
    const EnemyDef& e = ENEMIES[enemyId];
    const bool beastly = enemyId >= SPIDER_ID;
    pt++;
    int hr = IDLE + time / 10 % 6, er = IDLE + time / 11 % 6, hf = 0, ef = 0;
    double hX = HERO_X, eX = ENEMY_X;
    int sinceHit = pt - IMPACT;
    bool recoil = sinceHit >= 0 && sinceHit < 20;
    int flash = sinceHit >= 0 && sinceHit < 5 ? 125 : 0;

    if (phase == Phase::HeroDrinks) {
        hr = GUARD;
        if (pt == 6) { hpShown += round.healed; popups.push_back({150, 96, "+" + std::to_string(round.healed), GREEN, 0}); }
        if (pt < 26) for (int i = 0; i < 2; i++) parts.push_back({HERO_X + fx.unit() * 44 - 22, 198 - fx.unit() * 30, 0, -.8 - fx.unit(), 0, 34, fx.below(2) ? GREEN : 0xFFF6EFD5});
        if (pt >= 40) enemyTurn();
    } else if (phase == Phase::EnemyAttack) {
        const bool heavy = round.intent == Intent::Heavy;
        er = swingFrame(pt); eX -= lunge(pt);
        if (pt == 9) play(Sfx::Swing);
        if (round.dodged && pt == IMPACT - 4) { play(Sfx::Dodge); popups.push_back({130, 96, "Dodge!", BLUEC, 0}); }
        if (pt == IMPACT && !round.dodged) {
            hpShown -= round.damageTaken;
            if (round.playerHit) {
                popups.push_back({150, 96, (round.blocked ? "Blocked -" : "-") + std::to_string(round.damageTaken), round.blocked ? BLUEC : REDC, 0});
                if (round.goldLost) popups.push_back({150, 70, "-" + std::to_string(round.goldLost) + " gold", GOLDC, -10});
                burst(HERO_X + 6, 150, round.blocked ? BLUEC : round.poisoned ? 0xFF7ED957 : 0xFFE0412F, heavy ? 40 : 22, heavy ? 2.6 : 1.8);
                shake = round.blocked ? 7 : heavy ? 24 : 14;
                play(round.blocked ? Sfx::Block : Sfx::Hurt);
            } else { popups.push_back({150, 96, "Miss", BLUEC, 0}); play(Sfx::Dodge); }
        }
        if (round.dodged) {
            int d = pt - (IMPACT - 6);
            if (d >= 0 && d < 30) { hr = DODGE + (d < 5 ? 0 : d < 22 ? 1 : 2); hX -= std::sin(d / 30.0 * 3.14) * 50; }
        } else if (round.blocked) { if (pt > 6) hr = GUARD; if (recoil) hX -= std::sin(sinceHit / 20.0 * 3.14) * 8; }
        else if (recoil) {
            hr = round.playerHit ? HURT + sinceHit / 10 : DODGE + std::min(2, sinceHit / 5);
            hf = round.playerHit ? flash : 0; hX -= std::sin(sinceHit / 20.0 * 3.14) * (heavy ? 30 : 18);
        }
        if (pt >= SWING_END) heroTurn();
    } else if (phase == Phase::EnemyCast) {
        const bool howl = round.intent == Intent::Howl;
        er = !howl ? GUARD : beastly ? DODGE + (pt < 7 ? 0 : pt < 36 ? 1 : 2) : ATTACK + (pt < 7 ? 0 : 1);
        if (round.act == Act::Block || round.act == Act::Dodge) hr = GUARD;
        if (pt == 8) {
            popups.push_back({338, 82, howl ? "Fury!" : "Guard", howl ? REDC : BLUEC, 0});
            if (howl) shake = 16; else play(Sfx::Block);
            burst(ENEMY_X - 6, 140, howl ? 0xFFFF6A5A : BLUEC, 22, 1.6);
        }
        if (pt >= 44) heroTurn();
    } else if (phase == Phase::HeroAttack) {
        const bool skill = round.act == Act::Skill, guarded = round.enemyActs && round.intent == Intent::Guard && !(skill && st.weapon == 2);
        hr = swingFrame(pt); hX += lunge(pt);
        if (guarded) er = GUARD;
        if (pt == 9) play(Sfx::Swing);
        if (skill && pt < IMPACT) parts.push_back({hX + fx.unit() * 40 - 20, 190 - fx.unit() * 80, 0, -.6, 0, 20, GOLDC});
        if (pt == IMPACT) {
            bool big = skill || round.wasCounter || round.critical;
            enemyShown = std::max(0, enemyShown - round.damageDealt);
            popups.push_back({338, 88, (round.critical ? "Critical! -" : round.wasCounter ? "Counter! -" : guarded ? "Guarded -" : "-") + std::to_string(round.damageDealt), big ? GOLDC : guarded ? BLUEC : 0xFFFFFFFF, 0});
            if (skill) popups.push_back({338, 60, st.weapon == 0 ? "Stunned!" : WEAPONS[st.weapon].skill, GOLDC, -8});
            if (round.healed) { hpShown += round.healed; popups.push_back({150, 96, "+" + std::to_string(round.healed), GREEN, 0}); }
            burst(ENEMY_X - 8, 146, enemyId == SKELETON_ID ? 0xFFF6EFD5 : beastly && !guarded ? 0xFFE0412F : 0xFFFFC04A, big ? 40 : 24, big ? 2.6 : 1.9);
            shake = big ? 18 : 10; play(guarded ? Sfx::Block : Sfx::Hit);
        }
        if (recoil && !guarded) { er = HURT + sinceHit / 10; ef = flash; eX += std::sin(sinceHit / 20.0 * 3.14) * 16; }
        if (pt >= SWING_END) settle();
    } else if (phase == Phase::Poison) {
        if (pt >= 34) endRound();
    } else if (phase == Phase::EnemyDies) {
        er = DEATH + std::min(4, pt / 9);
        if (pt == 33) { burst(ENEMY_X + 10, 200, 0xFF9C8D9C, 20, 1.2); shake = 8; }
        if (pt >= 75) {
            if (enemyId == KING_ID) { go(Scene::Win); pt = 74; }
            else {
                collectReward(st, fight);
                if (noteVictory(st, enemyId)) notify("Soldiers at rest: " + std::to_string(st.soldiers) + " / " + std::to_string(SOLDIERS_NEEDED));
                if (forestSpot >= 0) st.forest |= 1 << forestSpot;
                popups.push_back({240, 80, "+" + std::to_string(e.gold + fight.stolen) + " gold   +" + std::to_string(e.xp) + " xp", GOLDC, -60});
                say(enemyId == GREAT_WOLF_ID ? "The Great Wolf falls. You take the key to the castle gate from its collar!"
                                             : "The enemy screams \"Arg!\" as it dies. You gain experience points and find gold.");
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
    const bool fighting = phase != Phase::Victory && phase != Phase::EnemyDies && phase != Phase::HeroDies;
    if (fighting) {  // el panel deja lugar para explicar la accion elegida
        std::string text; std::swap(text, msg); panel(); std::swap(text, msg);
        c->text(10, PANEL + 3, msg.substr(0, size_t(msgT) * 2), CREAM);
    } else panel();
    hud();
    c->frame(306, 4, 170, 36, 0xFF17112A, 0xFFB58A45, 225);
    c->text(314, 7, e.name, CREAM, Canvas::Bold);
    c->text(468, 7, "Lv " + std::to_string(e.level), DIM, Canvas::Small, 2);
    c->frame(314, 23, 154, 13, 0xFF3A1020, INK);
    int fill = std::max(0, enemyShown) * 152 / e.hp;
    c->rect(315, 24, fill, 11, 0xFFB92E37); c->rect(315, 24, fill, 3, 0xFFE65D4E);
    c->text(391, 23, std::to_string(std::max(0, enemyShown)), CREAM, Canvas::Small, 1);
    if (fighting) battleInfo();
    if (fight.counter && phase == Phase::Menu) c->text(156, 88 + int(std::sin(time * .1) * 2), "Counter ready!", GOLDC, Canvas::Bold, 1);

    if (phase == Phase::Victory) {
        if (pt < 20) { row({"", "", ""}, false); return; }
        if (canLevelUp(st)) {
            c->text(240, 104, "Level up!  Choose an improvement", GOLDC, Canvas::Title, 1);
            const int before = st.level();
            levelChoice();
            if (st.level() != before) { pt = 0; burst(HERO_X, 150, GOLDC, 40, 2.4); }
            return;
        }
        if (forestSpot >= 0) {
            int k = row({"Keep going", "Go to town entrance"});
            if (k == 0) go(Scene::Forest);
            if (k == 1) go(Scene::Town);
            return;
        }
        // El tercer boton repite el texto del primero a proposito: ahi esta el secreto del juego original.
        int k = row({"Go to town entrance", "Go to dungeon", "Go to town entrance"});
        if (k == 0) go(Scene::Town);
        if (k == 1) go(Scene::Dungeon);
        if (k == 2) go(Scene::Egg);
        return;
    }
    const WeaponDef& w = WEAPONS[st.weapon];
    static const Act acts[5] = {Act::Attack, Act::Block, Act::Dodge, Act::Skill, Act::Potion};
    int dim = 0;
    for (int i = 0; i < 5; i++) if (!canUse(st, fight, acts[i])) dim |= 1 << i;
    const bool ready = phase == Phase::Menu;
    int k = menu({"Attack", "Block", "Dodge", w.skill, "Potion (" + std::to_string(st.potions) + ")", "Run"}, 7, 251, 75, 16, 3, false, ready, dim);
    if (!ready) return;
    const std::string help[6] = {"Hit with your " + std::string(w.name) + ". +1 energy", st.has(SHIELD) ? "Take very little damage. No poison or theft. +1 energy" : "Take a third of the damage. No poison or theft. +1 energy", "Avoid an attack and prepare a stronger blow. -1 energy",
        std::string(w.help) + " -2 energy", "Recover " + std::to_string(st.potionHeal()) + " hp before the enemy acts", forestSpot >= 0 ? "Go back to the trail. The enemy recovers" : "Escape. The enemy recovers"};
    c->text(10, PANEL + 14, help[sel], DIM);
    if (k >= 0 && k < 5) beginRound(acts[k]);
    else if (k == 5) go(forestSpot >= 0 ? Scene::Forest : Scene::Town);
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
            if (st.hp <= 0) { enemyId = SKELETON_ID; forestSpot = -1; go(Scene::Lose); }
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
    int k = menu({"2", "8", "Go to town entrance?"}, 9, 249, 150, 17, 6, false, !rolling, eggDone ? 3 : 0);
    if (eggDone && (k == 0 || k == 1)) { play(Sfx::Deny); say("The numbers are gone. Win another fight in the dungeon to play again."); }
    else if (k == 0 || k == 1) {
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
    int k = row({"Wake up in town", "Load Game", "Main Menu"}, overlay == Overlay::None);
    if (k == 0) { defeat(st); woke = true; go(Scene::Town); }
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
