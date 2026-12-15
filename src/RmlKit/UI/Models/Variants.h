#pragma once

#include <cstdint>
#include <optional>
#include <type_traits>

#include <RmlUi/Core/Variant.h>

namespace RmlKit::UI {

//! RmlUi keeps an 8-bit or 16-bit number as a byte or a char, which its expressions cannot compare with a number, so these go to RmlUi as int.
template <typename T>
using VariantNumber = std::conditional_t<(sizeof(T) < sizeof(int)), int, std::conditional_t<std::is_signed_v<T>, std::int64_t, std::uint64_t>>;

template <typename T>
Rml::Variant toVariant(const T& value) {
    if constexpr (std::is_enum_v<T>)
        return Rml::Variant(static_cast<VariantNumber<std::underlying_type_t<T>>>(value));
    else if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool> && sizeof(T) < sizeof(int))
        return Rml::Variant(static_cast<int>(value));
    else
        return Rml::Variant(value);
}

template <typename T>
std::optional<T> fromVariant(const Rml::Variant& variant) {
    if constexpr (std::is_enum_v<T>) {
        std::optional<VariantNumber<std::underlying_type_t<T>>> raw = fromVariant<VariantNumber<std::underlying_type_t<T>>>(variant);
        if (!raw)
            return std::nullopt;
        return static_cast<T>(*raw);
    } else if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool> && sizeof(T) < sizeof(int)) {
        int value = 0;
        if (!variant.GetInto(value))
            return std::nullopt;
        return static_cast<T>(value);
    } else {
        T value{};
        if (!variant.GetInto(value))
            return std::nullopt;
        return value;
    }
}

}
