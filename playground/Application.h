#pragma once

#include "Board.h"
#include "Calendar.h"
#include "Catalog.h"
#include "Commands.h"
#include "FileTree.h"
#include "Look.h"
#include "Pages.h"
#include "Payments.h"
#include "RmlKit/UI/Backend/Application.h"
#include "Samples.h"
#include "SelfUpdate.h"
#include "SystemTray.h"
#include "Toaster.h"
#include "Todos.h"
#include "Training.h"
#include "Widgets.h"
#include "Windows.h"

namespace Playground {

class Application final : public RmlKit::UI::Application {
public:
    Application();
    ~Application() override;

    std::expected<void, RmlKit::Core::Error> startup() override;
    std::expected<void, RmlKit::Core::Error> shutdown() override;

private:
    void windowClosed(RmlKit::UI::SecondaryWindow& window) override;
    void closeRequested() override;
    void scaleChanged(float scale) override;

    Look look;
    Catalog catalog;
    Commands commands;
    Toaster toaster;
    Pages pages;
    Payments payments;
    Todos todos;
    RmlKit::UI::Query<getCount> count{this, "count"};
    RmlKit::UI::Action<changeCount> change{this, "change"};
    Calendar calendar;
    Samples samples;
    FileTree fileTree;
    Board board;
    Widgets widgets;
    Training training;
    Windows windows;
    SystemTray systemTray;
    SelfUpdate selfUpdate;
};

}
