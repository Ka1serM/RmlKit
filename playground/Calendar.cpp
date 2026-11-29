#include "Calendar.h"

#include <array>
#include <format>
#include <string_view>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

using RmlKit::UI::fatal;
using RmlKit::UI::Model;

namespace {

constexpr std::array<std::string_view, 12> monthNames{"January", "February", "March",     "April",   "May",      "June",
                                                      "July",    "August",   "September", "October", "November", "December"};

std::string_view nameOf(const std::chrono::month month) {
    return monthNames[static_cast<unsigned>(month) - 1];
}

}

Calendar::Calendar(Model& model)
    : model(model), today(std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())),
      shown(std::chrono::year_month_day(today).year(), std::chrono::year_month_day(today).month()), picked(today) {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto day = constructor.RegisterStruct<CalendarDay>();
        day.RegisterMember("day", &CalendarDay::day);
        day.RegisterMember("number", &CalendarDay::number);
        day.RegisterMember("outside", &CalendarDay::outside);
        day.RegisterMember("today", &CalendarDay::today);
        day.RegisterMember("selected", &CalendarDay::selected);
        constructor.RegisterArray<std::vector<CalendarDay>>();
        auto week = constructor.RegisterStruct<CalendarWeek>();
        week.RegisterMember("days", &CalendarWeek::days);
        constructor.RegisterArray<std::vector<CalendarWeek>>();
        auto fields = constructor.RegisterStruct<CalendarMonth>();
        fields.RegisterMember("title", &CalendarMonth::title);
        fields.RegisterMember("picked", &CalendarMonth::picked);
        fields.RegisterMember("weeks", &CalendarMonth::weeks);
        constructor.Bind("calendar", &month);
    });
    update();
    model.bindEvent("calendarStep", &Calendar::onStep, this);
    model.bindEvent("calendarPick", &Calendar::onPick, this);
}

void Calendar::update() {
    const std::chrono::sys_days first = shown / 1;
    std::chrono::sys_days day = first - (std::chrono::weekday(first) - std::chrono::Sunday);
    const std::chrono::year_month_day chosen(picked);
    month.title = std::format("{} {}", nameOf(shown.month()), static_cast<int>(shown.year()));
    month.picked = std::format("{} {}, {}", nameOf(chosen.month()), static_cast<unsigned>(chosen.day()), static_cast<int>(chosen.year()));
    month.weeks.assign(6, {});
    for (CalendarWeek& week : month.weeks)
        for (int column = 0; column < 7; ++column, day += std::chrono::days(1)) {
            const std::chrono::year_month_day date(day);
            week.days.push_back({static_cast<int>(static_cast<unsigned>(date.day())), static_cast<int>(day.time_since_epoch().count()),
                                 date.month() != shown.month(), day == today, day == picked});
        }
    model.dirty("calendar");
}

void Calendar::onStep(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("calendarStep takes one argument: the count of months");
    shown += std::chrono::months(arguments[0].Get<int>());
    update();
}

void Calendar::onPick(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("calendarPick takes one argument: the day");
    picked = std::chrono::sys_days(std::chrono::days(arguments[0].Get<int>()));
    update();
}

}
