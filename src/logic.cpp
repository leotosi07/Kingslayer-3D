#include "logic.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

Fight startFight(int enemy) { return {enemy, ENEMIES[enemy].hp, false}; }

Round attack(State& s, Fight& f, Rng& r) {
    Round o;
    // 80% de recibir el golpe; con menos de 20 de vida, siempre.
    o.playerHit = r.unit() > .2 || s.hp < 20;
    if (o.playerHit) {
        o.damageTaken = std::max(0, ENEMIES[f.enemy].level * 5 - r.below(s.xp));
        s.hp -= o.damageTaken;
    }
    o.damageDealt = WEAPONS[s.weapon].power + r.below(s.xp) + 1;
    o.wasCounter = f.counter;
    if (f.counter) o.damageDealt = o.damageDealt * 3 / 2;
    f.counter = false;

    if (s.hp <= 0) {  // si caen los dos a la vez, pierde el jugador (igual que el original)
        o.damageDealt = 0;
        o.outcome = Outcome::PlayerDead;
        return o;
    }
    f.enemyHp -= o.damageDealt;
    if (f.enemyHp <= 0) o.outcome = f.enemy == KING_ID ? Outcome::KingDead : Outcome::EnemyDead;
    return o;
}

void dodge(Fight& f) { f.counter = true; }

int goldReward(int enemy) { return int(ENEMIES[enemy].level * 6.7); }

void collectReward(State& s, int enemy) {
    s.gold += goldReward(enemy);
    s.xp += ENEMIES[enemy].level;
}

Buy buyHp(State& s) {
    if (s.gold < 10) return Buy::NoGold;
    s.gold -= 10;
    s.hp += 10;
    return Buy::Ok;
}

Buy buyWeapon(State& s) {
    if (s.weapon + 1 >= int(WEAPONS.size())) return Buy::MaxWeapon;
    int cost = WEAPONS[s.weapon + 1].cost;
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

// Una partida por linea: xp hp gold weapon|fecha|nombre. Las lineas danadas se ignoran.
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
        for (auto& s : saves)
            o << s.state.xp << ' ' << s.state.hp << ' ' << s.state.gold << ' ' << s.state.weapon << '|' << s.when << '|' << s.state.name << '\n';
        o.flush();
        if (!o) return false;
    }
    std::remove(path.c_str());
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}
