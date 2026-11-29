//go:build integration

package integration

import (
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"os"
	"strings"
	"testing"
	"time"

	"github.com/gorilla/websocket"

	"github.com/caiohperlin/wallace/api/internal/database"
)

func TestContinuousAlarmAndHistory(t *testing.T) {
	token := os.Getenv("API_TOKEN")
	if token == "" {
		t.Skip("set API_TOKEN to test the alarm endpoints")
	}
	client := &http.Client{Timeout: 5 * time.Second}
	device := fmt.Sprintf("test-alarm-%d", time.Now().UnixNano())
	path := "/api/devices/" + device
	other := path + "-other"
	request := func(method, route, body string, expected int, out any) {
		t.Helper()
		req, err := http.NewRequest(method, stackURL()+route, strings.NewReader(body))
		if err != nil {
			t.Fatal(err)
		}
		req.Header.Set("Authorization", "Bearer "+token)
		req.Header.Set("Content-Type", "application/json")
		response, err := client.Do(req)
		if err != nil {
			t.Fatal(err)
		}
		defer response.Body.Close()
		if response.StatusCode != expected {
			details, _ := io.ReadAll(response.Body)
			t.Fatalf("%s %s = %d, want %d (%s)", method, route, response.StatusCode, expected, details)
		}
		if out != nil {
			if err := json.NewDecoder(response.Body).Decode(out); err != nil {
				t.Fatal(err)
			}
		}
	}

	socketURL := "ws" + strings.TrimPrefix(stackURL(), "http") + "/ws/dashboard"
	socket, _, err := websocket.DefaultDialer.Dial(socketURL, nil)
	if err != nil {
		t.Fatal(err)
	}
	defer socket.Close()
	nextEvent := func(expected string) struct{ Type, DeviceID, ID, Kind string } {
		t.Helper()
		if err := socket.SetReadDeadline(time.Now().Add(5 * time.Second)); err != nil {
			t.Fatal(err)
		}
		for {
			var event struct {
				Type     string `json:"type"`
				DeviceID string `json:"device_id"`
				ID       string `json:"id"`
				Kind     string `json:"kind"`
			}
			if err := socket.ReadJSON(&event); err != nil {
				t.Fatal(err)
			}
			if event.DeviceID != device {
				continue
			}
			if event.Type != expected {
				t.Fatalf("event = %s, want %s", event.Type, expected)
			}
			return struct{ Type, DeviceID, ID, Kind string }{event.Type, event.DeviceID, event.ID, event.Kind}
		}
	}

	request(http.MethodPost, path+"/heartbeat", "", 200, nil)
	var state database.DeviceStatus
	request(http.MethodGet, path+"/status", "", 200, &state)
	if !state.Online || state.AlarmSupported || state.Mode != database.ModeNormal {
		t.Fatalf("unexpected legacy state: %+v", state)
	}

	var config database.DeviceConfig
	request(http.MethodPut, path+"/config", `{"led_enabled":true,"buzzer_enabled":false,"mode":"continuous"}`, 200, &config)
	request(http.MethodPut, path+"/config", `{"led_enabled":false,"buzzer_enabled":false}`, 200, &config)
	if config.Mode != database.ModeContinuous || config.AlarmRevision != 1 || config.LEDEnabled {
		t.Fatalf("legacy update changed the mode or revision: %+v", config)
	}

	request(http.MethodPost, path+"/heartbeat", `{"alarm_active":true,"alarm_revision":1}`, 200, nil)
	nextEvent("device_state")
	request(http.MethodGet, path+"/status", "", 200, &state)
	if !state.AlarmSupported || !state.AlarmActive || state.RearmPending {
		t.Fatalf("unexpected state after alarm report: %+v", state)
	}
	request(http.MethodPost, path+"/detections", `{"ts":1732300000}`, 201, nil)
	if event := nextEvent("detection"); event.Kind != database.KindDetection || event.ID == "" {
		t.Fatalf("unexpected detection event: %+v", event)
	}
	request(http.MethodPost, path+"/detections", `{"ts":1732300005,"kind":"alarm_active"}`, 201, nil)
	if event := nextEvent("detection"); event.Kind != database.KindAlarmActive {
		t.Fatalf("unexpected alarm event: %+v", event)
	}
	request(http.MethodPost, other+"/detections", `{"ts":1732300000}`, 201, nil)
	request(http.MethodDelete, path+"/detections", "", 204, nil)
	nextEvent("detections_cleared")
	var history []database.Detection
	request(http.MethodGet, path+"/detections", "", 200, &history)
	if len(history) != 0 {
		t.Fatalf("cleared history = %+v", history)
	}
	request(http.MethodGet, other+"/detections", "", 200, &history)
	if len(history) != 1 {
		t.Fatalf("other device history = %+v", history)
	}
	request(http.MethodPost, path+"/detections", `{"ts":1732300010,"kind":"alarm_active"}`, 201, nil)
	nextEvent("detection")
	request(http.MethodGet, path+"/detections", "", 200, &history)
	if len(history) != 1 || history[0].TS != 1732300010 {
		t.Fatalf("new history after clear = %+v", history)
	}

	request(http.MethodPost, path+"/alarm/rearm", `{"alarm_revision":1}`, 204, nil)
	nextEvent("device_state")
	request(http.MethodPost, path+"/alarm/rearm", `{"alarm_revision":1}`, 409, nil)
	request(http.MethodPost, path+"/heartbeat", `{"alarm_active":false,"alarm_revision":1}`, 200, nil)
	nextEvent("device_state")
	request(http.MethodGet, path+"/status", "", 200, &state)
	if !state.AlarmActive || !state.RearmPending || state.AlarmRevision != 2 {
		t.Fatalf("stale report acknowledged rearm: %+v", state)
	}
	request(http.MethodPost, path+"/heartbeat", `{"alarm_active":false,"alarm_revision":2}`, 200, nil)
	nextEvent("device_state")
	request(http.MethodGet, path+"/status", "", 200, &state)
	if state.AlarmActive || state.RearmPending || state.Mode != database.ModeContinuous {
		t.Fatalf("unexpected state after rearm: %+v", state)
	}
}
