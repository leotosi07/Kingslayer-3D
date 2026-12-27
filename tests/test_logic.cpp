#include "../src/logic.h"
#include <cstdio>
#include <fstream>

static int failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FALLO linea %d: %s\n", __LINE__, #c); failed++; } } while (0)

int main() {
    Rng r(1);
    {   // tienda
        State s; CHECK(s.hp == 100 && s.gold == 30 && s.xp == 0);
        CHECK(buyWeapon(s) == Buy::NoGold && s.gold == 30);
        CHECK(buyHp(s) == Buy::Ok && s.hp == 110 && s.gold == 20);
        s.gold = 300;
        CHECK(buyWeapon(s) == Buy::Ok && s.gold == 250); CHECK(buyWeapon(s) == Buy::Ok && s.gold == 150);
        CHECK(buyWeapon(s) == Buy::Ok && s.gold == 0); CHECK(buyWeapon(s) == Buy::MaxWeapon);
        CHECK(inventory(s) == "rod, dagger, rusted axe, sword"); CHECK(buyHp(s) == Buy::NoGold);
    }
    {   // sin xp el dano es fijo; esquivar da +50% una sola vez
        State s; Fight f = startFight(1);
        dodge(f); CHECK(s.hp == 100 && f.enemyHp == 60);
        Round a = attack(s, f, r); CHECK(a.wasCounter && a.damageDealt == 9 && f.enemyHp == 51);
        a = attack(s, f, r); CHECK(!a.wasCounter && a.damageDealt == 6);
        CHECK(a.playerHit ? a.damageTaken == 40 : a.damageTaken == 0);
    }
    {   // probabilidad de recibir golpe: 80%, y 100% con poca vida
        int hits = 0, low = 0;
        for (int i = 0; i < 20000; i++) { State s; Fight f = startFight(0); hits += attack(s, f, r).playerHit; }
        for (int i = 0; i < 2000; i++) { State s; s.hp = 19; Fight f = startFight(0); low += attack(s, f, r).playerHit; }
        CHECK(hits > 15600 && hits < 16400); CHECK(low == 2000);
    }
    {   // recompensas y finales
        CHECK(goldReward(0) == 13 && goldReward(1) == 53);
        State s; collectReward(s, 1); CHECK(s.gold == 83 && s.xp == 8);
        State k; k.hp = 5; Fight f = startFight(KING_ID); f.enemyHp = 1; CHECK(attack(k, f, r).outcome == Outcome::PlayerDead);
        State w; w.hp = 1000; w.weapon = 3; f = startFight(KING_ID); int n = 0; Round o;
        do { o = attack(w, f, r); n++; } while (o.outcome == Outcome::Continue);
        CHECK(o.outcome == Outcome::KingDead && n == 3);
    }
    {   // minijuego secreto
        State s; std::array<int, 10> n{}; CHECK(!applyPick(s, n, 2) && s.hp == 80); n[9] = 8; CHECK(applyPick(s, n, 8) && s.gold == 50);
        bool lo = false, hi = false; for (int i = 0; i < 200; i++) for (int v : rollNumbers(r)) { CHECK(v >= 0 && v <= 10); lo |= v == 0; hi |= v == 10; } CHECK(lo && hi);
    }
    {   // guardado
        const char* p = "test_saves.txt"; Save a; a.state = {7, 55, 12, 2, "Ana | Paz"}; a.when = "2026-01-01 10:00";
        CHECK(writeSaves(p, {a, a})); CHECK(writeSaves(p, {a}));
        std::ofstream(p, std::ios::app) << "basura\n1 1 1 99|x|y\n";
        auto v = readSaves(p); CHECK(v.size() == 1 && v[0].state.name == "Ana | Paz" && v[0].state.weapon == 2 && v[0].state.hp == 55);
        std::remove(p);
    }
    printf(failed ? "%d pruebas fallaron\n" : "Todas las pruebas de reglas pasaron\n", failed);
    return failed != 0;
}
