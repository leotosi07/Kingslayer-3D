// Reglas del juego, sin graficos. Portadas de game.js, combat.js y gameLogic.js.
#pragma once
#include <array>
#include <random>
#include <string>
#include <vector>

struct WeaponDef { const char* name; int power, cost; };
struct EnemyDef { const char* name; int level, hp; };

inline constexpr std::array<WeaponDef, 4> WEAPONS{{
    {"rod", 5, 0}, {"dagger", 30, 50}, {"rusted axe", 50, 100}, {"sword", 100, 150}}};
inline constexpr std::array<EnemyDef, 3> ENEMIES{{
    {"Skeleton", 2, 15}, {"Camelot Soldier", 8, 60}, {"King", 20, 300}}};
inline constexpr int KING_ID = 2;
inline constexpr int MAX_SAVES = 9;

struct State {
    int xp = 0, hp = 100, gold = 30, weapon = 0;
    std::string name;
};

class Rng {
public:
    explicit Rng(unsigned seed) : gen(seed) {}
    double unit() { return std::uniform_real_distribution<double>(0, 1)(gen); }   // Math.random()
    int below(int n) { return n > 0 ? int(unit() * n) : 0; }                      // floor(random * n)
private:
    std::mt19937 gen;
};

enum class Outcome { Continue, EnemyDead, PlayerDead, KingDead };

struct Fight {
    int enemy = 0, enemyHp = 0;
    bool counter = false;  // se gana al esquivar: el proximo ataque pega +50%
};

struct Round {
    bool playerHit = false, wasCounter = false;
    int damageTaken = 0, damageDealt = 0;
    Outcome outcome = Outcome::Continue;
};

Fight startFight(int enemy);
Round attack(State& s, Fight& f, Rng& r);  // el enemigo golpea y el jugador responde
void dodge(Fight& f);
void collectReward(State& s, int enemy);
int goldReward(int enemy);

enum class Buy { Ok, NoGold, MaxWeapon };
Buy buyHp(State& s);
Buy buyWeapon(State& s);
std::string inventory(const State& s);

std::array<int, 10> rollNumbers(Rng& r);
bool applyPick(State& s, const std::array<int, 10>& nums, int guess);  // true = gano 20 de oro

struct Save { State state; std::string when; };
std::vector<Save> readSaves(const std::string& path);
bool writeSaves(const std::string& path, const std::vector<Save>& saves);
