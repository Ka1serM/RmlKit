#pragma once

#include <cstddef>
#include <format>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Models/Variants.h"

namespace RmlKit::UI {

template <typename Function>
struct HandlerParameters : HandlerParameters<decltype(&Function::operator())> {};

template <typename Owner, typename Result, typename... Parameters>
struct HandlerParameters<Result (Owner::*)(Parameters...) const> {
    using Type = std::tuple<Parameters...>;
};

template <typename Owner, typename Result, typename... Parameters>
struct HandlerParameters<Result (Owner::*)(Parameters...)> {
    using Type = std::tuple<Parameters...>;
};

template <typename T>
T eventArgument(const Rml::String& event, const Rml::VariantList& arguments, const std::size_t index) {
    std::optional<T> value = fromVariant<T>(arguments[index]);
    if (!value)
        fatal(std::format("{}: argument {} has the wrong type", event, index + 1));
    return std::move(*value);
}

template <typename... Parameters, typename Handler, typename... Leading>
void invokeHandler(std::type_identity<std::tuple<Parameters...>>, Handler& handler, const Rml::String& event, const Rml::VariantList& arguments,
                   Leading&... leading) {
    if (arguments.size() != sizeof...(Parameters))
        fatal(std::format("{} takes {} arguments, not {}", event, sizeof...(Parameters), arguments.size()));
    [&]<std::size_t... Index>(std::index_sequence<Index...>) {
        handler(leading..., eventArgument<std::remove_cvref_t<Parameters>>(event, arguments, Index)...);
    }(std::index_sequence_for<Parameters...>{});
}

template <typename... Parameters, typename Handler>
void callHandler(std::type_identity<std::tuple<Rml::Event&, Parameters...>>, Handler& handler, const Rml::String& event, Rml::Event& source,
                 const Rml::VariantList& arguments) {
    invokeHandler(std::type_identity<std::tuple<Parameters...>>{}, handler, event, arguments, source);
}

template <typename... Parameters, typename Handler>
void callHandler(std::type_identity<std::tuple<Parameters...>> parameters, Handler& handler, const Rml::String& event, Rml::Event&,
                 const Rml::VariantList& arguments) {
    invokeHandler(parameters, handler, event, arguments);
}

template <typename Handler>
Rml::DataEventFunc eventFunction(Rml::String event, Handler handler) {
    return [event = std::move(event), handler = std::move(handler)](Rml::DataModelHandle, Rml::Event& source, const Rml::VariantList& arguments) mutable {
        callHandler(std::type_identity<typename HandlerParameters<Handler>::Type>{}, handler, event, source, arguments);
    };
}

}
