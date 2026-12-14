#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>

#include <RmlUi/Core/Types.h>

#include "RmlKit/Rpc/Client.h"
#include "RmlKit/UI/Models/Model.h"
#include "RmlKit/UI/Models/Scope.h"
#include "RmlKit/UI/Models/State.h"

namespace RmlKit::UI {

using Rpc::Client;

template <typename T>
struct QueryView {
    bool loading = true;
    bool ready = false;
    Rml::String error;
    T data{};
};

struct ActionView {
    bool pending = false;
    Rml::String error;
};

//! A function that returns the arguments of a method: a tuple, or the one argument of a method that takes one.
template <typename Make, typename Arguments>
concept MakesArguments = std::invocable<Make> && (std::convertible_to<std::invoke_result_t<Make>, Arguments> ||
                                                  (std::tuple_size_v<Arguments> == 1 && std::convertible_to<std::invoke_result_t<Make>, std::tuple_element_t<0, Arguments>>));

//! Calls the method when it is made, and again when a State that makeArguments reads changes.
template <const auto& M>
    requires Rpc::MethodVariable<M>
class Query final : public Signal, private Computation {
public:
    using Response = Rpc::ResponseOf<M>;
    using Arguments = Rpc::ArgumentsOf<M>;

    Query(const Scope scope, Rml::String name)
        requires(std::tuple_size_v<Arguments> == 0)
        : Query(scope, std::move(name), [] {
              return Arguments{};
          }) {}

    template <MakesArguments<Arguments> MakeArguments>
    Query(const Scope scope, Rml::String name, MakeArguments makeArguments)
        : model(scope.getModel()), name(std::move(name)), client(scope.getClient()), makeArguments([make = std::move(makeArguments)] {
              return Arguments(make());
          }) {
        bindValue<QueryView<Response>>(model, this->name, view, [this](const QueryView<Response>&) {
            fatal(this->name + " is a query, and RmlUi cannot write into it");
        });
        //! The events of the server do not reach a closed connection, so after a reconnect each query that has data or an error loads again.
        client.onOpen([this, alive = std::weak_ptr(self)] {
            if (!alive.expired() && (view.ready || !view.error.empty()))
                refetch();
        });
        //! The data of the last user goes at once, so the next user never sees it.
        client.onSession([this, alive = std::weak_ptr(self)] {
            if (alive.expired())
                return;
            view = QueryView<Response>{};
            changed();
            refetch();
        });
        rerun();
    }

    const QueryView<Response>& operator()() const {
        track();
        return view;
    }

    void refetch() { send(arguments); }

    void set(Response data) {
        view.data = std::move(data);
        changed();
    }

    template <std::invocable<Response&> Change>
    void update(Change&& change) {
        std::forward<Change>(change)(view.data);
        changed();
    }

    //! Takes the data from each event E that the server sends, so the query stays current without a new call.
    template <const auto& E>
        requires Rpc::EventVariable<E> && std::same_as<Rpc::PayloadOf<E>, Response>
    void follow() {
        client.on<E>([this, alive = std::weak_ptr(self)](const Response& data) {
            if (alive.expired())
                return;
            ++latest;
            view.loading = false;
            view.ready = true;
            view.error.clear();
            set(data);
        });
    }

private:
    //! New arguments drop the data of the old ones, so a view never shows the answer for another key.
    void rerun() override {
        arguments = tracked(makeArguments);
        if (view.ready || !view.error.empty()) {
            view = QueryView<Response>{};
            changed();
        }
        send(arguments);
    }

    void send(const Arguments& sent) {
        const std::uint32_t ticket = ++latest;
        if (!view.loading) {
            view.loading = true;
            changed();
        }
        client.call<M>(sent, [this, alive = std::weak_ptr(self), ticket](Rpc::Result<Response> result) {
            if (alive.expired() || ticket != latest)
                return;
            view.loading = false;
            view.ready = result.has_value();
            view.error = result ? Rml::String() : result.error().message;
            if (result)
                view.data = std::move(*result);
            changed();
        });
    }

    void changed() {
        model.dirty(name);
        notify();
    }

    Model& model;
    Rml::String name;
    Client& client;
    std::function<Arguments()> makeArguments;
    Arguments arguments{};
    QueryView<Response> view;
    std::uint32_t latest = 0;
    std::shared_ptr<bool> self = std::make_shared<bool>();
};

template <typename T>
concept EventArgument = Rml::is_builtin_data_scalar_v<T> || std::is_enum_v<T>;

//! Calls the method on run(arguments..., then?), or on the data event of its name: data-event-click="change(1)".
template <const auto& M>
    requires Rpc::MethodVariable<M>
class Action final : public Signal {
public:
    using Response = Rpc::ResponseOf<M>;
    using Arguments = Rpc::ArgumentsOf<M>;

    Action(const Scope scope, Rml::String name) : model(scope.getModel()), name(std::move(name)), client(scope.getClient()) {
        bindValue<ActionView>(model, this->name, view, [this](const ActionView&) {
            fatal(this->name + " is an action, and RmlUi cannot write into it");
        });
        bindEvent(std::type_identity<Arguments>{});
    }

    const ActionView& operator()() const {
        track();
        return view;
    }

    template <typename... Given>
    void run(Given&&... given) {
        constexpr std::size_t count = std::tuple_size_v<Arguments>;
        static_assert(sizeof...(Given) == count || sizeof...(Given) == count + 1, "run takes the arguments of the method, and then a function");
        if constexpr (sizeof...(Given) == count)
            send(Arguments(std::forward<Given>(given)...), [](const Response&) {});
        else {
            auto all = std::forward_as_tuple(std::forward<Given>(given)...);
            auto then = std::get<count>(std::move(all));
            Arguments arguments = [&]<std::size_t... Index>(std::index_sequence<Index...>) {
                return Arguments(std::get<Index>(std::move(all))...);
            }(std::make_index_sequence<count>{});
            send(std::move(arguments), [then = std::move(then)](const Response& response) mutable {
                if constexpr (std::invocable<decltype(then)&, const Response&>)
                    then(response);
                else
                    then();
            });
        }
    }

private:
    template <typename... Parameters>
    void bindEvent(std::type_identity<std::tuple<Parameters...>>) {
        if constexpr ((EventArgument<Parameters> && ...))
            model.on(name, [this](Parameters... arguments) {
                run(std::move(arguments)...);
            });
    }

    void send(const Arguments& arguments, std::move_only_function<void(const Response&)> done) {
        view.pending = true;
        view.error.clear();
        changed();
        client.call<M>(arguments, [this, alive = std::weak_ptr(self), done = std::move(done)](Rpc::Result<Response> result) mutable {
            if (alive.expired())
                return;
            view.pending = false;
            view.error = result ? Rml::String() : result.error().message;
            changed();
            if (result)
                done(*result);
        });
    }

    void changed() {
        model.dirty(name);
        notify();
    }

    Model& model;
    Rml::String name;
    Client& client;
    ActionView view;
    std::shared_ptr<bool> self = std::make_shared<bool>();
};

}
