// SPDX-License-Identifier: MIT
//
// Arsenal Mastery for OpenRAC, Ratchet & Clank (1): the game's side of src/rac1_logic.hpp.
//
//  * Moby_GetHitMessage: the hit an enemy reads. The attacker (+0x20 of the hit) says which weapon it
//    was (a moby class, or Ratchet himself with the item in his hand: the wrench and the gloves); the
//    damage (+0x2C) pays that weapon XP (10 a point) and is scaled once, by the weapon's level power
//    and the enemy rebalance, as the game reads it.
//  * Each weapon's XP is kept with the save (openrac_api.save_data_set), so a new game starts at
//    zero, a loaded save brings its levels back and New Game+ keeps them.
//  * A panel after each level-up and a small badge with the held weapon's level (the overlay).
//
// Not here: the gold form at V3 (the address of the game's gold flags is not documented), the perks, the
// nanotech levels, Mega, the ammo rules and the pause menu's badges. See README.md. Nothing here is
// tested against a running game.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "openrac/games/rac1.hpp"
#include "openrac/mod.hpp"
#include "rac1_logic.hpp"

namespace logic = am::rac1;
namespace hk = openrac::rac1;
using openrac::gaddr;

namespace {

// The addresses of the two discs (the same globals at each disc's address; rac1 of the OpenRAC difficulty
// mod's discs.h names them). Both go through relocate_data / relocate_level before use.
struct Disc {
    const char* version;
    std::uint32_t hero;          // the hero; +0x2080 his moby
    std::uint32_t item_in_hand;  // s32, the item id in hand
    std::uint32_t hit_ring;      // level 0's program: the 64 pending hits, 0x40 bytes each
};
constexpr Disc kDiscs[] = {
    {"pal", 0x0013F450u, 0x00140508u, 0x00178200u},
    {"ntsc", 0x0013F350u, 0x00140408u, 0x00178100u},
};

constexpr std::uint32_t kHeroMoby = 0x2080u;
constexpr std::uint32_t kMobyClass = 0xA6u;  // s16
constexpr std::uint32_t kHitAttacker = 0x20u;
constexpr std::uint32_t kHitDamage = 0x2Cu;  // f32
constexpr std::uint32_t kHitSize = 0x40u;
constexpr int kHits = 64;

constexpr int kSaveMagic = 0x31524D41;  // "AMR1"
constexpr int kSaveFormat = 1;
constexpr int kSaveEvery = 30;          // ticks between two looks at whether the XP changed
constexpr int kPanelTicks = 240;        // sixtieths of a second a panel stays
constexpr std::size_t kPanelQueue = 4;
constexpr int kNgGrace = 600;           // ticks after Save_NewGamePlus in which "no data" is not a new game

const char* const kPretty[logic::kWeaponCount] = {
    "OmniWrench 8000", "Suck Cannon", "Bomb Glove", "Devastator", "Visibomb Gun", "Taunter", "Blaster", "Pyrocitor",
    "Mine Glove", "Walloper", "Tesla Claw", "Glove of Doom", "Morph-o-Ray", "R.Y.N.O.", "Decoy Glove", "Drone Device"};

struct SaveBlob {
    std::int32_t magic;
    std::int32_t format;
    std::int32_t flags;  // bit 0: New Game+
    float xp[logic::kWeaponCount];
};

struct Event {
    int weapon = 0;
    int from = 1, to = 1;
    int born = 0;
    int started = -1;
};

struct State {
    openrac::Mod* mod = nullptr;
    const Disc* disc = nullptr;
    logic::Settings S{};
    bool panel = true, badge = true;
    double xp[logic::kWeaponCount]{};
    int last[logic::kWeaponCount]{};   // the level announced
    int tick = 0;
    int planet = 0;
    int ng_tick = -100000;
    int last_store = 0;
    bool dirty = false;
    std::uint32_t owner[kHits]{};
    float value[kHits]{};
    std::vector<Event> events;
    int logged_hits[logic::kWeaponCount]{};
    int logged_unseen = 0;

    openrac::Memory mem() const { return mod->memory(); }
    gaddr exe(std::uint32_t a) const { return mod->relocate(a); }
    gaddr level0(std::uint32_t a) const { return mod->relocate_level(0, a); }
    int sixtieths(int n) const { return std::max(1, n); }
};

State* g = nullptr;

void log(const std::string& s) { g->mod->info(s); }

// ---- settings ------------------------------------------------------------------------------------------

void read_settings() {
    openrac::Mod& m = *g->mod;
    logic::Settings& s = g->S;
    s.xp_rate = std::clamp(m.setting<double>("xp_rate"), 0.5, 3.0);
    const std::string cap = m.setting<std::string>("level_cap");
    s.cap = cap == "endless" ? logic::Cap::Endless : cap == "all8" ? logic::Cap::All8 : logic::Cap::Standard;
    const std::string rb = m.setting<std::string>("rebalance");
    s.rebalance = rb == "off" ? logic::Rebalance::Off : rb == "hard" ? logic::Rebalance::Hard : logic::Rebalance::Standard;
    s.level_power = m.setting<bool>("level_power");
    const std::string sl = m.setting<std::string>("start_level");
    s.start_floor = (sl.size() == 2 && sl[0] == 'v') ? std::clamp(sl[1] - '0', 1, 8) : 1;
    s.weapon_damage = std::clamp(m.setting<double>("weapon_damage"), 0.25, 4.0);
    g->panel = m.setting<bool>("panel");
    g->badge = m.setting<bool>("xp_display");
    g->planet = m.loaded_level();
}

int level_now(int w) { return logic::level_of(g->xp[w], logic::kWeapons[w].xp_scale, g->S); }

// ---- the save's data -----------------------------------------------------------------------------------

void store() {
    SaveBlob b{};
    b.magic = kSaveMagic;
    b.format = kSaveFormat;
    b.flags = g->S.ng_plus ? 1 : 0;
    for (int i = 0; i < logic::kWeaponCount; ++i) b.xp[i] = static_cast<float>(g->xp[i]);
    g->mod->save_data_set(&b, sizeof b);
    g->dirty = false;
    g->last_store = g->tick;
}

void resync_levels() {
    for (int i = 0; i < logic::kWeaponCount; ++i) g->last[i] = level_now(i);
}

// A save loaded or a new game started: the mod's data of that game.
void on_save_data() {
    const std::vector<std::uint8_t> bytes = g->mod->save_data();
    SaveBlob b{};
    if (bytes.size() == sizeof b) {
        std::memcpy(&b, bytes.data(), sizeof b);
    }
    if (bytes.size() == sizeof b && b.magic == kSaveMagic && b.format == kSaveFormat) {
        for (int i = 0; i < logic::kWeaponCount; ++i) g->xp[i] = std::isfinite(b.xp[i]) && b.xp[i] > 0 ? b.xp[i] : 0.0;
        g->S.ng_plus = (b.flags & 1) != 0;
        log("save data loaded" + std::string(g->S.ng_plus ? " (New Game+)" : ""));
    } else if (g->tick - g->ng_tick < kNgGrace) {
        // New Game+ starts a game in the port's eyes but keeps what the player had: so does the mod.
        g->S.ng_plus = true;
        g->dirty = true;
        log("New Game+: the weapons keep their XP");
    } else {
        std::fill(std::begin(g->xp), std::end(g->xp), 0.0);
        g->S.ng_plus = false;
        log("no save data: a new game, every weapon at zero");
    }
    g->events.clear();
    resync_levels();
}

// ---- hits ----------------------------------------------------------------------------------------------

std::uint32_t hero_moby() { return g->mem().read<std::uint32_t>(g->exe(g->disc->hero) + kHeroMoby); }

bool plausible_moby(std::uint32_t m) { return m >= 0x100000u && m < 0x2000000u && (m & 3u) == 0; }

// The weapon (an index into kWeapons) a hit is credited to, -1 for none.
int attribute(std::uint32_t attacker) {
    if (!plausible_moby(attacker)) return -1;
    if (attacker == hero_moby()) {
        return logic::weapon_of_item(g->mem().read<std::int32_t>(g->exe(g->disc->item_in_hand)));
    }
    const int cls = g->mem().read<std::int16_t>(attacker + kMobyClass);
    const int w = logic::weapon_of_class(cls);
    if (w < 0 && g->logged_unseen < 12) {
        ++g->logged_unseen;
        log("a hit by an unknown attacker class " + std::to_string(cls) + ": no XP");
    }
    return w;
}

void level_up(int w, int from, int to) {
    char line[160];
    std::snprintf(line, sizeof line, "%s: V%d -> V%d (XP %.0f, damage x%.2f)", kPretty[w], from, to, g->xp[w], logic::power_at(to));
    log(line);
    if (g->panel && g->events.size() < kPanelQueue) {
        Event e;
        e.weapon = w;
        e.from = from;
        e.to = to;
        e.born = g->tick;
        g->events.push_back(e);
    }
}

void add_xp(int w, double amount) {
    const int before = level_now(w);
    g->xp[w] += amount * g->S.xp_rate;
    g->dirty = true;
    const int after = level_now(w);
    if (after > before && after > g->last[w]) {
        level_up(w, std::max(before, g->last[w]), after);
    }
    g->last[w] = std::max(g->last[w], after);
}

// The hit an enemy reads: paid and scaled once. The same hit read again keeps the value the mod wrote,
// which is how it is told from a new one.
template <class Original>
std::uint32_t on_get_hit(Original original, std::uint32_t moby, std::int32_t mask, std::int32_t keep) {
    const std::uint32_t hit = original(moby, mask, keep);
    if (hit == 0 || g == nullptr) return hit;

    const gaddr ring = g->level0(g->disc->hit_ring);
    if (hit < ring || (hit - ring) % kHitSize != 0 || (hit - ring) / kHitSize >= static_cast<std::uint32_t>(kHits)) return hit;
    if (moby == hero_moby() || !plausible_moby(moby)) return hit;
    if (!logic::is_enemy_class(g->mem().read<std::int16_t>(moby + kMobyClass))) return hit;

    const std::uint32_t i = (hit - ring) / kHitSize;
    const float damage = g->mem().read<float>(hit + kHitDamage);
    if (g->owner[i] == moby && g->value[i] == damage) return hit;  // scaled already

    // An unattributed hit is left alone and not marked: it is looked at again if it is read again.
    const int w = std::isfinite(damage) && damage > 0.0f ? attribute(g->mem().read<std::uint32_t>(hit + kHitAttacker)) : -1;
    if (w < 0) return hit;

    const int level = level_now(w);  // the level the hit is made at
    add_xp(w, damage * logic::kXpPerDamage);
    // The value written carries a relative offset of 2^-20, far under what a hit's damage can mean: a later hit
    // of the same damage in this ring slot on the same enemy is then not taken for this one read again.
    const float scaled = static_cast<float>(damage * logic::damage_factor(g->S, level, g->planet) * (1.0 + 1.0 / 1048576.0));
    g->mem().write<float>(hit + kHitDamage, scaled);
    if (g->logged_hits[w] < 5) {
        ++g->logged_hits[w];
        char line[160];
        std::snprintf(line, sizeof line, "hit: %s V%d, damage %.3f -> %.3f, XP %.0f", kPretty[w], level, damage, scaled, g->xp[w]);
        log(line);
    }
    g->owner[i] = moby;
    g->value[i] = scaled;
    return hit;
}

// ---- the overlay ---------------------------------------------------------------------------------------

void draw(void*, const openrac_overlay* ov) {
    if (g == nullptr || ov == nullptr) return;

    // The held weapon's level and the XP inside it.
    if (g->badge && g->mod->loaded_level() >= 0) {
        const int w = logic::weapon_of_item(g->mem().read<std::int32_t>(g->exe(g->disc->item_in_hand)));
        if (w >= 0) {
            const int l = level_now(w);
            char t[32];
            std::snprintf(t, sizeof t, "V%d", l);
            const float x = 22.0f, y = 396.0f;
            ov->rect(ov->context, x, y, 70.0f, 22.0f, 0x00000090u);
            ov->text(ov->context, x + 6.0f, y + 3.0f, 12.0f, 0xFFFFFFE0u, t);
            const float frac = static_cast<float>(logic::progress_of(g->xp[w], logic::kWeapons[w].xp_scale, g->S));
            ov->rect(ov->context, x + 34.0f, y + 8.0f, 30.0f, 6.0f, 0x30303090u);
            ov->rect(ov->context, x + 34.0f, y + 8.0f, 30.0f * frac, 6.0f, 0x4FB3FFE0u);
        }
    }

    if (g->events.empty()) return;
    Event& e = g->events.front();
    if (e.started < 0) e.started = g->tick;
    const int age = g->tick - e.started;
    if (age > kPanelTicks) {
        g->events.erase(g->events.begin());
        return;
    }
    const double count = std::clamp(age / 60.0, 0.0, 1.0);
    const double from = g->S.level_power ? logic::power_at(e.from) : 1.0;
    const double to = g->S.level_power ? logic::power_at(e.to) : 1.0;
    const double shown = from + (to - from) * count;
    const double fade = std::clamp((kPanelTicks - age) / 40.0, 0.0, 1.0);
    const std::uint32_t a = static_cast<std::uint32_t>(fade * 230.0);

    char title[96], body[96];
    std::snprintf(title, sizeof title, "%s  V%d", kPretty[e.weapon], e.to);
    if (g->S.level_power) {
        std::snprintf(body, sizeof body, "Damage x%.2f >> x%.2f", from, shown);
    } else {
        std::snprintf(body, sizeof body, "Level %d", e.to);
    }
    const float tw = std::max(ov->text_width(ov->context, 15.0f, title), ov->text_width(ov->context, 12.0f, body));
    const float pw = tw + 28.0f, ph = 46.0f;
    const float x = (512.0f - pw) / 2.0f, y = 64.0f;
    ov->rect(ov->context, x, y, pw, ph, 0x0A142800u | (a * 190 / 230));
    ov->rect(ov->context, x, y, pw, 2.0f, 0x4FB3FF00u | a);
    ov->text(ov->context, x + 14.0f, y + 6.0f, 15.0f, 0xFFFFFF00u | a, title);
    ov->text(ov->context, x + 14.0f, y + 25.0f, 12.0f, 0x9FD4FF00u | a, body);
}

}  // namespace

namespace am {

void load_rac1(openrac::Mod& mod) {
    const Disc* disc = nullptr;
    for (const Disc& d : kDiscs) {
        if (mod.version() == d.version) disc = &d;
    }
    if (disc == nullptr) {
        throw openrac::Error("Arsenal Mastery does not know this disc of Ratchet & Clank");
    }

    static State state;
    state = State{};  // a clean start, whatever an earlier load in this process left
    g = &state;
    g->mod = &mod;
    g->disc = disc;
    read_settings();
    resync_levels();

    mod.hook<hk::Moby_GetHitMessage>([](auto original, std::uint32_t m, std::int32_t mask, std::int32_t keep) -> std::uint32_t {
        return on_get_hit(original, m, mask, keep);
    });
    try {
        mod.hook<hk::Save_NewGamePlus>([](auto original, std::int32_t slot) {
            original(slot);
            g->ng_tick = g->tick;
            g->S.ng_plus = true;
            g->dirty = true;
        });
    } catch (const openrac::Error& e) {
        mod.warn(std::string("no New Game+ hook (") + e.what() + "): New Game+ is not told; use the Level cap setting");
    }

    mod.on_save_data([] { on_save_data(); });  // throws when the port keeps no data with saves: the mod then refuses to load

    mod.on_frame([] {
        State& s = *g;
        ++s.tick;
        if (s.tick % 60 == 0) {
            read_settings();
            for (int i = 0; i < logic::kWeaponCount; ++i) {
                // A change of cap or New Game+ moves a level without a hit: no panel for that.
                if (level_now(i) < s.last[i]) s.last[i] = level_now(i);
                if (level_now(i) > s.last[i] && s.events.empty()) s.last[i] = level_now(i);
            }
        }
        if (s.dirty && s.tick - s.last_store >= kSaveEvery) store();
    });

    if (!mod.on_overlay(&draw, nullptr)) mod.warn("this port draws no overlay: no level-up panel");
    mod.info(std::string("ready on ") + std::string(mod.version()) + " (Ratchet & Clank): " + std::to_string(logic::kWeaponCount) + " weapons");
}

}  // namespace am
