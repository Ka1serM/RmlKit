#include "FileTree.h"

#include <algorithm>

#include <RmlUi/Core/Input.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

using RmlKit::UI::Model;

namespace {

Rml::String iconOf(const FileNode& node) {
    if (node.folder)
        return node.open ? "folder-open" : "folder";
    if (node.name.ends_with(".json"))
        return "file-json";
    if (node.name.ends_with(".md"))
        return "file-text";
    return node.name.ends_with(".svg") ? "image" : "file-code";
}

}

FileTree::FileTree(Model& model)
    : model(model), nodes{{"app", 0, true, true, ""},
                          {"api", 1, true, false, ""},
                          {"hello", 2, true, false, ""},
                          {"route.ts", 3, false, false, "U"},
                          {"page.tsx", 1, false, false, "M"},
                          {"layout.tsx", 1, false, false, ""},
                          {"blog", 1, true, true, ""},
                          {"page.tsx", 2, false, false, ""},
                          {"post.tsx", 2, false, false, "U"},
                          {"components", 0, true, true, ""},
                          {"ui", 1, true, true, ""},
                          {"button.tsx", 2, false, false, ""},
                          {"card.tsx", 2, false, false, "M"},
                          {"file-tree.tsx", 2, false, false, "U"},
                          {"header.tsx", 1, false, false, ""},
                          {"footer.tsx", 1, false, false, ""},
                          {"lib", 0, true, false, ""},
                          {"utils.ts", 1, false, false, ""},
                          {"public", 0, true, false, ""},
                          {"favicon.svg", 1, false, false, ""},
                          {"package.json", 0, false, false, ""},
                          {"README.md", 0, false, false, ""}} {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        constructor.RegisterArray<std::vector<int>>();
        auto row = constructor.RegisterStruct<FileRow>();
        row.RegisterMember("node", &FileRow::node);
        row.RegisterMember("name", &FileRow::name);
        row.RegisterMember("icon", &FileRow::icon);
        row.RegisterMember("status", &FileRow::status);
        row.RegisterMember("depth", &FileRow::depth);
        row.RegisterMember("guides", &FileRow::guides);
        row.RegisterMember("folder", &FileRow::folder);
        row.RegisterMember("open", &FileRow::open);
        row.RegisterMember("selected", &FileRow::selected);
        constructor.RegisterArray<std::vector<FileRow>>();
        auto fields = constructor.RegisterStruct<FileTreeModel>();
        fields.RegisterMember("rows", &FileTreeModel::rows);
        fields.RegisterMember("path", &FileTreeModel::path);
        constructor.Bind("files", &tree);
    });
    update();
    model.bindEvent("filePick", &FileTree::onPick, this);
    model.bindEvent("fileOpenAll", &FileTree::onOpenAll, this);
    model.bindEvent("fileKey", &FileTree::onKey, this);
}

int FileTree::parentOf(const int node) const {
    for (int at = node - 1; at >= 0; --at)
        if (nodes[at].depth < nodes[node].depth)
            return at;
    return -1;
}

void FileTree::update() {
    tree.rows.clear();
    int hiddenBelow = -1;
    for (int at = 0; at < static_cast<int>(nodes.size()); ++at) {
        const FileNode& node = nodes[at];
        if (hiddenBelow >= 0 && node.depth > hiddenBelow)
            continue;
        hiddenBelow = node.folder && !node.open ? node.depth : -1;
        tree.rows.push_back({at, Rml::String(node.name), iconOf(node), Rml::String(node.status), node.depth, std::vector<int>(node.depth), node.folder,
                             node.open, at == selected});
    }
    tree.path.clear();
    for (int at = selected; at >= 0; at = parentOf(at))
        tree.path.insert(tree.path.begin(), Rml::String(nodes[at].name));
    model.dirty("files");
}

void FileTree::openAll(const bool open) {
    for (FileNode& node : nodes)
        node.open = node.folder && open;
    while (!open && parentOf(selected) >= 0)
        selected = parentOf(selected);
    update();
}

void FileTree::onPick(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    selected = static_cast<int>(Model::indexArgument(arguments, "filePick", nodes.size()));
    FileNode& node = nodes[selected];
    node.open = node.folder && !node.open;
    update();
}

void FileTree::onOpenAll(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        RmlKit::UI::fatal("fileOpenAll takes one argument: true to open the folders");
    openAll(arguments[0].Get<bool>());
}

void FileTree::onKey(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "fileKey");
    const int row = static_cast<int>(std::ranges::find(tree.rows, selected, &FileRow::node) - tree.rows.begin());
    const int last = static_cast<int>(tree.rows.size()) - 1;
    FileNode& node = nodes[selected];
    switch (event.GetParameter<int>("key_identifier", Rml::Input::KI_UNKNOWN)) {
    case Rml::Input::KI_UP:
        selected = tree.rows[std::clamp(row - 1, 0, last)].node;
        break;
    case Rml::Input::KI_DOWN:
        selected = tree.rows[std::clamp(row + 1, 0, last)].node;
        break;
    case Rml::Input::KI_RIGHT:
        node.open = node.folder;
        break;
    case Rml::Input::KI_LEFT:
        if (!node.open && parentOf(selected) >= 0)
            selected = parentOf(selected);
        else
            node.open = false;
        break;
    default:
        return;
    }
    event.StopPropagation();
    update();
}

}
