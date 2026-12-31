-- Live cross-device persistence tables for Dinezzy (Customer <-> Admin <-> KDS <-> Billing <-> Reviews)
-- Applied to Supabase project `eabuffbyrrurrtclgxuw` (ap-south-1 Mumbai).
-- Enabled in Supabase Realtime so every phone, laptop, tablet, and Vercel lambda stays in sync.

create table if not exists public.dinezzy_live_orders (
  id text primary key,
  order_number text not null unique,
  kot_number text not null,
  table_label text not null,
  customer_name text not null default 'Guest',
  lines jsonb not null default '[]'::jsonb,
  subtotal integer not null default 0 check (subtotal >= 0),
  taxes jsonb not null default '[]'::jsonb,
  total integer not null default 0 check (total >= 0),
  status text not null default 'new'
    check (status in ('new', 'accepted', 'preparing', 'ready', 'served', 'completed', 'cancelled')),
  payment_status text not null default 'unpaid'
    check (payment_status in ('unpaid', 'pending-verification', 'paid', 'refunded')),
  payment_method text not null default 'pay-at-counter',
  history jsonb not null default '[]'::jsonb,
  note text,
  created_at timestamptz not null default timezone('utc', now()),
  updated_at timestamptz not null default timezone('utc', now())
);

create index if not exists idx_dinezzy_live_orders_created on public.dinezzy_live_orders (created_at desc);
create index if not exists idx_dinezzy_live_orders_status on public.dinezzy_live_orders (status);

create table if not exists public.dinezzy_live_order_issues (
  id text primary key,
  order_id text not null,
  order_number text not null,
  table_label text not null,
  customer_name text not null default 'Guest',
  category text not null
    check (category in ('wrong-item', 'missing-item', 'delay', 'quality', 'allergy', 'other')),
  message text not null check (char_length(message) between 3 and 500),
  status text not null default 'open'
    check (status in ('open', 'in-progress', 'resolved')),
  resolution_note text,
  resolved_by text,
  created_at timestamptz not null default timezone('utc', now()),
  updated_at timestamptz not null default timezone('utc', now())
);

create index if not exists idx_dinezzy_live_issues_order on public.dinezzy_live_order_issues (order_id, created_at desc);

create table if not exists public.dinezzy_live_invoices (
  id text primary key,
  invoice_number text not null unique,
  table_label text not null,
  total integer not null default 0 check (total >= 0),
  payment_method text not null,
  status text not null default 'paid' check (status in ('paid', 'unpaid', 'void')),
  issued_at timestamptz not null default timezone('utc', now())
);

create index if not exists idx_dinezzy_live_invoices_issued on public.dinezzy_live_invoices (issued_at desc);

create table if not exists public.dinezzy_live_counters (
  name text primary key,
  value integer not null
);

insert into public.dinezzy_live_counters (name, value)
values ('order_seq', 1049), ('kot_seq', 232), ('invoice_seq', 415)
on conflict (name) do nothing;

alter table public.dinezzy_live_orders enable row level security;
alter table public.dinezzy_live_order_issues enable row level security;
alter table public.dinezzy_live_invoices enable row level security;
alter table public.dinezzy_live_counters enable row level security;

grant usage on schema public to anon, authenticated;
grant select, insert, update on public.dinezzy_live_orders to anon, authenticated;
grant select, insert, update on public.dinezzy_live_order_issues to anon, authenticated;
grant select, insert, update on public.dinezzy_live_invoices to anon, authenticated;
grant select, update on public.dinezzy_live_counters to anon, authenticated;

-- Demo operational policies (tighten to service_role + Supabase Auth before commercial launch)
drop policy if exists "dinezzy_live_orders_all" on public.dinezzy_live_orders;
create policy "dinezzy_live_orders_all" on public.dinezzy_live_orders
  for all to anon, authenticated using (true) with check (true);

drop policy if exists "dinezzy_live_issues_all" on public.dinezzy_live_order_issues;
create policy "dinezzy_live_issues_all" on public.dinezzy_live_order_issues
  for all to anon, authenticated using (true) with check (true);

drop policy if exists "dinezzy_live_invoices_all" on public.dinezzy_live_invoices;
create policy "dinezzy_live_invoices_all" on public.dinezzy_live_invoices
  for all to anon, authenticated using (true) with check (true);

drop policy if exists "dinezzy_live_counters_all" on public.dinezzy_live_counters;
create policy "dinezzy_live_counters_all" on public.dinezzy_live_counters
  for all to anon, authenticated using (true) with check (true);

create or replace function public.dinezzy_next_seq(p_name text)
returns integer
language plpgsql
security invoker
set search_path = public
as $$
declare
  v_val integer;
begin
  update public.dinezzy_live_counters
  set value = value + 1
  where name = p_name
  returning value - 1 into v_val;
  return coalesce(v_val, 1100);
end;
$$;

grant execute on function public.dinezzy_next_seq(text) to anon, authenticated;

do $$
begin
  if exists (select 1 from pg_publication where pubname = 'supabase_realtime') then
    if not exists (select 1 from pg_publication_tables where pubname = 'supabase_realtime' and schemaname = 'public' and tablename = 'dinezzy_live_orders') then
      alter publication supabase_realtime add table public.dinezzy_live_orders;
    end if;
    if not exists (select 1 from pg_publication_tables where pubname = 'supabase_realtime' and schemaname = 'public' and tablename = 'dinezzy_live_order_issues') then
      alter publication supabase_realtime add table public.dinezzy_live_order_issues;
    end if;
  end if;
end $$;
