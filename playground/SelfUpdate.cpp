#include "SelfUpdate.h"

#include <utility>

#include <RmlUi/Core/DataModelHandle.h>

#include "RmlKit/UI/Backend/SelfUpdate.h"

namespace Playground {

SelfUpdate::SelfUpdate(RmlKit::UI::Model& model, Quit quit) : model(model), quit(std::move(quit)) {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto fields = constructor.RegisterStruct<UpdateForm>();
        fields.RegisterMember("url", &UpdateForm::url);
        fields.RegisterMember("status", &UpdateForm::status);
        fields.RegisterMember("busy", &UpdateForm::busy);
        fields.RegisterMember("installed", &UpdateForm::installed);
        constructor.Bind("update", &form);
    });
    model.on("updateInstall", [this] {
        onInstall();
    });
    model.on("updateRestart", [this] {
        onRestart();
    });
}

void SelfUpdate::onInstall() {
    form.busy = true;
    form.installed = false;
    show("Downloading...");
    RmlKit::UI::installUpdate(form.url, [this](std::expected<void, RmlKit::Core::Error> installed) {
        form.busy = false;
        if (!installed) {
            show(installed.error().message);
            return;
        }
        form.installed = true;
        show("The new version is in place. Restart to run it.");
    });
}

void SelfUpdate::onRestart() {
    if (auto started = RmlKit::UI::restartApp(); !started) {
        show(started.error().message);
        return;
    }
    quit();
}

void SelfUpdate::show(Rml::String status) {
    form.status = std::move(status);
    model.dirty("update");
}

}
