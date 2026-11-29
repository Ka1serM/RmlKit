#pragma once

#include <vector>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include "Catalog.h"
#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct CommandModel {
    Rml::String query;
    std::vector<Page> rows;
    int active = 0;
    bool open = false;
};

//! The command palette: it finds a page of the gallery and shows it.
class Commands final : private Rml::EventListener {
public:
    Commands(RmlKit::UI::Model& model, Rml::Context& context, Catalog& catalog);
    Commands(const Commands&) = delete;
    Commands& operator=(const Commands&) = delete;
    ~Commands() override;

    void open();

private:
    void close();
    void run(std::size_t row);
    void search();
    void onOpen(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onClose(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onSearch(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onRun(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    //! The text field stops Enter and Escape from bubbling, so every .command takes its keys in the capture phase of the whole context.
    void ProcessEvent(Rml::Event& event) override;

    RmlKit::UI::Model& model;
    Rml::Context& context;
    Catalog& catalog;
    CommandModel command;
};

}
