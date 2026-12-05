#! Creates an RmlKit counter app with a view, shared types and a server: python3 tools/new_app.py <folder> [name]
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

CMAKE = """cmake_minimum_required(VERSION 3.29)
include({kit}/cmake/RmlKit.cmake)
project({name} VERSION 0.1.0 LANGUAGES C CXX)

add_executable({name} App.cpp)
rmlkit_add_app({name})
rmlkit_add_server({name}Server Server/Main.cpp)
"""

API = """#pragma once

#include "RmlKit/Rpc/Method.h"

inline constexpr RmlKit::Method<int()> getCount;
inline constexpr RmlKit::Method<int(int by)> changeCount;
inline constexpr RmlKit::Event<int> countChanged;
"""

SERVER = """#include "RmlKit/Rpc/Server.h"
#include "Shared/Api.h"

using namespace RmlKit::Rpc;

int main() {
    int count = 0;
    Server server({.origins = {"http://127.0.0.1:8080"}});

    server.on<getCount>([&] {
        return count;
    });

    server.on<changeCount>([&](int by) {
        count += by;
        server.broadcast<countChanged>(count);
        return count;
    });

    return server.run();
}
"""

APP = """#include "RmlKit/UI/App.h"
#include "Shared/Api.h"

using namespace RmlKit::UI;

class App final : public Application {
public:
    App() : Application({.id = "@APP_ID@", .server = "ws://127.0.0.1:9080"}) {
        count.follow<countChanged>();
    }

private:
    Query<getCount> count{this, "count"};
    Action<changeCount> change{this, "change"};
};

int main(int argc, char** argv) {
    return run<App>(argc, argv);
}
"""

MAIN_RML = """<rml>
<head>
    <title>Main</title>
    <link type="text/rcss" href="../RmlKit/Styles/window.rcss"/>
    <link type="text/rcss" href="../RmlKit/Styles/window-buttons.rcss"/>
    <link type="text/template" href="../RmlKit/Templates/window-buttons-start.rml"/>
    <link type="text/template" href="../RmlKit/Templates/window-buttons-end.rml"/>
</head>
<body id="main" data-model="app">
    <header class="title-bar">
        <div class="window-drag-region"></div>
        <template src="rmlkit-window-buttons-start"/>
        <div class="title-left"><span class="title-card">{{ productName }}</span></div>
        <div class="title-right"><template src="rmlkit-window-buttons-end"/></div>
    </header>
    <main class="content" id="views"></main>
    <div id="tooltip" class="tooltip floating"></div>
</body>
</rml>
"""

HOME_RML = """<div id="home" class="view flex flex-col items-center gap-4 p-6">
    <h1 class="text-2xl">{{ count.data }}</h1>
    <div class="flex gap-2">
        <btn data-event-click="change(-1)">-1</btn>
        <btn variant="primary" data-event-click="change(1)">+1</btn>
    </div>
</div>
"""


def main() -> int:
    if len(sys.argv) < 2:
        print("python3 tools/new_app.py <folder> [name]")
        return 1
    folder = Path(sys.argv[1]).resolve()
    name = sys.argv[2] if len(sys.argv) > 2 else folder.name
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9]*", name):
        print(f"The name {name!r} must start with a letter and have only letters and digits.")
        return 1
    if folder.exists() and any(folder.iterdir()):
        print(f"{folder} is not empty.")
        return 1
    kit = Path(os.path.relpath(ROOT, folder)).as_posix()
    files = {
        "CMakeLists.txt": CMAKE.format(kit=kit, name=name),
        "Shared/Api.h": API,
        "Server/Main.cpp": SERVER,
        "App.cpp": APP.replace("@APP_ID@", f"dev.example.{name.lower()}"),
        "UI/Documents/main.rml": MAIN_RML,
        "UI/Views/home.rml": HOME_RML,
        ".gitignore": "/build-*/\n",
    }
    presets = json.loads((ROOT / "playground" / "CMakePresets.json").read_text())
    files["CMakePresets.json"] = json.dumps(presets, indent=2) + "\n"
    for path, text in files.items():
        target = folder / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text)
    print(f"Created {name} in {folder}. Run it with: python3 {ROOT / 'tools' / 'dev.py'} {folder}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
