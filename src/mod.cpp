// SPDX-License-Identifier: MIT
//
// Arsenal Mastery's entry: one library for Ratchet & Clank and Going Commando. openrac_api.game says which
// game loaded it, and that game's part takes over: rac1.cpp (weapon XP from the damage dealt, kept with the
// save) and rac2.cpp (the game's own weapon XP and forms).

#include <string>

#include "openrac/mod.hpp"

namespace am {
void load_rac1(openrac::Mod& mod);
void load_rac2(openrac::Mod& mod);
}  // namespace am

namespace {

void load(openrac::Mod& mod) {
    if (mod.game() == "rac1") {
        am::load_rac1(mod);
        return;
    }
    if (mod.game() == "rac2") {
        am::load_rac2(mod);
        return;
    }
    throw openrac::Error("Arsenal Mastery is for Ratchet & Clank (rac1) and Going Commando (rac2), not " + std::string(mod.game()));
}

}  // namespace

OPENRAC_MOD_CPP("arsenal-mastery", "0.2.0", load)
