#include "inspect.hpp"
#include "decode.hpp"
#include "bulk.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string_view>

static_assert(std::endian::native == std::endian::little);
using Clock = std::chrono::steady_clock;
using std::to_string;

static auto elapsed(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
}

bool texture_layout(const PackEntry& e) {
    if (!e.width || !e.height || e.width > 16384 || e.height > 16384 || !e.levels ||
        e.levels > unsigned(std::bit_width(std::max(e.width, e.height))) ||
        e.format < TextureFormat::bc1 || e.format > TextureFormat::bc7) {
        return false;
    }
    std::uint64_t size = 0;
    for (unsigned i = 0; i < e.levels; ++i) {
        size += texture_level_bytes(e.format, std::max(1u, e.width >> i),
                                    std::max(1u, e.height >> i));
    }
    return size == e.size;
}

static std::string scan(const char* path, FILE* detail, PackProgress progress) {
    Pack pack;
    std::string error;
    const auto start = Clock::now();
    if (!pack_read(path, pack, error)) {
        return "FAIL " + error;
    }
    const auto& h = *pack.header;
    const auto* data = pack.bytes;
    std::string log = "Core buffered read " + to_string(pack.size) + " bytes in " +
                      to_string(elapsed(start)) + " us\n";
    const auto decode_start = Clock::now();
    PackEntry tables[4]{};
    unsigned counts[4]{};
    unsigned textures = 0, bad = 0;
    for (std::uint32_t i = 0; i < h.entry_count; ++i) {
        PackEntry e;
        e = pack.entries[i];
        if (e.kind == PackKind::texture) {
            ++textures;
            bad += !texture_layout(e);
        }
        if (e.kind >= PackKind::manifest && e.kind <= PackKind::plan && e.id == -1) {
            const auto slot = unsigned(e.kind) - unsigned(PackKind::manifest);
            tables[slot] = e;
            ++counts[slot];
        }
    }
    log += "Index OK v" + to_string(h.version) + ", " + to_string(h.entry_count) +
           " entries\nTexture layouts " + to_string(textures) + ", invalid " + to_string(bad) + "\n";
    CoreTables core;
    DecodeBudget budget;
    const auto decode = [&](PackKind kind, const char* name, auto& value) {
        const auto slot = unsigned(kind) - unsigned(PackKind::manifest);
        const auto& e = tables[slot];
        log += name;
        try {
            if (counts[slot] != 1) {
                throw "missing or duplicate";
            }
            const auto* first = data + e.at;
            if (kind == PackKind::plan && hash_bytes(first, e.size) != h.plan_hash) {
                throw "plan hash mismatch";
            }
            CoreReader reader{{first, first + e.size}, budget};
            reader(value);
            if (reader.bytes.at != reader.bytes.end) {
                throw "trailing bytes";
            }
            log += " OK " + to_string(e.size) + " bytes\n";
            return true;
        } catch (const char* why) {
            log += std::string(" FAIL ") + why + "\n";
            return false;
        }
    };
    const bool plan = decode(PackKind::plan, "Plan + hash", core.plan);
    const bool manifest = decode(PackKind::manifest, "Manifest", core.manifest);
    if (decode(PackKind::stage_tables, "Stages", core.stages)) {
        std::size_t objects = 0;
        for (const auto& stage : core.stages.stages) {
            objects += stage.objects.size();
        }
        log += "Stage objects " + to_string(objects) + "\n";
    }
    if (decode(PackKind::fighter_tables, "Fighters", core.fighters)) {
        log += "Builds " + to_string(core.fighters.builds.size()) + ", nodes " +
               to_string(core.fighters.nodes.size()) + "\n";
    }
    log += "Index + decode " + to_string(elapsed(decode_start)) + " us\n";
    if (plan && manifest) {
        std::vector<std::string_view> names;
        budget.charge(core.plan.packs.size(), sizeof(std::string_view));
        names.reserve(core.plan.packs.size());
        for (const auto& pack : core.plan.packs) {
            names.push_back(pack.name);
        }
        std::sort(names.begin(), names.end());
        unsigned unresolved = 0, unassigned = 0;
        for (const auto& [id, asset] : core.manifest.assets) {
            if (asset.pack.empty()) {
                ++unassigned;
            } else if (!std::binary_search(names.begin(), names.end(), asset.pack)) {
                ++unresolved;
            }
        }
        log += "Packs " + to_string(names.size()) + ", assets " +
               to_string(core.manifest.assets.size()) + ", unassigned " + to_string(unassigned) +
               ", unresolved " + to_string(unresolved) + "\n";
    }
    log += "Decoded storage estimate " + to_string(budget.used) + " bytes\n";
    log += "Core " + inspect_payloads(pack, detail) + "\n";
    if (detail) {
        std::fprintf(detail, "%s", log.c_str());
        std::fflush(detail);
    }
    if (plan && !core.plan.packs.empty()) {
        const std::string full(path);
        log += inspect_secondary(full.substr(0, full.find_last_of('/')), core.plan, detail, progress);
    }
    return log;
}

std::string inspect_core(const char* path, FILE* detail, PackProgress progress) {
    try {
        return scan(path, detail, progress);
    } catch (const std::bad_alloc&) {
        return "FAIL allocation";
    } catch (const char* why) {
        return why;
    }
}
