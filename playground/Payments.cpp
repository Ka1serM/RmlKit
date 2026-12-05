#include "Payments.h"

#include <algorithm>
#include <format>

#include <RmlUi/Core/StringUtilities.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

using RmlKit::UI::fatal;
using RmlKit::UI::Model;

Payments::Payments(Model& model)
    : payments({{"Success", "ada@example.com", 316},
                {"Success", "alan@example.com", 242},
                {"Processing", "barbara@example.com", 837},
                {"Success", "donald@example.com", 874},
                {"Failed", "edsger@example.com", 721},
                {"Pending", "grace@example.com", 125},
                {"Processing", "john@example.com", 410},
                {"Success", "ken@example.com", 99},
                {"Pending", "linus@example.com", 560},
                {"Success", "margaret@example.com", 1204},
                {"Failed", "niklaus@example.com", 48},
                {"Success", "radia@example.com", 655}}),
      filter(model, "paymentFilter"), sorted(model, "paymentSorted", "person"), descending(model, "paymentDescending"), page(model, "paymentRequestedPage"),
      found([this] {
          const Rml::String wanted = Rml::StringUtilities::ToLower(filter());
          const std::vector<Payment>& list = payments();
          std::vector<int> indices;
          for (int index = 0; index < static_cast<int>(list.size()); ++index)
              if (list[index].person.contains(wanted))
                  indices.push_back(index);
          const bool byAmount = sorted() == "amount";
          std::ranges::stable_sort(indices, [&](const int left, const int right) {
              const Payment& a = list[descending() ? right : left];
              const Payment& b = list[descending() ? left : right];
              return byAmount ? a.amount < b.amount : a.person < b.person;
          });
          return indices;
      }),
      matches(model, "paymentMatches", [this] { return static_cast<int>(found().size()); }),
      pages(model, "paymentPages", [this] { return std::max(1, (matches() + pageSize - 1) / pageSize); }),
      shownPage(model, "paymentPage", [this] { return std::clamp(page(), 0, pages() - 1); }),
      selected(model, "paymentSelected",
               [this] { return static_cast<int>(std::ranges::count_if(found(), [this](const int index) { return payments()[index].selected; })); }),
      rows(model, "paymentRows",
           [this] {
               std::vector<PaymentRow> shown;
               const int end = std::min((shownPage() + 1) * pageSize, matches());
               for (int at = shownPage() * pageSize; at < end; ++at) {
                   const int index = found()[at];
                   const Payment& payment = payments()[index];
                   shown.push_back({index, payment.status, payment.person, std::format("${}.00", payment.amount), payment.selected});
               }
               return shown;
           }),
      all(model, "paymentAll", [this] { return !rows().empty() && std::ranges::all_of(rows(), &PaymentRow::selected); }), firstPageOnFilter([this] {
          filter();
          page = 0;
      }) {
    model.on("paymentSort", [this](const Rml::String& column) {
        descending = sorted() == column && !descending();
        sorted = column;
    });
    model.on("paymentStep", [this](const int step) { page = shownPage() + step; });
    model.on("paymentSelect", [this](const int index) {
        if (index < 0 || index >= static_cast<int>(payments().size()))
            fatal(std::format("paymentSelect: there is no payment {}", index));
        payments.update([index](std::vector<Payment>& list) { list[index].selected = !list[index].selected; });
    });
    model.on("paymentSelectAll", [this] {
        const bool select = !all();
        payments.update([&](std::vector<Payment>& list) {
            for (const PaymentRow& row : rows())
                list[row.index].selected = select;
        });
    });
}

}
