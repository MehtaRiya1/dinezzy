import tempfile
import unittest
from pathlib import Path

from forecast import (
    IngredientSeries,
    compute_clamped_trend_ratio,
    compute_ewma,
    forecast_ingredient,
    load_series_from_csv,
    rank_recommendations,
)


class ForecastingEngineTests(unittest.TestCase):
    def test_ewma_weights_recent_observations(self) -> None:
        self.assertEqual(compute_ewma([]), 0.0)
        flat = compute_ewma([2.0, 2.0, 2.0, 2.0])
        rising = compute_ewma([1.0, 1.0, 1.0, 5.0])
        self.assertEqual(flat, 2.0)
        self.assertGreater(rising, flat)

    def test_trend_ratio_clamps_extremes(self) -> None:
        self.assertEqual(compute_clamped_trend_ratio([1.0, 2.0]), 0.0)
        self.assertEqual(compute_clamped_trend_ratio([1.0, 1.0, 100.0, 100.0], clamp=0.30), 0.30)
        self.assertEqual(compute_clamped_trend_ratio([100.0, 100.0, 1.0, 1.0], clamp=0.30), -0.30)

    def test_critical_risk_when_available_drops_below_two_days(self) -> None:
        item = IngredientSeries(
            ingredient_id="ing_cashew",
            name="Cashew",
            unit="kg",
            current_stock=0.4,
            reserved_stock=0.2,
            min_threshold=1.0,
            daily_consumption=[0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5],
        )
        rec = forecast_ingredient(item)
        self.assertEqual(rec.risk_level, "critical")
        self.assertGreater(rec.suggested_replenishment_7d, 3.0)
        self.assertEqual(rec.confidence, "medium")

    def test_healthy_stock_returns_low_risk_and_zero_order(self) -> None:
        item = IngredientSeries(
            ingredient_id="ing_salt",
            name="Salt",
            unit="kg",
            current_stock=20.0,
            reserved_stock=0.0,
            min_threshold=2.0,
            daily_consumption=[0.2] * 14,
        )
        rec = forecast_ingredient(item)
        self.assertEqual(rec.risk_level, "low")
        self.assertEqual(rec.suggested_replenishment_7d, 0.0)
        self.assertEqual(rec.confidence, "high")

    def test_csv_loader_and_ranking(self) -> None:
        csv_text = (
            "ingredient_id,name,unit,current_stock,reserved_stock,min_threshold,daily_consumption,is_simulated_demo\n"
            "a,Basmati,kg,25,1,5,2.0|2.0|2.0|2.0,true\n"
            "b,Paneer,kg,1.0,0.4,2,0.8|0.9|1.0|1.1,true\n"
        )
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "stock.csv"
            path.write_text(csv_text, encoding="utf-8")
            items = load_series_from_csv(path)
        recs = rank_recommendations(forecast_ingredient(i) for i in items)
        self.assertEqual(recs[0].name, "Paneer")
        self.assertTrue(recs[0].is_simulated_demo)


if __name__ == "__main__":
    unittest.main()
