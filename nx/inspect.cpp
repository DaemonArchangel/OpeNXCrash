#include "inspect.hpp"
#include "cook/pack_format.hpp"

#include <bit>
#include <cstdio>
#include <memory>

static_assert(std::endian::native == std::endian::little);

// read the index in place on SD, without allocating the pack in applet memory
std::string inspect_core(const char* path) {
    std::unique_ptr<FILE, int (*)(FILE*)> file(std::fopen(path, "rb"), std::fclose);
    if (!file) {
        return "Cannot open core.pack. Boot and input still work.";
    }
    FILE* in = file.get();
    if (std::fseek(in, 0, SEEK_END) != 0) {
        return "Cannot seek to end of pack.";
    }
    const long length = std::ftell(in);
    PackHeader h;
    if (length < 0 || std::fseek(in, 0, SEEK_SET) != 0 ||
        std::fread(&h, sizeof h, 1, in) != 1 || h.magic != pack_magic) {
        return "Unreadable or invalid PCPK header.";
    }
    if (h.version != pack_version) {
        return "Pack version " + std::to_string(h.version) + ", expected " +
               std::to_string(pack_version) + ".";
    }
    const auto inside = [&](std::uint64_t at, std::uint64_t size) {
        return at >= sizeof h && at <= h.file_size && size <= h.file_size - at;
    };
    if (h.file_size != static_cast<std::uint64_t>(length) || !h.strings_size ||
        !inside(h.entries_at, std::uint64_t{h.entry_count} * sizeof(PackEntry)) ||
        !inside(h.sources_at, std::uint64_t{h.source_count} * sizeof(PackSource)) ||
        !inside(h.strings_at, h.strings_size)) {
        return "Invalid pack length or table range.";
    }
    if (std::fseek(in, static_cast<long>(h.entries_at), SEEK_SET) != 0) {
        return "Cannot seek to index.";
    }
    bool plan = false;
    for (std::uint32_t i = 0; i < h.entry_count; ++i) {
        PackEntry entry;
        if (std::fread(&entry, sizeof entry, 1, in) != 1 || !inside(entry.at, entry.size)) {
            return "Unreadable or out-of-range entry " + std::to_string(i);
        }
        if (entry.kind == PackKind::plan && entry.id == -1 && entry.size) {
            plan = true;
        }
    }
    if (!plan) {
        return "Missing core plan.";
    }
    return "Core index OK, v" + std::to_string(h.version) + ", " +
           std::to_string(h.entry_count) + " entries, " + std::to_string(length) + " bytes.";
}
