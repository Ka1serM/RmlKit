#include "Server/CounterStore.h"

#include <sqlite3.h>

namespace Playground {

namespace {
constexpr const char* schema = "PRAGMA journal_mode = WAL;"
                               "PRAGMA synchronous = NORMAL;"
                               "PRAGMA busy_timeout = 2000;"
                               "CREATE TABLE IF NOT EXISTS counter (id INTEGER PRIMARY KEY CHECK (id = 1), value INTEGER NOT NULL, clicks INTEGER NOT NULL);"
                               "INSERT OR IGNORE INTO counter VALUES (1, 0, 0);";
}

void CounterStore::CloseDatabase::operator()(sqlite3* database) const {
    sqlite3_close(database);
}

void CounterStore::FinalizeStatement::operator()(sqlite3_stmt* statement) const {
    sqlite3_finalize(statement);
}

CounterStore::CounterStore() = default;

CounterStore::~CounterStore() = default;

std::expected<void, RmlKit::Core::Error> CounterStore::open(const std::string& path) {
    sqlite3* opened = nullptr;
    const int result = sqlite3_open_v2(path.c_str(), &opened, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX, nullptr);
    database.reset(opened);
    if (result != SQLITE_OK)
        return RmlKit::Core::fail("database", "The server cannot open " + path + ": " + sqlite3_errmsg(opened));
    if (sqlite3_exec(database.get(), schema, nullptr, nullptr, nullptr) != SQLITE_OK)
        return std::unexpected(failure());
    auto select = prepare("SELECT value, clicks FROM counter WHERE id = 1");
    auto change = prepare("UPDATE counter SET value = max(-?2, min(?2, value + ?1)), clicks = clicks + 1 WHERE id = 1 RETURNING value, clicks");
    auto reset = prepare("UPDATE counter SET value = 0, clicks = 0 WHERE id = 1 RETURNING value, clicks");
    if (!select)
        return std::unexpected(select.error());
    if (!change)
        return std::unexpected(change.error());
    if (!reset)
        return std::unexpected(reset.error());
    selecting = std::move(*select);
    changing = std::move(*change);
    resetting = std::move(*reset);
    return {};
}

std::expected<Counter, RmlKit::Core::Error> CounterStore::load() {
    return readRow(selecting.get());
}

std::expected<Counter, RmlKit::Core::Error> CounterStore::change(const std::int64_t by, const std::int64_t limit) {
    sqlite3_bind_int64(changing.get(), 1, by);
    sqlite3_bind_int64(changing.get(), 2, limit);
    return readRow(changing.get());
}

std::expected<Counter, RmlKit::Core::Error> CounterStore::reset() {
    return readRow(resetting.get());
}

std::expected<CounterStore::Statement, RmlKit::Core::Error> CounterStore::prepare(const char* sql) {
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v3(database.get(), sql, -1, SQLITE_PREPARE_PERSISTENT, &statement, nullptr) != SQLITE_OK)
        return std::unexpected(failure());
    return Statement(statement);
}

std::expected<Counter, RmlKit::Core::Error> CounterStore::readRow(sqlite3_stmt* statement) {
    if (sqlite3_step(statement) != SQLITE_ROW) {
        sqlite3_reset(statement);
        return std::unexpected(failure());
    }
    const Counter counter{.value = sqlite3_column_int64(statement, 0), .clicks = sqlite3_column_int64(statement, 1)};
    //! An UPDATE with RETURNING saves the row only when it steps to its end.
    const bool done = sqlite3_step(statement) == SQLITE_DONE;
    if (sqlite3_reset(statement) != SQLITE_OK || !done)
        return std::unexpected(failure());
    return counter;
}

RmlKit::Core::Error CounterStore::failure() const {
    return {"database", sqlite3_errmsg(database.get())};
}

}
