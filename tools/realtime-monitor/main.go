package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"net/http"
	"os"
	"sort"
	"strings"
	"time"
)

// HealthResponse mirrors Dinezzy's GET /api/health payload.
type HealthResponse struct {
	Success bool `json:"success"`
	Data    struct {
		Status             string `json:"status"`
		Service            string `json:"service"`
		Timezone           string `json:"timezone"`
		SupabaseConfigured bool   `json:"supabaseConfigured"`
		TimestampUTC       string `json:"timestampUtc"`
	} `json:"data"`
	RequestID string `json:"requestId"`
}

// LiveOrder represents a minimal row returned by Supabase `dinezzy_live_orders`.
type LiveOrder struct {
	ID     string `json:"id"`
	Status string `json:"status"`
	Total  int    `json:"total"`
}

// QueueSummary summarizes live KOT / order pipeline counts.
type QueueSummary struct {
	Total       int            `json:"total"`
	OpenKitchen int            `json:"open_kitchen"`
	ByStatus    map[string]int `json:"by_status"`
	RevenueINR  float64        `json:"revenue_inr"`
}

// LatencyStats holds summary percentiles across HTTP health probes.
type LatencyStats struct {
	Samples int     `json:"samples"`
	MinMs   float64 `json:"min_ms"`
	AvgMs   float64 `json:"avg_ms"`
	P50Ms   float64 `json:"p50_ms"`
	MaxMs   float64 `json:"max_ms"`
}

func SummarizeQueue(orders []LiveOrder) QueueSummary {
	byStatus := make(map[string]int)
	revenuePaise := 0
	openKitchen := 0
	for _, o := range orders {
		s := strings.ToLower(strings.TrimSpace(o.Status))
		byStatus[s]++
		if s != "cancelled" {
			revenuePaise += o.Total
		}
		if s == "new" || s == "accepted" || s == "preparing" || s == "ready" {
			openKitchen++
		}
	}
	return QueueSummary{
		Total:       len(orders),
		OpenKitchen: openKitchen,
		ByStatus:    byStatus,
		RevenueINR:  float64(revenuePaise) / 100.0,
	}
}

func ComputeLatencyStats(durations []time.Duration) LatencyStats {
	if len(durations) == 0 {
		return LatencyStats{}
	}
	ms := make([]float64, len(durations))
	var sum float64
	for i, d := range durations {
		v := float64(d.Microseconds()) / 1000.0
		ms[i] = v
		sum += v
	}
	sort.Float64s(ms)
	p50 := ms[len(ms)/2]
	return LatencyStats{
		Samples: len(ms),
		MinMs:   ms[0],
		AvgMs:   sum / float64(len(ms)),
		P50Ms:   p50,
		MaxMs:   ms[len(ms)-1],
	}
}

func ProbeHealth(client *http.Client, baseURL string) (*HealthResponse, time.Duration, error) {
	url := strings.TrimRight(baseURL, "/") + "/api/health"
	start := time.Now()
	resp, err := client.Get(url)
	elapsed := time.Since(start)
	if err != nil {
		return nil, elapsed, err
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		return nil, elapsed, fmt.Errorf("health check returned HTTP %d", resp.StatusCode)
	}
	var parsed HealthResponse
	if err := json.NewDecoder(resp.Body).Decode(&parsed); err != nil {
		return nil, elapsed, err
	}
	return &parsed, elapsed, nil
}

func FetchQueue(client *http.Client, supabaseURL, apiKey string) (*QueueSummary, error) {
	endpoint := strings.TrimRight(supabaseURL, "/") + "/rest/v1/dinezzy_live_orders?select=id,status,total&limit=200"
	req, err := http.NewRequest(http.MethodGet, endpoint, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("apikey", apiKey)
	req.Header.Set("Authorization", "Bearer "+apiKey)
	req.Header.Set("Accept", "application/json")

	resp, err := client.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		return nil, fmt.Errorf("supabase orders query returned HTTP %d", resp.StatusCode)
	}
	var orders []LiveOrder
	if err := json.NewDecoder(resp.Body).Decode(&orders); err != nil {
		return nil, err
	}
	summary := SummarizeQueue(orders)
	return &summary, nil
}

func main() {
	baseURL := flag.String("url", "https://v0-dinezzy.vercel.app", "Dinezzy app base URL")
	once := flag.Bool("once", true, "Run a single probe cycle and exit")
	interval := flag.Duration("interval", 10*time.Second, "Polling interval when --once=false")
	samples := flag.Int("samples", 3, "Health probe samples per cycle")
	asJSON := flag.Bool("json", false, "Emit JSON report")
	flag.Parse()

	client := &http.Client{Timeout: 10 * time.Second}
	sbURL := os.Getenv("NEXT_PUBLIC_SUPABASE_URL")
	sbKey := os.Getenv("NEXT_PUBLIC_SUPABASE_ANON_KEY")

	runCycle := func() error {
		var durations []time.Duration
		var lastHealth *HealthResponse
		for i := 0; i < *samples; i++ {
			h, d, err := ProbeHealth(client, *baseURL)
			if err != nil {
				return err
			}
			lastHealth = h
			durations = append(durations, d)
		}
		stats := ComputeLatencyStats(durations)

		var queue *QueueSummary
		if sbURL != "" && sbKey != "" {
			q, err := FetchQueue(client, sbURL, sbKey)
			if err != nil {
				return err
			}
			queue = q
		}

		if *asJSON {
			out := map[string]any{
				"checked_at": time.Now().UTC().Format(time.RFC3339),
				"url":        *baseURL,
				"health":     lastHealth,
				"latency":    stats,
				"queue":      queue,
			}
			return json.NewEncoder(os.Stdout).Encode(out)
		}

		fmt.Printf("[%s] %s -> %s (avg %.1fms, p50 %.1fms, max %.1fms)\n",
			time.Now().Format(time.RFC3339),
			*baseURL,
			lastHealth.Data.Status,
			stats.AvgMs,
			stats.P50Ms,
			stats.MaxMs,
		)
		if queue != nil {
			fmt.Printf("  KOT Queue: %d open | %d total | Revenue INR %.2f | new=%d accepted=%d preparing=%d ready=%d served=%d\n",
				queue.OpenKitchen,
				queue.Total,
				queue.RevenueINR,
				queue.ByStatus["new"],
				queue.ByStatus["accepted"],
				queue.ByStatus["preparing"],
				queue.ByStatus["ready"],
				queue.ByStatus["served"],
			)
		}
		return nil
	}

	if err := runCycle(); err != nil {
		fmt.Fprintf(os.Stderr, "monitor error: %v\n", err)
		os.Exit(1)
	}
	if *once {
		return
	}
	ticker := time.NewTicker(*interval)
	defer ticker.Stop()
	for range ticker.C {
		if err := runCycle(); err != nil {
			fmt.Fprintf(os.Stderr, "monitor error: %v\n", err)
		}
	}
}
