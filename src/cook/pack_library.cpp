#include "cook/pack_library.hpp"

#include "cook/cook.hpp"

#include <algorithm>
#include <cstdio>

#ifndef __SWITCH__
namespace {

CookOptions options_of(const PackLibrary& library) {
    CookOptions options;
    options.data_dir = library.data_dir;
    options.cooked_dir = library.cooked_dir;
    return options;
}

} // namespace
#else
namespace {

constexpr std::size_t idle_budget = 32 * 1024 * 1024;

bool cacheable(const std::string& name) {
    for (const char* prefix : {"stage_", "body_", "leg_", "arm_", "back_", "paint_"}) {
        if (name.compare(0, std::char_traits<char>::length(prefix), prefix) == 0) {
            return true;
        }
    }
    return name == "battle";
}

void evict_idle(PackLibrary& library) {
    const auto oldest = std::min_element(
        library.idle.begin(), library.idle.end(),
        [](const auto& a, const auto& b) { return a.second.age < b.second.age; });
    if (oldest != library.idle.end()) {
        library.idle_bytes -= oldest->second.pack->owned.capacity();
        library.idle.erase(oldest);
        ++library.cache_evictions;
    }
}

} // namespace

void pack_cache_log(const PackLibrary& library) {
    std::printf("pack cache: hits=%llu misses=%llu evictions=%llu saved=%.2f MiB idle=%.2f MiB\n",
                static_cast<unsigned long long>(library.cache_hits),
                static_cast<unsigned long long>(library.cache_misses),
                static_cast<unsigned long long>(library.cache_evictions),
                static_cast<double>(library.cache_saved_bytes) / 1048576.0,
                static_cast<double>(library.idle_bytes) / 1048576.0);
}
#endif

bool packs_start(PackLibrary& library, const std::string& data_dir, const std::string& cooked_dir,
                 std::string& error) {
    library.data_dir = data_dir;
    library.cooked_dir = cooked_dir;
    library.open.clear();
#ifdef __SWITCH__
    library.idle.clear();
    library.idle_bytes = 0;
    library.cache_age = library.cache_hits = library.cache_misses = library.cache_evictions = 0;
    library.cache_saved_bytes = 0;
#endif
    const std::string core_path = pack_path(cooked_dir, "core");
#ifdef __SWITCH__
    // Horizon receives cooked packs from the desktop. Never recook or change source stamps.
    if (!pack_read(core_path, library.core, error)) {
        return false;
    }
#else
    const CookOptions options = options_of(library);
    std::string why;
    if (!pack_read(core_path, library.core, why) || !pack_sources_fresh(library.core, data_dir)) {
        // first run, or data/'s tables changed: everything stale
        pack_release(library.core);
        CookReport report;
        if (!cook_all(options, report, error) || !pack_read(core_path, library.core, error)) {
            return false;
        }
    }
#endif
    const PackEntry* plan = pack_find(library.core, PackKind::plan, -1);
    if (!plan) {
        error = "the core pack has no plan";
        return false;
    }
    if (hash_bytes(pack_blob(library.core, *plan), plan->size) != library.core.header->plan_hash) {
        error = "core pack plan hash mismatch";
        return false;
    }
    BlobReader reader = pack_reader(library.core, *plan);
    reader(library.plan);
    if (!reader.ok || reader.at != reader.end) {
        error = "the core pack's plan is short";
        return false;
    }
    return true;
}

const Pack* pack_open(PackLibrary& library, const std::string& name, std::string& error) {
    const auto found = library.open.find(name);
    if (found != library.open.end()) {
        return found->second.get();
    }
    if (name == "core") {
        return &library.core;
    }
    const PackPlan* plan = plan_pack(library.plan, name);
    if (!plan) {
        error = "no pack " + name + " in the plan";
        return nullptr;
    }
#ifdef __SWITCH__
    const auto cached = library.idle.find(name);
    if (cached != library.idle.end()) {
        auto pack = std::move(cached->second.pack);
        library.idle_bytes -= pack->owned.capacity();
        library.idle.erase(cached);
        ++library.cache_hits;
        library.cache_saved_bytes += pack->size;
        const Pack* opened = pack.get();
        library.open[name] = std::move(pack);
        return opened;
    }
    if (cacheable(name)) {
        ++library.cache_misses;
    }
#endif
    auto pack = std::make_unique<Pack>();
    const std::string path = pack_path(library.cooked_dir, name);
#ifdef __SWITCH__
    if (!pack_read(path, *pack, error)) {
        // give the active load precedence if the idle cache put pressure on the heap
        if (library.idle.empty() || error.find("pack allocation failed ") != 0) {
            return nullptr;
        }
        while (!library.idle.empty()) {
            evict_idle(library);
        }
        pack_release(*pack);
        if (!pack_read(path, *pack, error)) {
            return nullptr;
        }
        error.clear();
    }
    if (pack->header->plan_hash != pack_plan_hash(library.plan, *plan)) {
        error = "pack plan hash mismatch " + path;
        return nullptr;
    }
#else
    std::string why;
    const bool fresh = pack_read(path, *pack, why) &&
                       pack->header->plan_hash == pack_plan_hash(library.plan, *plan) &&
                       pack_sources_fresh(*pack, library.data_dir);
    if (!fresh) {
        pack_release(*pack);
        CookReport report;
        if (!cook_packs(options_of(library), library.plan, {name}, report, error) ||
            !pack_read(path, *pack, error)) {
            return nullptr;
        }
    }
#endif
    const Pack* opened = pack.get();
    library.open[name] = std::move(pack);
    return opened;
}

void pack_close(PackLibrary& library, const std::string& name) {
#ifdef __SWITCH__
    const auto found = library.open.find(name);
    if (found == library.open.end()) {
        return;
    }
    const std::size_t bytes = found->second->owned.capacity();
    if (cacheable(name) && bytes > 0 && bytes <= idle_budget) {
        while (library.idle_bytes > idle_budget - bytes && !library.idle.empty()) {
            evict_idle(library);
        }
        library.idle[name] = {std::move(found->second), ++library.cache_age};
        library.idle_bytes += bytes;
    }
    library.open.erase(found);
#else
    library.open.erase(name);
#endif
}
