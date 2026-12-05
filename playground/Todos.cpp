#include "Todos.h"

#include <algorithm>

namespace Playground {

Todos::Todos(const RmlKit::UI::Scope scope)
    : draft(scope, "todoDraft"), todos(scope, "todos"), open(scope, "todosOpen", [this] {
          return static_cast<int>(std::ranges::count(todos().data, false, &Todo::done));
      }),
      add(scope, "todoAdding"), toggle(scope, "todoToggling"), counter(scope, "counter"), change(scope, "counterChanging"), reset(scope, "counterResetting") {
    RmlKit::UI::Model& model = scope.getModel();
    todos.follow<todosChanged>();
    counter.follow<counterChanged>();

    model.on("todoAdd", [this] {
        add.run(draft(), [this] {
            draft = "";
        });
    });
    model.on("todoToggle", [this](const std::int64_t id) {
        toggle.run(id);
    });
    model.on("todoRefetch", [this] {
        todos.refetch();
    });
    model.on("counterChange", [this](const std::int64_t by) {
        change.run(by);
    });
    model.on("counterReset", [this] {
        reset.run();
    });
}

}
