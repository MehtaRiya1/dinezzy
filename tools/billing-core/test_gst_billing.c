#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "gst_billing.h"

static void test_basic_five_percent_gst(void) {
    BillingLine lines[] = {
        {36000, 1}, /* Paneer Tikka */
        {48000, 1}, /* Butter Chicken */
    };
    BillingTotals out;
    assert(compute_gst_invoice(lines, 2, 0, 0, 500, &out) == 0);
    assert(out.subtotal_paise == 84000);
    assert(out.discount_paise == 0);
    assert(out.service_charge_paise == 0);
    assert(out.taxable_paise == 84000);
    assert(out.cgst_paise == 2100);
    assert(out.sgst_paise == 2100);
    assert(out.tax_total_paise == 4200);
    assert(out.grand_total_paise == 88200);
    assert(out.checksum_fnv1a == invoice_checksum(&out));
}

static void test_discount_and_service_charge(void) {
    BillingLine lines[] = {{50000, 2}}; /* Rs. 1000.00 */
    BillingTotals out;
    /* Rs. 100 discount -> Rs. 900; 10% service -> Rs. 990; 5% GST -> Rs. 49.50 -> Rs. 1039.50 */
    assert(compute_gst_invoice(lines, 1, 10000, 1000, 500, &out) == 0);
    assert(out.subtotal_paise == 100000);
    assert(out.discount_paise == 10000);
    assert(out.service_charge_paise == 9000);
    assert(out.taxable_paise == 99000);
    assert(out.tax_total_paise == 4950);
    assert(out.cgst_paise == 2475);
    assert(out.sgst_paise == 2475);
    assert(out.grand_total_paise == 103950);
}

static void test_discount_clamped_to_subtotal(void) {
    BillingLine lines[] = {{15000, 1}};
    BillingTotals out;
    assert(compute_gst_invoice(lines, 1, 50000, 500, 500, &out) == 0);
    assert(out.discount_paise == 15000);
    assert(out.taxable_paise == 0);
    assert(out.grand_total_paise == 0);
}

static void test_odd_paise_gst_rounding(void) {
    for (int64_t price = 1; price <= 500; price++) {
        BillingLine lines[] = {{price, 1}};
        BillingTotals out;
        assert(compute_gst_invoice(lines, 1, 0, 0, 500, &out) == 0);
        assert(out.cgst_paise + out.sgst_paise == out.tax_total_paise);
        assert(out.grand_total_paise == out.taxable_paise + out.tax_total_paise);
    }
}

static void test_invalid_inputs_rejected(void) {
    BillingLine valid[] = {{10000, 1}};
    BillingLine negative_price[] = {{-100, 1}};
    BillingLine zero_qty[] = {{10000, 0}};
    BillingTotals out;

    assert(compute_gst_invoice(valid, 1, 0, 0, 500, NULL) == -1);
    assert(compute_gst_invoice(NULL, 1, 0, 0, 500, &out) == -1);
    assert(compute_gst_invoice(valid, 1, -1, 0, 500, &out) == -2);
    assert(compute_gst_invoice(valid, 1, 0, 6000, 500, &out) == -2);
    assert(compute_gst_invoice(valid, 1, 0, 0, 3000, &out) == -2);
    assert(compute_gst_invoice(negative_price, 1, 0, 0, 500, &out) == -3);
    assert(compute_gst_invoice(zero_qty, 1, 0, 0, 500, &out) == -3);
}

static void test_checksum_tamper_detection(void) {
    BillingLine lines[] = {{24000, 3}};
    BillingTotals out;
    assert(compute_gst_invoice(lines, 1, 0, 0, 500, &out) == 0);
    BillingTotals copy = out;
    copy.cgst_paise += 1;
    assert(invoice_checksum(&copy) != out.checksum_fnv1a);
    assert(invoice_checksum(NULL) == 0);
}

static void test_overflow_protection(void) {
    BillingLine huge[] = {{9223372036854775807LL, 2}};
    BillingTotals out;
    assert(compute_gst_invoice(huge, 1, 0, 0, 500, &out) == -4);
}

int main(void) {
    test_basic_five_percent_gst();
    test_discount_and_service_charge();
    test_discount_clamped_to_subtotal();
    test_odd_paise_gst_rounding();
    test_invalid_inputs_rejected();
    test_checksum_tamper_detection();
    test_overflow_protection();
    puts("PASS: all 7 C11 GST billing library tests passed.");
    return 0;
}
