#include "Windows.h"

#include <algorithm>
#include <format>
#include <utility>

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/StringUtilities.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

using RmlKit::UI::fatal;
using RmlKit::UI::Model;
using RmlKit::UI::SecondaryWindow;
using RmlKit::UI::WindowOptions;

Windows::Windows(Model& model, SDL_Window* main, Open open) : model(model), main(main), open(std::move(open)) {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto row = constructor.RegisterStruct<WindowRow>();
        row.RegisterMember("title", &WindowRow::title);
        constructor.RegisterArray<std::vector<WindowRow>>();
        auto fields = constructor.RegisterStruct<WindowForm>();
        fields.RegisterMember("title", &WindowForm::title);
        fields.RegisterMember("width", &WindowForm::width);
        fields.RegisterMember("height", &WindowForm::height);
        fields.RegisterMember("child", &WindowForm::child);
        constructor.Bind("windowForm", &form);
        constructor.Bind("openWindows", &rows);
    });
    model.on("windowOpen", [this] { onOpen(); });
    model.on("windowPop", [this](const Rml::String& view, const Rml::String& title) { onPop(view, title); });
    model.on("windowRaise", [this](const int index) { onRaise(index); });
    model.on("windowClose", [this](const int index) { onClose(index); });
    model.on("windowMinimize", [this] { onMinimize(); });
    model.on("windowMaximize", [this] { onMaximize(); });
    model.on("windowFullscreen", [this] { onFullscreen(); });
    model.on("buttonStyle", [this](const Rml::String& style) { onButtonStyle(style); });
    model.on("buttonSide", [this] { onButtonSide(); });
}

void Windows::show(const WindowOptions& options, const Rml::String& content) {
    Rml::String rml;
    if (!Rml::GetFileInterface()->LoadFile(content, rml))
        fatal(std::format("RmlUi cannot read {}", content));
    SecondaryWindow& window = open(options);
    model.share(window.getModel());
    Rml::ElementDocument* document = window.getContext().LoadDocument("UI/Documents/window.rml");
    if (!document)
        fatal("RmlUi cannot load UI/Documents/window.rml");
    document->GetElementById("window-title")->SetInnerRML(Rml::StringUtilities::EncodeRml(options.title));
    Rml::Factory::InstanceElementText(document->GetElementById("views"), rml);
    document->Show();
    windows.push_back(&window);
    rows.push_back({options.title});
    model.dirty("openWindows");
}

void Windows::closed(const SecondaryWindow& window) {
    const auto at = std::ranges::find(windows, &window);
    rows.erase(rows.begin() + (at - windows.begin()));
    windows.erase(at);
    model.dirty("openWindows");
}

void Windows::onOpen() {
    show({.title = form.title,
          .width = std::max(form.width, 360),
          .height = std::max(form.height, 240),
          .minimumHeight = 240,
          .parent = form.child ? main : nullptr},
         "UI/Windows/shared.rml");
}

void Windows::onPop(const Rml::String& view, const Rml::String& title) {
    show({.title = title, .width = 900, .height = 680}, std::format("UI/Views/{}.rml", view));
}

SecondaryWindow& Windows::windowAt(const char* event, const int index) const {
    if (index < 0 || index >= static_cast<int>(windows.size()))
        fatal(std::format("{}: the list has {} windows, not a window {}", event, windows.size(), index));
    return *windows[static_cast<std::size_t>(index)];
}

void Windows::onRaise(const int index) {
    SDL_RaiseWindow(windowAt("windowRaise", index).getNative());
}

void Windows::onClose(const int index) {
    windowAt("windowClose", index).close();
}

void Windows::onMinimize() {
    SDL_MinimizeWindow(main);
}

void Windows::onMaximize() {
    if (SDL_GetWindowFlags(main) & SDL_WINDOW_MAXIMIZED)
        SDL_RestoreWindow(main);
    else
        SDL_MaximizeWindow(main);
}

void Windows::onFullscreen() {
    //! The page is the window on the web: as with minimize and maximize, the browser keeps the size of the canvas.
    if (PLATFORM_WEB)
        return;
    SDL_SetWindowFullscreen(main, !(SDL_GetWindowFlags(main) & SDL_WINDOW_FULLSCREEN));
}

void Windows::onButtonStyle(const Rml::String& style) {
    model.windowButtonStyle = style;
    model.dirty("windowButtonStyle");
}

void Windows::onButtonSide() {
    std::swap(model.windowButtonsStart, model.windowButtonsEnd);
    std::ranges::reverse(model.windowButtonsStart);
    std::ranges::reverse(model.windowButtonsEnd);
    model.dirty("windowButtonsStart");
    model.dirty("windowButtonsEnd");
}

}
