// SPDX-License-Identifier: MIT
//
// Arsenal Mastery for Ratchet & Clank (1): the rules with no game in them. The levels and their
// numbers are the RAC-RS mod's (levels.luau, power.luau), without Mega, perks and gold: a weapon
// earns XP from the damage it deals, and V1..V5 (V8 in New Game+, V99 in Endless) raise its damage.
// tests/rac1_logic_test.cpp holds them.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "rac1_data.hpp"

namespace am::rac1 {

enum class Cap : std::uint8_t { Standard, All8, Endless };
enum class Rebalance : std::uint8_t { Off, Standard, Hard };

struct Settings {
    double xp_rate = 1.0;
    Cap cap = Cap::Standard;
    Rebalance rebalance = Rebalance::Standard;
    bool level_power = true;
    int start_floor = 1;       // "start_level": 1 (off) to 8
    double weapon_damage = 1.0;
    bool ng_plus = false;      // New Game+ (not a setting: the mod's own mark of the save)
};

inline constexpr int kEndlessCap = 99;
inline constexpr double kXpPerDamage = 10.0;  // XP per point of damage dealt (RAC-RS: per point of health taken)

// Cumulative XP at which level 2..5 begins for a weapon with XP scale 1.
inline constexpr double kXpTo[6] = {0, 0, 750, 2250, 5000, 10000};
inline constexpr double kV6Cost = 15000;                      // XP from V5 to V6
inline constexpr double kAfterV6[9] = {0, 0, 0, 0, 0, 0, 0, 20000, 40000};  // XP after V6 at which V7 / V8 begin
inline constexpr double kEndlessGrowth = 1.15;

// XP (scale 1) after V6 at which level n begins, n = 7..99.
inline double after_v6(int n) {
    if (n <= 8) {
        return kAfterV6[n];
    }
    double step = kAfterV6[8] - kAfterV6[7];
    double cum = kAfterV6[8];
    for (int i = 9; i <= n; ++i) {
        step *= kEndlessGrowth;
        cum += step;
    }
    return cum;
}

// XP at which level n (2..99) begins for a weapon with XP scale s.
inline double xp_for(int n, double s) {
    if (n <= 5) {
        return kXpTo[n] * s;
    }
    return (kXpTo[5] + kV6Cost + after_v6(n)) * s;
}

// The highest level reachable now.
inline int cap_now(const Settings& s) {
    if (s.cap == Cap::Endless) {
        return kEndlessCap;
    }
    if (s.cap == Cap::All8 || s.ng_plus) {
        return 8;
    }
    return 5;
}

inline int level_of(double xp, double scale, const Settings& s) {
    const int cap = cap_now(s);
    int l = 1;
    for (int n = 2; n <= cap; ++n) {
        if (xp >= xp_for(n, scale)) {
            l = n;
        } else {
            break;
        }
    }
    if (s.start_floor > l) {
        l = std::min(s.start_floor, cap);
    }
    return l;
}

// Fraction of the way from the level's start to the next one (1 at the cap).
inline double progress_of(double xp, double scale, const Settings& s) {
    const int l = level_of(xp, scale, s);
    if (l >= cap_now(s)) {
        return 1.0;
    }
    const double lo = (l == 1) ? 0.0 : xp_for(l, scale);
    const double hi = xp_for(l + 1, scale);
    return std::clamp((xp - lo) / (hi - lo), 0.0, 1.0);
}

// Damage multiplier of a level over V1.
inline constexpr double kPower[5] = {1.0, 1.2, 1.5, 1.9, 2.6};  // V5: the RAC-RS value for a weapon with no gold form
inline constexpr double kV6Power = 2.0, kV7Power = 1.25, kV8Power = 1.25, kEndlessPower = 1.03;

inline double power_at(int l) {
    l = std::max(l, 1);
    if (l <= 5) {
        return kPower[l - 1];
    }
    double p = kPower[4] * kV6Power;
    if (l >= 7) p *= kV7Power;
    if (l >= 8) p *= kV8Power;
    if (l >= 9) p *= std::pow(kEndlessPower, l - 8);
    return p;
}

// Enemies take 1/T of the damage: T grows with the planet (Hard a third more, New Game+ two and a half times).
inline double rebalance_of(const Settings& s, int level) {
    if (s.rebalance == Rebalance::Off) {
        return 1.0;
    }
    double t = (level >= 0 && level < 19) ? kRebalanceT[level] : 1.0;
    if (s.rebalance == Rebalance::Hard) t *= 1.3;
    if (s.ng_plus) t *= 2.5;
    return t;
}

// What a hit's damage is multiplied by for a weapon at level l on planet `level`.
inline double damage_factor(const Settings& s, int l, int level) {
    const double p = s.level_power ? power_at(l) : 1.0;
    return p * s.weapon_damage / rebalance_of(s, level);
}

inline int weapon_of_class(int cls) {
    for (const AttackerClass& a : kAttackers) {
        if (a.cls == cls) return a.weapon;
    }
    return -1;
}

inline int weapon_of_item(int item) {
    for (int i = 0; i < kWeaponCount; ++i) {
        if (kWeapons[i].item == item) return i;
    }
    return -1;
}

inline bool is_enemy_class(int cls) {
    for (int c : kEnemyClasses) {
        if (c == cls) return true;
    }
    return false;
}

}  // namespace am::rac1
