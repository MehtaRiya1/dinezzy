package main

import (
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"testing"
	"time"
)

func TestSummarizeQueue(t *testing.T) {
	orders := []LiveOrder{
		{ID: "1", Status: "new", Total: 36000},
		{ID: "2", Status: "accepted", Total: 24000},
		{ID: "3", Status: "preparing", Total: 15000},
		{ID: "4", Status: "ready", Total: 10000},
		{ID: "5", Status: "served", Total: 5000},
		{ID: "6", Status: "cancelled", Total: 99000},
	}
	sum := SummarizeQueue(orders)
	if sum.Total != 6 {
		t.Fatalf("expected total=6, got %d", sum.Total)
	}
	if sum.OpenKitchen != 4 {
		t.Fatalf("expected openKitchen=4, got %d", sum.OpenKitchen)
	}
	if sum.RevenueINR != 900.0 {
		t.Fatalf("expected revenue=900.0, got %.2f", sum.RevenueINR)
	}
}

func TestComputeLatencyStats(t *testing.T) {
	stats := ComputeLatencyStats([]time.Duration{
		10 * time.Millisecond,
		30 * time.Millisecond,
		20 * time.Millisecond,
	})
	if stats.Samples != 3 || stats.MinMs != 10 || stats.P50Ms != 20 || stats.MaxMs != 30 {
		t.Fatalf("unexpected latency stats: %+v", stats)
	}
}

func TestProbeHealthAndFetchQueue(t *testing.T) {
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		switch r.URL.Path {
		case "/api/health":
			_ = json.NewEncoder(w).Encode(map[string]any{
				"success": true,
				"data": map[string]any{
					"status":             "ok",
					"service":            "smart-restaurant-ecosystem",
					"timezone":           "Asia/Kolkata",
					"supabaseConfigured": true,
				},
			})
		case "/rest/v1/dinezzy_live_orders":
			_ = json.NewEncoder(w).Encode([]LiveOrder{
				{ID: "ord_1", Status: "preparing", Total: 42000},
			})
		default:
			http.NotFound(w, r)
		}
	}))
	defer srv.Close()

	h, _, err := ProbeHealth(srv.Client(), srv.URL)
	if err != nil {
		t.Fatalf("ProbeHealth failed: %v", err)
	}
	if h.Data.Status != "ok" {
		t.Fatalf("expected ok, got %q", h.Data.Status)
	}
	q, err := FetchQueue(srv.Client(), srv.URL, "public-key")
	if err != nil {
		t.Fatalf("FetchQueue failed: %v", err)
	}
	if q.OpenKitchen != 1 || q.RevenueINR != 420.0 {
		t.Fatalf("unexpected queue summary: %+v", q)
	}
}

func TestEvaluateAlertsAndPrometheusMetrics(t *testing.T) {
	stats := LatencyStats{Samples: 3, MinMs: 500, AvgMs: 950, P50Ms: 900, MaxMs: 1400}
	queue := &QueueSummary{
		Total:       15,
		OpenKitchen: 14,
		ByStatus:    map[string]int{"new": 6, "preparing": 8},
		RevenueINR:  4520.50,
	}
	alerts := EvaluateAlerts(stats, queue, DefaultAlertPolicy())
	if len(alerts) != 3 {
		t.Fatalf("expected 3 alerts, got %d: %+v", len(alerts), alerts)
	}
	prom := FormatPrometheusMetrics(stats, queue, true)
	if len(prom) < 100 {
		t.Fatalf("unexpected empty prometheus output: %q", prom)
	}
}
