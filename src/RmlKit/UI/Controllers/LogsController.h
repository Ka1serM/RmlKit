#pragma once

#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>

namespace RmlKit::UI {

class Model;

class LogsController {
public:
    explicit LogsController(Model& model);
    LogsController(const LogsController&) = delete;
    LogsController& operator=(const LogsController&) = delete;

private:
    void showLevel(const Rml::String& level);
    void search(Rml::Event& event);
    void showSource(Rml::Event& event);
    void scroll(Rml::Event& event);
    int requireRow(const char* event, int row) const;
    void pick(int row);
    void copyPicked();

    void filter();
    void copy(int row);

    Model& model;
};

}
