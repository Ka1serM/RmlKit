#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string>

#include "RmlKit/Core/Error.h"
#include "Shared/Api.h"

struct sqlite3;
struct sqlite3_stmt;

namespace Playground {

//! The counter lives in one row of a SQLite file, so it stays when the server restarts.
class CounterStore final {
public:
    CounterStore();
    ~CounterStore();
    CounterStore(const CounterStore&) = delete;
    CounterStore& operator=(const CounterStore&) = delete;

    std::expected<void, RmlKit::Core::Error> open(const std::string& path);
    std::expected<Counter, RmlKit::Core::Error> load();
    //! The database adds the step in one statement, so a click is never lost.
    std::expected<Counter, RmlKit::Core::Error> change(std::int64_t by, std::int64_t limit);
    std::expected<Counter, RmlKit::Core::Error> reset();

private:
    struct CloseDatabase {
        void operator()(sqlite3* database) const;
    };
    struct FinalizeStatement {
        void operator()(sqlite3_stmt* statement) const;
    };
    using Statement = std::unique_ptr<sqlite3_stmt, FinalizeStatement>;

    std::expected<Statement, RmlKit::Core::Error> prepare(const char* sql);
    std::expected<Counter, RmlKit::Core::Error> readRow(sqlite3_stmt* statement);
    RmlKit::Core::Error failure() const;

    std::unique_ptr<sqlite3, CloseDatabase> database;
    Statement selecting;
    Statement changing;
    Statement resetting;
};

}
