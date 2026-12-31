# Dinezzy AI Inventory Forecasting Engine (Python)

Zero-dependency Python 3.10+ engine implementing **EWMA + clamped linear trend** demand forecasting, stockout risk grading, and replenishment suggestions.

## Run Tests
```bash
python -m unittest discover -v
```

## Usage
```bash
# Built-in sample demo dataset
python forecast.py --demo

# JSON output from an exported CSV file
python forecast.py --csv stock_export.csv --json

# Live dish demand from Supabase REST API
NEXT_PUBLIC_SUPABASE_URL=https://eabuffbyrrurrtclgxuw.supabase.co \
NEXT_PUBLIC_SUPABASE_ANON_KEY=<your-publishable-key> \
python forecast.py --supabase
```
