#include <cassert>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "gst_billing.h"
#include "order_reconciler.hpp"

namespace {

std::string format_inr(int64_t paise) {
    std::ostringstream oss;
    int64_t abs_val = paise < 0 ? -paise : paise;
    oss << (paise < 0 ? "-" : "") << "INR " << (abs_val / 100) << '.'
        << std::setw(2) << std::setfill('0') << (abs_val % 100);
    return oss.str();
}

int run_self_tests() {
    // 1. Standard 5% GST invoice with no discount
    BillingLine order1[] = {
        {36000, 1}, // Paneer Tikka
        {48000, 1}, // Butter Chicken
    };
    BillingTotals t1{};
    assert(compute_gst_invoice(order1, 2, 0, 0, 500, &t1) == 0);
    assert(t1.subtotal_paise == 84000);
    assert(t1.cgst_paise == 2100);
    assert(t1.sgst_paise == 2100);
    assert(t1.grand_total_paise == 88200);
    assert(t1.checksum_fnv1a == invoice_checksum(&t1));

    // 2. Odd-paise GST split stays exact (CGST + SGST == tax_total)
    BillingLine order2[] = {{1001, 1}};
    BillingTotals t2{};
    assert(compute_gst_invoice(order2, 1, 0, 0, 500, &t2) == 0);
    assert(t2.cgst_paise + t2.sgst_paise == t2.tax_total_paise);
    assert(t2.grand_total_paise == t2.taxable_paise + t2.tax_total_paise);

    // 3. Discount clamped safely at subtotal (never negative total)
    BillingTotals t3{};
    assert(compute_gst_invoice(order2, 1, 999999, 0, 500, &t3) == 0);
    assert(t3.discount_paise == 1001);
    assert(t3.grand_total_paise == 0);

    // 4. Rejects invalid rates
    BillingTotals t4{};
    assert(compute_gst_invoice(order2, 1, 0, 0, 9999, &t4) != 0);

    // 5. Checksum detects tampering
    BillingTotals tampered = t1;
    tampered.grand_total_paise -= 100;
    assert(invoice_checksum(&tampered) != t1.checksum_fnv1a);

    // 6. Batch reconciliation detects matched & mismatched invoices
    std::vector<dinezzy::InvoiceRow> batch = {
        {"INV-1", "T-01", 88200, 0, 500, 0, {{36000, 1}, {48000, 1}}},
        {"INV-2", "T-02", 99999, 0, 500, 0, {{36000, 1}}},
    };
    auto rec = dinezzy::reconcile_invoices(batch);
    assert(rec.total_invoices == 2);
    assert(rec.matched_invoices == 1);
    assert(rec.mismatched_invoices == 1);
    assert(rec.discrepancies.size() == 1);

    std::cout << "PASS: all 6 C/C++ GST billing & reconciliation self-tests passed.\n";
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    if (argc >= 2 && std::string(argv[1]) == "--self-test") {
        return run_self_tests();
    }
    if (argc >= 3 && std::string(argv[1]) == "--csv") {
        auto rows = dinezzy::load_invoices_csv(argv[2]);
        auto rec = dinezzy::reconcile_invoices(rows);
        std::cout << "Reconciled " << rec.total_invoices << " invoices: "
                  << rec.matched_invoices << " matched, "
                  << rec.mismatched_invoices << " mismatched\n"
                  << "Subtotal: " << format_inr(rec.total_subtotal_paise) << "\n"
                  << "Discount: -" << format_inr(rec.total_discount_paise) << "\n"
                  << "Tax:      " << format_inr(rec.total_tax_paise) << "\n"
                  << "Total:    " << format_inr(rec.total_grand_paise) << "\n";
        for (const auto &d : rec.discrepancies) {
            std::cerr << "DISCREPANCY: " << d << "\n";
        }
        return rec.mismatched_invoices == 0 ? 0 : 1;
    }

    int32_t gst_bps = 500;
    int32_t service_bps = 0;
    int64_t discount_paise = 0;
    std::vector<BillingLine> lines;

    for (int i = 1; i < argc; i++) {
        std::string arg(argv[i]);
        if (arg == "--gst-bps" && i + 1 < argc) {
            gst_bps = std::stoi(argv[++i]);
        } else if (arg == "--service-bps" && i + 1 < argc) {
            service_bps = std::stoi(argv[++i]);
        } else if (arg == "--discount" && i + 1 < argc) {
            discount_paise = std::stoll(argv[++i]);
        } else if (arg == "--line" && i + 1 < argc) {
            std::string spec(argv[++i]);
            auto sep = spec.find(':');
            if (sep == std::string::npos) {
                std::cerr << "Invalid --line format (expected pricePaise:qty): " << spec << "\n";
                return 2;
            }
            BillingLine line{};
            line.unit_price_paise = std::stoll(spec.substr(0, sep));
            line.quantity = std::stoi(spec.substr(sep + 1));
            lines.push_back(line);
        }
    }

    if (lines.empty()) {
        lines = {{36000, 1}, {48000, 1}};
    }

    BillingTotals totals{};
    int rc = compute_gst_invoice(lines.data(), lines.size(), discount_paise, service_bps, gst_bps, &totals);
    if (rc != 0) {
        std::cerr << "Billing calculation failed with error code " << rc << "\n";
        return 1;
    }

    std::cout << "Dinezzy GST Billing Summary\n"
              << "---------------------------\n"
              << "Subtotal:       " << format_inr(totals.subtotal_paise) << "\n"
              << "Discount:      -" << format_inr(totals.discount_paise) << "\n"
              << "Service Charge: " << format_inr(totals.service_charge_paise) << "\n"
              << "Taxable Amount: " << format_inr(totals.taxable_paise) << "\n"
              << "CGST:           " << format_inr(totals.cgst_paise) << "\n"
              << "SGST:           " << format_inr(totals.sgst_paise) << "\n"
              << "Grand Total:    " << format_inr(totals.grand_total_paise) << "\n"
              << "FNV-1a Chksum:  0x" << std::hex << std::setw(8) << std::setfill('0') << totals.checksum_fnv1a << "\n";
    return 0;
}
