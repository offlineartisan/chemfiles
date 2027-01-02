// Chemfiles, a modern library for chemistry file reading and writing
// Copyright (C) Guillaume Fraux and contributors -- BSD license

#include <array>
#include <cassert>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "chemfiles/Atom.hpp"
#include "chemfiles/periodic_table.hpp"

#include "chemfiles/utils.hpp"
#include "chemfiles/external/optional.hpp"

using namespace chemfiles;

namespace {

constexpr size_t ASCII_LETTERS = 26;
constexpr size_t TABLE_STRIDE = 27; // slot 0: 1-char symbol; slots 1..26: 2-char symbol
constexpr size_t TABLE_SIZE = ASCII_LETTERS * TABLE_STRIDE; // 702
constexpr size_t MAX_INLINE_LONG_SYMBOLS = 8;

inline size_t ascii_letter_index(unsigned char c) noexcept {
    // Fold ASCII [A-Z] (0x41..0x5A) and [a-z] (0x61..0x7A) to [0..25];
    // return ASCII_LETTERS for any other byte.
    const unsigned lower = static_cast<unsigned>(c) | 0x20U;
    if (lower < static_cast<unsigned>('a') || lower > static_cast<unsigned>('z')) {
        return ASCII_LETTERS;
    }
    return static_cast<size_t>(lower - static_cast<unsigned>('a'));
}

struct LongSymbolEntry {
    const char* key = nullptr;
    size_t size = 0;
    const AtomicData* data = nullptr;
};

struct PeriodicTableIndex {
    std::array<const AtomicData*, TABLE_SIZE> short_symbols{};
    std::array<LongSymbolEntry, MAX_INLINE_LONG_SYMBOLS> long_symbols{};
    std::array<uint8_t, 256> long_first_byte{};
    size_t long_count = 0;
    size_t max_key_length = 0;
    bool has_overflow_long = false;
};

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
PeriodicTableIndex build_periodic_table_index() {
    PeriodicTableIndex index;
    for (const auto& entry : PERIODIC_TABLE) {
        const auto& key = entry.first;
        if (key.size() > index.max_key_length) {
            index.max_key_length = key.size();
        }
        if (key.size() == 1) {
            auto i0 = ascii_letter_index(static_cast<unsigned char>(key[0]));
            assert(i0 < ASCII_LETTERS);
            index.short_symbols[i0 * TABLE_STRIDE] = &entry.second;
        } else if (key.size() == 2) {
            auto i0 = ascii_letter_index(static_cast<unsigned char>(key[0]));
            auto i1 = ascii_letter_index(static_cast<unsigned char>(key[1]));
            assert(i0 < ASCII_LETTERS && i1 < ASCII_LETTERS);
            index.short_symbols[i0 * TABLE_STRIDE + i1 + 1] = &entry.second;
        } else if (!key.empty()) {
            index.long_first_byte[static_cast<unsigned char>(key[0])] = 1;
            if (index.long_count < MAX_INLINE_LONG_SYMBOLS) {
                index.long_symbols[index.long_count++] = {key.data(), key.size(), &entry.second};
            } else {
                index.has_overflow_long = true;
            }
        }
    }
    return index;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
optional<const AtomicData&> find_long_symbol(
    const PeriodicTableIndex& index,
    const std::string& type
) {
    for (size_t i = 0; i < index.long_count; ++i) {
        const auto& entry = index.long_symbols[i];
        if (entry.size == type.size() && std::string_view(entry.key, entry.size) == type) {
            return *entry.data;
        }
    }
    if (index.has_overflow_long) {
        auto it = PERIODIC_TABLE.find(type);
        if (it != PERIODIC_TABLE.end()) {
            return it->second;
        }
    }
    return nullopt;
}

} // namespace

optional<const AtomicData&> chemfiles::find_in_periodic_table(const std::string& type) {
    const auto len = type.size();
    if (len == 0) {
        return nullopt;
    }

    static const PeriodicTableIndex index = build_periodic_table_index();
    const char* data = type.data();
    if (len <= 2) {
        const auto i0 = ascii_letter_index(static_cast<unsigned char>(data[0]));
        if (i0 >= ASCII_LETTERS) {
            return nullopt;
        }
        size_t slot = i0 * TABLE_STRIDE;
        if (len == 2) {
            const auto i1 = ascii_letter_index(static_cast<unsigned char>(data[1]));
            if (i1 >= ASCII_LETTERS) {
                return nullopt;
            }
            slot += i1 + 1;
        }
        const auto* elem = index.short_symbols[slot];
        if (elem != nullptr) {
            return *elem;
        }
        return nullopt;
    }

    if (len > index.max_key_length || index.long_first_byte[static_cast<unsigned char>(data[0])] == 0) {
        return nullopt;
    }

    return find_long_symbol(index, type);
}

static optional<const AtomicData&> find_element(const std::string& type) {
    return find_in_periodic_table(type);
}

Atom::Atom(std::string name): name_(std::move(name)), type_(name_) {
    auto element = find_element(type_);
    if (element) {
        mass_ = element->mass.value_or(0);
        charge_ = element->charge.value_or(0);
    }
}

Atom::Atom(std::string name, std::string type): name_(std::move(name)), type_(std::move(type)) {
    auto element = find_element(type_);
    if (element) {
        mass_ = element->mass.value_or(0);
        charge_ = element->charge.value_or(0);
    }
}

optional<std::string> Atom::full_name() const {
    auto element = find_element(type_);
    if (element) {
        return element->full_name;
    } else {
        return nullopt;
    }
}

optional<double> Atom::vdw_radius() const {
    auto element = find_element(type_);
    if (element) {
        return element->vdw_radius;
    } else {
        return nullopt;
    }
}

optional<double> Atom::covalent_radius() const {
    auto element = find_element(type_);
    if (element) {
        return element->covalent_radius;
    } else {
        return nullopt;
    }
}

optional<uint64_t> Atom::atomic_number() const {
    auto element = find_element(type_);
    if (element) {
        return element->number;
    } else {
        return nullopt;
    }
}
