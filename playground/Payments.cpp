#include "Payments.h"

#include <algorithm>
#include <format>

#include <RmlUi/Core/StringUtilities.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

using RmlKit::UI::fatal;
using RmlKit::UI::Model;

Payments::Payments(Model& model)
    : model(model), payments{{"Success", "ada@example.com", 316},       {"Success", "alan@example.com", 242},  {"Processing", "barbara@example.com", 837},
                             {"Success", "donald@example.com", 874},    {"Failed", "edsger@example.com", 721}, {"Pending", "grace@example.com", 125},
                             {"Processing", "john@example.com", 410},   {"Success", "ken@example.com", 99},    {"Pending", "linus@example.com", 560},
                             {"Success", "margaret@example.com", 1204}, {"Failed", "niklaus@example.com", 48}, {"Success", "radia@example.com", 655}} {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto row = constructor.RegisterStruct<PaymentRow>();
        row.RegisterMember("index", &PaymentRow::index);
        row.RegisterMember("status", &PaymentRow::status);
        row.RegisterMember("person", &PaymentRow::person);
        row.RegisterMember("amount", &PaymentRow::amount);
        row.RegisterMember("selected", &PaymentRow::selected);
        constructor.RegisterArray<std::vector<PaymentRow>>();
        auto fields = constructor.RegisterStruct<PaymentTable>();
        fields.RegisterMember("rows", &PaymentTable::rows);
        fields.RegisterMember("filter", &PaymentTable::filter);
        fields.RegisterMember("sorted", &PaymentTable::sorted);
        fields.RegisterMember("descending", &PaymentTable::descending);
        fields.RegisterMember("page", &PaymentTable::page);
        fields.RegisterMember("pages", &PaymentTable::pages);
        fields.RegisterMember("matches", &PaymentTable::matches);
        fields.RegisterMember("selected", &PaymentTable::selected);
        fields.RegisterMember("all", &PaymentTable::all);
        constructor.Bind("payments", &table);
    });
    update();
    model.bindEvent("paymentFilter", &Payments::onFilter, this);
    model.bindEvent("paymentSort", &Payments::onSort, this);
    model.bindEvent("paymentPage", &Payments::onPage, this);
    model.bindEvent("paymentSelect", &Payments::onSelect, this);
    model.bindEvent("paymentSelectAll", &Payments::onSelectAll, this);
}

void Payments::update() {
    const Rml::String wanted = Rml::StringUtilities::ToLower(table.filter);
    std::vector<int> found;
    found.reserve(payments.size());
    for (int index = 0; index < static_cast<int>(payments.size()); ++index)
        if (payments[index].person.contains(wanted))
            found.push_back(index);
    std::ranges::stable_sort(found, [this](const int left, const int right) {
        const Payment& a = payments[table.descending ? right : left];
        const Payment& b = payments[table.descending ? left : right];
        return table.sorted == "amount" ? a.amount < b.amount : a.person < b.person;
    });
    table.matches = static_cast<int>(found.size());
    table.pages = std::max(1, (table.matches + pageSize - 1) / pageSize);
    table.page = std::clamp(table.page, 0, table.pages - 1);
    table.selected = static_cast<int>(std::ranges::count_if(found, [this](const int index) { return payments[index].selected; }));
    table.rows.clear();
    const int end = std::min((table.page + 1) * pageSize, table.matches);
    for (int at = table.page * pageSize; at < end; ++at) {
        const Payment& payment = payments[found[at]];
        table.rows.push_back({found[at], payment.status, payment.person, std::format("${}.00", payment.amount), payment.selected});
    }
    table.all = !table.rows.empty() && std::ranges::all_of(table.rows, &PaymentRow::selected);
    model.dirty("payments");
}

void Payments::onFilter(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "paymentFilter");
    //! data-value stores the text after this event runs, so the event carries the newer text.
    table.filter = event.GetParameter<Rml::String>("value", table.filter);
    table.page = 0;
    update();
}

void Payments::onSort(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("paymentSort takes one argument: the column");
    const Rml::String column = arguments[0].Get<Rml::String>();
    table.descending = table.sorted == column && !table.descending;
    table.sorted = column;
    update();
}

void Payments::onPage(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("paymentPage takes one argument: the step");
    table.page += arguments[0].Get<int>();
    update();
}

void Payments::onSelect(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Payment& payment = payments[Model::indexArgument(arguments, "paymentSelect", payments.size())];
    payment.selected = !payment.selected;
    update();
}

void Payments::onSelectAll(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "paymentSelectAll");
    const bool selected = !table.all;
    for (const PaymentRow& row : table.rows)
        payments[row.index].selected = selected;
    update();
}

}
