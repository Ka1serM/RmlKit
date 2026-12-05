#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "RmlKit/Rpc/Method.h"

namespace Playground {

struct Todo {
    std::int64_t id = 0;
    std::string title;
    bool done = false;

    bool operator==(const Todo&) const = default;
};

//! The server keeps one counter for all apps, so a click in one window shows in every window.
struct Counter {
    std::int64_t value = 0;
    std::int64_t clicks = 0;
};

inline constexpr RmlKit::Method<std::vector<Todo>()> listTodos;
inline constexpr RmlKit::Method<Todo(std::string title)> addTodo;
inline constexpr RmlKit::Method<Todo(std::int64_t id)> toggleTodo;
inline constexpr RmlKit::Event<std::vector<Todo>> todosChanged;

inline constexpr RmlKit::Method<Counter()> getCounter;
inline constexpr RmlKit::Method<Counter(std::int64_t by)> changeCounter;
inline constexpr RmlKit::Method<Counter()> resetCounter;
inline constexpr RmlKit::Event<Counter> counterChanged;

//! The counter of the home page: the same value, with the API of the example in tools/new_app.py.
inline constexpr RmlKit::Method<int()> getCount;
inline constexpr RmlKit::Method<int(int by)> changeCount;
inline constexpr RmlKit::Event<int> countChanged;

}
