#pragma once
// The game's cooked/ packs: the core pack held from start, the others opened for a stage, a
// fighter or a screen and closed when it's done with them. A pack that's missing or stale is
// cooked when it's opened; a missing or stale core pack cooks everything stale first.
#include "cook/cook_plan.hpp"
#include "cook/pack.hpp"

#include <map>
#include <memory>
#include <string>

struct PackLibrary {
    std::string data_dir;
    std::string cooked_dir;
    Pack core;
    CookPlan plan; // read from the core pack
    std::map<std::string, std::unique_ptr<Pack>> open;
#ifdef __SWITCH__
    // a bounded LRU of validated, closed packs; live packs stay in open
    struct IdlePack {
        std::unique_ptr<Pack> pack;
        std::uint64_t age = 0;
    };
    std::map<std::string, IdlePack> idle;
    std::size_t idle_bytes = 0;
    std::size_t idle_budget = 32 * 1024 * 1024;
    std::uint64_t cache_age = 0, cache_hits = 0, cache_misses = 0, cache_evictions = 0;
    std::uint64_t cache_saved_bytes = 0;
#endif
};

bool packs_start(PackLibrary& library, const std::string& data_dir, const std::string& cooked_dir,
                 std::string& error);
// the pack, opened (or already open); null with why on failure
const Pack* pack_open(PackLibrary& library, const std::string& name, std::string& error);
void pack_close(PackLibrary& library, const std::string& name);

#ifdef __SWITCH__
void pack_cache_log(const PackLibrary& library);
#endif
