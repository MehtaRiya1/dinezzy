# Dinezzy Realtime Health & KOT Queue Monitor (Go)

Lightweight Go 1.22+ CLI utility that probes `/api/health`, computes latency statistics (`min`, `avg`, `p50`, `max`), and optionally watches live Supabase `dinezzy_live_orders` queue counts.

## Test & Run
```bash
go test -v ./...

# Single check against live Vercel deployment
go run . --url https://v0-dinezzy.vercel.app --samples 3

# Continuous monitoring with Supabase KOT queue counts
NEXT_PUBLIC_SUPABASE_URL=https://eabuffbyrrurrtclgxuw.supabase.co \
NEXT_PUBLIC_SUPABASE_ANON_KEY=<your-publishable-key> \
go run . --url https://v0-dinezzy.vercel.app --once=false --interval 15s
```
