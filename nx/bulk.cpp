#include "bulk.hpp"
#include "assets/collision_grid.hpp"
#include "assets/model_sets.hpp"
#include "assets/motion_sets.hpp"
#include "decode.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cerrno>
#include <new>

using std::to_string;
using Clock = std::chrono::steady_clock;

struct Counts {
    unsigned textures = 0, models = 0, motions = 0, collisions = 0, errors = 0, skipped = 0;
};

template<class T>
static void decode_entry(const Pack& pack, const PackEntry& e, T& value) {
    DecodeBudget budget;
    CoreReader reader{pack_reader(pack, e), budget};
    reader(value);
    if (reader.bytes.at != reader.bytes.end || value.asset != e.id) {
        throw "payload ID or size mismatch";
    }
}

static Counts payloads(const Pack& pack, FILE* detail) {
    Counts c;
    for (unsigned i = 0; i < pack.header->entry_count; ++i) {
        const auto& e = pack.entries[i];
        try {
            if (e.kind == PackKind::texture) {
                ++c.textures;
                if (!texture_layout(e)) {
                    throw "texture layout";
                }
            } else if (e.kind == PackKind::model_set) {
                ++c.models;
                ModelSet set;
                decode_entry(pack, e, set);
                for (const auto& obj : set.objects) {
                    for (const auto index : obj.indices) {
                        if (index >= obj.vertices.size()) {
                            throw "vertex index out of bounds";
                        }
                    }
                }
            } else if (e.kind == PackKind::motion_set) {
                ++c.motions;
                MotionSet set;
                decode_entry(pack, e, set);
            } else if (e.kind == PackKind::collision) {
                ++c.collisions;
                CollisionGrid grid;
                decode_entry(pack, e, grid);
            } else {
                ++c.skipped;
            }
        } catch (const char* why) {
            ++c.errors;
            if (detail) {
                std::fprintf(detail, "  entry %u kind %u id %d FAIL %s\n",
                             i, unsigned(e.kind), e.id, why);
            }
        } catch (const std::bad_alloc&) {
            ++c.errors;
            if (detail) {
                std::fprintf(detail, "  entry %u FAIL allocation\n", i);
            }
        }
    }
    return c;
}

static std::string summary(const Counts& c) {
    return "Textures " + to_string(c.textures) + ", models " + to_string(c.models) +
           ", motions " + to_string(c.motions) + ", collision " + to_string(c.collisions) +
           ", other " + to_string(c.skipped) + ", payload failures " + to_string(c.errors);
}

std::string inspect_payloads(const Pack& pack, FILE* detail) {
    return summary(payloads(pack, detail));
}

static bool safe_name(const std::string& name) {
    return !name.empty() && name.size() <= 160 && name != "." && name != ".." &&
           std::all_of(name.begin(), name.end(), [](unsigned char ch) {
               return ch >= 32 && ch < 127 && ch != '/' && ch != '\\' && ch != ':';
           });
}

std::string inspect_secondary(const std::string& directory, const CookPlan& plan,
                              FILE* detail, PackProgress progress) {
    const auto expected = std::count_if(plan.packs.begin(), plan.packs.end(),
                                       [](const auto& p) { return p.name != "core"; });
    unsigned ok = 0, absent = 0, failed = 0, done = 0;
    std::uint64_t bytes = 0, largest = 0;
    Counts total;
    const auto begin = Clock::now();
    for (const auto& item : plan.packs) {
        if (item.name == "core") {
            continue;
        }
        if (progress && !progress(done, expected)) {
            break;
        }
        ++done;
        if (!safe_name(item.name)) {
            if (detail) std::fprintf(detail, "FAIL unsafe pack name\n");
            ++failed;
            continue;
        }
        const auto path = directory + "/" + item.name + ".pack";
        // distinguish an absent SD file from a malformed or unreadable pack
        FILE* probe = std::fopen(path.c_str(), "rb");
        if (!probe) {
            if (errno == ENOENT) {
                ++absent;
            } else {
                ++failed;
                if (detail) std::fprintf(detail, "%s FAIL open errno %d\n", item.name.c_str(), errno);
            }
            continue;
        }
        std::fclose(probe);
        if (detail) {
            std::fprintf(detail, "%s begin\n", item.name.c_str());
            std::fflush(detail);
        }
        Pack pack;
        std::string error;
        const auto start = Clock::now();
        if (!pack_read(path, pack, error)) {
            ++failed;
            if (detail) std::fprintf(detail, "  FAIL %s\n", error.c_str());
            continue;
        }
        const auto read = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
        bytes += pack.size;
        largest = std::max(largest, std::uint64_t(pack.size));
        BlobWriter writer;
        writer(item);
        if (hash_bytes(writer.bytes.data(), writer.bytes.size()) != pack.header->plan_hash) {
            ++failed;
            if (detail) std::fprintf(detail, "  FAIL plan hash mismatch\n");
            continue;
        }
        const auto c = payloads(pack, detail);
        total.textures += c.textures;
        total.models += c.models;
        total.motions += c.motions;
        total.collisions += c.collisions;
        total.skipped += c.skipped;
        total.errors += c.errors;
        if (c.errors) ++failed;
        else ++ok;
        if (detail) {
            std::fprintf(detail, "  %s bytes %zu read %lld us %s\n", c.errors ? "FAIL" : "OK",
                         pack.size, static_cast<long long>(read), summary(c).c_str());
            std::fflush(detail);
        }
    }
    const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-begin).count();
    return "Secondary packs: " + to_string(ok) + " OK, " + to_string(absent) +
           " absent, " + to_string(failed) + " failed\nChecked " + to_string(done) +
           " of " + to_string(expected) + "\n" +
           summary(total) + "\nRead " + to_string(bytes) + " bytes; largest " +
           to_string(largest) + "; " + to_string(time) + " ms";
}
