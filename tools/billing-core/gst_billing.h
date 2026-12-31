#ifndef DINEZZY_GST_BILLING_H
#define DINEZZY_GST_BILLING_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int64_t unit_price_paise;
    int32_t quantity;
} BillingLine;

typedef struct {
    int64_t subtotal_paise;
    int64_t discount_paise;
    int64_t service_charge_paise;
    int64_t taxable_paise;
    int64_t cgst_paise;
    int64_t sgst_paise;
    int64_t tax_total_paise;
    int64_t grand_total_paise;
    uint32_t checksum_fnv1a;
} BillingTotals;

/*
 * Computes server-authoritative invoice totals strictly in integer paise.
 * Rates are expressed in basis points (e.g. 500 bps = 5.00% GST).
 * Returns 0 on success, non-zero on invalid arguments or overflow.
 */
int compute_gst_invoice(
    const BillingLine *lines,
    size_t line_count,
    int64_t discount_paise,
    int32_t service_charge_bps,
    int32_t gst_rate_bps,
    BillingTotals *out
);

/* Computes a deterministic FNV-1a 32-bit integrity checksum over invoice totals. */
uint32_t invoice_checksum(const BillingTotals *totals);

#ifdef __cplusplus
}
#endif

#endif /* DINEZZY_GST_BILLING_H */
