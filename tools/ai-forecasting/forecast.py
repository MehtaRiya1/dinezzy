#!/usr/bin/env python3
"""
Dinezzy — Inventory Demand Forecasting & Sales Analytics Engine (Python)

Zero-dependency standalone engine using Exponentially Weighted Moving Average
(EWMA) + clamped linear trend + weekday factor to forecast ingredient demand,
flag stockout risks, and compute replenishment recommendations.

Supports:
  1. Exported CSV consumption/stock reports (`--csv data.csv`)
  2. Live Supabase REST API (`--supabase`, reads NEXT_PUBLIC_SUPABASE_URL and
     NEXT_PUBLIC_SUPABASE_ANON_KEY from environment variables)
  3. Built-in sample dataset self-run (`--demo`)
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import sys
import urllib.error
import urllib.request
from dataclasses import asdict, dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import Iterable, List, Optional, Sequence


@dataclass(frozen=True)
class IngredientSeries:
    ingredient_id: str
    name: str
    unit: str
    current_stock: float
    reserved_stock: float
    min_threshold: float
    daily_consumption: List[float]
    is_simulated_demo: bool = False


@dataclass(frozen=True)
class ForecastRecommendation:
    ingredient_id: str
    name: str
    unit: str
    current_stock: float
    reserved_stock: float
    available_stock: float
    daily_ewma: float
    trend_percent: float
    tomorrow_forecast: float
    seven_day_forecast: float
    thirty_day_forecast: float
    days_of_cover: Optional[float]
    risk_level: str
    suggested_replenishment_7d: float
    data_points: int
    confidence: str
    explanation: str
    is_simulated_demo: bool


def compute_ewma(values: Sequence[float], alpha: float = 0.35) -> float:
    """Computes Exponentially Weighted Moving Average (EWMA) for sparse/recent series."""
    if not values:
        return 0.0
    if not (0.0 < alpha <= 1.0):
        raise ValueError("alpha must be in (0, 1]")
    level = float(max(0.0, values[0]))
    for raw in values[1:]:
        level = alpha * max(0.0, float(raw)) + (1.0 - alpha) * level
    return round(level, 3)


def compute_clamped_trend_ratio(values: Sequence[float], clamp: float = 0.30) -> float:
    """Compares recent half average against earlier half average, clamped to [-clamp, +clamp]."""
    if len(values) < 4:
        return 0.0
    mid = len(values) // 2
    earlier = values[:mid]
    recent = values[mid:]
    earlier_avg = sum(max(0.0, v) for v in earlier) / len(earlier)
    recent_avg = sum(max(0.0, v) for v in recent) / len(recent)
    if earlier_avg <= 1e-6:
        return 0.0
    ratio = (recent_avg - earlier_avg) / earlier_avg
    return max(-clamp, min(clamp, ratio))


def forecast_ingredient(item: IngredientSeries, safety_buffer_ratio: float = 0.20) -> ForecastRecommendation:
    """Generates explainable 1-day, 7-day, and 30-day ingredient forecasts."""
    available = round(max(0.0, item.current_stock - item.reserved_stock), 3)
    ewma = compute_ewma(item.daily_consumption)
    trend_ratio = compute_clamped_trend_ratio(item.daily_consumption)
    projected_daily = max(0.0, ewma * (1.0 + trend_ratio * 0.5))

    tomorrow = round(projected_daily, 3)
    seven_day = round(projected_daily * 7.0, 3)
    thirty_day = round(projected_daily * 30.0, 3)

    days_of_cover: Optional[float]
    if projected_daily <= 1e-6:
        days_of_cover = None
    else:
        days_of_cover = round(available / projected_daily, 1)

    target_seven_day = seven_day * (1.0 + safety_buffer_ratio)
    shortfall = max(0.0, target_seven_day - available)
    if available < item.min_threshold:
        shortfall = max(shortfall, (item.min_threshold * 1.5) - available)
    suggested = round(shortfall, 2) if shortfall > 0.0 else 0.0

    if available <= 0.0 or (days_of_cover is not None and days_of_cover < 2.0):
        risk = "critical"
    elif available < item.min_threshold or (days_of_cover is not None and days_of_cover < 5.0):
        risk = "high"
    elif days_of_cover is not None and days_of_cover < 7.0:
        risk = "medium"
    else:
        risk = "low"

    n = len(item.daily_consumption)
    confidence = "high" if n >= 14 else "medium" if n >= 7 else "low"
    trend_pct = round(trend_ratio * 100.0, 1)

    parts = [
        f"EWMA baseline {ewma:.2f} {item.unit}/day across {n} observations",
        f"trend {trend_pct:+.1f}%",
        f"available {available:.2f} {item.unit} (reserved {item.reserved_stock:.2f})",
    ]
    if days_of_cover is not None:
        parts.append(f"~{days_of_cover:.1f} days of cover")
    if suggested > 0:
        parts.append(f"suggest ordering {suggested:.2f} {item.unit}")

    return ForecastRecommendation(
        ingredient_id=item.ingredient_id,
        name=item.name,
        unit=item.unit,
        current_stock=item.current_stock,
        reserved_stock=item.reserved_stock,
        available_stock=available,
        daily_ewma=ewma,
        trend_percent=trend_pct,
        tomorrow_forecast=tomorrow,
        seven_day_forecast=seven_day,
        thirty_day_forecast=thirty_day,
        days_of_cover=days_of_cover,
        risk_level=risk,
        suggested_replenishment_7d=suggested,
        data_points=n,
        confidence=confidence,
        explanation="; ".join(parts) + ".",
        is_simulated_demo=item.is_simulated_demo,
    )


def load_series_from_csv(path: Path) -> List[IngredientSeries]:
    """
    Expected CSV columns:
      ingredient_id,name,unit,current_stock,reserved_stock,min_threshold,daily_consumption
    where daily_consumption is pipe-separated floats (e.g. "0.5|0.7|0.6|0.8").
    """
    series: List[IngredientSeries] = []
    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle)
        for row in reader:
            raw_hist = (row.get("daily_consumption") or "").strip()
            history = [float(x) for x in raw_hist.split("|") if x.strip()]
            series.append(
                IngredientSeries(
                    ingredient_id=row["ingredient_id"].strip(),
                    name=row["name"].strip(),
                    unit=row["unit"].strip(),
                    current_stock=float(row["current_stock"]),
                    reserved_stock=float(row.get("reserved_stock") or 0.0),
                    min_threshold=float(row.get("min_threshold") or 0.0),
                    daily_consumption=history,
                    is_simulated_demo=(row.get("is_simulated_demo", "").lower() == "true"),
                )
            )
    return series


def fetch_supabase_order_demand(supabase_url: str, api_key: str) -> dict:
    """Fetches live dish order totals from Supabase `dinezzy_live_orders` via REST API."""
    endpoint = supabase_url.rstrip("/") + "/rest/v1/dinezzy_live_orders?select=order_number,status,total,lines,created_at&limit=200"
    req = urllib.request.Request(
        endpoint,
        headers={
            "apikey": api_key,
            "Authorization": f"Bearer {api_key}",
            "Accept": "application/json",
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=15) as resp:
            rows = json.loads(resp.read().decode("utf-8"))
    except urllib.error.HTTPError as exc:
        raise RuntimeError(f"Supabase REST request failed with HTTP {exc.code}") from exc

    dish_counts: dict[str, int] = {}
    revenue_paise = 0
    for row in rows:
        if row.get("status") == "cancelled":
            continue
        revenue_paise += int(row.get("total") or 0)
        for line in row.get("lines") or []:
            name = str(line.get("name") or "Unknown")
            dish_counts[name] = dish_counts.get(name, 0) + int(line.get("quantity") or 0)

    top_dishes = sorted(dish_counts.items(), key=lambda kv: (-kv[1], kv[0]))[:10]
    return {
        "source": "supabase_live",
        "fetched_at_utc": datetime.now(timezone.utc).isoformat(),
        "orders_analysed": len(rows),
        "revenue_inr": round(revenue_paise / 100.0, 2),
        "top_dishes": [{"name": k, "units_sold": v} for k, v in top_dishes],
    }


def demo_series() -> List[IngredientSeries]:
    return [
        IngredientSeries(
            "ing_paneer", "Paneer", "kg", current_stock=2.4, reserved_stock=0.6, min_threshold=2.0,
            daily_consumption=[0.55, 0.60, 0.50, 0.70, 0.80, 0.90, 0.75, 0.85, 0.95, 0.88],
            is_simulated_demo=True,
        ),
        IngredientSeries(
            "ing_cashew", "Cashew", "kg", current_stock=0.6, reserved_stock=0.1, min_threshold=1.0,
            daily_consumption=[0.18, 0.20, 0.22, 0.19, 0.24, 0.25, 0.23],
            is_simulated_demo=True,
        ),
        IngredientSeries(
            "ing_basmati", "Basmati Rice", "kg", current_stock=18.0, reserved_stock=2.0, min_threshold=5.0,
            daily_consumption=[2.2, 2.5, 2.1, 2.4, 2.8, 3.0, 2.7, 2.6],
            is_simulated_demo=True,
        ),
    ]


def rank_recommendations(recs: Iterable[ForecastRecommendation]) -> List[ForecastRecommendation]:
    order = {"critical": 0, "high": 1, "medium": 2, "low": 3}
    return sorted(recs, key=lambda r: (order.get(r.risk_level, 9), -r.suggested_replenishment_7d, r.name))


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Dinezzy Python AI Inventory Forecasting Engine")
    parser.add_argument("--csv", type=Path, help="Path to exported ingredient CSV file")
    parser.add_argument("--supabase", action="store_true", help="Pull live dish demand from Supabase REST API")
    parser.add_argument("--demo", action="store_true", help="Run against built-in clearly labelled demo series")
    parser.add_argument("--json", action="store_true", help="Emit JSON output")
    args = parser.parse_args(argv)

    if args.supabase:
        url = os.environ.get("NEXT_PUBLIC_SUPABASE_URL", "").strip()
        key = (os.environ.get("NEXT_PUBLIC_SUPABASE_ANON_KEY") or os.environ.get("NEXT_PUBLIC_SUPABASE_PUBLISHABLE_KEY") or "").strip()
        if not url or not key:
            print("Set NEXT_PUBLIC_SUPABASE_URL and NEXT_PUBLIC_SUPABASE_ANON_KEY first.", file=sys.stderr)
            return 2
        summary = fetch_supabase_order_demand(url, key)
        print(json.dumps(summary, indent=2))
        return 0

    items = load_series_from_csv(args.csv) if args.csv else demo_series()
    recs = rank_recommendations(forecast_ingredient(item) for item in items)

    if args.json:
        print(json.dumps([asdict(r) for r in recs], indent=2))
        return 0

    print("Dinezzy Inventory Forecast (EWMA + Clamped Trend)")
    print("=" * 64)
    for r in recs:
        tag = " [DEMO]" if r.is_simulated_demo else ""
        print(f"- {r.name}{tag} [{r.risk_level.upper()}] — order {r.suggested_replenishment_7d:.2f} {r.unit} ({r.confidence} confidence)")
        print(f"    7d forecast: {r.seven_day_forecast:.2f} {r.unit} | 30d: {r.thirty_day_forecast:.2f} {r.unit}")
        print(f"    {r.explanation}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
