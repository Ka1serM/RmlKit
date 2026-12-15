#include "Application.h"

#include <format>

#include "RmlKit/UI/Main.h"

namespace Playground {

namespace {
//! The web page reaches the server through its own host at /rpc: nginx on the site, and tools/serve_web.py on 127.0.0.1.
constexpr const char* serverUrl = PLATFORM_WEB ? "/rpc" : "ws://127.0.0.1:9080";
constexpr const char* appId = "dev.marcelk.rmlkitplayground";
}

Application::Application()
    : RmlKit::UI::Application(
          {.id = appId, .comment = "Try the controls, styles and windows of RmlKit", .categories = "Development;", .server = serverUrl, .tray = true}),
      look(getModel(),
           [this](const float scale) {
               setScale(scale);
           }),
      catalog(getModel(),
              [this](const Rml::String& view) {
                  getRouter().show(view);
              }),
      commands(getModel(), getContext(), catalog), toaster(getModel(), getContext()), pages(getModel(), toaster), payments(getModel()), todos(this),
      calendar(getModel()), samples(getModel(), getWindow()), fileTree(getModel()), board(getModel()), widgets(getModel(), getContext()),
      training(getModel(), getContext()), windows(getModel(), getWindow(),
                                                  [this](const RmlKit::UI::WindowOptions& options) -> RmlKit::UI::SecondaryWindow& {
                                                      return openWindow(options);
                                                  }),
      systemTray(getModel(), getWindow(), appId), selfUpdate(getModel(), [this] {
          quit();
      }) {
    count.follow<countChanged>();
    getHotkeys().bind("Mod+K", [this] {
        commands.open();
    });
    getHotkeys().bind("F3", [this] {
        setStatsShown(!areStatsShown());
    });
}

Application::~Application() {
    closeDocuments();
}

std::expected<void, RmlKit::Core::Error> Application::startup() {
    getRouter().open();
    getRouter().showUrlView();
    getModel().report(RmlKit::UI::ReportLevel::Info, "playground", std::format("Started on {}.", Samples::platform));
    return {};
}

std::expected<void, RmlKit::Core::Error> Application::shutdown() {
    return {};
}

void Application::scaleChanged(const float scale) {
    look.showScale(scale);
}

void Application::closeRequested() {
    if (!systemTray.hideOnClose())
        quit();
}

void Application::windowClosed(RmlKit::UI::SecondaryWindow& window) {
    windows.closed(window);
}

}

int main(int argc, char** argv) {
    return RmlKit::UI::run<Playground::Application>(argc, argv);
}
