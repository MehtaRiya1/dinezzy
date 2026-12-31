# Dinezzy Integer-Paise GST Billing Core (C & C++)

Standalone C11 calculation library (`gst_billing.h` / `gst_billing.c`) + C++17 CLI (`billing_cli.cpp`) implementing exact integer-paise CGST/SGST/service-charge/discount billing and FNV-1a invoice integrity checksums.

## Build & Test
```bash
gcc -std=c11 -Wall -Wextra -O2 -c gst_billing.c -o gst_billing.o
g++ -std=c++17 -Wall -Wextra -O2 billing_cli.cpp gst_billing.o -o billing_cli
./billing_cli --self-test

# Example custom invoice (5% GST = 500 bps, Rs. 50 discount = 5000 paise)
./billing_cli --gst-bps 500 --discount 5000 --line 36000:2 --line 18000:1
```
