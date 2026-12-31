package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"net/http"
	"sort"
	"strings"
	"time"
)

// Alert represents an operational threshold breach detected by the monitor.
type Alert struct {
	Severity string `json:"severity"`
	Code     string `json:"code"`
	Message  string `json:"message"`
}

// AlertPolicy defines latency and kitchen-queue alert thresholds.
type AlertPolicy struct {
	MaxAvgLatencyMs float64
	MaxOpenKitchen  int
	MaxNewOrders    int
}

func DefaultAlertPolicy() AlertPolicy {
	return AlertPolicy{
		MaxAvgLatencyMs: 800.0,
		MaxOpenKitchen:  12,
		MaxNewOrders:    5,
	}
}

func EvaluateAlerts(stats LatencyStats, queue *QueueSummary, policy AlertPolicy) []Alert {
	var alerts []Alert
	if stats.Samples > 0 && stats.AvgMs > policy.MaxAvgLatencyMs {
		alerts = append(alerts, Alert{
			Severity: "warning",
			Code:     "HIGH_LATENCY",
			Message:  fmt.Sprintf("Health check avg latency %.1fms exceeds %.1fms threshold", stats.AvgMs, policy.MaxAvgLatencyMs),
		})
	}
	if queue != nil {
		if queue.OpenKitchen > policy.MaxOpenKitchen {
			alerts = append(alerts, Alert{
				Severity: "critical",
				Code:     "KDS_BACKLOG",
				Message:  fmt.Sprintf("Open kitchen queue (%d) exceeds limit (%d)", queue.OpenKitchen, policy.MaxOpenKitchen),
			})
		}
		if queue.ByStatus["new"] > policy.MaxNewOrders {
			alerts = append(alerts, Alert{
				Severity: "warning",
				Code:     "UNACCEPTED_ORDERS",
				Message:  fmt.Sprintf("%d new orders awaiting staff acceptance", queue.ByStatus["new"]),
			})
		}
	}
	return alerts
}

// FormatPrometheusMetrics renders Prometheus exposition text for scraping.
func FormatPrometheusMetrics(stats LatencyStats, queue *QueueSummary, healthy bool) string {
	var b strings.Builder
	up := 0
	if healthy {
		up = 1
	}
	b.WriteString("# HELP dinezzy_up Whether the Dinezzy /api/health endpoint returned ok.\n")
	b.WriteString("# TYPE dinezzy_up gauge\n")
	fmt.Fprintf(&b, "dinezzy_up %d\n", up)
	b.WriteString("# HELP dinezzy_health_latency_avg_ms Average health check latency in milliseconds.\n")
	b.WriteString("# TYPE dinezzy_health_latency_avg_ms gauge\n")
	fmt.Fprintf(&b, "dinezzy_health_latency_avg_ms %.3f\n", stats.AvgMs)
	fmt.Fprintf(&b, "dinezzy_health_latency_p50_ms %.3f\n", stats.P50Ms)
	fmt.Fprintf(&b, "dinezzy_health_latency_max_ms %.3f\n", stats.MaxMs)

	if queue != nil {
		b.WriteString("# HELP dinezzy_orders_total Total live orders observed.\n")
		b.WriteString("# TYPE dinezzy_orders_total gauge\n")
		fmt.Fprintf(&b, "dinezzy_orders_total %d\n", queue.Total)
		fmt.Fprintf(&b, "dinezzy_orders_open_kitchen %d\n", queue.OpenKitchen)
		fmt.Fprintf(&b, "dinezzy_revenue_inr %.2f\n", queue.RevenueINR)

		keys := make([]string, 0, len(queue.ByStatus))
		for k := range queue.ByStatus {
			keys = append(keys, k)
		}
		sort.Strings(keys)
		for _, k := range keys {
			fmt.Fprintf(&b, "dinezzy_orders_by_status{status=\"%s\"} %d\n", k, queue.ByStatus[k])
		}
	}
	return b.String()
}

// SendWebhookAlerts posts alert payloads as JSON to a configured Slack/Discord/HTTP webhook.
func SendWebhookAlerts(client *http.Client, webhookURL string, alerts []Alert) error {
	if webhookURL == "" || len(alerts) == 0 {
		return nil
	}
	payload := map[string]any{
		"service":   "dinezzy-realtime-monitor",
		"timestamp": time.Now().UTC().Format(time.RFC3339),
		"alerts":    alerts,
	}
	body, err := json.Marshal(payload)
	if err != nil {
		return err
	}
	resp, err := client.Post(webhookURL, "application/json", bytes.NewReader(body))
	if err != nil {
		return err
	}
	defer resp.Body.Close()
	if resp.StatusCode >= 300 {
		return fmt.Errorf("webhook returned HTTP %d", resp.StatusCode)
	}
	return nil
}
