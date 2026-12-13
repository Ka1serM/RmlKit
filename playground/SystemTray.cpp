#include "SystemTray.h"

#include <algorithm>
#include <format>
#include <utility>

#include <RmlUi/Core/DataModelHandle.h>
#include <SDL3/SDL_events.h>

#include "RmlKit/UI/Backend/Autostart.h"
#include "RmlKit/UI/Backend/EmbeddedResources.h"

namespace Playground {

using RmlKit::UI::Model;

SystemTray::SystemTray(Model& model, SDL_Window* main, Rml::String appId)
    : model(model), main(main), appId(std::move(appId)), tray(RmlKit::UI::EmbeddedResources::read("assets/touch-icon.png"), PRODUCT_NAME) {
    if (const auto on = RmlKit::UI::isAutostartOn(this->appId))
        form.autostart = *on;
    else
        report(on.error());
    tray.setMenu({{"Show the window",
                   [this] {
                       showWindow();
                   }},
                  {"Add one to the count",
                   [this] {
                       setBadge(form.badge + 1);
                   }},
                  {"Clear the count",
                   [this] {
                       setBadge(0);
                   }},
                  {},
                  {"Quit", [] {
                       SDL_Event quit{.type = SDL_EVENT_QUIT};
                       SDL_PushEvent(&quit);
                   }}});
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto fields = constructor.RegisterStruct<TrayForm>();
        fields.RegisterMember("shown", &TrayForm::shown);
        fields.RegisterMember("closeToTray", &TrayForm::closeToTray);
        fields.RegisterMember("autostart", &TrayForm::autostart);
        fields.RegisterMember("badge", &TrayForm::badge);
        constructor.Bind("tray", &form);
    });
    model.on("trayShow", [this] {
        onShow();
    });
    model.on("trayBadge", [this](const int step) {
        onBadge(step);
    });
    model.on("trayAutostart", [this] {
        onAutostart();
    });
}

bool SystemTray::hideOnClose() {
    if (!tray.isShown() || !form.closeToTray)
        return false;
    SDL_HideWindow(main);
    return true;
}

void SystemTray::onShow() {
    if (tray.isShown())
        tray.hide();
    else if (auto shown = tray.show(); !shown)
        report(shown.error());
    form.shown = tray.isShown();
    model.dirty("tray");
}

void SystemTray::onBadge(const int step) {
    setBadge(std::max(form.badge + step, 0));
}

void SystemTray::setBadge(const int count) {
    form.badge = count;
    tray.setBadge(count);
    model.dirty("tray");
}

void SystemTray::onAutostart() {
    if (auto set = RmlKit::UI::setAutostart(appId, !form.autostart); !set)
        return report(set.error());
    form.autostart = !form.autostart;
    model.dirty("tray");
}

void SystemTray::showWindow() {
    SDL_ShowWindow(main);
    SDL_RaiseWindow(main);
}

void SystemTray::report(const RmlKit::Core::Error& error) {
    model.report(RmlKit::UI::ReportLevel::Error, error.code, error.message);
}

}
