#pragma once

#include <optional>
#include <type_traits>

#include <RmlUi/Core/Variant.h>

namespace RmlKit::UI {

template <typename T>
Rml::Variant toVariant(const T& value) {
    if constexpr (std::is_enum_v<T>)
        return Rml::Variant(static_cast<std::underlying_type_t<T>>(value));
    else
        return Rml::Variant(value);
}

template <typename T>
std::optional<T> fromVariant(const Rml::Variant& variant) {
    if constexpr (std::is_enum_v<T>) {
        std::optional<std::underlying_type_t<T>> raw = fromVariant<std::underlying_type_t<T>>(variant);
        if (!raw)
            return std::nullopt;
        return static_cast<T>(*raw);
    } else {
        T value{};
        if (!variant.GetInto(value))
            return std::nullopt;
        return value;
    }
}

}
