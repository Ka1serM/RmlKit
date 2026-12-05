#pragma once

#include <format>
#include <functional>
#include <utility>
#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Models/Events.h"
#include "RmlKit/UI/Models/LogsModel.h"
#include "RmlKit/UI/Models/MessageBoxModel.h"
#include "RmlKit/UI/Models/NavigationModel.h"

namespace Rml {
class Context;
}

namespace RmlKit::UI {

enum class ReportLevel { Info, Done, Warning, Error };

class Model {
public:
    explicit Model(Rml::Context& context);
    ~Model();
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    using Binder = std::function<void(Rml::DataModelConstructor&)>;

    void bindData(Binder binder);
    //! RmlUi cannot unbind an event, so what the handler captures must outlive the model.
    template <typename Handler>
    void on(const Rml::String& name, Handler handler) {
        bindData([name, handler](Rml::DataModelConstructor& constructor) {
            if (!constructor.BindEventCallback(name, eventFunction(name, handler)))
                fatal(std::format("RmlUi cannot bind the data event {}", name));
        });
    }
    //! An event of one window stays in that window's model, out of the bindings a shared model passes on.
    template <typename Handler>
    void onWindow(const Rml::String& name, Handler handler) {
        if (!constructor.BindEventCallback(name, eventFunction(name, std::move(handler))))
            fatal(std::format("RmlUi cannot bind the data event {}", name));
    }
    void share(Model& window);
    //! A data view in one window writes its value straight into the variable, so the other windows of the group look at every variable again.
    void refreshShared();
    void dirty(const Rml::String& variable);
    bool takeChanged() { return std::exchange(changed, false); }
    void report(ReportLevel level, const Rml::String& source, Rml::String message);

    NavigationModel navigation;
    LogsModel logs;
    MessageBoxModel messageBox;
    Rml::String productName;
    bool windowButtons = !PLATFORM_WEB;
    bool windowMaximized = false;
    //! False while another window has the keyboard; the title bar buttons then get the class unfocused, as GTK shows its backdrop state.
    bool windowFocused = true;
    //! The title bar buttons of the platform, from WindowButtonLayout.
    Rml::String windowButtonStyle;
    std::vector<Rml::String> windowButtonsStart;
    std::vector<Rml::String> windowButtonsEnd;

private:
    Rml::Context& context;
    Rml::DataModelConstructor constructor;
    Rml::DataModelHandle handle;
    bool changed = false;
    std::vector<Binder> binders;
    std::vector<Model*> windows;
    Model* source = nullptr;
};

}
