// Juega miles de partidas con las reglas reales y dos formas de jugar, para cuidar la dificultad.
//   atenta: mira lo que anuncia el enemigo y responde.   apurada: ataca siempre.
#include "../src/logic.h"
#include <cstdio>

static int failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FALLO linea %d: %s\n", __LINE__, #c); failed++; } } while (0)

static Act careful(const State& s, const Fight& f) {
    auto can = [&](Act a) { return canUse(s, f, a); };
    const bool hit = isAttack(f.intent), low = s.hp <= intentDamage(f) * 1.2 + f.poisonPower || s.hp < s.maxHp() * 35 / 100;
    if (!hit) return low && can(Act::Potion) ? Act::Potion : f.intent == Intent::Guard && s.weapon != 2 ? Act::Attack : can(Act::Skill) ? Act::Skill : Act::Attack;
    if (s.weapon == 0 && f.intent == Intent::Heavy && can(Act::Skill)) return Act::Skill;
    if (f.intent == Intent::Heavy || f.intent == Intent::Venom || low) return can(Act::Dodge) ? Act::Dodge : Act::Block;
    if (f.counter) return can(Act::Skill) && s.weapon >= 2 ? Act::Skill : Act::Attack;
    if (f.energy >= 3 && can(Act::Skill)) return Act::Skill;
    return Act::Attack;
}
static Act hasty(const State& s, const Fight& f) { return s.hp < s.maxHp() * 35 / 100 && canUse(s, f, Act::Potion) ? Act::Potion : Act::Attack; }
using Policy = Act (*)(const State&, const Fight&);

struct Stats { int fights = 0, turns = 0, deaths = 0; bool won = false; int levels = 0; };
static bool fight(State& s, int enemy, Policy p, Rng& r, Stats& t) {
    Fight f = startFight(s, enemy, r);
    t.fights++;
    for (int n = 0; n < 200; n++) {
        Round o = playRound(s, f, p(s, f), r);
        t.turns++;
        if (o.outcome == Outcome::PlayerDead) { t.deaths++; defeat(s); return false; }
        if (o.outcome != Outcome::Continue) {
            collectReward(s, f);
            noteVictory(s, enemy);
            while (canLevelUp(s)) { levelUp(s, Upgrade(t.levels++ % 3)); }
            return true;
        }
    }
    return false;
}
static const int ALL = (1 << RELICS) - 1;
static double odds(int enemy, int weapon, int points, Policy p, double* turns = nullptr, int relics = 0) {
    Rng r(3);
    int won = 0;
    Stats t;
    for (int i = 0; i < 4000; i++) {
        State s;
        s.weapon = weapon; s.potions = 2; s.relics = relics;
        for (int k = 0; k < points; k++) levelUp(s, Upgrade(k % 3));
        s.hp = s.maxHp();
        won += fight(s, enemy, p, r, t);
    }
    if (turns) *turns = t.turns / 4000.;
    return won / 40.;
}

// Una partida entera: pelea en la mazmorra lo que haga falta, avanza por el bosque y va por el rey.
static Stats campaign(Policy p, Rng& r, bool explore = false) {  // explore: hace las misiones y abre los cofres
    State s;
    Stats t;
    auto shop = [&] {
        while (buyWeapon(s) == Buy::Ok) {}
        while (s.hp < s.maxHp() * (s.weapon == 3 ? 100 : 55) / 100 && buyHp(s) == Buy::Ok) {}  // sin la espada, ahorra
        while (s.weapon > 0 && s.potions < 2 && s.gold > 60 && buyPotion(s) == Buy::Ok) {}
    };
    while (t.fights < 200) {
        if (explore) for (int q = 0; q < QUESTS; q++) { if (s.quests[q] == QuestState::New) s.quests[q] = QuestState::Active; finishQuest(s, Quest(q)); }
        if (explore) { openChest(s, 0); openChest(s, KEY_CHEST); }
        while (canLevelUp(s)) levelUp(s, Upgrade(t.levels++ % 3));
        shop();
        const int before = t.fights;
        int need = s.cleared(2) ? 2 : s.weapon >= 1 ? 1 : 9;  // arma recomendada para cada mitad del bosque
        if (!s.hasKey() && s.weapon >= need) {
            bool rested = false;
            for (int i = 0; i < int(FOREST.size()); i++) {
                if (s.cleared(i)) continue;
                if (i >= 3 && s.weapon < 2) break;
                if (i >= 3 && !rested) { rested = true; s.hp = std::max(s.hp, std::min(s.maxHp(), s.hp + s.maxHp() / 2)); }
                if (s.hp < s.maxHp() / 2 && !drinkPotion(s)) break;
                if (!fight(s, FOREST[i], p, r, t)) break;
                s.forest |= 1 << i;
                if (explore) {  // lo que aparece detras de cada enemigo
                    static const int behind[7] = {2, 3, -1, STRONGBOX, 5, 6, -1};
                    if (behind[i] >= 0) openChest(s, behind[i]);
                    s.caps |= i < CAPS_TOTAL ? 1 << i : 0;
                    if (i == 4) s.horse = 1;
                }
            }
        } else if (s.hasKey() && s.weapon == 3 && s.potions >= 2 && (!explore || s.quests[SOLDIERS_QUEST] == QuestState::Done)) {
            if (fight(s, KING_ID, p, r, t)) { t.won = true; return t; }
        }
        if (t.fights == before) fight(s, s.hp > s.maxHp() * 2 / 3 && s.weapon >= 1 && s.level() >= 3 ? SOLDIER_ID : SKELETON_ID, p, r, t);
    }
    return t;
}

int main() {
    printf("%% de victorias con la vida llena y 2 pociones (atenta / apurada, turnos)\n");
    struct Case { int enemy, weapon, points; };
    for (Case c : {Case{SKELETON_ID, 0, 0}, {GOBLIN_ID, 0, 0}, {GOBLIN_ID, 1, 1}, {SPIDER_ID, 1, 1}, {WOLF_ID, 1, 1}, {SOLDIER_ID, 1, 1}, {SOLDIER_ID, 2, 2}, {GREAT_WOLF_ID, 1, 2},
                   {GREAT_WOLF_ID, 2, 2}, {GREAT_WOLF_ID, 2, 3}, {KING_ID, 2, 4}, {KING_ID, 3, 3}, {KING_ID, 3, 4}, {KING_ID, 3, 5}}) {
        double n, a = odds(c.enemy, c.weapon, c.points, careful, &n), b = odds(c.enemy, c.weapon, c.points, hasty);
        printf("  %-16s %-10s nivel %d: %5.1f / %5.1f   %4.1f\n", ENEMIES[c.enemy].name, WEAPONS[c.weapon].name, c.points + 1, a, b, n);
    }
    // Los primeros enemigos perdonan; los jefes castigan a quien no mira las intenciones.
    CHECK(odds(SKELETON_ID, 0, 0, hasty) > 97); CHECK(odds(GOBLIN_ID, 0, 0, careful) > 95);
    double boss = odds(GREAT_WOLF_ID, 2, 3, careful), kingOdds = odds(KING_ID, 3, 4, careful);
    CHECK(boss > 50 && boss < 85); CHECK(boss - odds(GREAT_WOLF_ID, 2, 3, hasty) > 20);
    CHECK(kingOdds > 80 && kingOdds < 99); CHECK(odds(KING_ID, 3, 4, hasty) < 10);
    CHECK(odds(GREAT_WOLF_ID, 1, 2, careful) < 35);  // ir con la daga no alcanza
    double richBoss = odds(GREAT_WOLF_ID, 2, 3, careful, nullptr, ALL), richKing = odds(KING_ID, 3, 5, careful, nullptr, ALL);
    printf("con todas las reliquias: Gran Lobo %.1f, Rey %.1f (apurada %.1f)\n", richBoss, richKing, odds(KING_ID, 3, 5, hasty, nullptr, ALL));
    for (int i = 0; i < RELICS; i++) printf("  solo %-17s Gran Lobo %.1f, Rey nivel 5 %.1f\n", RELIC_INFO[i].name, odds(GREAT_WOLF_ID, 2, 3, careful, nullptr, 1 << i), odds(KING_ID, 3, 4, careful, nullptr, 1 << i));
    {
        Rng r(12); int won = 0; double fights = 0, turns = 0, deaths = 0; const int N = 500;
        for (int i = 0; i < N; i++) { Stats t = campaign(careful, r, true); won += t.won; fights += t.fights; turns += t.turns; deaths += t.deaths; }
        printf("atenta, con misiones y cofres: termina %.1f%%, %.1f peleas, %.0f turnos, %.1f derrotas\n", 100. * won / N, fights / N, turns / N, deaths / N);
        CHECK(won > N * .99);
    }
    double played[2];
    for (Policy p : {careful, hasty}) {
        Rng r(11);
        Stats sum;
        int won = 0;
        const int N = 500;
        for (int i = 0; i < N; i++) { Stats t = campaign(p, r); won += t.won; sum.fights += t.fights; sum.turns += t.turns; sum.deaths += t.deaths; }
        printf("%s: termina %.1f%%, %.1f peleas, %.0f turnos, %.1f derrotas\n", p == careful ? "atenta " : "apurada", 100. * won / N, sum.fights / double(N), sum.turns / double(N), sum.deaths / double(N));
        if (p == careful) { CHECK(won > N * .99); CHECK(sum.fights / double(N) > 20 && sum.fights / double(N) < 40); CHECK(sum.deaths / double(N) < 2); }
        played[p == hasty] = sum.fights / double(N);
    }
    CHECK(played[1] > played[0] * 2);
    printf(failed ? "%d pruebas fallaron\n" : "Dificultad dentro de lo esperado\n", failed);
    return failed != 0;
}
