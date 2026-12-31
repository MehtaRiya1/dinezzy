# Dinezzy — Smart Restaurant Ecosystem

> **Bundals × New LJ Hackathon (30 December 2026)**
> A connected, QR-based smart dining and restaurant operations platform combining a mobile-first customer ordering experience (with 3D/AR food visualization readiness, UPI QR camera scanning, live tracking, and in-timeline issue reviews) with a role-protected Admin/POS/KDS/Billing/Inventory/AI Insights suite and a companion Android APK.

- **Live Web App (Vercel):** https://v0-dinezzy.vercel.app/
- **Staff / Admin Sign In:** https://v0-dinezzy.vercel.app/login *(protected — redirects unauthenticated users from `/admin`)*
- **Download Android APK (v2.1.0):** https://v0-dinezzy.vercel.app/downloads/dinezzy-app-v2.1.apk
- **GitHub Repository:** https://github.com/JS-code7/Dinezzy
- **Supabase Project (`ap-south-1` Mumbai):** https://supabase.com/dashboard/project/eabuffbyrrurrtclgxuw *(API: `https://eabuffbyrrurrtclgxuw.supabase.co`)*

---

## Architecture Overview

```mermaid
flowchart LR
  subgraph Customer["Customer Experience (Public)"]
    Q["Walk-in Seating / /q/[token]"]
    M["Menu & Dish Details"]
    AR["3D / AR Viewer (model-viewer)"]
    CO["Cart & Checkout (UPI QR Scanner)"]
    TR["Live Tracking & Issue Review"]
  end

  subgraph Staff["Admin & Staff Suite (Auth + RBAC)"]
    LG["/login (Signed HttpOnly / Supabase Auth)"]
    OV["Overview & Reports"]
    TB["Tables & QR Management"]
    OR["Orders & Guest Issues"]
    KDS["Kitchen Display (KDS)"]
    BL["Billing & Invoices (UPI QR Scanner)"]
    INV["Inventory & AI Insights"]
  end

  subgraph Shared["Shared Backend Layer"]
    OPS["Demo Mode: operationsStore + tableStore\n(In-memory process store)"]
    SB["Production Mode: Supabase\nPostgreSQL + RLS + RPC + Auth + Realtime"]
    API["Next.js App Router\nServer Actions + Route Handlers + Zod"]
  end

  Q --> M --> AR --> CO --> TR
  LG --> OV & TB & OR & KDS & BL & INV
  Customer --> API
  Staff --> API
  API --> OPS
  API --> SB
```

---

## Key Features

### Customer Experience
- **Walk-in Seating & QR Entry (`/` and `/q/[token]`):** Pick party size, choose a matching available table, confirm seating, and generate a scoped table session (`safeUuid()` compatible on both HTTPS and plain HTTP LAN origins).
- **Editorial Mobile-First Menu (`/r/[restaurantSlug]/menu`):** Categories, search, dietary indicators, availability states, dish customization, ingredients, and declared allergens.
- **3D & AR Food Visualization (`/r/[restaurantSlug]/dish/[dishId]/3d`, `/ar`):** Powered by `@google/model-viewer` with lazy loading, camera controls, WebXR / Scene Viewer / Quick Look configuration, and honest fallback states when `.glb`/`.usdz` files are missing.
- **Cart & Server-Revalidated Checkout (`/cart`, `/checkout`):** Subtotal, CGST/SGST tax calculation, server-side price validation, and automatic **UPI / QR camera scanner** (`BarcodeDetector` + native photo capture fallback).
- **Order Confirmation & Live Tracking (`/order/[orderId]`, `/order/[orderId]/track`):** Auto-polls every 4 seconds so kitchen status transitions (`received → accepted → preparing → ready → served`) appear live.
- **In-Timeline Order Issue & Review Panel:** Guests can report problems (`Wrong item`, `Missing item`, `Taking too long`, `Food quality`, `Allergy / note`, `Other`) right below the tracking timeline and receive live status updates (`Sent to restaurant → Team is resolving → Resolved`) plus staff resolution notes.

### Restaurant Admin & Operations
- **Authentication & Role-Based Access Control (`/login` + `proxy.ts`):** Protects `/admin`, every `/admin/*` route, and every admin Server Action. Supports **Supabase Auth + `restaurant_memberships`** when configured, and salted `scrypt` + HMAC-SHA256 signed `HttpOnly` cookies in local/demo mode.
- **Unified Live Sync:** Customer orders, KOT tickets, table bills, invoices, notifications, and guest issue reports flow through one shared backend store with 4-second live auto-refresh across Overview, Orders, KDS, Tables, and Billing.
- **Kitchen Display System (`/admin/kitchen`):** `NEW`, `PREPARING`, and `READY` columns with live elapsed timer, item-ready checkboxes, and audible chime on new incoming tickets.
- **Billing & Invoices (`/admin/billing`):** Itemised bills, discounts, additional charges, GST recalculation, duplicate-settlement prevention, printable invoice preview, and **auto-opening UPI / QR camera scanner** that extracts transaction references while requiring explicit staff confirmation.
- **Tables & QR Management (`/admin/tables`, `/admin/qr-management`):** Floor plan, open/close/move/merge sessions, mark cleaned, add/edit tables, and QR code management.
- **Inventory, AI Insights & Reports (`/admin/inventory`, `/admin/ai-insights`, `/admin/reports`):** Stock levels, low-stock/expiry alerts, demand forecasts, waste records, dish trends, and CSV exports.

---

## Route Map

| Area | Routes | Access |
|---|---|---|
| **Customer** | `/`, `/q/[token]`, `/r/[restaurantSlug]/menu`, `/r/[restaurantSlug]/dish/[dishId]`, `/.../3d`, `/.../ar`, `/r/[restaurantSlug]/cart`, `/r/[restaurantSlug]/checkout`, `/r/[restaurantSlug]/order/[orderId]`, `/r/[restaurantSlug]/order/[orderId]/track` | Public (order/table scoped) |
| **Auth** | `/login` *(note: `/admin/login` redirects to `/login`)* | Public |
| **Admin** | `/admin`, `/admin/tables`, `/admin/orders`, `/admin/menu`, `/admin/kitchen`, `/admin/billing`, `/admin/inventory`, `/admin/ai-insights`, `/admin/customers`, `/admin/reports`, `/admin/qr-management`, `/admin/settings` | Staff Auth + RBAC |
| **Public APIs** | `/api/health`, `/api/public/qr/resolve`, `/api/public/session`, `/api/public/restaurants/[slug]/menu`, `/api/public/orders`, `/api/public/orders/track/[trackingToken]`, `/api/public/models/status` | Public (Zod-validated) |
| **Demo Sync APIs** | `/api/demo/orders/[orderId]`, `/api/demo/orders/[orderId]/issues` | Demo mode |
| **Auth APIs** | `/api/auth/staff/login`, `/api/auth/staff/logout` | Public / Session |
| **Admin APIs** | `/api/admin/dashboard`, `/api/admin/tables`, `/api/admin/orders`, `/api/admin/orders/[id]/status`, `/api/admin/kitchen/kots`, `/api/admin/kitchen/kots/[id]/status`, `/api/admin/menu/items`, `/api/admin/invoices`, `/api/admin/payments`, `/api/admin/inventory/ingredients`, `/api/admin/inventory/movements`, `/api/admin/ai-insights`, `/api/admin/customers`, `/api/admin/qr-tokens`, `/api/admin/qr-tokens/[id]/revoke`, `/api/admin/reports/daily`, `/api/admin/settings` | Staff Auth + RBAC (`requireStaffPermission`) |

---

## Staff Roles & Demo Account Access Matrix

Demo accounts use **salted `scrypt` password hashes** in `lib/staff-auth.ts` (no plaintext passwords are committed to source code or shipped in client JS). For production, create real accounts in **Supabase Auth** and assign roles via `restaurant_memberships`.

| Role | Name | Demo Email | Default Landing | Permitted Modules |
|---|---|---|---|---|
| **Owner** | Meera Kapoor | `owner@saffronclay.demo` | `/admin` | All 12 modules (full read/write) |
| **Manager** | Dev Malhotra | `manager@saffronclay.demo` | `/admin` | All operational modules (`settings:read` only) |
| **Kitchen Staff** | Tomas D'Souza | `kitchen@saffronclay.demo` | `/admin/kitchen` | Overview, Orders, Menu, Kitchen Display, Inventory |
| **Cashier** | Asha Iyer | `cashier@saffronclay.demo` | `/admin/billing` | Overview, Tables, Orders, Menu, Billing, Customers, Reports |
| **Waiter** | Nikhil Verma | `waiter@saffronclay.demo` | `/admin/tables` | Overview, Tables, Orders, Menu, Kitchen Display |

> **Security:** Every restricted route is enforced server-side via `lib/staff-guard.tsx` (`guardAdminPage`), every admin mutation is enforced via `requireStaffAccess(permission)`, and the sidebar + global search hide unauthorized routes per role.

---

## Tech Stack

- **Framework:** Next.js `16.5.3` (App Router, Turbopack, Cache Components, Partial Prefetching)
- **UI & Styling:** React `19.3.1`, TypeScript `5`, Tailwind CSS `4.3.3`, Lucide Icons, `Fraunces` & `DM Sans` fonts
- **3D / AR & QR:** `@google/model-viewer` `4.4.0`, `qrcode`, `qrcode.react`, native `BarcodeDetector` + `getUserMedia` camera scanner
- **Data & Auth:** Supabase (`@supabase/supabase-js`, `@supabase/ssr`) PostgreSQL / Auth / Storage / Realtime, Zod `4.6.7`, SWR `2.5.1`, Resend `6.51.2`
- **Testing:** Vitest `5.1.2`
- **Package Manager:** `pnpm` `10.34.3`
- **Android Companion:** Native WebView APK (`com.dinezzy.smartrestaurant`, `v2.1.0`, `minSdkVersion 24`, `targetSdkVersion 34`, `CAMERA` permission, `onShowFileChooser`, persistent `CookieManager`, POSIX-packed offline fallback)

---

## Project Structure

```text
app/
  page.tsx                        # Customer walk-in seating entry
  login/page.tsx                  # Role-protected staff sign-in page
  q/[token]/page.tsx              # Table QR welcome & session validation
  r/[restaurantSlug]/             # Menu, dish, 3D/AR, cart, checkout, order, track
  admin/                          # Protected Admin/POS/KDS/Billing/Inventory/Settings
  api/                            # Public, Auth, Demo Sync, and Admin Route Handlers
components/
  seating/                        # Walk-in & QR party/table selection flow
  admin/                          # Admin workspaces, KDS, billing, QR scanner, issues
  order-issue-panel.tsx           # Customer in-timeline issue & review card
hooks/
  use-auto-refresh.ts             # 4s visibility-aware refresh for live sync
  use-order-updates.ts            # Live order status polling / subscription hook
lib/
  data/                           # repository.ts, table-store.ts, operations-store.ts
  staff-auth.ts                   # Scrypt hashing, HMAC HttpOnly cookie & Supabase Auth
  staff-guard.tsx                 # Server-side RBAC page guard
  supabase/                       # Client, server, and admin Supabase helpers
  env.ts, format.ts, auth.ts      # Env validation, INR/IST formatting, API RBAC
services/                         # Pure domain logic (RBAC, pricing, forecasting, etc.)
supabase/
  migrations/                     # 5 PostgreSQL migrations (schema, RPCs, RLS, tables)
  seed*.sql, verify_garden_table.sql
tests/unit/                       # 6 Vitest suites (23 passing tests)
public/downloads/                 # Prebuilt signed Android APK (v2.1.0)
android/                          # Native Android APK wrapper source (no keystores)
docs/                             # Architecture, DB schema, API & setup docs
proxy.ts                          # Next.js 16 edge redirect guard for /admin/*
```

---

## How to Run Locally

### Prerequisites
- Node.js `20+` (tested on Node `22.14.0`)
- `pnpm` `10.x`

### 1. Install Dependencies
```bash
pnpm install
```
*(On Windows PowerShell where `.ps1` shims may be restricted, use `pnpm.cmd` instead of `pnpm`.)*

### 2. Configure Environment (Optional for Demo Mode)
Copy `.env.example` to `.env.local`:
```bash
cp .env.example .env.local
```

| Variable | Required For | Notes |
|---|---|---|
| `NEXT_PUBLIC_SUPABASE_URL` | Live DB / Auth | Public Supabase project URL |
| `NEXT_PUBLIC_SUPABASE_ANON_KEY` | Live DB / Auth | Public anon / publishable key |
| `SUPABASE_SERVICE_ROLE_KEY` | Server-only RPCs | **Never expose to client or prefix with `NEXT_PUBLIC_`** |
| `RESEND_API_KEY` | Order Emails | Optional — queued in `email_outbox` if unset |
| `NEXT_PUBLIC_APP_URL` | QR URLs / links | e.g. `http://localhost:3000` or `https://v0-dinezzy.vercel.app` |
| `STAFF_SESSION_SECRET` | Demo Auth Sessions | Recommended 32+ random chars so sessions survive restarts |
| `MENU_DATA_SOURCE` | Switch to Supabase | Set to `backend` **only after** applying migrations & env vars |

### 3. Run Tests, Build, and Start
```bash
# Run unit, sync, pricing, security, and auth/RBAC tests (23 tests)
pnpm exec vitest run

# Run ESLint
pnpm run lint

# Build production bundle
pnpm run build

# Start production server (accessible on localhost and LAN)
pnpm exec next start -H 0.0.0.0 -p 3000

# Or run dev server with hot reload
pnpm run dev
```

Open:
- Customer App: http://localhost:3000/
- Sample QR Table: http://localhost:3000/q/demo-table-12
- Customer Menu: http://localhost:3000/r/saffron-and-clay/menu
- Staff Login: http://localhost:3000/login
- Admin Dashboard: http://localhost:3000/admin *(redirects to `/login` when signed out)*
- Health Check: http://localhost:3000/api/health

---

## Connecting Persistent Supabase PostgreSQL

Apply the SQL migrations in order inside your Supabase SQL Editor or CLI:
1. `supabase/migrations/20261229000001_initial_schema.sql` — 40 normalized tables, UUID PKs, `NUMERIC(12,2)`, UTC `TIMESTAMPTZ`, RLS enabled
2. `supabase/migrations/20261229000002_transactions_and_workflows.sql` — Atomic `FOR UPDATE` RPCs (`place_order_atomic`, `settle_invoice_payment_atomic`, stock ledger/reservation RPCs) & Realtime publication
3. `supabase/migrations/20261229000003_model_asset_metadata.sql` — 3D/AR calibration metadata (`is_3d_enabled`, `physical_width_m`, `asset_version`)
4. `supabase/migrations/20261230000000_table_sessions.sql` — Row-locked `allocate_table` RPC for walk-in/QR seating
5. `supabase/migrations/20261230000001_ingredient_consumption_summaries.sql` — Forecasting & consumption summaries
6. `supabase/migrations/20261230000002_dinezzy_live_sync.sql` — Live cross-device `dinezzy_live_orders`, `dinezzy_live_order_issues`, `dinezzy_live_invoices`, `dinezzy_live_counters`, `dinezzy_next_seq`, and Realtime publication (already applied to `eabuffbyrrurrtclgxuw`)
7. Optionally run `supabase/seed_garden_table_demo.sql` (**The Garden Table** idempotent demo dataset) and verify with `supabase/verify_garden_table.sql`.

Once migrations and `.env.local` are configured, set `MENU_DATA_SOURCE=backend` and redeploy.

---

## Android Companion APK (v2.1.0)

- **Direct Download (Vercel HTTPS):** https://v0-dinezzy.vercel.app/downloads/dinezzy-app-v2.1.apk
- **Direct Download (Local File):** `public/downloads/dinezzy-app-v2.1.apk`
- **Details:** `com.dinezzy.smartrestaurant` · `versionCode 4` · `versionName 2.1.0` · `minSdkVersion 24` · `targetSdkVersion 34` · `v1 + v2 + v3` signed (`25.3 KB`) · persistent keystore *(not committed)* · runtime `CAMERA` permission + native file chooser + persistent `CookieManager` + POSIX-packed offline fallback.
- **Note:** On first launch you can switch between your local Wi-Fi URL or the live HTTPS deployment (`https://v0-dinezzy.vercel.app/`) via the app's server connection dialog.

---

## Security & Engineering Guarantees

- Service-role credentials stay strictly server-side (`import "server-only"`).
- All external inputs are validated with **Zod**.
- All menu prices, options, discounts, and GST totals are recalculated **server-side** in integer minor units (paise).
- Staff dashboard routes and Server Actions verify authentication and role permissions on the server.
- No fake online payment gateway success — UPI/QR scans extract references for reconciliation and still require explicit confirmation.
- No fake 3D/AR assets — interactive 3D/AR controls render only when verified model files exist.

---

## Current Status & Honest Limitations

- **Demo Mode on Vercel / Local:** Without Supabase credentials in environment variables, demo state (`tableStore` and `operationsStore`) lives in server process memory. On a single local server it syncs instantaneously across all tabs/devices; on serverless Vercel instances, cold starts or separate instances do **not** share process memory until Supabase is connected (`MENU_DATA_SOURCE=backend`).
- **Live Camera QR Scanning:** Mobile browsers allow `getUserMedia` only on **HTTPS** (like `https://v0-dinezzy.vercel.app/`) or `localhost`. On plain HTTP LAN URLs, the scanner automatically falls back to **Capture / Upload QR Photo** and manual reference input.
- **3D/AR Assets:** Candidate Tripo `.glb`/`.usdz` models (`paneer-tikka.glb`, `margherita-pizza.glb`, `brownie-vanilla-ice-cream.glb`) are not yet bundled; 3D/AR controls stay safely disabled until real assets are uploaded.

---

## Companion Tools (`tools/`)

Real standalone restaurant utilities alongside the Next.js/TypeScript core:

| Tool | Language | Purpose | Quick Test |
|---|---|---|---|
| [`tools/ai-forecasting/`](tools/ai-forecasting/) | **Python** | EWMA + clamped-trend inventory demand forecasting & Supabase REST analytics | `python -m unittest discover -s tools/ai-forecasting -v` |
| [`tools/realtime-monitor/`](tools/realtime-monitor/) | **Go** | `/api/health` latency probe (`min`/`avg`/`p50`/`max`) & live Supabase KOT queue monitor | `go test -v ./...` |
| [`tools/pos-printer-bridge/`](tools/pos-printer-bridge/) | **C#** | Windows/cross-platform ESC/POS thermal receipt & KOT printer bridge (`TCP:9100`) | `dotnet run -- --mode kot` |
| [`tools/billing-core/`](tools/billing-core/) | **C / C++** | Integer-paise CGST/SGST/discount billing library & CLI with FNV-1a checksum | `make test` |

---

## Additional Documentation

- [System Architecture](docs/SYSTEM_ARCHITECTURE.md)
- [Database Schema](docs/DATABASE_SCHEMA.md)
- [Database Mapping](docs/DATABASE_MAPPING.md)
- [API Contracts](docs/API_CONTRACTS.md)
- [Supabase Setup Audit](docs/SUPABASE_SETUP_AUDIT.md)
- [Demo Data Catalog](docs/DEMO_DATA_CATALOG.md)
