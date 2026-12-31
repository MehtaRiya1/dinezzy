using System.Text;

namespace Dinezzy.PosPrinterBridge;

public sealed record OrderLineItem(string Name, int Quantity, long UnitPricePaise, string[]? Modifiers = null, string? Note = null);

public sealed record PrintableOrder(
    string RestaurantName,
    string OrderNumber,
    string KotNumber,
    string TableLabel,
    string CustomerName,
    string IssuedAt,
    List<OrderLineItem> Lines,
    long DiscountPaise,
    double GstRatePercent,
    string PaymentMethod,
    string PaymentStatus
);

/// <summary>
/// Encodes KOT tickets and GST-itemised customer bills into raw ESC/POS bytes
/// suitable for 58mm/80mm USB or LAN (TCP:9100) thermal receipt printers.
/// Uses integer-paise arithmetic to prevent floating-point rounding drift.
/// </summary>
public static class EscPosFormatter
{
    public const int LineWidth = 32; // Standard 58mm thermal roll

    private static readonly byte[] InitPrinter = { 0x1B, 0x40 };
    private static readonly byte[] AlignLeft = { 0x1B, 0x61, 0x00 };
    private static readonly byte[] AlignCenter = { 0x1B, 0x61, 0x01 };
    private static readonly byte[] BoldOn = { 0x1B, 0x45, 0x01 };
    private static readonly byte[] BoldOff = { 0x1B, 0x45, 0x00 };
    private static readonly byte[] DoubleSizeOn = { 0x1D, 0x21, 0x11 };
    private static readonly byte[] NormalSize = { 0x1D, 0x21, 0x00 };
    private static readonly byte[] CutPaper = { 0x1D, 0x56, 0x41, 0x03 };

    public static string FormatInr(long paise)
    {
        var sign = paise < 0 ? "-" : "";
        var abs = Math.Abs(paise);
        return $"{sign}Rs.{abs / 100}.{abs % 100:D2}";
    }

    public static string PadColumns(string left, string right, int width = LineWidth)
    {
        var gap = width - left.Length - right.Length;
        if (gap >= 1) return left + new string(' ', gap) + right;
        var maxLeft = Math.Max(1, width - right.Length - 1);
        return left[..Math.Min(left.Length, maxLeft)] + " " + right;
    }

    public static (long Subtotal, long Discount, long Taxable, long Cgst, long Sgst, long Total) ComputeBill(PrintableOrder order)
    {
        long subtotal = 0;
        foreach (var line in order.Lines)
        {
            subtotal += line.UnitPricePaise * line.Quantity;
        }
        long discount = Math.Clamp(order.DiscountPaise, 0, subtotal);
        long taxable = subtotal - discount;
        long totalTax = (long)Math.Round(taxable * (order.GstRatePercent / 100.0), MidpointRounding.AwayFromZero);
        long cgst = totalTax / 2;
        long sgst = totalTax - cgst;
        return (subtotal, discount, taxable, cgst, sgst, taxable + totalTax);
    }

    public static byte[] BuildKotBytes(PrintableOrder order)
    {
        using var ms = new MemoryStream();
        void Write(byte[] raw) => ms.Write(raw, 0, raw.Length);
        void Line(string text)
        {
            var bytes = Encoding.ASCII.GetBytes(text + "\n");
            ms.Write(bytes, 0, bytes.Length);
        }

        Write(InitPrinter);
        Write(AlignCenter);
        Write(BoldOn);
        Write(DoubleSizeOn);
        Line(order.KotNumber);
        Write(NormalSize);
        Line($"TABLE {order.TableLabel}");
        Write(BoldOff);
        Line(order.RestaurantName);
        Line(new string('-', LineWidth));

        Write(AlignLeft);
        Line(PadColumns(order.OrderNumber, order.IssuedAt));
        Line($"Guest: {order.CustomerName}");
        Line(new string('-', LineWidth));

        foreach (var item in order.Lines)
        {
            Write(BoldOn);
            Line($"{item.Quantity}x {item.Name}");
            Write(BoldOff);
            if (item.Modifiers is { Length: > 0 })
            {
                Line($"   + {string.Join(", ", item.Modifiers)}");
            }
            if (!string.IsNullOrWhiteSpace(item.Note))
            {
                Line($"   ! NOTE: {item.Note}");
            }
        }

        Line(new string('-', LineWidth));
        Write(AlignCenter);
        Line("*** KITCHEN COPY ***\n");
        Write(CutPaper);
        return ms.ToArray();
    }

    public static byte[] BuildBillBytes(PrintableOrder order)
    {
        var totals = ComputeBill(order);
        using var ms = new MemoryStream();
        void Write(byte[] raw) => ms.Write(raw, 0, raw.Length);
        void Line(string text)
        {
            var bytes = Encoding.ASCII.GetBytes(text + "\n");
            ms.Write(bytes, 0, bytes.Length);
        }

        Write(InitPrinter);
        Write(AlignCenter);
        Write(BoldOn);
        Line(order.RestaurantName.ToUpperInvariant());
        Write(BoldOff);
        Line($"Table {order.TableLabel} | {order.OrderNumber}");
        Line(order.IssuedAt);
        Line(new string('-', LineWidth));

        Write(AlignLeft);
        foreach (var item in order.Lines)
        {
            var lineTotal = item.UnitPricePaise * item.Quantity;
            Line(PadColumns($"{item.Quantity}x {item.Name}", FormatInr(lineTotal)));
        }

        Line(new string('-', LineWidth));
        Line(PadColumns("Subtotal", FormatInr(totals.Subtotal)));
        if (totals.Discount > 0)
        {
            Line(PadColumns("Discount", "-" + FormatInr(totals.Discount)));
        }
        var halfRate = order.GstRatePercent / 2.0;
        Line(PadColumns($"CGST ({halfRate:0.#}%)", FormatInr(totals.Cgst)));
        Line(PadColumns($"SGST ({halfRate:0.#}%)", FormatInr(totals.Sgst)));

        Write(BoldOn);
        Line(PadColumns("TOTAL DUE", FormatInr(totals.Total)));
        Write(BoldOff);
        Line(new string('-', LineWidth));
        Line(PadColumns("Payment", $"{order.PaymentMethod.ToUpperInvariant()} ({order.PaymentStatus})"));
        Write(AlignCenter);
        Line("\nThank you for dining with us!\n");
        Write(CutPaper);
        return ms.ToArray();
    }

    public static string RenderPlainPreview(byte[] escPosBytes)
    {
        var sb = new StringBuilder();
        for (int i = 0; i < escPosBytes.Length; i++)
        {
            byte b = escPosBytes[i];
            if (b == 0x1B || b == 0x1D)
            {
                // Skip standard 2- or 3-byte ESC/POS control sequences.
                if (i + 1 < escPosBytes.Length && escPosBytes[i + 1] == 0x40) { i += 1; continue; }
                i += 2;
                continue;
            }
            if (b >= 0x20 && b <= 0x7E) sb.Append((char)b);
            else if (b == 0x0A) sb.Append('\n');
        }
        return sb.ToString();
    }
}
