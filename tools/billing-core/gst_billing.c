#include "gst_billing.h"

#include <limits.h>

static int64_t round_mul_bps(int64_t amount_paise, int32_t bps) {
    if (amount_paise <= 0 || bps <= 0) {
        return 0;
    }
    /* Round half up: (amount * bps + 5000) / 10000 */
    return (amount_paise * (int64_t)bps + 5000) / 10000;
}

static void fnv1a_feed_u64(uint32_t *hash, uint64_t val) {
    for (int i = 0; i < 8; i++) {
        uint8_t byte = (uint8_t)((val >> (i * 8)) & 0xFFu);
        *hash ^= byte;
        *hash *= 16777619u;
    }
}

uint32_t invoice_checksum(const BillingTotals *totals) {
    uint32_t h = 2166136261u;
    if (!totals) {
        return 0;
    }
    fnv1a_feed_u64(&h, (uint64_t)totals->subtotal_paise);
    fnv1a_feed_u64(&h, (uint64_t)totals->discount_paise);
    fnv1a_feed_u64(&h, (uint64_t)totals->service_charge_paise);
    fnv1a_feed_u64(&h, (uint64_t)totals->taxable_paise);
    fnv1a_feed_u64(&h, (uint64_t)totals->cgst_paise);
    fnv1a_feed_u64(&h, (uint64_t)totals->sgst_paise);
    fnv1a_feed_u64(&h, (uint64_t)totals->grand_total_paise);
    return h;
}

int compute_gst_invoice(
    const BillingLine *lines,
    size_t line_count,
    int64_t discount_paise,
    int32_t service_charge_bps,
    int32_t gst_rate_bps,
    BillingTotals *out
) {
    if (!out || (!lines && line_count > 0)) {
        return -1;
    }
    if (discount_paise < 0 || service_charge_bps < 0 || service_charge_bps > 5000 ||
        gst_rate_bps < 0 || gst_rate_bps > 2800) {
        return -2;
    }

    int64_t subtotal = 0;
    for (size_t i = 0; i < line_count; i++) {
        if (lines[i].unit_price_paise < 0 || lines[i].quantity <= 0) {
            return -3;
        }
        if (lines[i].unit_price_paise > INT64_MAX / lines[i].quantity) {
            return -4;
        }
        int64_t line_total = lines[i].unit_price_paise * (int64_t)lines[i].quantity;
        if (subtotal > INT64_MAX - line_total) {
            return -4;
        }
        subtotal += line_total;
    }

    int64_t clamped_discount = discount_paise > subtotal ? subtotal : discount_paise;
    int64_t after_discount = subtotal - clamped_discount;
    int64_t service_charge = round_mul_bps(after_discount, service_charge_bps);
    int64_t taxable = after_discount + service_charge;
    int64_t tax_total = round_mul_bps(taxable, gst_rate_bps);
    int64_t cgst = tax_total / 2;
    int64_t sgst = tax_total - cgst;
    int64_t grand_total = taxable + tax_total;

    out->subtotal_paise = subtotal;
    out->discount_paise = clamped_discount;
    out->service_charge_paise = service_charge;
    out->taxable_paise = taxable;
    out->cgst_paise = cgst;
    out->sgst_paise = sgst;
    out->tax_total_paise = tax_total;
    out->grand_total_paise = grand_total;
    out->checksum_fnv1a = invoice_checksum(out);
    return 0;
}
