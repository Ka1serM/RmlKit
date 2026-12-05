#pragma once

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

#include "RmlKit/Core/Reflect.h"

namespace RmlKit::Rpc {

static_assert(std::endian::native == std::endian::little, "The wire format is little-endian, and RmlKit copies numbers as they lie in memory.");

template <typename T>
concept Number = std::is_arithmetic_v<T> && !std::same_as<T, bool>;

template <typename T>
struct IsTuple : std::false_type {};
template <typename... T>
struct IsTuple<std::tuple<T...>> : std::true_type {};

class Writer {
public:
    explicit Writer(std::vector<std::byte>& bytes) : bytes(bytes) {}

    template <typename T>
    void write(const T& value) {
        if constexpr (std::same_as<T, bool>)
            write(static_cast<std::uint8_t>(value));
        else if constexpr (Number<T>)
            append(&value, sizeof(T));
        else if constexpr (std::is_enum_v<T>)
            write(static_cast<std::underlying_type_t<T>>(value));
        else if constexpr (std::same_as<T, std::string>)
            writeBytes(value.data(), value.size());
        else if constexpr (Core::IsVector<T>::value) {
            write(static_cast<std::uint32_t>(value.size()));
            for (const auto& item : value)
                write(item);
        } else if constexpr (Core::IsOptional<T>::value) {
            write(value.has_value());
            if (value)
                write(*value);
        } else if constexpr (IsTuple<T>::value)
            std::apply([&](const auto&... items) { (write(items), ...); }, value);
        else if constexpr (Core::Reflectable<T>)
            Core::forEachField(value, [&](std::string_view, const auto& field) { write(field); });
        else
            static_assert(false, "The wire format has no encoding for this type. Use numbers, strings, vectors, optionals and plain structs.");
    }

    void writeBytes(const void* data, const std::size_t size) {
        write(static_cast<std::uint32_t>(size));
        append(data, size);
    }

private:
    void append(const void* data, const std::size_t size) {
        const std::size_t start = bytes.size();
        bytes.resize(start + size);
        if (size)
            std::memcpy(bytes.data() + start, data, size);
    }

    std::vector<std::byte>& bytes;
};

//! A message comes from the network, so the reader limits the memory and the nesting that a message can claim.
class Reader {
public:
    explicit Reader(const std::span<const std::byte> bytes) : bytes(bytes), budget(bytes.size() * budgetPerByte + budgetBase) {}

    template <typename T>
    bool read(T& value) {
        if constexpr (std::same_as<T, bool>) {
            std::uint8_t byte = 0;
            if (!read(byte) || byte > 1)
                return fail();
            value = byte == 1;
        } else if constexpr (Number<T>)
            return take(&value, sizeof(T));
        else if constexpr (std::is_enum_v<T>) {
            std::underlying_type_t<T> raw{};
            if (!read(raw))
                return false;
            value = static_cast<T>(raw);
        } else if constexpr (std::same_as<T, std::string>) {
            std::uint32_t size = 0;
            if (!read(size) || size > remaining())
                return fail();
            value.assign(reinterpret_cast<const char*>(bytes.data() + position), size);
            position += size;
        } else if constexpr (Core::IsVector<T>::value) {
            std::uint32_t size = 0;
            if (!read(size) || size > remaining() || !claim(size, sizeof(typename T::value_type)))
                return fail();
            value.clear();
            value.resize(size);
            for (auto& item : value)
                if (!read(item))
                    return false;
        } else if constexpr (Core::IsOptional<T>::value) {
            bool present = false;
            if (!read(present))
                return false;
            if (!present) {
                value.reset();
                return true;
            }
            return read(value.emplace());
        } else if constexpr (IsTuple<T>::value)
            std::apply([&](auto&... items) { (read(items), ...); }, value);
        else if constexpr (Core::Reflectable<T>) {
            if (depth == maxDepth)
                return fail();
            ++depth;
            Core::forEachField(value, [&](std::string_view, auto& field) { read(field); });
            --depth;
        } else
            static_assert(false, "The wire format has no encoding for this type. Use numbers, strings, vectors, optionals and plain structs.");
        return !failed;
    }

    bool atEnd() const { return !failed && position == bytes.size(); }
    std::span<const std::byte> rest() const { return bytes.subspan(position); }

private:
    static constexpr std::size_t budgetPerByte = 64;
    static constexpr std::size_t budgetBase = 64 * 1024;
    static constexpr int maxDepth = 64;

    bool claim(const std::size_t count, const std::size_t size) {
        if (count > budget / size)
            return false;
        budget -= count * size;
        return true;
    }

    bool take(void* data, const std::size_t size) {
        if (failed || size > remaining())
            return fail();
        std::memcpy(data, bytes.data() + position, size);
        position += size;
        return true;
    }

    bool fail() {
        failed = true;
        return false;
    }

    std::size_t remaining() const { return bytes.size() - position; }

    std::span<const std::byte> bytes;
    std::size_t position = 0;
    std::size_t budget;
    int depth = 0;
    bool failed = false;
};

template <typename T>
std::optional<T> decode(const std::span<const std::byte> bytes) {
    Reader reader(bytes);
    T value{};
    if (!reader.read(value) || !reader.atEnd())
        return std::nullopt;
    return value;
}

constexpr std::uint64_t mix(std::uint64_t hash, const std::string_view text) {
    for (const char character : text) {
        hash ^= static_cast<std::uint8_t>(character);
        hash *= 0x100000001b3ull;
    }
    return hash;
}

constexpr std::uint64_t mix(const std::uint64_t hash, const std::size_t number) {
    const char digit[2] = {static_cast<char>('0' + number % 10), static_cast<char>('0' + number / 10)};
    return mix(hash, std::string_view(digit, 2));
}

template <typename T, typename... Visiting>
constexpr std::uint64_t signature(const std::uint64_t hash) {
    if constexpr (std::same_as<T, bool>)
        return mix(hash, "b");
    else if constexpr (std::is_floating_point_v<T>)
        return mix(mix(hash, "f"), sizeof(T));
    else if constexpr (std::is_integral_v<T>)
        return mix(mix(hash, std::is_signed_v<T> ? "i" : "u"), sizeof(T));
    else if constexpr (std::is_enum_v<T>)
        return signature<std::underlying_type_t<T>>(mix(mix(hash, "e"), Core::typeName<T>()));
    else if constexpr (std::same_as<T, std::string>)
        return mix(hash, "s");
    else if constexpr (Core::IsVector<T>::value)
        return signature<typename T::value_type, Visiting...>(mix(hash, "v"));
    else if constexpr (Core::IsOptional<T>::value)
        return signature<typename T::value_type, Visiting...>(mix(hash, "o"));
    else if constexpr ((std::same_as<T, Visiting> || ...))
        return mix(mix(hash, "r"), Core::typeName<T>());
    else if constexpr (IsTuple<T>::value)
        return [&]<std::size_t... Index>(std::index_sequence<Index...>) {
            std::uint64_t result = mix(hash, "(");
            ((result = signature<std::tuple_element_t<Index, T>, Visiting...>(result)), ...);
            return mix(result, ")");
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    else if constexpr (Core::Reflectable<T>) {
        std::uint64_t result = mix(mix(hash, "{"), Core::typeName<T>());
        Core::forEachMember<T>(
            [&]<std::size_t Index>(const std::string_view name) { result = signature<Core::MemberType<T, Index>, T, Visiting...>(mix(result, name)); });
        return mix(result, "}");
    } else
        static_assert(false, "The wire format has no encoding for this type. Use numbers, strings, vectors, optionals and plain structs.");
}

template <typename T>
constexpr std::uint64_t signature() {
    return signature<T>(0xcbf29ce484222325ull);
}

}
