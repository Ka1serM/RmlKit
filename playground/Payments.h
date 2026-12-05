#pragma once

#include <vector>

#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Models/Model.h"
#include "RmlKit/UI/Models/State.h"

namespace Playground {

struct Payment {
    Rml::String status;
    Rml::String person;
    int amount = 0;
    bool selected = false;

    bool operator==(const Payment&) const = default;
};

struct PaymentRow {
    int index = 0;
    Rml::String status;
    Rml::String person;
    Rml::String amount;
    bool selected = false;

    bool operator==(const PaymentRow&) const = default;
};

class Payments {
public:
    explicit Payments(RmlKit::UI::Model& model);

private:
    static constexpr int pageSize = 5;

    RmlKit::UI::State<std::vector<Payment>> payments;
    RmlKit::UI::State<Rml::String> filter;
    RmlKit::UI::State<Rml::String> sorted;
    RmlKit::UI::State<bool> descending;
    RmlKit::UI::State<int> page;
    RmlKit::UI::Derived<std::vector<int>> found;
    RmlKit::UI::Derived<int> matches;
    RmlKit::UI::Derived<int> pages;
    RmlKit::UI::Derived<int> shownPage;
    RmlKit::UI::Derived<int> selected;
    RmlKit::UI::Derived<std::vector<PaymentRow>> rows;
    RmlKit::UI::Derived<bool> all;
    RmlKit::UI::Effect firstPageOnFilter;
};

}
