// SPDX-License-Identifier: MIT
// src/rac1_logic.hpp against the numbers of the RAC-RS mod (README.md, levels.luau, power.luau).
//   g++ -std=c++17 -Isrc tests/rac1_logic_test.cpp -o rac1_logic_test && ./rac1_logic_test
#include <cmath>
#include <cstdio>

#include "rac1_logic.hpp"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
static bool near(double a, double b) { return std::fabs(a - b) < 1e-6 * std::max(1.0, std::fabs(b)); }

int main() {
    using namespace am::rac1;
    Settings s;

    // README: V2 750, V3 2,250, V4 5,000, V5 10,000; late weapons need 3/4 or 1/2 of that.
    CHECK(near(xp_for(2, 1.0), 750) && near(xp_for(3, 1.0), 2250) && near(xp_for(4, 1.0), 5000) && near(xp_for(5, 1.0), 10000));
    CHECK(near(xp_for(5, 0.5), 5000) && near(xp_for(5, 0.75), 7500));
    CHECK(near(xp_for(6, 1.0), 25000));   // V5 + 15,000 (RAC-RS xp_mega_cost)
    CHECK(near(xp_for(7, 1.0), 45000));   // + 20,000 after V6
    CHECK(near(xp_for(8, 1.0), 65000));   // + 40,000 after V6
    CHECK(near(xp_for(9, 1.0), 25000 + 40000 + 20000 * 1.15));
    CHECK(near(xp_for(10, 1.0), xp_for(9, 1.0) + 20000 * 1.15 * 1.15));

    // Levels and the cap: V5 in the first playthrough, V8 in New Game+ or "all 8", V99 in Endless.
    CHECK(level_of(0, 1.0, s) == 1 && level_of(749, 1.0, s) == 1 && level_of(750, 1.0, s) == 2);
    CHECK(level_of(10000, 1.0, s) == 5 && level_of(1e9, 1.0, s) == 5);
    s.ng_plus = true;
    CHECK(level_of(24999, 1.0, s) == 5 && level_of(25000, 1.0, s) == 6 && level_of(1e9, 1.0, s) == 8);
    s.ng_plus = false;
    s.cap = Cap::All8;
    CHECK(level_of(65000, 1.0, s) == 8 && level_of(1e9, 1.0, s) == 8);
    s.cap = Cap::Endless;
    CHECK(level_of(1e12, 1.0, s) == 99);
    CHECK(level_of(xp_for(20, 1.0), 1.0, s) == 20 && level_of(xp_for(20, 1.0) - 1, 1.0, s) == 19);
    s.cap = Cap::Standard;
    s.start_floor = 4;
    CHECK(level_of(0, 1.0, s) == 4);
    s.start_floor = 8;
    CHECK(level_of(0, 1.0, s) == 5);   // never above the cap
    s.start_floor = 1;

    // Progress bar inside the level.
    CHECK(near(progress_of(375, 1.0, s), 0.5));
    CHECK(near(progress_of(1500, 1.0, s), 0.5));   // (1500-750)/(2250-750)
    CHECK(near(progress_of(99999, 1.0, s), 1.0));

    // Power: 1.0, 1.2, 1.5, 1.9, 2.6 (no gold form); V6 x2, V7 x1.25, V8 x1.25, then x1.03 a level.
    CHECK(near(power_at(1), 1.0) && near(power_at(2), 1.2) && near(power_at(3), 1.5) && near(power_at(4), 1.9) && near(power_at(5), 2.6));
    CHECK(near(power_at(6), 5.2) && near(power_at(7), 6.5) && near(power_at(8), 8.125));
    CHECK(near(power_at(9), 8.125 * 1.03) && near(power_at(99), 8.125 * std::pow(1.03, 91)));
    for (int l = 2; l <= 99; ++l) CHECK(power_at(l) > power_at(l - 1));   // no level makes a weapon weaker

    // Rebalance: T by planet, Hard x1.3, New Game+ x2.5.
    CHECK(near(rebalance_of(s, 0), 1.0) && near(rebalance_of(s, 10), 2.1) && near(rebalance_of(s, 18), 2.5));
    CHECK(near(rebalance_of(s, 99), 1.0) && near(rebalance_of(s, -1), 1.0));
    s.rebalance = Rebalance::Hard;
    CHECK(near(rebalance_of(s, 10), 2.1 * 1.3));
    s.ng_plus = true;
    CHECK(near(rebalance_of(s, 10), 2.1 * 1.3 * 2.5));
    s.rebalance = Rebalance::Off;
    CHECK(near(rebalance_of(s, 10), 1.0));
    s = Settings{};
    s.weapon_damage = 2.0;
    CHECK(near(damage_factor(s, 5, 10), 2.6 * 2.0 / 2.1));
    s.level_power = false;
    CHECK(near(damage_factor(s, 5, 10), 2.0 / 2.1));

    // Data: 16 weapons with distinct item ids, every attacker names a weapon, no class both attacks and is hit.
    CHECK(kWeaponCount == 16);
    for (int i = 0; i < kWeaponCount; ++i)
        for (int j = i + 1; j < kWeaponCount; ++j) CHECK(kWeapons[i].item != kWeapons[j].item);
    CHECK(weapon_of_item(8) == 0 && kWeapons[weapon_of_item(15)].name[0] == 'b');   // wrench, blaster
    CHECK(weapon_of_class(305) == weapon_of_item(15) && weapon_of_class(71) == 0 && weapon_of_class(12345) == -1);
    for (const AttackerClass& a : kAttackers) { CHECK(a.weapon >= 0 && a.weapon < kWeaponCount); CHECK(!is_enemy_class(a.cls)); }
    CHECK(is_enemy_class(28) && is_enemy_class(217) && !is_enemy_class(0));

    std::printf(failures == 0 ? "rac1 logic: all checks passed\n" : "rac1 logic: %d failed\n", failures);
    return failures != 0;
}
