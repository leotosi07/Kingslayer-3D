// Reglas del juego, sin graficos. Nacen de game.js, combat.js y gameLogic.js; el combate por intenciones es nuevo.
#pragma once
#include <array>
#include <random>
#include <string>
#include <vector>

// ------------------------------------------------------------ balance: aca se cambian todos los numeros
struct WeaponDef { const char* name; int power, cost; const char* skill; const char* help; };
inline constexpr std::array<WeaponDef, 4> WEAPONS{{
    {"rod", 8, 0, "Stun", "Hits first. The enemy loses its turn."},
    {"dagger", 13, 60, "Venom Stab", "Hits and poisons the enemy for 3 turns."},
    {"rusted axe", 19, 170, "Sunder", "Huge blow that ignores guard."},
    {"sword", 27, 340, "Royal Slash", "Double damage. Heals part of it."}}};

// Lo que el enemigo anuncia antes de cada turno.
enum class Intent { Strike, Heavy, Guard, Venom, Howl, Steal, Count };
struct EnemyDef { const char* name; int level, hp, damage, gold, xp; std::array<int, int(Intent::Count)> odds; };  // odds: peso de cada intencion
inline constexpr std::array<EnemyDef, 7> ENEMIES{{
    //                                      golpe fuerte guardia veneno aullido robo
    {"Skeleton", 2, 34, 9, 14, 5, {6, 2, 2, 0, 0, 0}},
    {"Camelot Soldier", 8, 120, 17, 40, 14, {4, 3, 3, 0, 0, 0}},
    {"King", 20, 520, 28, 200, 120, {4, 3, 2, 0, 1, 0}},
    {"Goblin", 3, 60, 11, 22, 10, {4, 1, 2, 0, 0, 4}},
    {"Giant Spider", 4, 66, 11, 24, 12, {3, 2, 0, 4, 0, 0}},
    {"Wolf", 5, 80, 14, 28, 14, {5, 4, 0, 0, 2, 0}},
    {"Great Wolf", 10, 280, 16, 90, 50, {4, 3, 0, 2, 1, 0}}}};
enum EnemyId { SKELETON_ID, SOLDIER_ID, KING_ID, GOBLIN_ID, SPIDER_ID, WOLF_ID, GREAT_WOLF_ID };

// El bosque: peleas en orden, desde la entrada hasta la guarida. Las vencidas quedan vencidas.
inline constexpr std::array<int, 7> FOREST{GOBLIN_ID, SPIDER_ID, WOLF_ID, GOBLIN_ID, SPIDER_ID, WOLF_ID, GREAT_WOLF_ID};
inline constexpr int MAX_SAVES = 9, MAX_LEVEL = 10, MAX_POTIONS = 5, POTION_COST = 20, HEAL_COST = 10;

// Reliquias: premios de cofres y misiones. Todas las que se tienen hacen efecto a la vez.
enum Relic { HERBS, COIN, SHIELD, CLOAK, FANG, RELICS };
struct RelicDef { const char* name; const char* effect; };
inline constexpr std::array<RelicDef, RELICS> RELIC_INFO{{
    {"Healer's Herbs", "potions heal 75% instead of 50%"},
    {"Lucky Coin", "12% chance of a critical hit"},
    {"Veteran's Shield", "blocking stops twice as much"},
    {"Silk Cloak", "venom cannot poison you"},
    {"Wolf Fang", "your hits heal a little"}}};

// Misiones de los vecinos.
enum Quest { CAPS_QUEST, HORSE_QUEST, SOLDIERS_QUEST, BOX_QUEST, QUESTS };
enum class QuestState { New, Active, Done };
inline constexpr int CAPS_NEEDED = 5, CAPS_TOTAL = 6, SOLDIERS_NEEDED = 5;
struct QuestDef { const char* giver; const char* title; int gold, xp, relic; };  // relic: -1 = ninguna
inline constexpr std::array<QuestDef, QUESTS> QUEST_INFO{{
    {"Elda", "Bring Elda 5 golden caps", 0, 10, HERBS},
    {"Tom", "Find Tom's wooden horse", 0, 10, COIN},
    {"Bram", "Give rest to 5 Camelot Soldiers", 20, 16, SHIELD},
    {"Shopkeeper", "Recover the stolen strongbox", 0, 14, -1}}};  // el premio del tendero es un descuento

// Cofres: los dos primeros estan en el pueblo y el resto en el bosque.
struct ChestDef { int gold, potions, relic; };
inline constexpr std::array<ChestDef, 7> CHESTS{{{10, 0, -1}, {25, 2, -1}, {0, 1, -1}, {15, 0, -1}, {0, 0, -1}, {0, 0, CLOAK}, {0, 1, FANG}}};
inline constexpr int KEY_CHEST = 1, STRONGBOX = 4;  // uno se abre con la llave del castillo; el otro es la caja del tendero

enum class Upgrade { Strength, Vitality, Focus };
struct State {
    int xp = 0, hp = 100, gold = 30, weapon = 0;
    int strength = 0, vitality = 0, focus = 0, potions = 1;
    int forest = 0;  // un bit por pelea de FOREST ya ganada
    int chests = 0, relics = 0, caps = 0, horse = 0, soldiers = 0;  // cofres, reliquias y hongos: un bit cada uno
    std::array<QuestState, QUESTS> quests{};
    std::string name;

    int maxHp() const { return 100 + vitality * 25; }
    int maxEnergy() const { return 3 + focus; }
    int level() const { return 1 + strength + vitality + focus; }
    bool cleared(int i) const { return forest >> i & 1; }
    bool has(Relic r) const { return relics >> r & 1; }
    bool opened(int chest) const { return chests >> chest & 1; }
    int capCount() const { int n = 0; for (int i = 0; i < CAPS_TOTAL; i++) n += caps >> i & 1; return n; }
    int potionHeal() const { return maxHp() * (has(HERBS) ? 75 : 50) / 100; }
    bool hasKey() const { return cleared(int(FOREST.size()) - 1); }  // la llave del castillo la tiene el Gran Lobo
};
int xpFor(int level);                 // experiencia total para llegar a ese nivel
bool canLevelUp(const State& s);
void levelUp(State& s, Upgrade u);

int questProgress(const State& s, Quest q);
int questGoal(Quest q);
bool questReady(const State& s, Quest q);    // aceptada y con todo listo para cobrar
bool finishQuest(State& s, Quest q);         // cobra el premio
bool openChest(State& s, int chest);         // falso si ya estaba abierto o falta la llave
bool noteVictory(State& s, int enemy);       // verdadero si la pelea sirvio para una mision

class Rng {
public:
    explicit Rng(unsigned seed) : gen(seed) {}
    double unit() { return std::uniform_real_distribution<double>(0, 1)(gen); }   // Math.random()
    int below(int n) { return n > 0 ? int(unit() * n) : 0; }                      // floor(random * n)
private:
    std::mt19937 gen;
};

// ------------------------------------------------------------ combate
enum class Act { Attack, Block, Dodge, Skill, Potion };
enum class Outcome { Continue, EnemyDead, PlayerDead, KingDead };

struct Fight {
    int enemy = 0, enemyHp = 0, energy = 2;
    Intent intent = Intent::Strike;       // lo que hara en este turno; se muestra al jugador
    bool counter = false;                 // se gana al esquivar un golpe: el proximo ataque pega +50%
    int poison = 0, poisonPower = 0;      // turnos y dano sobre el jugador
    int enemyPoison = 0, enemyPoisonPower = 0;
    int rage = 0;                         // aullidos: +25% de dano cada uno
    bool halfway = false;                 // el jefe ya se enfurecio
    int stolen = 0;                       // oro robado; vuelve si se lo vence
};

struct Round {
    Act act = Act::Attack;
    Intent intent = Intent::Strike;
    bool enemyActs = true;                // falso si quedo aturdido
    bool playerHit = false, wasCounter = false, dodged = false, blocked = false, poisoned = false, critical = false;
    int damageTaken = 0, damageDealt = 0, healed = 0, goldLost = 0, poisonTaken = 0, poisonDealt = 0;
    Outcome outcome = Outcome::Continue;
};

Fight startFight(const State& s, int enemy, Rng& r);
bool isAttack(Intent i);                          // golpes que se pueden esquivar o bloquear
int intentDamage(const Fight& f);                 // dano medio anunciado (0 si no ataca)
int energyCost(Act a);
bool canUse(const State& s, const Fight& f, Act a);
Round playRound(State& s, Fight& f, Act a, Rng& r);  // un turno completo; deja lista la proxima intencion
void collectReward(State& s, const Fight& f);
void defeat(State& s);                            // volver al pueblo despues de caer

enum class Buy { Ok, NoGold, Max };
int price(const State& s, int cost);              // 10% menos si se recupero la caja del tendero
Buy buyHp(State& s);
Buy buyPotion(State& s);
Buy buyWeapon(State& s);
bool drinkPotion(State& s);                       // fuera de combate
std::string inventory(const State& s);

std::array<int, 10> rollNumbers(Rng& r);
bool applyPick(State& s, const std::array<int, 10>& nums, int guess);  // true = gano 20 de oro

struct Save { State state; std::string when; };
std::vector<Save> readSaves(const std::string& path);
bool writeSaves(const std::string& path, const std::vector<Save>& saves);
