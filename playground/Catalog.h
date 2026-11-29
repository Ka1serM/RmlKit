#pragma once

#include <functional>
#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

//! heading names the group on its first page and is empty on the others.
struct Page {
    Rml::String id;
    Rml::String title;
    Rml::String icon;
    Rml::String heading;
};

//! The pages in the sidebar, as the search field filters them.
class Catalog {
public:
    using Show = std::function<void(const Rml::String&)>;

    Catalog(RmlKit::UI::Model& model, Show show);
    Catalog(const Catalog&) = delete;
    Catalog& operator=(const Catalog&) = delete;

    void toggleSidebar();
    void open(const Rml::String& page) { show(page); }
    std::vector<Page> matching(const Rml::String& text) const;

private:
    void onSearch(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onToggleSidebar(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onToggleDrawer(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onPickPage(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onOpenLink(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onStep(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);

    RmlKit::UI::Model& model;
    Show show;
    Rml::String search;
    std::vector<Page> pages;
    bool sidebar = true;
    //! A phone layout shows the pages as a drawer over the page, and this opens it.
    bool drawer = false;
};

}
