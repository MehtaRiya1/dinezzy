using System.Net.Sockets;
using System.Text.Json;

namespace Dinezzy.PosPrinterBridge;

internal static class Program
{
    public static int Main(string[] args)
    {
        string mode = "kot";
        string? inputPath = null;
        string? outputPath = null;
        string? printerHost = null;
        int printerPort = 9100;

        for (int i = 0; i < args.Length; i++)
        {
            switch (args[i])
            {
                case "--self-test": return PrinterSelfTests.RunAll();
                case "--mode" when i + 1 < args.Length: mode = args[++i].ToLowerInvariant(); break;
                case "--input" when i + 1 < args.Length: inputPath = args[++i]; break;
                case "--out" when i + 1 < args.Length: outputPath = args[++i]; break;
                case "--printer-host" when i + 1 < args.Length: printerHost = args[++i]; break;
                case "--printer-port" when i + 1 < args.Length && int.TryParse(args[++i], out var p): printerPort = p; break;
            }
        }

        PrintableOrder order;
        if (!string.IsNullOrWhiteSpace(inputPath))
        {
            var json = File.ReadAllText(inputPath);
            order = JsonSerializer.Deserialize<PrintableOrder>(json, new JsonSerializerOptions { PropertyNameCaseInsensitive = true })
                ?? throw new InvalidOperationException("Failed to deserialize order JSON.");
        }
        else
        {
            order = new PrintableOrder(
                RestaurantName: "Saffron & Clay",
                OrderNumber: "ORD-1048",
                KotNumber: "KOT-0231",
                TableLabel: "T-02",
                CustomerName: "Rohan",
                IssuedAt: DateTime.Now.ToString("dd MMM HH:mm"),
                Lines: new List<OrderLineItem>
                {
                    new("Paneer Tikka", 1, 36000, new[] { "Regular" }),
                    new("Butter Chicken", 1, 48000, new[] { "Medium", "Butter naan" }, "Less oil"),
                },
                DiscountPaise: 0,
                GstRatePercent: 5.0,
                PaymentMethod: "upi",
                PaymentStatus: "unpaid"
            );
        }

        byte[] payload = mode == "bill"
            ? EscPosFormatter.BuildBillBytes(order)
            : EscPosFormatter.BuildKotBytes(order);

        Console.WriteLine(EscPosFormatter.RenderPlainPreview(payload));
        Console.WriteLine($"[ESC/POS] Generated {payload.Length} bytes ({mode.ToUpperInvariant()}).");

        if (!string.IsNullOrWhiteSpace(outputPath))
        {
            File.WriteAllBytes(outputPath, payload);
            Console.WriteLine($"[ESC/POS] Wrote binary payload to {outputPath}");
        }

        if (!string.IsNullOrWhiteSpace(printerHost))
        {
            using var tcp = new TcpClient(printerHost, printerPort);
            using var stream = tcp.GetStream();
            stream.Write(payload, 0, payload.Length);
            stream.Flush();
            Console.WriteLine($"[ESC/POS] Sent {payload.Length} bytes to {printerHost}:{printerPort}");
        }

        return 0;
    }
}
