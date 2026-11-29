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
    model.bindEvent("windowOpen", &Windows::onOpen, this);
    model.bindEvent("windowPop", &Windows::onPop, this);
    model.bindEvent("windowRaise", &Windows::onRaise, this);
    model.bindEvent("windowClose", &Windows::onClose, this);
    model.bindEvent("windowMinimize", &Windows::onMinimize, this);
    model.bindEvent("windowMaximize", &Windows::onMaximize, this);
    model.bindEvent("windowFullscreen", &Windows::onFullscreen, this);
    model.bindEvent("buttonStyle", &Windows::onButtonStyle, this);
    model.bindEvent("buttonSide", &Windows::onButtonSide, this);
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

void Windows::onOpen(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "windowOpen");
    show({.title = form.title,
          .width = std::max(form.width, 360),
          .height = std::max(form.height, 240),
          .minimumHeight = 240,
          .parent = form.child ? main : nullptr},
         "UI/Windows/shared.rml");
}

void Windows::onPop(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 2)
        fatal("windowPop takes two arguments: the view and its title");
    show({.title = arguments[1].Get<Rml::String>(), .width = 900, .height = 680}, std::format("UI/Views/{}.rml", arguments[0].Get<Rml::String>()));
}

void Windows::onRaise(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    SDL_RaiseWindow(windows[Model::indexArgument(arguments, "windowRaise", windows.size())]->getNative());
}

void Windows::onClose(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    windows[Model::indexArgument(arguments, "windowClose", windows.size())]->close();
}

void Windows::onMinimize(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "windowMinimize");
    SDL_MinimizeWindow(main);
}

void Windows::onMaximize(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "windowMaximize");
    if (SDL_GetWindowFlags(main) & SDL_WINDOW_MAXIMIZED)
        SDL_RestoreWindow(main);
    else
        SDL_MaximizeWindow(main);
}

void Windows::onFullscreen(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "windowFullscreen");
    //! The page is the window on the web: as with minimize and maximize, the browser keeps the size of the canvas.
    if (PLATFORM_WEB)
        return;
    SDL_SetWindowFullscreen(main, !(SDL_GetWindowFlags(main) & SDL_WINDOW_FULLSCREEN));
}

void Windows::onButtonStyle(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("buttonStyle takes one argument: the style");
    model.windowButtonStyle = arguments[0].Get<Rml::String>();
    model.dirty("windowButtonStyle");
}

void Windows::onButtonSide(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "buttonSide");
    std::swap(model.windowButtonsStart, model.windowButtonsEnd);
    std::ranges::reverse(model.windowButtonsStart);
    std::ranges::reverse(model.windowButtonsEnd);
    model.dirty("windowButtonsStart");
    model.dirty("windowButtonsEnd");
}

}
