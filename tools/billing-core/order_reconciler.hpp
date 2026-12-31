#ifndef DINEZZY_ORDER_RECONCILER_HPP
#define DINEZZY_ORDER_RECONCILER_HPP

#include <cstdint>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "gst_billing.h"

namespace dinezzy {

struct InvoiceRow {
    std::string invoice_number;
    std::string table_label;
    int64_t expected_grand_total_paise = 0;
    int64_t discount_paise = 0;
    int32_t gst_bps = 500;
    int32_t service_bps = 0;
    std::vector<BillingLine> lines;
};

struct ReconciliationResult {
    size_t total_invoices = 0;
    size_t matched_invoices = 0;
    size_t mismatched_invoices = 0;
    int64_t total_subtotal_paise = 0;
    int64_t total_discount_paise = 0;
    int64_t total_tax_paise = 0;
    int64_t total_grand_paise = 0;
    std::vector<std::string> discrepancies;
};

inline std::vector<std::string> split(const std::string &input, char delim) {
    std::vector<std::string> out;
    std::stringstream ss(input);
    std::string token;
    while (std::getline(ss, token, delim)) {
        out.push_back(token);
    }
    return out;
}

inline ReconciliationResult reconcile_invoices(const std::vector<InvoiceRow> &rows) {
    ReconciliationResult summary{};
    summary.total_invoices = rows.size();

    for (const auto &row : rows) {
        BillingTotals totals{};
        int rc = compute_gst_invoice(
            row.lines.data(),
            row.lines.size(),
            row.discount_paise,
            row.service_bps,
            row.gst_bps,
            &totals
        );
        if (rc != 0) {
            summary.mismatched_invoices++;
            summary.discrepancies.push_back(row.invoice_number + ": calculation error " + std::to_string(rc));
            continue;
        }
        summary.total_subtotal_paise += totals.subtotal_paise;
        summary.total_discount_paise += totals.discount_paise;
        summary.total_tax_paise += totals.tax_total_paise;
        summary.total_grand_paise += totals.grand_total_paise;

        if (totals.grand_total_paise == row.expected_grand_total_paise) {
            summary.matched_invoices++;
        } else {
            summary.mismatched_invoices++;
            std::ostringstream msg;
            msg << row.invoice_number << " (Table " << row.table_label << "): expected "
                << row.expected_grand_total_paise << " paise, computed " << totals.grand_total_paise << " paise";
            summary.discrepancies.push_back(msg.str());
        }
    }
    return summary;
}

/*
 * CSV schema:
 *   invoice_number,table_label,expected_grand_total_paise,discount_paise,gst_bps,items
 * where items is pipe-separated pricePaise:qty pairs (e.g. "36000:1|48000:1").
 */
inline std::vector<InvoiceRow> load_invoices_csv(const std::string &path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("Could not open CSV file: " + path);
    }
    std::vector<InvoiceRow> rows;
    std::string line;
    bool first = true;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (first && line.find("invoice_number") != std::string::npos) {
            first = false;
            continue;
        }
        first = false;
        auto cols = split(line, ',');
        if (cols.size() < 6) continue;

        InvoiceRow row{};
        row.invoice_number = cols[0];
        row.table_label = cols[1];
        row.expected_grand_total_paise = std::stoll(cols[2]);
        row.discount_paise = std::stoll(cols[3]);
        row.gst_bps = std::stoi(cols[4]);
        for (const auto &item : split(cols[5], '|')) {
            auto kv = split(item, ':');
            if (kv.size() != 2) continue;
            row.lines.push_back({std::stoll(kv[0]), std::stoi(kv[1])});
        }
        rows.push_back(row);
    }
    return rows;
}

} // namespace dinezzy

#endif // DINEZZY_ORDER_RECONCILER_HPP
