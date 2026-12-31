using System.Text;

namespace Dinezzy.PosPrinterBridge;

/// <summary>
/// Dependency-free self-test suite for ESC/POS formatting and integer-paise GST billing.
/// Run with: dotnet run -- --self-test
/// </summary>
public static class PrinterSelfTests
{
    public static int RunAll()
    {
        int passed = 0;
        void Check(bool condition, string name)
        {
            if (!condition)
            {
                throw new InvalidOperationException($"FAIL: {name}");
            }
            Console.WriteLine($"  [PASS] {name}");
            passed++;
        }

        Console.WriteLine("Running Dinezzy C# ESC/POS & GST self-tests...");

        var sampleOrder = new PrintableOrder(
            RestaurantName: "Saffron & Clay",
            OrderNumber: "ORD-2001",
            KotNumber: "KOT-0501",
            TableLabel: "T-04",
            CustomerName: "Aanya",
            IssuedAt: "31 Dec 11:50",
            Lines: new List<OrderLineItem>
            {
                new("Paneer Tikka", 2, 36000, new[] { "Regular" }, "Extra mint chutney"),
                new("Butter Chicken", 1, 48000, new[] { "Medium", "Butter naan" }),
            },
            DiscountPaise: 5000,
            GstRatePercent: 5.0,
            PaymentMethod: "upi",
            PaymentStatus: "paid"
        );

        var totals = EscPosFormatter.ComputeBill(sampleOrder);
        Check(totals.Subtotal == 120000, "Subtotal equals 2*36000 + 48000 = 120000 paise");
        Check(totals.Discount == 5000, "Discount applied accurately");
        Check(totals.Taxable == 115000, "Taxable amount equals subtotal minus discount");
        Check(totals.Cgst == 2875 && totals.Sgst == 2875, "5% GST splits evenly into 2.5% CGST + 2.5% SGST");
        Check(totals.Total == 120750, "Grand total equals Rs.1207.50");

        var oddOrder = sampleOrder with
        {
            Lines = new List<OrderLineItem> { new("Test Item", 1, 1001) },
            DiscountPaise = 0,
        };
        var oddTotals = EscPosFormatter.ComputeBill(oddOrder);
        Check(oddTotals.Cgst + oddTotals.Sgst == oddTotals.Total - oddTotals.Taxable, "Odd-paise GST split never loses a paisa");

        var overDiscount = sampleOrder with { DiscountPaise = 9999999 };
        var overTotals = EscPosFormatter.ComputeBill(overDiscount);
        Check(overTotals.Discount == overTotals.Subtotal && overTotals.Total == 0, "Discount is clamped to subtotal so total is never negative");

        Check(EscPosFormatter.FormatInr(0) == "Rs.0.00", "FormatInr handles zero");
        Check(EscPosFormatter.FormatInr(88205) == "Rs.882.05", "FormatInr zero-pads paise");
        Check(EscPosFormatter.FormatInr(-1500) == "-Rs.15.00", "FormatInr preserves negative sign");

        var padded = EscPosFormatter.PadColumns("Subtotal", "Rs.1200.00", 32);
        Check(padded.Length == 32 && padded.StartsWith("Subtotal") && padded.EndsWith("Rs.1200.00"), "PadColumns aligns to exact 58mm width");

        var truncated = EscPosFormatter.PadColumns("A Very Long Dish Name For Testing", "Rs.999.00", 24);
        Check(truncated.EndsWith("Rs.999.00") && truncated.Length <= 24, "PadColumns truncates long dish names without wrapping price");

        byte[] kot = EscPosFormatter.BuildKotBytes(sampleOrder);
        Check(kot.Length > 40 && kot[0] == 0x1B && kot[1] == 0x40, "KOT bytes begin with ESC @ printer init");
        Check(kot[^4] == 0x1D && kot[^3] == 0x56, "KOT bytes end with GS V paper cut");
        var kotText = EscPosFormatter.RenderPlainPreview(kot);
        Check(kotText.Contains("KOT-0501") && kotText.Contains("TABLE T-04") && kotText.Contains("Extra mint chutney"), "KOT preview includes ticket, table, and kitchen note");

        byte[] bill = EscPosFormatter.BuildBillBytes(sampleOrder);
        var billText = EscPosFormatter.RenderPlainPreview(bill);
        Check(billText.Contains("SAFFRON & CLAY") && billText.Contains("Rs.1207.50") && billText.Contains("UPI (paid)"), "Bill preview contains restaurant, total, and payment status");

        Console.WriteLine($"PASS: {passed}/{passed} C# ESC/POS printer bridge tests passed.");
        return 0;
    }
}
