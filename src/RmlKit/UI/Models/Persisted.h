#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "RmlKit/Rpc/Wire.h"
#include "RmlKit/UI/Models/State.h"

namespace RmlKit::UI {

//! The bytes saved under the key for this app id: a file in the preferences folder on the desktop, localStorage in the browser.
std::optional<std::vector<std::byte>> loadPersisted(std::string_view key);
void savePersisted(std::string_view key, std::span<const std::byte> bytes);
void warnUnreadablePersisted(std::string_view key);

inline bool isPersistedKey(const std::string_view key) {
    return !key.empty() && key.front() != '.' && std::ranges::all_of(key, [](const char character) {
        return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || (character >= '0' && character <= '9') || character == '.'
               || character == '-' || character == '_';
    });
}

//! A State that keeps its value across starts of the app. The key is a file name, so it uses only letters, digits, '.', '-' and '_'.
template <typename T>
class Persisted final {
public:
    Persisted(std::string key, T initial = T{}) : key(std::move(key)), state(load(this->key, std::move(initial))) {}
    Persisted(const Scope scope, Rml::String name, std::string key, T initial = T{})
        : key(std::move(key)), state(scope, std::move(name), load(this->key, std::move(initial))) {}

    const T& operator()() const { return state(); }

    Persisted& operator=(T next) {
        state.set(std::move(next));
        return *this;
    }

    void set(T next) { state.set(std::move(next)); }

    template <std::invocable<T&> Change>
    void update(Change&& change) {
        state.update(std::forward<Change>(change));
    }

private:
    using Stored = std::tuple<std::uint64_t, T>;

    static T load(const std::string_view key, T initial) {
        if (!isPersistedKey(key))
            fatal(std::format("The persisted key '{}' is not a valid file name", key));
        const std::optional<std::vector<std::byte>> bytes = loadPersisted(key);
        if (!bytes)
            return initial;
        std::optional<Stored> stored = Rpc::decode<Stored>(*bytes);
        if (!stored || std::get<0>(*stored) != Rpc::signature<T>()) {
            warnUnreadablePersisted(key);
            return initial;
        }
        return std::move(std::get<1>(*stored));
    }

    void save(const T& value) {
        std::vector<std::byte> bytes;
        Rpc::Writer writer(bytes);
        writer.write(Rpc::signature<T>());
        writer.write(value);
        savePersisted(key, bytes);
    }

    std::string key;
    State<T> state;
    bool loaded = false;
    Effect saver{[this] {
        const T& value = state();
        if (std::exchange(loaded, true))
            save(value);
    }};
};

}
