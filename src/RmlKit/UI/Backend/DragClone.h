#pragma once

#include <vector>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/ID.h>

namespace RmlKit::UI {

//! RmlUi puts the clone of a drag: clone element in a document of its own, where it has no parent to size it and nothing to inherit; so while it drags, the element holds its width and inherited text style as its own properties, and the clone copies them.
class DragClone final : public Rml::EventListener {
public:
    explicit DragClone(Rml::Context& context);
    DragClone(const DragClone&) = delete;
    DragClone& operator=(const DragClone&) = delete;
    ~DragClone() override;

    void ProcessEvent(Rml::Event& event) override;

private:
    void release();

    Rml::Context& context;
    Rml::Element* held = nullptr;
    std::vector<Rml::String> pinned;
};

}
