#include "RmlKit/UI/Controllers/LogsController.h"

#include <algorithm>
#include <array>
#include <format>

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/SystemInterface.h>

#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Models/Model.h"

namespace RmlKit::UI {

namespace {

constexpr std::array<const char*, 5> levels = {"", "INFO", "DONE", "WARN", "ERR"};

}

LogsController::LogsController(Model& model) : model(model) {
    model.on("logsLevel", [this](const Rml::String& level) { showLevel(level); });
    model.on("logsSearch", [this](Rml::Event& event) { search(event); });
    model.on("logsSource", [this](Rml::Event& event) { showSource(event); });
    model.on("logsViewport", [this](Rml::Event& event) { scroll(event); });
    model.on("logsPick", [this](const int row) { pick(row); });
    model.on("logsCopy", [this](const int row) { copy(requireRow("logsCopy", row)); });
    model.on("logsCopyPicked", [this] { copyPicked(); });
}

void LogsController::showLevel(const Rml::String& level) {
    if (!std::ranges::contains(levels, level))
        fatal(std::format("logsLevel: {} is not a level", level));
    model.logs.levelFilter = level;
    filter();
}

void LogsController::search(Rml::Event& event) {
    model.logs.search = event.GetParameter<Rml::String>("value", "");
    filter();
}

void LogsController::showSource(Rml::Event& event) {
    model.logs.sourceFilter = event.GetParameter<Rml::String>("value", "");
    filter();
}

void LogsController::scroll(Rml::Event& event) {
    const bool changed = model.logs.setViewport(event.GetParameter("scroll_top", 0.0f), event.GetParameter("height", 0.0f), event.GetParameter("at_end", true));
    if (changed)
        model.dirty("logRows");
}

int LogsController::requireRow(const char* event, const int row) const {
    if (row < 0 || row >= static_cast<int>(model.logs.lines.size()))
        fatal(std::format("{}: the list has {} rows, not a row {}", event, model.logs.lines.size(), row));
    return row;
}

void LogsController::pick(const int row) {
    model.logs.pickedRow = requireRow("logsPick", row);
    model.logs.picked = model.logs.lines[static_cast<std::size_t>(row)];
    model.dirty("logs");
}

void LogsController::copyPicked() {
    if (model.logs.pickedRow < 0)
        fatal("logsCopyPicked: no line is picked");
    copy(model.logs.pickedRow);
}

void LogsController::filter() {
    model.logs.filter();
    model.dirty("logs");
    model.dirty("logRows");
}

void LogsController::copy(const int row) {
    model.logs.copiedRow = row;
    const LogLine& line = model.logs.lines[static_cast<std::size_t>(row)];
    Rml::GetSystemInterface()->SetClipboardText(std::format("{} {} {}: {}", line.time, line.level, line.source, line.message));
    model.dirty("logs");
}

}
