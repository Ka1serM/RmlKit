#pragma once

#include <chrono>
#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct CalendarDay {
    int day = 0;
    int number = 0;
    bool outside = false;
    bool today = false;
    bool selected = false;
};

struct CalendarWeek {
    std::vector<CalendarDay> days;
};

struct CalendarMonth {
    Rml::String title;
    Rml::String picked;
    std::vector<CalendarWeek> weeks;
};

//! The month that the date page shows. A day is known by its count of days since 1970.
class Calendar {
public:
    explicit Calendar(RmlKit::UI::Model& model);
    Calendar(const Calendar&) = delete;
    Calendar& operator=(const Calendar&) = delete;

private:
    void update();
    void onStep(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onPick(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);

    RmlKit::UI::Model& model;
    std::chrono::sys_days today;
    std::chrono::year_month shown;
    std::chrono::sys_days picked;
    CalendarMonth month;
};

}
