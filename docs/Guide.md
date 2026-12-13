# RmlKit guide

An RmlKit app has two parts: the app, an RmlUi window in C++, and an optional server in C++.
Both parts use the same C++ types. They talk binary over a WebSocket.

## Start

```sh
python3 tools/new_app.py ../Hello
python3 tools/dev.py ../Hello
```

`dev.py` builds the app and the server, starts both, and rebuilds and restarts them when a C++ or CMake file changes.
A debug build shows a change to an RML or RCSS file at once, without a restart.

```
Hello/
├── CMakeLists.txt        rmlkit_add_app(Hello) and rmlkit_add_server(HelloServer Server/Main.cpp)
├── App.cpp               the app: state, queries, event handlers
├── Shared/Api.h          the types that the app and the server share
├── Server/Main.cpp       the server: one handler for each method
└── UI/
    ├── Documents/main.rml   the window
    └── Views/home.rml       one view; the router shows one view at a time
```

## Types

A type is a plain struct. RmlKit reads its members and their names, so RmlUi shows it and the wire format sends it as it is:

```cpp
struct Todo {
    std::int64_t id = 0;
    std::string title;
    bool done = false;
};
```

A member is a `bool`, a number, an enum, a `std::string`, a `std::vector`, a `std::optional` (not in RML), or another plain struct.
A plain struct has only public members, no base class and no constructor. Use fixed-size integers such as `std::int64_t`:
`long` has 4 bytes on the web and 8 bytes on Linux.

## Methods and events

A method is a function type, and an event is the type that the server sends:

```cpp
inline constexpr RmlKit::Method<std::vector<Todo>()> listTodos;
inline constexpr RmlKit::Method<Todo(std::string title)> addTodo;
inline constexpr RmlKit::Method<std::vector<Todo>(std::string text)> findTodos;
inline constexpr RmlKit::Event<std::vector<Todo>> todosChanged;
```

A method that returns `void` gives the app `Done{}`. The name of the variable, with its namespace, and the types make the id of the method. An app and a server that declare
a method differently get different ids, and the server answers `unknown-method`.

## Server

```cpp
Server server({.port = 9080, .origins = {"http://127.0.0.1:8080"}});

server.on<listTodos>([&] {
    return todos;
});

server.on<addTodo>([&](const std::string& title) -> Result<Todo> {
    if (title.empty())
        return fail("empty-title", "A todo needs a title.");
    todos.push_back({nextId++, title, false});
    server.broadcast<todosChanged>(todos);
    return todos.back();
});

return server.run();
```

The server reads and writes on all cores, but runs one handler at a time, as Node.js does.
A handler takes the arguments of the method and returns the response, or an error with a code and a message. The app gets the error as the value of the call.
`broadcast` works from any thread. `ServerOptions` sets `host`, `port`, `threads` (0: one for each core), `workers`, `maxConnections`,
`maxMessageSize`, `maxQueuedBytes`, `sessions` and `sessionLifetime`. The server builds on Linux and Windows.

A browser page connects only when its origin is in `origins`, so other websites cannot use the server from your browser.
The desktop app connects without this list. The server listens on 127.0.0.1; for a server that other computers use, add TLS and
a login, and check every request in its handler: any program can send any request.

The same port serves HTTP `GET` and `HEAD` next to the WebSocket:

```cpp
Server server({.webFolder = "/srv/app/web"});

server.onDownload("/files/", [&](std::string_view token) -> Result<Download> {
    if (!valid(token))
        return fail("expired", "The link expired.");
    return Download{.file = pathOf(token), .fileName = "output.zip"};
});
```

- `webFolder` serves its files for every path that no download takes, `index.html` for a folder. When the browser accepts
  Brotli and `app.wasm.br` is next to `app.wasm`, the server sends the `.br` file. Every file has
  `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`, so the page can use threads.
- `onDownload` gives the handler the rest of the path. It runs one at a time with the other handlers. A failure answers 403
  with its message. The server streams the file from the disk in chunks, with `Range` and `Content-Disposition: attachment`.

## Login

```cpp
server.onWorker<signUp>([&](Session& session, const std::string& name, const std::string& password) -> Result<void> {
    const std::string hash = hashPassword(password);
    std::scoped_lock lock(usersMutex);
    if (!users.emplace(name, hash).second)
        return fail("taken", "This name is taken.");
    session.login(name);
    return {};
});

server.on<logOut>([](Session& session) {
    session.logout();
});

server.on<addNote>([&](const LoggedIn& caller, const std::string& text) {
    notes[caller.user].push_back(text);
    server.sendTo<notesChanged>(caller.user, notes[caller.user]);
});

enum class Role : std::uint8_t { User, Admin };

server.on<removeUser>([&](const Authorized<Role::Admin>& caller, const std::string& name) {
    users.erase(name);
});
```

- A handler whose first parameter is `Session&` gets the connection. A first parameter `const LoggedIn&` lets only a user
  that logged in call the method; the others get `unauthorized`. A first parameter `const Authorized<Role::Admin>&`, or
  `Authorized<Role::Admin, Role::User>` for several roles, lets only users with one of those roles call it.
- `session.login(user, role)` logs in with a role of the app's own enum, and `session.role<Role>()` reads it back.
  `session.login(user)` gives the role with the value 0. The token store keeps the role with the token.
- `session.login(user)` gives the app a new token. The app saves it, in the preferences folder on the desktop and in
  `localStorage` on the web, and sends it again after each connect. `session.logout()` ends this token, and
  `server.logout(user)` ends every token of the user.
- `hashPassword` makes an Argon2id hash, and `checkPassword` checks a password against it. Both take about 50 ms, so call
  them in an `onWorker` handler, which runs on a worker thread next to the other handlers and locks what it shares.
- `session.address()` gives the address of the app. Behind a proxy, set `ServerOptions::addressHeader` to the header with the
  address of the app, for example `CF-Connecting-IP`.
- `server.sendTo<event>(user, payload)` sends to each connection of the user, and `session.send<event>(payload)` to one connection.
  `server.sendIf<event>(filter, payload)` sends to each connection whose session the filter accepts.
- `session.login(user, role, subject)` also keeps the id of what logged in, such as a device, for this connection only;
  `session.subject()` reads it back.
- `server.every(interval, action)` runs the action at each interval, and `server.post(action)` runs it once soon, from any
  thread. Both run one at a time with the handlers.
- The server keeps the tokens in memory. Give `ServerOptions::sessions` a `TokenStore` on a database, so the tokens stay
  after a restart. The store gets a hash of each token, never the token.
- Passwords and tokens use Monocypher.

In the app, `session()` gives `loggedIn` and `user`, and the views bind `session.loggedIn` and `session.user`. A `Query`
clears its data and calls again when the user changes. A guard of the router picks the view for a user:

```cpp
router.guard([this](const Rml::String& view) -> Rml::String {
    return session().loggedIn || view == "login" ? view : "login";
});
```

## State

```cpp
State<Rml::String> filter{this, "filter"};
State<std::vector<Payment>> payments{this, "payments", loadPayments()};

Derived<std::vector<Payment>> shown{this, "shown", [this] {
    return payments() | std::views::filter(matching(filter())) | std::ranges::to<std::vector>();
}};

Effect firstPage{[this] {
    filter();
    page = 0;
}};
```

- `state()` reads the value. A `Derived` or an `Effect` that reads it runs again when it changes.
- `state = value` and `state.update([](T& value) { ... })` change it. RmlUi then shows the new value.
- A state of a number, a bool, an enum or a string is two-way: `<input data-value="filter"/>` changes `filter`.
- The name is the name in RML. A state without a model and a name is only for C++.

## Events

```cpp
on("sort", [this](const Rml::String& column) {
    sorted = column;
});
on("key", [this](Rml::Event& event) {
    ...
});
```

```html
<button data-event-click="sort('amount')">Amount</button>
```

The parameters of the handler are the arguments of the event. A first parameter `Rml::Event&` gets the RmlUi event.

## Server data

```cpp
App() : Application({.id = "dev.example.todos", .server = "ws://127.0.0.1:9080"}) {
    todos.follow<todosChanged>();
}

Query<listTodos> todos{this, "todos"};
Query<findTodos> found{this, "found", [this] {
    return filter();
}};
Action<addTodo> add{this, "adding"};

on("add", [this] {
    add.run(draft(), [this] {
        draft = "";
    });
});
```

```html
<p data-if="todos.loading">Loading...</p>
<p data-if="todos.error != ''">{{ todos.error }}</p>
<div data-if="todos.ready" data-for="todo : todos.data">{{ todo.title }}</div>
<btn data-attrif-disabled="adding.pending" data-event-click="add()">Add</btn>
```

- A `Query` calls the method at once. A method with arguments needs a function that returns them; the query calls again
  when a state that this function reads changes. An older answer that comes later is dropped.
- `follow<event>()` takes the data of each such event from the server. `refetch()` calls again, and `set()` and `update()`
  change the data in the app.
- An `Action` calls the method on demand and shows `pending` and `error`. `run(arguments..., then)` calls `then` on success.
- `.server` in the identity is the URL of the server. On the web, a path such as `/rpc` goes to the host of the page, with
  `wss://` on an https page; put a proxy such as nginx at that path, and `tools/serve_web.py` passes `/rpc` to port 9080.
- The server allows the origin of the site in `origins`, for example `https://example.com`. `{this, name}` gives the query the model and the client of the app.
- An `Action` whose arguments are numbers, bools or strings is also a data event: `data-event-click="change(1)"` runs it.
- The client keeps the requests until the connection opens, and connects again when the server restarts.

## Blobs

A blob is a file that goes over the same WebSocket in chunks of 256 KiB. The app picks its key, for example the BLAKE2b hash of the content.

```cpp
BlobServer blobs(server, {
    .upload = [&](Session& session, const std::string& key, std::int64_t size) -> Result<std::filesystem::path> {
        return partsFolder / key;
    },
    .commit = [&](Session& session, const std::string& key, const std::filesystem::path& file) -> Result<void> {
        return checkAndMove(file, blobFolder / key);
    },
    .download = [&](Session& session, const std::string& key) -> Result<std::filesystem::path> {
        return blobFolder / key;
    },
});
```

```cpp
BlobUpload upload{client, key, "/mnt/files/0/scene.blend", [](Result<void> result) { ... }, [](std::int64_t sent, std::int64_t size) { ... }};
BlobDownload download{client, key, cacheFolder / key, [](Result<void> result) { ... }};
```

- `upload` and `download` allow or refuse each transfer with a failure, and give the file. They run as handlers; `commit`
  runs on a worker thread once the file holds every byte, and checks and moves it.
- The partial file stays after a lost connection. The transfer then asks the server for the size of the file and goes on
  from there; a download goes on from the size of its own file. `done` runs once.
- A transfer keeps 8 chunks in flight, so it queues at most 2 MiB; keep `maxMessageSize` above 256 KiB and `maxQueuedBytes`
  above 2 MiB for each transfer of a connection. Neither side holds more than these chunks in memory.
- On the web, upload a file that the user picked: the browser mount reads it in chunks.

## From React, Svelte and Solid

| React | Svelte | Solid | RmlKit |
|---|---|---|---|
| `useState` | `$state` | `createSignal` | `State<T>` |
| `useMemo` | `$derived` | `createMemo` | `Derived<T>` |
| `useEffect` | `$effect` | `createEffect` | `Effect` |
| `onClick={...}` | `on:click` | `onClick` | `data-event-click="name()"` and `on("name", ...)` |
| `{cond && ...}` | `{#if}` | `<Show>` | `data-if="..."` |
| `items.map(...)` | `{#each}` | `<For>` | `data-for="item : items"` |
| `value` + `onChange` | `bind:value` | — | `data-value="name"` |
| TanStack `useQuery` | `load` | `createResource` | `Query<method>` |
| `useMutation` | form actions | actions | `Action<method>` |
| tRPC or server functions | server endpoints | server functions | `server.on<method>` and `Method<R(Args...)>` |
| pages folder | `routes/` | file routes | `UI/Views/<name>.rml` and `router.show("name")` |

## Not supported

- TLS in the server: put a reverse proxy with TLS in front of it, and give the web app a path such as `/rpc`.
- State that stays after a restart of the app.
