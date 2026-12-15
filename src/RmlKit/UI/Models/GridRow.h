#pragma once

#include <vector>

#include <RmlUi/Core/Types.h>

namespace RmlKit::UI {

template <typename Item>
struct GridRow {
    float height = 0;
    float widthPercent = 0;
    bool header = false;
    Rml::String icon;
    Rml::String title;
    Rml::String countText;
    bool collapsed = false;
    std::vector<Item> items;
    int emptyColumns = 0;
    float emptyGaps = 0;
};

template <typename Item>
struct GridModel {
    int itemCount = 0;
    std::vector<GridRow<Item>> rows;
    Rml::String scrollTo;
};
}
