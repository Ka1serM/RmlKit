#pragma once

#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Models/Model.h"
#include "RmlKit/UI/Models/Query.h"
#include "RmlKit/UI/Models/State.h"
#include "Shared/Api.h"

namespace Playground {

class Todos {
public:
    explicit Todos(RmlKit::UI::Scope scope);

private:
    RmlKit::UI::State<Rml::String> draft;
    RmlKit::UI::Query<listTodos> todos;
    RmlKit::UI::Derived<int> open;
    RmlKit::UI::Action<addTodo> add;
    RmlKit::UI::Action<toggleTodo> toggle;
    RmlKit::UI::Query<getCounter> counter;
    RmlKit::UI::Action<changeCounter> change;
    RmlKit::UI::Action<resetCounter> reset;
};

}
