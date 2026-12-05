#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "RmlKit/Rpc/Server.h"
#include "Server/CounterStore.h"
#include "Shared/Api.h"

using namespace Playground;
using namespace RmlKit::Rpc;

namespace {
constexpr std::size_t maxTitle = 200;
constexpr std::size_t maxTodos = 1000;
constexpr std::int64_t maxStep = 100;
constexpr std::int64_t maxValue = 1'000'000'000;
}

//! The first argument is the path of the database; without it, the database is next to the program.
int main(const int argc, char** argv) {
    CounterStore store;
    const std::filesystem::path database = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path(argv[0]).parent_path() / "RmlKitPlayground.sqlite";
    if (const auto opened = store.open(database.string()); !opened) {
        std::fprintf(stderr, "%s\n", opened.error().message.c_str());
        return 1;
    }
    std::vector<Todo> todos{{1, "Read the guide", true}, {2, "Write a server handler", false}};
    std::int64_t nextId = 3;
    Server server({.origins = {"http://127.0.0.1:8080", "http://localhost:8080", "https://rmlkit.marcelk.dev"}});

    server.on<listTodos>([&] {
        return todos;
    });

    server.on<addTodo>([&](const std::string& title) -> Result<Todo> {
        if (title.empty())
            return fail("empty-title", "A todo needs a title.");
        if (title.size() > maxTitle)
            return fail("long-title", "A title has 200 characters or fewer.");
        if (todos.size() >= maxTodos)
            return fail("full", "The list has 1000 todos, and it cannot have more.");
        todos.push_back({nextId++, title, false});
        server.broadcast<todosChanged>(todos);
        return todos.back();
    });

    server.on<toggleTodo>([&](const std::int64_t id) -> Result<Todo> {
        const auto todo = std::ranges::find(todos, id, &Todo::id);
        if (todo == todos.end())
            return fail("not-found", "The todo does not exist.");
        todo->done = !todo->done;
        server.broadcast<todosChanged>(todos);
        return *todo;
    });

    const auto publish = [&](const Result<Counter>& counter) {
        if (!counter)
            return;
        server.broadcast<counterChanged>(*counter);
        server.broadcast<countChanged>(static_cast<int>(counter->value));
    };

    server.on<getCounter>([&] {
        return store.load();
    });

    server.on<changeCounter>([&](const std::int64_t by) -> Result<Counter> {
        if (by == 0 || by < -maxStep || by > maxStep)
            return fail("bad-step", "A step is between -100 and 100, and it is not 0.");
        const Result<Counter> counter = store.change(by, maxValue);
        publish(counter);
        return counter;
    });

    server.on<resetCounter>([&] {
        const Result<Counter> counter = store.reset();
        publish(counter);
        return counter;
    });

    server.on<getCount>([&] -> Result<int> {
        const Result<Counter> counter = store.load();
        if (!counter)
            return std::unexpected(counter.error());
        return static_cast<int>(counter->value);
    });

    server.on<changeCount>([&](const int by) -> Result<int> {
        if (by == 0 || by < -maxStep || by > maxStep)
            return fail("bad-step", "A step is between -100 and 100, and it is not 0.");
        const Result<Counter> counter = store.change(by, maxValue);
        publish(counter);
        if (!counter)
            return std::unexpected(counter.error());
        return static_cast<int>(counter->value);
    });

    return server.run();
}
