#pragma once

#include <cstdint>
#include <expected>
#include <string_view>
#include <tuple>
#include <type_traits>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Core/Reflect.h"
#include "RmlKit/Rpc/Wire.h"

namespace RmlKit::Rpc {

//! The response of a method that returns void: Method<void()> logout; its handler returns nothing or a Result<Done>.
struct Done {};

//! A call that the app sends to the server, declared as a function type: Method<Todo(std::string title)> addTodo;
template <typename Signature>
struct Method;

template <typename R, typename... Parameters>
struct Method<R(Parameters...)> {
    using Response = std::conditional_t<std::is_void_v<R>, Done, R>;
    using Arguments = std::tuple<std::decay_t<Parameters>...>;
};

//! A message that the server sends to every app: Event<std::vector<Todo>> todosChanged;
template <typename T>
struct Event {
    using Payload = T;
};

template <typename T>
struct IsMethod : std::false_type {};
template <typename Signature>
struct IsMethod<Method<Signature>> : std::true_type {};

template <typename T>
struct IsEvent : std::false_type {};
template <typename T>
struct IsEvent<Event<T>> : std::true_type {};

template <const auto& M>
concept MethodVariable = IsMethod<std::remove_cvref_t<decltype(M)>>::value;

template <const auto& E>
concept EventVariable = IsEvent<std::remove_cvref_t<decltype(E)>>::value;

template <const auto& M>
using ResponseOf = typename std::remove_cvref_t<decltype(M)>::Response;

template <const auto& M>
using ArgumentsOf = typename std::remove_cvref_t<decltype(M)>::Arguments;

template <const auto& E>
using PayloadOf = typename std::remove_cvref_t<decltype(E)>::Payload;

template <typename T>
using Result = std::expected<T, Core::Error>;

using Core::fail;

template <const auto& M>
constexpr std::string_view nameOf = Core::variableName<M>();

//! The name and the types make the id, so an app and a server with different declarations do not talk past each other.
template <const auto& M>
    requires MethodVariable<M>
constexpr std::uint64_t methodId = signature<ResponseOf<M>>(signature<ArgumentsOf<M>>(mix(mix(0xcbf29ce484222325ull, "method"), nameOf<M>)));

template <const auto& E>
    requires EventVariable<E>
constexpr std::uint64_t eventId = signature<PayloadOf<E>>(mix(mix(0xcbf29ce484222325ull, "event"), nameOf<E>));

}

namespace RmlKit {
using Rpc::Event;
using Rpc::Method;
}
