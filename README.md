# <img src="playground/assets/icon.svg" alt="" width="36" height="36"> RmlKit

<img src="docs/playground-dark.png" alt="The playground in the dark color scheme" width="100%">

<img src="docs/playground-light.png" alt="The playground in the light color scheme" width="100%">

RmlKit is a minimal app framework on top of [RmlUi](https://github.com/mikke89/RmlUi) for desktop and web apps in C++23.
It gives the window, the frame loop, the router, the data model, the window chrome, two style libraries and a set of
controls, so an app supplies only its views and its logic.

## Usage

```cmake
cmake_minimum_required(VERSION 3.29)
include(external/RmlKit/cmake/RmlKit.cmake)
project(App VERSION 1.0.0 LANGUAGES C CXX)

add_executable(App App.cpp)
rmlkit_add_app(App)
```

`UI/Documents/main.rml` is the window, and `#views` shows one `UI/Views/<name>.rml` at a time. Every document gets
the styles of the window, its round corners and the window buttons of the platform. `<title-bar>` and `<side-nav>`
give the styled chrome. An app needs no style sheet of its own: it links one only to change a look or a layout:

```html
<!-- UI/Documents/main.rml -->
<rml>
<head><link type="text/rcss" href="../Styles/app.rcss"/></head>
<body id="main" data-model="app">
    <title-bar title="App" drawer="true"><btn variant="ghost" size="small">Help</btn></title-bar>
    <div class="app-body">
        <side-nav title="App">
            <side-nav-item icon="house" view="home" label="Home"/>
            <side-nav-heading>More</side-nav-heading>
            <side-nav-item icon="settings" view="settings" label="Settings"/>
            <side-nav-account slot="foot" name="Ada" detail="Admin" initials="AD">
                <menu-item icon="log-out" data-event-click="logOut()">Log out</menu-item>
            </side-nav-account>
        </side-nav>
        <main class="content" id="views"></main>
    </div>
</body>
</rml>

<!-- UI/Views/home.rml -->
<div class="view flex items-center justify-center" id="home">
    <card title="Counter" class="flex flex-col gap-4">
        <p>Clicked {{ count }} times</p>
        <btn variant="primary" icon="plus" data-event-click="add()">Add one</btn>
    </card>
</div>
```

The app binds its data and events to the model `app`:

```cpp
#include "RmlKit/UI/Main.h"
#include "RmlKit/UI/Models/State.h"

class App : public RmlKit::UI::Application {
public:
    App() : Application({.id = "dev.example.app"}) {
        on("add", [this] {
            count = count() + 1;
        });
    }

private:
    RmlKit::UI::State<int> count{this, "count"};
};

int main(int argc, char** argv) {
    return RmlKit::UI::run<App>(argc, argv);
}
```

[`docs/Guide.md`](docs/Guide.md) shows the server, the shared types, reactive state and server queries.

## Playground

[`playground/`](playground) shows each component on its own page, with its RML next to the result.

```sh
cd playground
cmake --preset linux-release && cmake --build build-linux-release && ./build-linux-release/RmlKitPlayground
cmake --preset web-release && cmake --build build-web-release && python3 ../tools/serve_web.py build-web-release
```

A web release writes a Brotli `.br` file next to each file. A server sends it with `Content-Encoding: br`, and sends
`Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`, which threads need.

## Dependencies

Linux (Fedora):

```sh
sudo dnf install cmake ninja-build clang lld libcxx-devel libcxxabi-devel compiler-rt llvm-libunwind-devel wayland-devel pulseaudio-libs-devel python3 git
```

Windows:

```powershell
winget install Kitware.CMake Ninja-build.Ninja MartinStorsjo.LLVM-MinGW.UCRT Python.Python.3.13 Git.Git
```

The other dependencies are Git submodules in `external/`: `git submodule update --init --recursive`.
