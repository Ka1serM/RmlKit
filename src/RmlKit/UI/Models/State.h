#pragma once

#include <concepts>
#include <format>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <RmlUi/Core/Variant.h>

#include "RmlKit/Core/Reflect.h"
#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Models/Bind.h"
#include "RmlKit/UI/Models/Model.h"
#include "RmlKit/UI/Models/Scope.h"
#include "RmlKit/UI/Models/Variants.h"

namespace RmlKit::UI {

class Computation;

class Signal {
public:
    Signal(const Signal&) = delete;
    Signal& operator=(const Signal&) = delete;

protected:
    Signal() = default;
    ~Signal();

    void track() const;
    void notify();

private:
    friend class Computation;

    mutable std::vector<Computation*> dependents;
};

class Computation {
public:
    Computation(const Computation&) = delete;
    Computation& operator=(const Computation&) = delete;

protected:
    Computation() = default;
    ~Computation();

    template <typename F>
    decltype(auto) tracked(F& body) {
        unlink();
        Computation* previous = std::exchange(current, this);
        running = true;
        struct Restore {
            Computation& self;
            Computation* previous;
            ~Restore() {
                self.running = false;
                current = previous;
            }
        } restore{*this, previous};
        return body();
    }

    virtual void rerun() = 0;

private:
    friend class Signal;

    void unlink();
    void changed();

    static inline Computation* current = nullptr;
    std::vector<const Signal*> sources;
    bool running = false;
};

template <typename T>
void bindValue(Model& model, const Rml::String& name, T& value, std::function<void(T)> write) {
    model.bindData([&model, name, &value, write = std::move(write)](Rml::DataModelConstructor& constructor) {
        registerType<T>(constructor);
        bool bound = false;
        if constexpr (Rml::is_builtin_data_scalar_v<T>)
            bound = constructor.BindFunc(
                name,
                [&value](Rml::Variant& variant) {
                    variant = toVariant(value);
                },
                [name, write](const Rml::Variant& variant) {
                    std::optional<T> next = fromVariant<T>(variant);
                    if (!next)
                        fatal(std::format("RmlUi wrote a value of the wrong type into {}", name));
                    write(std::move(*next));
                });
        else
            bound = constructor.Bind(name, &value);
        if (!bound)
            fatal(std::format("RmlUi cannot bind the variable {}", name));
    });
}

template <typename T>
class State final : public Signal {
public:
    State() = default;
    explicit State(T initial) : value(std::move(initial)) {}
    State(const Scope scope, Rml::String name, T initial = T{}) : value(std::move(initial)) { bind(scope, std::move(name)); }

    //! The state shows its value as the variable name, from now on.
    void bind(const Scope scope, Rml::String variable) {
        if (model)
            fatal(std::format("The state {} is already bound, and cannot also be {}", name, variable));
        model = &scope.getModel();
        name = std::move(variable);
        bindValue<T>(*model, name, value, [this](T next) {
            set(std::move(next));
        });
    }

    const T& operator()() const {
        track();
        return value;
    }

    State& operator=(T next) {
        set(std::move(next));
        return *this;
    }

    void set(T next) {
        if constexpr (std::equality_comparable<T>)
            if (value == next)
                return;
        value = std::move(next);
        changed();
    }

    template <std::invocable<T&> Change>
    void update(Change&& change) {
        std::forward<Change>(change)(value);
        changed();
    }

private:
    void changed() {
        if (model)
            model->dirty(name);
        notify();
    }

    Model* model = nullptr;
    Rml::String name;
    T value{};
};

template <typename T>
class Derived final : public Signal, private Computation {
public:
    template <std::invocable Compute>
    explicit Derived(Compute compute) : compute(std::move(compute)), value(tracked(this->compute)) {}

    template <std::invocable Compute>
    Derived(const Scope scope, Rml::String name, Compute compute)
        : model(&scope.getModel()), name(std::move(name)), compute(std::move(compute)), value(tracked(this->compute)) {
        bindValue<T>(*model, this->name, value, [this](const T&) {
            fatal(std::format("{} is derived, and RmlUi cannot write into it", this->name));
        });
    }

    const T& operator()() const {
        track();
        return value;
    }

private:
    void rerun() override {
        T next = tracked(compute);
        if constexpr (std::equality_comparable<T>)
            if (value == next)
                return;
        value = std::move(next);
        if (model)
            model->dirty(name);
        notify();
    }

    Model* model = nullptr;
    Rml::String name;
    std::function<T()> compute;
    T value;
};

//! Each member of the struct is a State, which shows its value as the variable of the member's name.
template <Core::Reflectable T>
void bindStates(const Scope scope, T& states) {
    Core::forEachField(states, [&](const std::string_view name, auto& state) {
        state.bind(scope, Rml::String(name));
    });
}

//! The struct of states, bound as it is built: Bound<AppModel> app{model} names app.status "status".
template <Core::Reflectable T>
struct Bound : T {
    explicit Bound(const Scope scope) : T{} { bindStates(scope, static_cast<T&>(*this)); }
    Bound(const Bound&) = delete;
    Bound& operator=(const Bound&) = delete;
};

class Effect final : private Computation {
public:
    template <std::invocable Body>
    explicit Effect(Body body) : body(std::move(body)) {
        tracked(this->body);
    }

private:
    void rerun() override { tracked(body); }

    std::function<void()> body;
};

}
