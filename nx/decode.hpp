#pragma once

#include "cook/cook_plan.hpp"
#include "cook/pack_format.hpp"

// use the desktop io layouts, charging counts before they reach resize or map insertion
struct DecodeBudget {
    static constexpr std::size_t limit = 32 * 1024 * 1024;
    std::size_t used = 0;

    void charge(std::size_t count, std::size_t stride) {
        if (count > (limit - used) / stride) {
            throw "decoded storage limit";
        }
        used += count * stride;
    }
};

struct CoreReader {
    static constexpr bool reading = true;
    BlobReader bytes;
    DecodeBudget& budget;

    void check() const {
        if (!bytes.ok) {
            throw "short payload";
        }
    }

    template <class T> void operator()(T& value) {
        if constexpr (std::is_trivially_copyable_v<T>) {
            bytes(value);
            check();
        } else {
            io(*this, value);
        }
    }

    void operator()(std::string& text) {
        std::uint32_t size = 0;
        (*this)(size);
        budget.charge(size + std::size_t{1}, 1);
        if (size > static_cast<std::size_t>(bytes.end - bytes.at)) {
            throw "invalid string length";
        }
        text.assign(reinterpret_cast<const char*>(bytes.at), size);
        bytes.at += size;
    }

    template <class T> void operator()(std::vector<T>& list) {
        std::uint32_t count = 0;
        (*this)(count);
        budget.charge(count, sizeof(T));
        if (count > static_cast<std::size_t>(bytes.end - bytes.at)) {
            throw "invalid list length";
        }
        list.resize(count);
        if constexpr (std::is_trivially_copyable_v<T>) {
            bytes.raw(list.data(), list.size() * sizeof(T));
            check();
        } else {
            for (auto& item : list) {
                (*this)(item);
            }
        }
    }

    void operator()(AssetManifest& manifest) {
        BlobReader peek = bytes;
        std::uint32_t count = 0;
        peek(count);
        // allow for tree links and alignment in addition to the stored key and value
        budget.charge(count, sizeof(decltype(manifest.assets)::value_type) + 64);
        io(*this, manifest);
        if (manifest.assets.size() != count) {
            throw "duplicate manifest ID";
        }
    }
};
