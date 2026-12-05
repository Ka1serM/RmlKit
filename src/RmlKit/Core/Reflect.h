#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

//! Clang has the structured binding packs and the pack indexing of C++26 in C++23 too.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++26-extensions"
#pragma clang diagnostic ignored "-Wundefined-var-template"

namespace RmlKit::Core {

template <typename T>
struct IsVector : std::false_type {};
template <typename T>
struct IsVector<std::vector<T>> : std::true_type {};

template <typename T>
struct IsOptional : std::false_type {};
template <typename T>
struct IsOptional<std::optional<T>> : std::true_type {};

template <typename T>
struct IsArray : std::false_type {};
template <typename T, std::size_t Size>
struct IsArray<std::array<T, Size>> : std::true_type {};

//! A plain struct: RmlKit reads its members and their names, so it needs no list of them.
template <typename T>
concept Reflectable = std::is_class_v<std::remove_cvref_t<T>> && std::is_aggregate_v<std::remove_cvref_t<T>> && !IsArray<std::remove_cvref_t<T>>::value;

template <typename T>
struct Specimen {
    T value;
};

//! The object is never defined: RmlKit takes only the addresses of its members, at compile time.
template <typename T>
extern const Specimen<T> specimen;

template <Reflectable T>
constexpr std::size_t memberCount = [] {
    const auto& [... members] = specimen<T>.value;
    return sizeof...(members);
}();

template <std::size_t Index, Reflectable T>
constexpr auto& member(T& value) {
    auto& [... members] = value;
    return members...[Index];
}

template <typename T, std::size_t Index>
using MemberType = std::remove_cvref_t<decltype(member<Index>(std::declval<T&>()))>;

template <auto* Member>
consteval std::string_view addressName() {
    //! Clang ends __PRETTY_FUNCTION__ with the template argument: "... [Member = &RmlKit::Core::specimen<Type>.value.name]".
    const std::string_view function = __PRETTY_FUNCTION__;
    const std::size_t end = function.rfind(']');
    const std::size_t start = function.rfind('.', end) + 1;
    return function.substr(start, end - start);
}

template <typename T, std::size_t Index>
constexpr std::string_view memberName = addressName<&member<Index>(specimen<T>.value)>();

template <const auto& Variable>
consteval std::string_view variableName() {
    //! Clang ends __PRETTY_FUNCTION__ with the template argument: "... [Variable = Namespace::name]".
    const std::string_view function = __PRETTY_FUNCTION__;
    const std::size_t start = function.rfind("[Variable = ") + 12;
    return function.substr(start, function.rfind(']') - start);
}

template <typename T>
consteval std::string_view typeName() {
    //! Clang ends __PRETTY_FUNCTION__ with the template argument: "... [T = Namespace::Type]".
    const std::string_view function = __PRETTY_FUNCTION__;
    const std::size_t start = function.rfind("[T = ") + 5;
    return function.substr(start, function.rfind(']') - start);
}

//! Calls visitor.template operator()<Index>(name) for each member of T.
template <Reflectable T, typename Visitor>
constexpr void forEachMember(Visitor&& visitor) {
    [&]<std::size_t... Index>(std::index_sequence<Index...>) {
        (visitor.template operator()<Index>(memberName<T, Index>), ...);
    }(std::make_index_sequence<memberCount<T>>{});
}

template <Reflectable T, typename Visitor>
constexpr void forEachField(T& value, Visitor&& visitor) {
    forEachMember<std::remove_const_t<T>>([&]<std::size_t Index>(const std::string_view name) { visitor(name, member<Index>(value)); });
}

}

#pragma clang diagnostic pop
