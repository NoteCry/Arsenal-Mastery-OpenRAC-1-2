// SPDX-License-Identifier: MIT
// Loads the built mod as Ratchet & Clank (NTSC-U) into a fake game: a hero, a hit ring, an enemy and shots. It
// checks the XP a hit pays, the damage the enemy reads, the levels, the save data and New Game+. The fake
// game is the SDK's table of host functions with memory of its own; whether the real game's hits look like
// these needs the game.
//   sim_rac1_test <path to arsenal_mastery.so>
#include <dlfcn.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "openrac/mod.hpp"
#include "rac1_logic.hpp"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
static bool near(double a, double b, double e = 1e-4) { return std::fabs(a - b) <= e * std::max(1.0, std::fabs(b)); }

static uint8_t* mem;
template <class T> T rd(uint32_t a) { T v; std::memcpy(&v, mem + a, sizeof v); return v; }
template <class T> void wr(uint32_t a, T v) { std::memcpy(mem + a, &v, sizeof v); }

// NTSC-U addresses of the mod's table.
constexpr uint32_t HERO = 0x0013F350u, HAND = 0x00140408u, RING = 0x00178100u;
constexpr uint32_t HERO_MOBY = 0x400000u, ENEMY = 0x401000u, SHOT = 0x402000u, CRATE = 0x403000u;

static std::map<std::string, std::string> settings;
static std::map<std::string, void*> hooks;
static std::vector<std::string> logs;
static std::vector<uint8_t> saved;
static openrac_frame_fn frame_fn, save_fn;
static void *frame_user, *save_user;
static int level = 0;
static int tick_n = 0;

static int32_t fake_get_hit(uint32_t, int32_t, int32_t) { return 0; }
static uint32_t g_hit_to_return;
static uint32_t orig_get_hit(uint32_t, int32_t, int32_t) { return g_hit_to_return; }
static void orig_ng(int32_t) {}

static int host_hook(openrac_mod*, const char* name, const char*, void* replacement, void** original) {
    std::string n = name;
    if (n.find("GetHit") != std::string::npos || n.find("get_hit") != std::string::npos) *original = reinterpret_cast<void*>(&orig_get_hit);
    else if (n.find("NewGamePlus") != std::string::npos || n.find("new_game_plus") != std::string::npos) *original = reinterpret_cast<void*>(&orig_ng);
    else return OPENRAC_HOOK_UNKNOWN;
    hooks[n] = replacement;
    return OPENRAC_HOOK_OK;
}
static void host_log(openrac_mod*, int, const char* t) { logs.push_back(t); }
static void host_fail(openrac_mod*, const char* r) { logs.push_back(std::string("FAIL: ") + r); }
static int host_bool(openrac_mod*, const char* k) { return settings.count(k) && settings[k] == "1"; }
static double host_float(openrac_mod*, const char* k) { return settings.count(k) ? std::atof(settings[k].c_str()) : 0.0; }
static const char* host_string(openrac_mod*, const char* k) { return settings.count(k) ? settings[k].c_str() : ""; }
static int host_on_frame(openrac_mod*, openrac_frame_fn fn, void* u) { frame_fn = fn; frame_user = u; return 0; }
static int host_on_save_data(openrac_mod*, openrac_frame_fn fn, void* u) { save_fn = fn; save_user = u; return 0; }
static int host_save_data_set(openrac_mod*, const void* b, uint32_t n) { saved.assign((const uint8_t*)b, (const uint8_t*)b + n); return 1; }
static uint32_t host_save_data_get(openrac_mod*, void* out, uint32_t n) {
    if (out && n >= saved.size()) std::memcpy(out, saved.data(), saved.size());
    return (uint32_t)saved.size();
}
static openrac_gaddr host_relocate(openrac_gaddr a) { return a; }
static openrac_gaddr host_relocate_level(int, openrac_gaddr a) { return a; }
static int host_loaded_level() { return level; }
static int host_on_overlay(openrac_mod*, openrac_overlay_fn, void*) { return OPENRAC_HOOK_OK; }

static void tick(int n = 1) { for (int i = 0; i < n; ++i) { ++tick_n; frame_fn(frame_user); } }
static void game_changed() { save_fn(save_user); tick(1); }

// A hit record in ring slot i: attacker, damage; the enemy then reads it through the hook.
static float read_hit(int slot, uint32_t victim, uint32_t attacker, float damage) {
    const uint32_t rec = RING + 0x40u * slot;
    wr<uint32_t>(rec + 0x20, attacker);
    wr<float>(rec + 0x2C, damage);
    g_hit_to_return = rec;
    uint32_t r = 0;
    for (auto& [k, v] : hooks)
        if (k.find("et") != std::string::npos && k.find("it") != std::string::npos && k.find("NewGame") == std::string::npos && k.find("new_game") == std::string::npos)
            r = reinterpret_cast<uint32_t (*)(uint32_t, int32_t, int32_t)>(v)(victim, 0, 1);
    return rd<float>(r + 0x2C);
}

static void reset(const std::map<std::string, std::string>& s) {
    std::memset(mem, 0, 32u << 20);
    settings = {{"xp_rate", "1.0"}, {"level_cap", "standard"}, {"rebalance", "off"}, {"level_power", "1"}, {"start_level", "off"},
                {"weapon_damage", "1.0"}, {"panel", "1"}, {"xp_display", "1"}};
    for (auto& [k, v] : s) settings[k] = v;
    hooks.clear(); logs.clear(); saved.clear();
    wr<uint32_t>(HERO + 0x2080, HERO_MOBY);
    wr<int16_t>(ENEMY + 0xA6, 28);    // a plasmabot: an enemy
    wr<int16_t>(SHOT + 0xA6, 305);    // a Blaster shot
    wr<int16_t>(CRATE + 0xA6, 5000);  // not an enemy
    wr<int16_t>(HERO_MOBY + 0xA6, 1);
    wr<int32_t>(HAND, 15);            // the Blaster in hand
    level = 0;
}

static void* lib;
static openrac_api api;
static void load_mod() {
    std::memset(&api, 0, sizeof api);
    api.size = sizeof api; api.api_major = 1; api.api_minor = 42;
    api.game = "rac1"; api.version = "ntsc"; api.openrac_version = "test"; api.platform = "test";
    api.memory = mem;
    api.log = host_log; api.fail = host_fail;
    api.setting_bool = host_bool; api.setting_float = host_float; api.setting_string = host_string;
    api.hook = host_hook; api.on_frame = host_on_frame; api.on_overlay = host_on_overlay;
    api.relocate_data = host_relocate; api.relocate_level_data = host_relocate_level; api.loaded_level = host_loaded_level;
    api.save_data_set = host_save_data_set; api.save_data_get = host_save_data_get; api.on_save_data = host_on_save_data;
    auto load = reinterpret_cast<int (*)(const openrac_api*, openrac_mod*)>(dlsym(lib, "openrac_mod_load"));
    if (load(&api, reinterpret_cast<openrac_mod*>(0x1000)) != 0) {
        std::printf("mod refused to load\n"); for (auto& l : logs) std::printf("  %s\n", l.c_str()); std::exit(2);
    }
    tick(1);
    game_changed();   // the game starts: no data
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: sim_rac1_test <arsenal_mastery.so>\n"); return 2; }
    lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { std::printf("dlopen: %s\n", dlerror()); return 2; }
    mem = static_cast<uint8_t*>(std::calloc(32u << 20, 1));
    (void)fake_get_hit;
    using namespace am::rac1;

    // ---- A: a Blaster's first shots: V1, damage as the game gives it, 10 XP a point ----------------------
    reset({});
    load_mod();
    CHECK(near(read_hit(0, ENEMY, SHOT, 1.0f), 1.0f));          // V1: x1.0
    // the same hit read again keeps the value, pays nothing more
    const float again = rd<float>(RING + 0x2C);
    CHECK(near(read_hit(0, ENEMY, SHOT, again), again));
    tick(40);
    CHECK(saved.size() == sizeof(float) * 16 + 12);             // the XP is kept with the save
    float xp0[16]; std::memcpy(xp0, saved.data() + 12, sizeof xp0);
    CHECK(near(xp0[6], 10.0));                                  // the Blaster is weapon 6: one hit of 1.0 = 10 XP

    // ---- B: levels: 750 XP = V2 (x1.2), then V5 is the cap and x2.6 ----------------------------------------
    for (int i = 1; i <= 80; ++i) read_hit(i % 60, ENEMY, SHOT, 1.0f + (float)(i % 3) * 0.0f);   // 10 XP each: 800 in all
    CHECK(near(read_hit(1, ENEMY, SHOT, 1.0f), 1.2f));          // V2
    bool lvlup = false; for (auto& l : logs) if (l.find("V1 -> V2") != std::string::npos) lvlup = true;
    CHECK(lvlup);
    // push the XP: set it through hits of 100
    for (int i = 0; i < 200; ++i) read_hit(i % 60, ENEMY, SHOT, 100.0f);
    CHECK(near(read_hit(2, ENEMY, SHOT, 1.0f), 2.6f, 1e-3));    // V5, the cap of the first playthrough: x2.6
    for (int i = 0; i < 100; ++i) read_hit(i % 60, ENEMY, SHOT, 1000.0f);
    CHECK(near(read_hit(3, ENEMY, SHOT, 1.0f), 2.6f, 1e-3));    // still the cap

    // ---- C: other attackers: the wrench (Ratchet himself with item 8), crates, the hero ------------------------
    wr<int32_t>(HAND, 8);
    const float w1 = read_hit(4, ENEMY, HERO_MOBY, 2.0f);
    CHECK(near(w1, 2.0f));                                      // the wrench is at V1
    wr<int32_t>(HAND, 15);
    CHECK(near(read_hit(5, CRATE, SHOT, 3.0f), 3.0f));          // a crate: no XP, no scaling
    CHECK(near(read_hit(6, HERO_MOBY, SHOT, 3.0f), 3.0f));      // a hit on Ratchet: untouched
    CHECK(near(read_hit(7, ENEMY, 0x123, 3.0f), 3.0f));         // no such attacker

    // ---- D: the save: a loaded game brings the levels back, a new game zero ------------------------------------
    tick(40);
    const std::vector<uint8_t> keep = saved;
    reset({});                          // the game restarts, the mod is loaded again
    saved = keep;
    load_mod();
    saved = keep;
    game_changed();                     // a save loads
    CHECK(near(read_hit(0, ENEMY, SHOT, 1.0f), 2.6f, 1e-3));
    saved.clear();
    game_changed();                     // a new game: no data
    CHECK(near(read_hit(1, ENEMY, SHOT, 1.0f), 1.0f));

    // ---- E: New Game+: the cap is V8, the XP stays (the port tells a new game without data) -------------------------
    reset({});
    load_mod();
    for (int i = 0; i < 300; ++i) read_hit(i % 60, ENEMY, SHOT, 1000.0f);   // 3,000,000 XP: far past V8's 65,000
    CHECK(near(read_hit(0, ENEMY, SHOT, 1.0f), 2.6f, 1e-3));    // V5 only, first playthrough
    for (auto& [k, v] : hooks)
        if (k.find("NewGamePlus") != std::string::npos || k.find("new_game_plus") != std::string::npos) reinterpret_cast<void (*)(int32_t)>(v)(0);
    saved.clear();
    game_changed();                                              // the port's "new game, no data" after New Game+
    CHECK(near(read_hit(1, ENEMY, SHOT, 1.0f), 8.125f, 1e-3));   // V8 now, with the XP kept
    tick(40);
    CHECK(saved.size() > 0 && (rd<int32_t>(0) , true));
    int32_t flags; std::memcpy(&flags, saved.data() + 8, 4);
    CHECK((flags & 1) == 1);                                     // New Game+ is kept with the save

    // ---- F: settings: all 8 in the first game, Endless, rebalance, weapon damage ---------------------------------------
    reset({{"level_cap", "all8"}});
    load_mod();
    for (int i = 0; i < 300; ++i) read_hit(i % 60, ENEMY, SHOT, 1000.0f);
    CHECK(near(read_hit(0, ENEMY, SHOT, 1.0f), 8.125f, 1e-3));
    reset({{"level_cap", "endless"}});
    load_mod();
    for (int i = 0; i < 600; ++i) read_hit(i % 60, ENEMY, SHOT, 10000.0f);   // 60,000,000 XP
    const float endless = read_hit(0, ENEMY, SHOT, 1.0f);
    CHECK(endless > 8.125f * 1.03f);                              // past V8
    reset({{"rebalance", "standard"}, {"weapon_damage", "2.0"}});
    level = 10;
    load_mod();
    read_hit(0, ENEMY, SHOT, 1.0f);   // (slot 0 spent: the next hit uses slot 1)
    CHECK(near(read_hit(1, ENEMY, SHOT, 1.0f), 2.0f / 2.1f, 1e-3));   // weapon damage x2, planet 10: T 2.1
    reset({{"level_power", "0"}});
    load_mod();
    for (int i = 0; i < 100; ++i) read_hit(i % 60, ENEMY, SHOT, 1000.0f);
    CHECK(near(read_hit(0, ENEMY, SHOT, 1.0f), 1.0f));            // the levels give no power

    std::printf(failures == 0 ? "rac1 simulation: all checks passed\n" : "rac1 simulation: %d failed\n", failures);
    return failures != 0;
}
