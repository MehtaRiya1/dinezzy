# Dinezzy POS Thermal Printer Bridge (C# / .NET 8)

Windows/cross-platform ESC/POS binary receipt and KOT ticket formatter supporting 58mm/80mm USB or LAN (`TCP:9100`) thermal printers using integer-paise GST billing.

## Build & Run
```bash
dotnet build

# Preview KOT ticket
dotnet run -- --mode kot

# Preview GST bill and write raw ESC/POS bytes
dotnet run -- --mode bill --out bill.bin

# Send directly to a LAN thermal printer
dotnet run -- --mode kot --input order.json --printer-host 192.168.1.50 --printer-port 9100
```
