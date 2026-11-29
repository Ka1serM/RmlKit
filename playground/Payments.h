#pragma once

#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct Payment {
    Rml::String status;
    Rml::String person;
    int amount = 0;
    bool selected = false;
};

//! What the table shows of the payments: the filtered, sorted rows of one page.
struct PaymentRow {
    int index = 0;
    Rml::String status;
    Rml::String person;
    Rml::String amount;
    bool selected = false;
};

struct PaymentTable {
    std::vector<PaymentRow> rows;
    Rml::String filter;
    Rml::String sorted = "person";
    bool descending = false;
    int page = 0;
    int pages = 0;
    int matches = 0;
    int selected = 0;
    bool all = false;
};

class Payments {
public:
    explicit Payments(RmlKit::UI::Model& model);
    Payments(const Payments&) = delete;
    Payments& operator=(const Payments&) = delete;

private:
    static constexpr int pageSize = 5;

    void update();
    void onFilter(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onSort(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onPage(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onSelect(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onSelectAll(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);

    RmlKit::UI::Model& model;
    std::vector<Payment> payments;
    PaymentTable table;
};

}
