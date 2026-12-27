#include "logic.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

// ------------------------------------------------------------ niveles
int xpFor(int level) { return 6 * level * (level - 1); }  // 12, 36, 72, 120...
bool canLevelUp(const State& s) { return s.level() < MAX_LEVEL && s.xp >= xpFor(s.level() + 1); }
void levelUp(State& s, Upgrade u) {
    if (u == Upgrade::Strength) s.strength++;
    if (u == Upgrade::Vitality) { s.vitality++; s.hp += 25; }
    if (u == Upgrade::Focus) s.focus++;
}

// ------------------------------------------------------------ misiones y cofres
int questProgress(const State& s, Quest q) {
    int n = q == CAPS_QUEST ? s.capCount() : q == HORSE_QUEST ? s.horse : q == SOLDIERS_QUEST ? s.soldiers : int(s.opened(STRONGBOX));
    return std::min(n, questGoal(q));
}
int questGoal(Quest q) { return q == CAPS_QUEST ? CAPS_NEEDED : q == SOLDIERS_QUEST ? SOLDIERS_NEEDED : 1; }
bool questReady(const State& s, Quest q) { return s.quests[q] == QuestState::Active && questProgress(s, q) >= questGoal(q); }
bool finishQuest(State& s, Quest q) {
    if (!questReady(s, q)) return false;
    const QuestDef& d = QUEST_INFO[q];
    s.quests[q] = QuestState::Done;
    s.gold += d.gold;
    s.xp += d.xp;
    if (d.relic >= 0) s.relics |= 1 << d.relic;
    return true;
}
bool openChest(State& s, int i) {
    if (s.opened(i) || (i == KEY_CHEST && !s.hasKey())) return false;
    const ChestDef& c = CHESTS[i];
    s.chests |= 1 << i;
    s.gold += c.gold;
    s.potions = std::min(MAX_POTIONS, s.potions + c.potions);
    if (c.relic >= 0) s.relics |= 1 << c.relic;
    return true;
}
bool noteVictory(State& s, int enemy) {
    if (enemy != SOLDIER_ID || s.quests[SOLDIERS_QUEST] != QuestState::Active || s.soldiers >= SOLDIERS_NEEDED) return false;
    s.soldiers++;
    return true;
}

// ------------------------------------------------------------ combate
static Intent nextIntent(const Fight& f, Rng& r) {
    auto odds = ENEMIES[f.enemy].odds;
    // No repite golpe fuerte, guardia ni aullido, y deja de aullar con la furia al maximo.
    if (f.intent == Intent::Heavy || f.intent == Intent::Guard || f.intent == Intent::Howl) odds[int(f.intent)] = 0;
    if (f.rage >= 2) odds[int(Intent::Howl)] = 0;
    int total = 0;
    for (int o : odds) total += o;
    int pick = r.below(total);
    for (int i = 0; i < int(odds.size()); i++) if ((pick -= odds[i]) < 0) return Intent(i);
    return Intent::Strike;
}

Fight startFight(const State& s, int enemy, Rng& r) {
    Fight f;
    f.enemy = enemy;
    f.enemyHp = ENEMIES[enemy].hp;
    f.energy = std::min(s.maxEnergy(), 2 + s.focus);
    f.intent = nextIntent(f, r);
    if (f.intent == Intent::Heavy) f.intent = Intent::Strike;  // el primer turno no castiga a quien recien aprende
    return f;
}

bool isAttack(Intent i) { return i != Intent::Guard && i != Intent::Howl; }
static double intentScale(Intent i) {
    switch (i) {
    case Intent::Strike: return 1;
    case Intent::Heavy: return 2.1;
    case Intent::Venom: return .6;
    case Intent::Steal: return .5;
    default: return 0;
    }
}
int intentDamage(const Fight& f) { return int(ENEMIES[f.enemy].damage * intentScale(f.intent) * (1 + f.rage * .25) + .5); }
int energyCost(Act a) { return a == Act::Dodge ? 1 : a == Act::Skill ? 2 : 0; }
bool canUse(const State& s, const Fight& f, Act a) { return a == Act::Potion ? s.potions > 0 && s.hp < s.maxHp() : f.energy >= energyCost(a); }

static int heal(State& s, int amount) {  // nunca baja la vida de quien ya tenia de mas (partidas viejas)
    int got = std::clamp(s.maxHp() - s.hp, 0, amount);
    s.hp += got;
    return got;
}

Round playRound(State& s, Fight& f, Act a, Rng& r) {
    Round o;
    o.act = a;
    o.intent = f.intent;
    f.energy -= energyCost(a);
    if (a == Act::Potion) { s.potions--; o.healed = heal(s, s.potionHeal()); }
    const bool skill = a == Act::Skill;
    o.enemyActs = !(skill && s.weapon == 0);

    // --- el enemigo cumple lo que anuncio
    if (o.enemyActs && isAttack(f.intent)) {
        o.dodged = a == Act::Dodge;
        o.blocked = a == Act::Block;
        // 20% de fallar un golpe normal; con menos de 20 de vida, nunca falla (igual que el original).
        bool miss = f.intent == Intent::Strike && r.unit() <= .2 && s.hp >= 20;
        o.playerHit = !o.dodged && !miss;
        if (o.playerHit) {
            double d = intentDamage(f) * (.85 + r.unit() * .3) * (!o.blocked ? 1 : s.has(SHIELD) ? .15 : .3);
            o.damageTaken = std::max(1, int(d + .5));
            s.hp -= o.damageTaken;
            if (!o.blocked && f.intent == Intent::Venom && !s.has(CLOAK)) { o.poisoned = true; f.poison = 3; f.poisonPower = std::max(2, ENEMIES[f.enemy].damage * 35 / 100); }
            if (!o.blocked && f.intent == Intent::Steal) { o.goldLost = std::min(s.gold, 8 + r.below(5)); s.gold -= o.goldLost; f.stolen += o.goldLost; }
        }
        if (o.dodged) f.counter = true;
    } else if (o.enemyActs && f.intent == Intent::Howl) f.rage++;
    if (s.hp <= 0) { o.outcome = Outcome::PlayerDead; return o; }  // si cae, su golpe no llega a contar

    // --- responde el jugador
    if (a == Act::Attack || skill) {
        double power = WEAPONS[s.weapon].power * (1 + s.strength * .15);
        double d = power * (.95 + r.unit() * .3) + 1;
        if (skill) d *= s.weapon == 0 ? 1.1 : s.weapon == 1 ? 1.3 : 2;
        o.wasCounter = f.counter;
        if (f.counter) d *= 1.5;
        f.counter = false;
        if (o.enemyActs && f.intent == Intent::Guard && !(skill && s.weapon == 2)) d *= .35;
        if (s.has(COIN) && r.unit() < .12) { o.critical = true; d *= 2; }
        o.damageDealt = std::max(1, int(d + .5));
        f.enemyHp -= o.damageDealt;
        if (skill && s.weapon == 1) { f.enemyPoison = 3; f.enemyPoisonPower = std::max(2, int(power * .4)); }
        int back = skill && s.weapon == 3 ? o.damageDealt / 4 : 0;
        if (s.has(FANG)) back += std::max(1, o.damageDealt / 14);
        if (back) o.healed = heal(s, back);
    }
    if (a == Act::Attack || a == Act::Block) f.energy = std::min(s.maxEnergy(), f.energy + 1);

    // --- venenos: el del jugador nunca lo mata
    if (f.enemyHp > 0 && f.enemyPoison > 0) { f.enemyPoison--; o.poisonDealt = f.enemyPoisonPower; f.enemyHp -= o.poisonDealt; }
    if (f.enemyHp <= 0) { o.outcome = f.enemy == KING_ID ? Outcome::KingDead : Outcome::EnemyDead; return o; }
    if (f.poison > 0 && !o.poisoned) { f.poison--; o.poisonTaken = std::min(s.hp - 1, f.poisonPower); s.hp -= o.poisonTaken; }

    // --- proxima intencion; el jefe del bosque se enfurece a mitad de la pelea
    f.intent = nextIntent(f, r);
    if (f.enemy == GREAT_WOLF_ID && !f.halfway && f.enemyHp < ENEMIES[f.enemy].hp / 2) { f.halfway = true; f.intent = Intent::Howl; }
    return o;
}

void collectReward(State& s, const Fight& f) {
    s.gold += ENEMIES[f.enemy].gold + f.stolen;
    s.xp += ENEMIES[f.enemy].xp;
}
void defeat(State& s) { s.hp = s.maxHp() / 2; s.gold -= s.gold / 2; }

// ------------------------------------------------------------ tienda y minijuego
int price(const State& s, int cost) { return s.quests[BOX_QUEST] == QuestState::Done ? cost * 9 / 10 : cost; }
Buy buyHp(State& s) {
    if (s.hp >= s.maxHp()) return Buy::Max;
    if (s.gold < price(s, HEAL_COST)) return Buy::NoGold;
    s.gold -= price(s, HEAL_COST);
    heal(s, 25);
    return Buy::Ok;
}
Buy buyPotion(State& s) {
    if (s.potions >= MAX_POTIONS) return Buy::Max;
    if (s.gold < price(s, POTION_COST)) return Buy::NoGold;
    s.gold -= price(s, POTION_COST);
    s.potions++;
    return Buy::Ok;
}
bool drinkPotion(State& s) {
    if (s.potions <= 0 || s.hp >= s.maxHp()) return false;
    s.potions--;
    heal(s, s.potionHeal());
    return true;
}
Buy buyWeapon(State& s) {
    if (s.weapon + 1 >= int(WEAPONS.size())) return Buy::Max;
    int cost = price(s, WEAPONS[s.weapon + 1].cost);
    if (s.gold < cost) return Buy::NoGold;
    s.gold -= cost;
    s.weapon++;
    return Buy::Ok;
}

std::string inventory(const State& s) {
    std::string o;
    for (int i = 0; i <= s.weapon; i++) o += (i ? ", " : "") + std::string(WEAPONS[i].name);
    return o;
}

std::array<int, 10> rollNumbers(Rng& r) {
    std::array<int, 10> n;
    for (int& v : n) v = r.below(11);
    return n;
}

bool applyPick(State& s, const std::array<int, 10>& nums, int guess) {
    bool win = std::find(nums.begin(), nums.end(), guess) != nums.end();
    if (win) s.gold += 20; else s.hp -= 20;
    return win;
}

// Una partida por linea: xp hp gold weapon strength vitality focus potions forest
//                        chests relics caps horse soldiers mision1..mision4|fecha|nombre.
// Las de la version 0.1 traen solo los 4 primeros numeros y las de la 0.2, los 9 primeros. Las lineas danadas se ignoran.
std::vector<Save> readSaves(const std::string& path) {
    std::vector<Save> out;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line) && int(out.size()) < MAX_SAVES) {
        size_t a = line.find('|'), b = a == std::string::npos ? a : line.find('|', a + 1);
        if (b == std::string::npos) continue;
        Save s;
        std::istringstream nums(line.substr(0, a));
        if (!(nums >> s.state.xp >> s.state.hp >> s.state.gold >> s.state.weapon)) continue;
        if (s.state.xp < 0 || s.state.hp <= 0 || s.state.gold < 0 || s.state.weapon < 0 ||
            s.state.weapon >= int(WEAPONS.size())) continue;
        State& t = s.state;
        int x[5];
        if (nums >> x[0] >> x[1] >> x[2] >> x[3] >> x[4]) {
            bool ok = x[4] >= 0 && x[4] < 1 << FOREST.size() && x[3] <= MAX_POTIONS && x[0] + x[1] + x[2] < MAX_LEVEL;
            for (int i = 0; i < 4; i++) ok &= x[i] >= 0 && x[i] <= MAX_LEVEL;
            if (!ok) continue;
            t.strength = x[0]; t.vitality = x[1]; t.focus = x[2]; t.potions = x[3]; t.forest = x[4];
            int y[5 + QUESTS], n = 0;
            while (n < 5 + QUESTS && nums >> y[n]) n++;
            if (n == 5 + QUESTS) {
                static const int top[5] = {(1 << CHESTS.size()) - 1, (1 << RELICS) - 1, (1 << CAPS_TOTAL) - 1, 1, SOLDIERS_NEEDED};
                for (int i = 0; i < n; i++) ok &= y[i] >= 0 && y[i] <= (i < 5 ? top[i] : int(QuestState::Done));
                if (!ok) continue;
                t.chests = y[0]; t.relics = y[1]; t.caps = y[2]; t.horse = y[3]; t.soldiers = y[4];
                for (int i = 0; i < QUESTS; i++) t.quests[i] = QuestState(y[5 + i]);
            }
        }
        s.when = line.substr(a + 1, b - a - 1);
        s.state.name = line.substr(b + 1);
        out.push_back(s);
    }
    return out;
}

bool writeSaves(const std::string& path, const std::vector<Save>& saves) {
    // Se escribe aparte y se reemplaza, para no perder todo si algo falla a mitad de camino.
    std::string tmp = path + ".tmp";
    {
        std::ofstream o(tmp, std::ios::trunc);
        for (auto& s : saves) {
            o << s.state.xp << ' ' << s.state.hp << ' ' << s.state.gold << ' ' << s.state.weapon << ' ' << s.state.strength << ' ' << s.state.vitality
              << ' ' << s.state.focus << ' ' << s.state.potions << ' ' << s.state.forest
              << ' ' << s.state.chests << ' ' << s.state.relics << ' ' << s.state.caps << ' ' << s.state.horse << ' ' << s.state.soldiers;
            for (QuestState q : s.state.quests) o << ' ' << int(q);
            o << '|' << s.when << '|' << s.state.name << '\n';
        }
        o.flush();
        if (!o) return false;
    }
    std::remove(path.c_str());
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}
