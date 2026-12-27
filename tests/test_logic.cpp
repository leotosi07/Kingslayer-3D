#include "../src/logic.h"
#include <cstdio>
#include <fstream>

static int failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FALLO linea %d: %s\n", __LINE__, #c); failed++; } } while (0)

int main() {
    Rng r(1);
    auto start = [&](const State& s, int enemy, Intent i) { Fight f = startFight(s, enemy, r); f.intent = i; return f; };
    {   // tienda
        State s; CHECK(s.hp == 100 && s.gold == 30 && s.xp == 0 && s.potions == 1);
        CHECK(buyWeapon(s) == Buy::NoGold && s.gold == 30); CHECK(buyHp(s) == Buy::Max && s.gold == 30);
        s.hp = 60; CHECK(buyHp(s) == Buy::Ok && s.hp == 85 && s.gold == 20); CHECK(buyHp(s) == Buy::Ok && s.hp == 100 && s.gold == 10);
        CHECK(buyPotion(s) == Buy::NoGold); s.gold = 200;
        for (int i = 1; i < MAX_POTIONS; i++) CHECK(buyPotion(s) == Buy::Ok);
        CHECK(buyPotion(s) == Buy::Max && s.potions == MAX_POTIONS && s.gold == 200 - POTION_COST * (MAX_POTIONS - 1));
        s.gold = WEAPONS[1].cost + WEAPONS[2].cost + WEAPONS[3].cost;
        for (int i = 0; i < 3; i++) CHECK(buyWeapon(s) == Buy::Ok);
        CHECK(s.gold == 0 && buyWeapon(s) == Buy::Max && inventory(s) == "rod, dagger, rusted axe, sword");
        CHECK(!drinkPotion(s) && s.potions == MAX_POTIONS); s.hp = 10; CHECK(drinkPotion(s) && s.hp == 60 && s.potions == MAX_POTIONS - 1);
    }
    {   // esquivar evita el golpe, cuesta energia y prepara un contraataque que se usa una vez
        State s; Fight f = start(s, SOLDIER_ID, Intent::Heavy); CHECK(f.energy == 2);
        Round a = playRound(s, f, Act::Dodge, r); CHECK(a.dodged && !a.playerHit && s.hp == 100 && f.energy == 1 && f.counter);
        f.intent = Intent::Howl; a = playRound(s, f, Act::Attack, r); CHECK(a.wasCounter && a.damageDealt >= 12 && !f.counter && f.energy == 2);
        f.intent = Intent::Howl; a = playRound(s, f, Act::Attack, r); CHECK(!a.wasCounter && a.damageDealt <= 11);
        f.intent = Intent::Guard; playRound(s, f, Act::Dodge, r); CHECK(!f.counter);  // esquivar cuando nadie ataca no sirve
        f.energy = 0; CHECK(!canUse(s, f, Act::Dodge) && !canUse(s, f, Act::Skill) && canUse(s, f, Act::Block));
    }
    {   // bloquear reduce el dano y corta el veneno y el robo
        State s; Fight f = start(s, SPIDER_ID, Intent::Venom); playRound(s, f, Act::Block, r); CHECK(s.hp >= 97 && f.poison == 0 && f.energy == 3);
        f = start(s, GOBLIN_ID, Intent::Steal); playRound(s, f, Act::Block, r); CHECK(s.gold == 30 && f.stolen == 0);
        Round o = (f = start(s, GOBLIN_ID, Intent::Steal), playRound(s, f, Act::Attack, r)); CHECK(o.goldLost >= 8 && s.gold == 30 - o.goldLost);
        collectReward(s, f); CHECK(s.gold == 30 + ENEMIES[GOBLIN_ID].gold);  // lo robado vuelve al vencerlo
    }
    {   // el veneno dura 3 turnos y no mata
        State s; s.hp = 40; Fight f = start(s, SPIDER_ID, Intent::Venom); playRound(s, f, Act::Attack, r); CHECK(f.poison == 3);
        for (int i = 0; i < 3; i++) { f.intent = Intent::Guard; CHECK(playRound(s, f, Act::Block, r).poisonTaken == 3); }
        f.intent = Intent::Guard; CHECK(f.poison == 0 && playRound(s, f, Act::Block, r).poisonTaken == 0);
        s.hp = 2; f.poison = 2; f.poisonPower = 5; f.intent = Intent::Guard; playRound(s, f, Act::Block, r); CHECK(s.hp == 1);
    }
    {   // cada arma trae su habilidad
        State s; Fight f = start(s, KING_ID, Intent::Heavy); Round o = playRound(s, f, Act::Skill, r); CHECK(!o.enemyActs && s.hp == 100 && f.energy == 0);
        s.weapon = 1; f = start(s, KING_ID, Intent::Howl); o = playRound(s, f, Act::Skill, r); CHECK(f.enemyPoison == 2 && o.poisonDealt == 5);
        s.weapon = 2; f = start(s, KING_ID, Intent::Guard); CHECK(playRound(s, f, Act::Skill, r).damageDealt >= 36);
        f = start(s, KING_ID, Intent::Guard); CHECK(playRound(s, f, Act::Attack, r).damageDealt <= 9);
        s.weapon = 3; s.hp = 50; f = start(s, KING_ID, Intent::Howl); o = playRound(s, f, Act::Skill, r); CHECK(o.healed == o.damageDealt / 4 && s.hp == 50 + o.healed);
    }
    {   // un golpe normal acierta el 80%, y siempre con poca vida
        int hits = 0, low = 0;
        for (int i = 0; i < 20000; i++) { State s; Fight f = start(s, 0, Intent::Strike); hits += playRound(s, f, Act::Attack, r).playerHit; }
        for (int i = 0; i < 2000; i++) { State s; s.hp = 19; Fight f = start(s, 0, Intent::Strike); low += playRound(s, f, Act::Attack, r).playerHit; }
        CHECK(hits > 15600 && hits < 16400); CHECK(low == 2000);
    }
    {   // intenciones: nunca dos golpes fuertes ni dos guardias seguidas, y solo las de cada enemigo
        for (int e = 0; e < int(ENEMIES.size()); e++) {
            State s; Fight f = startFight(s, e, r); CHECK(f.intent != Intent::Heavy);
            for (int i = 0; i < 3000; i++) { Intent was = f.intent; f.enemyHp = 200; f.halfway = true; s.hp = 100; playRound(s, f, Act::Block, r);
                CHECK(ENEMIES[e].odds[int(f.intent)] > 0); CHECK(f.intent != was || was == Intent::Strike || was == Intent::Venom || was == Intent::Steal); CHECK(f.rage <= 2); }
        }
        State s; Fight f = start(s, GREAT_WOLF_ID, Intent::Strike); f.enemyHp = ENEMIES[GREAT_WOLF_ID].hp / 2 + 1; playRound(s, f, Act::Attack, r); CHECK(f.halfway && f.intent == Intent::Howl);
    }
    {   // niveles
        State s; CHECK(s.level() == 1 && !canLevelUp(s)); s.xp = xpFor(2); CHECK(canLevelUp(s)); levelUp(s, Upgrade::Vitality);
        CHECK(s.level() == 2 && s.maxHp() == 125 && s.hp == 125 && !canLevelUp(s)); s.xp = 9999; while (canLevelUp(s)) levelUp(s, Upgrade::Focus);
        CHECK(s.level() == MAX_LEVEL && s.maxEnergy() == 3 + 8);
    }
    {   // finales y derrota
        State k; k.hp = 5; Fight f = start(k, KING_ID, Intent::Strike); f.enemyHp = 1; CHECK(playRound(k, f, Act::Attack, r).outcome == Outcome::PlayerDead);
        k.gold = 31; defeat(k); CHECK(k.hp == 50 && k.gold == 16);
        State w; f = start(w, KING_ID, Intent::Guard); f.enemyHp = 1; CHECK(playRound(w, f, Act::Attack, r).outcome == Outcome::KingDead);
        CHECK(!w.hasKey()); w.forest = 1 << 6; CHECK(w.hasKey() && !w.cleared(0));
    }
    {   // misiones: se aceptan, se cumplen y se cobran una sola vez
        State s; s.gold = 0; CHECK(!finishQuest(s, CAPS_QUEST)); s.caps = 0b101111; CHECK(s.capCount() == 5 && !questReady(s, CAPS_QUEST));  // sin aceptar no se cobra
        s.quests[CAPS_QUEST] = QuestState::Active; CHECK(questReady(s, CAPS_QUEST) && finishQuest(s, CAPS_QUEST) && s.has(HERBS) && s.xp == 10 && s.potionHeal() == 75); CHECK(!finishQuest(s, CAPS_QUEST) && s.xp == 10);
        CHECK(!noteVictory(s, SOLDIER_ID)); s.quests[SOLDIERS_QUEST] = QuestState::Active; CHECK(!noteVictory(s, SKELETON_ID));
        for (int i = 0; i < SOLDIERS_NEEDED; i++) { CHECK(!questReady(s, SOLDIERS_QUEST)); CHECK(noteVictory(s, SOLDIER_ID)); }
        CHECK(!noteVictory(s, SOLDIER_ID) && finishQuest(s, SOLDIERS_QUEST) && s.has(SHIELD) && s.gold == 20);
        s.quests[BOX_QUEST] = QuestState::Active; CHECK(price(s, 280) == 280 && !questReady(s, BOX_QUEST)); CHECK(openChest(s, STRONGBOX) && finishQuest(s, BOX_QUEST) && price(s, 280) == 252 && price(s, HEAL_COST) == 9);
        s.gold = 54; CHECK(buyWeapon(s) == Buy::Ok && s.gold == 0);
    }
    {   // cofres
        State s; CHECK(openChest(s, 0) && s.gold == 40 && !openChest(s, 0) && s.gold == 40); CHECK(!openChest(s, KEY_CHEST)); s.forest = 1 << 6; s.potions = 4; CHECK(openChest(s, KEY_CHEST) && s.potions == MAX_POTIONS);
        CHECK(openChest(s, 5) && s.has(CLOAK) && openChest(s, 6) && s.has(FANG));
        int got = 0; for (auto& c : CHESTS) if (c.relic >= 0) got |= 1 << c.relic; for (auto& q : QUEST_INFO) if (q.relic >= 0) { CHECK(!(got >> q.relic & 1)); got |= 1 << q.relic; } CHECK(got == (1 << RELICS) - 1);  // cada reliquia se consigue en un solo lugar
    }
    {   // efectos de las reliquias
        State s; s.relics = 1 << CLOAK; Fight f = start(s, SPIDER_ID, Intent::Venom); playRound(s, f, Act::Attack, r); CHECK(f.poison == 0 && s.hp < 100);
        s = State{}; s.relics = 1 << SHIELD; f = start(s, KING_ID, Intent::Heavy); CHECK(playRound(s, f, Act::Block, r).damageTaken <= 10);
        s = State{}; s.relics = 1 << FANG; s.hp = 50; f = start(s, KING_ID, Intent::Howl); Round o = playRound(s, f, Act::Attack, r); CHECK(o.healed == 1 && s.hp == 51);
        int crit = 0; s = State{}; s.relics = 1 << COIN;
        for (int i = 0; i < 20000; i++) { f = start(s, KING_ID, Intent::Howl); o = playRound(s, f, Act::Attack, r); crit += o.critical; CHECK(o.critical == (o.damageDealt > 12)); }
        CHECK(crit > 2150 && crit < 2650);
    }
    {   // minijuego secreto
        State s; std::array<int, 10> n{}; CHECK(!applyPick(s, n, 2) && s.hp == 80); n[9] = 8; CHECK(applyPick(s, n, 8) && s.gold == 50);
        bool lo = false, hi = false; for (int i = 0; i < 200; i++) for (int v : rollNumbers(r)) { CHECK(v >= 0 && v <= 10); lo |= v == 0; hi |= v == 10; } CHECK(lo && hi);
    }
    {   // guardado
        const char* p = "test_saves.txt"; Save a; a.state.xp = 7; a.state.hp = 55; a.state.gold = 12; a.state.weapon = 2; a.state.vitality = 1; a.state.potions = 3; a.state.forest = 5; a.state.chests = 33; a.state.relics = 9; a.state.caps = 7; a.state.horse = 1; a.state.soldiers = 2; a.state.quests[2] = QuestState::Active; a.state.quests[1] = QuestState::Done; a.state.name = "Ana | Paz"; a.when = "2026-01-01 10:00";
        CHECK(writeSaves(p, {a, a})); CHECK(writeSaves(p, {a}));
        std::ofstream(p, std::ios::app) << "basura\n1 1 1 99|x|y\n98 572 7 3|2026-01-01 10:00|Vieja\n1 1 1 1 0 0 0 0 999|x|y\n122 90 40 2 2 1 1 2 127|2026-12-27 10:00|Dos\n1 9 1 1 0 0 0 0 0 999 0 0 0 0 0 0 0 0|x|y\n";
        auto v = readSaves(p); CHECK(v.size() == 3 && v[0].state.chests == 33 && v[0].state.relics == 9 && v[0].state.caps == 7 && v[0].state.horse && v[0].state.soldiers == 2 && v[0].state.quests == a.state.quests); CHECK(v[0].state.vitality == 1 && v[0].state.potions == 3 && v[0].state.forest == 5 && v[0].state.name == "Ana | Paz" && v[0].state.weapon == 2 && v[0].state.hp == 55);
        CHECK(v[1].state.hp == 572 && v[1].state.forest == 0 && canLevelUp(v[1].state) && buyHp(v[1].state) == Buy::Max);  // partida de la version 0.1
        CHECK(v[2].state.level() == 5 && v[2].state.hasKey() && v[2].state.chests == 0 && v[2].state.quests[0] == QuestState::New);  // y de la 0.2
        std::remove(p);
    }
    printf(failed ? "%d pruebas fallaron\n" : "Todas las pruebas de reglas pasaron\n", failed);
    return failed != 0;
}
