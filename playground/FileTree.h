#pragma once

#include <string_view>
#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

//! The nodes stand in the order of a fully open tree, so the children of a folder follow it with a greater depth.
struct FileNode {
    std::string_view name;
    int depth = 0;
    bool folder = false;
    bool open = false;
    std::string_view status;
};

struct FileRow {
    int node = 0;
    Rml::String name;
    Rml::String icon;
    Rml::String status;
    int depth = 0;
    std::vector<int> guides;
    bool folder = false;
    bool open = false;
    bool selected = false;
};

struct FileTreeModel {
    std::vector<FileRow> rows;
    std::vector<Rml::String> path;
};

class FileTree {
public:
    explicit FileTree(RmlKit::UI::Model& model);
    FileTree(const FileTree&) = delete;
    FileTree& operator=(const FileTree&) = delete;

private:
    void update();
    void openAll(bool open);
    int parentOf(int node) const;
    void onPick(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onOpenAll(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onKey(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments);

    RmlKit::UI::Model& model;
    std::vector<FileNode> nodes;
    FileTreeModel tree;
    int selected = 4;
};

}
