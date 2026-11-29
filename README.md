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

`UI/Documents/main.rml` is the window, and `#views` shows one `UI/Views/<name>.rml` at a time:

```html
<!-- UI/Documents/main.rml -->
<rml>
<head><link type="text/rcss" href="../RmlKit/Styles/window.rcss"/></head>
<body id="main" data-model="app">
    <main class="content" id="views"></main>
    <div id="tooltip" class="tooltip floating"></div>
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

class App : public RmlKit::UI::Application {
public:
    App() : Application({.id = "dev.example.app"}) {
        getModel().bindData([this](Rml::DataModelConstructor& model) { model.Bind("count", &count); });
        getModel().bindEvent("add", &App::add, this);
    }

    std::expected<void, RmlKit::Core::Error> startup() override {
        // RmlKit::UI::Styles::use(RmlKit::UI::shadcnStyles);
        getRouter().open();
        getRouter().show("home");
        return {};
    }

    std::expected<void, RmlKit::Core::Error> shutdown() override { return {}; }

private:
    int count = 0;

    void add(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        ++count;
        getModel().dirty("count");
    }
};

int main(int argc, char** argv) {
    return RmlKit::UI::run<App>(argc, argv);
}
```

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
