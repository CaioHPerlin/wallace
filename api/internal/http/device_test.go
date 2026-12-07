package http

import (
	"context"
	"encoding/json"
	nethttp "net/http"
	"net/http/httptest"
	"strings"
	"testing"

	"github.com/caiohperlin/wallace/api/internal/database"
)

const testToken = "secret"

type fakeStore struct {
	devices        []database.Device
	config         database.DeviceConfig
	detections     []database.Detection
	listErr        error
	renameErr      error
	configErr      error
	heartbeatErr   error
	statusErr      error
	detectionsErr  error
	createErr      error
	renameCalled   bool
	heartbeatCalls int
	alarmReport    *database.AlarmReport
	rearmErr       error
	rearmRevision  int64
	clearedDevice  string
	clearErr       error
	armDelays      []int64
	disarmCalls    int
}

func (f *fakeStore) ListDevices(context.Context) ([]database.Device, error) {
	return f.devices, f.listErr
}

func (f *fakeStore) RenameDevice(_ context.Context, id, name string) (database.Device, error) {
	f.renameCalled = true
	if f.renameErr != nil {
		return database.Device{}, f.renameErr
	}
	return database.Device{ID: id, Name: name}, nil
}

func (f *fakeStore) UpdateSensorTiming(_ context.Context, _ string, timing database.SensorTiming) (database.DeviceConfig, error) {
	f.config.SensorTiming = timing
	return f.config, f.configErr
}

func (f *fakeStore) Disarm(context.Context, string) error {
	f.disarmCalls++
	return nil
}

func (f *fakeStore) ArmAfter(_ context.Context, _ string, delayS int64) error {
	f.armDelays = append(f.armDelays, delayS)
	return nil
}

func (f *fakeStore) GetConfig(context.Context, string) (database.DeviceConfig, error) {
	return f.config, f.configErr
}

func (f *fakeStore) UpdateConfig(_ context.Context, _ string, cfg database.DeviceConfig) (database.DeviceConfig, error) {
	if f.configErr != nil {
		return database.DeviceConfig{}, f.configErr
	}
	if cfg.Mode == "" {
		cfg.Mode = f.config.Mode
	}
	if cfg.Sound == "" {
		cfg.Sound = f.config.Sound
	}
	f.config = cfg
	return cfg, nil
}

func (f *fakeStore) RecordHeartbeat(_ context.Context, _ string, alarm *database.AlarmReport) error {
	f.heartbeatCalls++
	f.alarmReport = alarm
	return f.heartbeatErr
}

func (f *fakeStore) RearmAlarm(_ context.Context, _ string, revision int64) error {
	f.rearmRevision = revision
	return f.rearmErr
}

func (f *fakeStore) GetStatus(context.Context, string) (database.DeviceStatus, error) {
	return database.DeviceStatus{DeviceConfig: f.config}, f.statusErr
}

func (f *fakeStore) ListDetections(context.Context, string, int, int) ([]database.Detection, error) {
	return f.detections, f.detectionsErr
}

func (f *fakeStore) CreateDetection(_ context.Context, _ string, ts int64, kind string) (database.Detection, error) {
	if f.createErr != nil {
		return database.Detection{}, f.createErr
	}
	return database.Detection{ID: "det-1", TS: ts, Kind: kind}, nil
}

func (f *fakeStore) ClearDetections(_ context.Context, deviceID string) error {
	f.clearedDevice = deviceID
	return f.clearErr
}

type fakeNotifier struct {
	events []DashboardEvent
}

func (f *fakeNotifier) Broadcast(event DashboardEvent) {
	f.events = append(f.events, event)
}

func newTestRouter(store DeviceStore, notifier DetectionNotifier) nethttp.Handler {
	return NewRouter(Dependencies{
		Pinger:   fakePinger{},
		Store:    store,
		Token:    testToken,
		Notifier: notifier,
		Hub:      NewHub(),
	})
}

func doRequest(t *testing.T, router nethttp.Handler, method, path, body, token string) *httptest.ResponseRecorder {
	t.Helper()

	var reader *strings.Reader
	if body == "" {
		reader = strings.NewReader("")
	} else {
		reader = strings.NewReader(body)
	}

	req := httptest.NewRequest(method, path, reader)
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	rec := httptest.NewRecorder()
	router.ServeHTTP(rec, req)
	return rec
}

func TestDeviceRoutesRequireToken(t *testing.T) {
	router := newTestRouter(&fakeStore{}, &fakeNotifier{})

	rec := doRequest(t, router, nethttp.MethodGet, "/api/devices", "", "")
	if rec.Code != nethttp.StatusUnauthorized {
		t.Fatalf("status without token = %d, want %d", rec.Code, nethttp.StatusUnauthorized)
	}
	if challenge := rec.Header().Get("WWW-Authenticate"); challenge != `Bearer realm="wallace"` {
		t.Fatalf("authentication challenge = %q, want Bearer realm=wallace", challenge)
	}

	rec = doRequest(t, router, nethttp.MethodGet, "/api/devices", "", "wrong")
	if rec.Code != nethttp.StatusUnauthorized {
		t.Fatalf("status with wrong token = %d, want %d", rec.Code, nethttp.StatusUnauthorized)
	}
}

func TestListDevices(t *testing.T) {
	store := &fakeStore{
		devices: []database.Device{{ID: "A4:CF:12:34:56:78", Name: "Front door", DeviceStatus: database.DeviceStatus{Online: true}}},
	}
	router := newTestRouter(store, &fakeNotifier{})

	rec := doRequest(t, router, nethttp.MethodGet, "/api/devices", "", testToken)
	if rec.Code != nethttp.StatusOK {
		t.Fatalf("status = %d, want %d", rec.Code, nethttp.StatusOK)
	}

	var devices []database.Device
	if err := json.NewDecoder(rec.Body).Decode(&devices); err != nil {
		t.Fatalf("decode body: %v", err)
	}
	if len(devices) != 1 || devices[0].ID != "A4:CF:12:34:56:78" {
		t.Fatalf("unexpected devices: %+v", devices)
	}
}

func TestRenameDevice(t *testing.T) {
	store := &fakeStore{}
	router := newTestRouter(store, &fakeNotifier{})

	rec := doRequest(t, router, nethttp.MethodPatch, "/api/devices/A4:CF:12:34:56:78", `{"name":"Front door"}`, testToken)
	if rec.Code != nethttp.StatusOK {
		t.Fatalf("status = %d, want %d", rec.Code, nethttp.StatusOK)
	}
	if !store.renameCalled {
		t.Fatal("RenameDevice was not called")
	}
}

func TestCreateDetection(t *testing.T) {
	store := &fakeStore{}
	notifier := &fakeNotifier{}
	router := newTestRouter(store, notifier)

	rec := doRequest(t, router, nethttp.MethodPost, "/api/devices/A4:CF:12:34:56:78/detections", `{"ts":1732300000}`, testToken)
	if rec.Code != nethttp.StatusCreated {
		t.Fatalf("status = %d, want %d", rec.Code, nethttp.StatusCreated)
	}

	if len(notifier.events) != 1 {
		t.Fatalf("broadcast events = %d, want 1", len(notifier.events))
	}
	event := notifier.events[0]
	if event.Type != "detection" || event.DeviceID != "A4:CF:12:34:56:78" || event.TS != 1732300000 || event.Kind != database.KindDetection || event.ID != "det-1" {
		t.Fatalf("unexpected event: %+v", event)
	}
}

func TestCreateDetectionRejectsInvalidTimestamp(t *testing.T) {
	router := newTestRouter(&fakeStore{}, &fakeNotifier{})

	rec := doRequest(t, router, nethttp.MethodPost, "/api/devices/A4:CF:12:34:56:78/detections", `{"ts":0}`, testToken)
	if rec.Code != nethttp.StatusBadRequest {
		t.Fatalf("status = %d, want %d", rec.Code, nethttp.StatusBadRequest)
	}
}

func TestListDetectionsRejectsInvalidLimit(t *testing.T) {
	router := newTestRouter(&fakeStore{}, &fakeNotifier{})

	rec := doRequest(t, router, nethttp.MethodGet, "/api/devices/A4:CF:12:34:56:78/detections?limit=0", "", testToken)
	if rec.Code != nethttp.StatusBadRequest {
		t.Fatalf("status = %d, want %d", rec.Code, nethttp.StatusBadRequest)
	}
}

func TestHeartbeat(t *testing.T) {
	store := &fakeStore{}
	router := newTestRouter(store, &fakeNotifier{})

	rec := doRequest(t, router, nethttp.MethodPost, "/api/devices/A4:CF:12:34:56:78/heartbeat", "", testToken)
	if rec.Code != nethttp.StatusOK {
		t.Fatalf("status = %d, want %d", rec.Code, nethttp.StatusOK)
	}
	if store.heartbeatCalls != 1 {
		t.Fatalf("heartbeat calls = %d, want 1", store.heartbeatCalls)
	}
}

func TestAlarmCommandsAndReports(t *testing.T) {
	store := &fakeStore{config: database.DeviceConfig{Mode: database.ModeContinuous}}
	notifier := &fakeNotifier{}
	router := newTestRouter(store, notifier)
	const path = "/api/devices/prototype"
	request := func(method, route, body string, expected int) {
		t.Helper()
		response := doRequest(t, router, method, path+route, body, testToken)
		if response.Code != expected {
			t.Fatalf("%s %s = %d, want %d (%s)", method, route, response.Code, expected, response.Body)
		}
	}
	request(nethttp.MethodPut, "/config", `{"led_enabled":false,"buzzer_enabled":true}`, 200)
	if store.config.Mode != database.ModeContinuous || store.config.LEDEnabled {
		t.Fatalf("unexpected config: %+v", store.config)
	}
	request(nethttp.MethodPut, "/config", `{"mode":"other"}`, 400)
	request(nethttp.MethodPut, "/config", `{"led_enabled":true,"buzzer_enabled":true,"sound":"siren"}`, 200)
	if store.config.Sound != "siren" || store.config.Mode != database.ModeContinuous {
		t.Fatalf("unexpected sound config: %+v", store.config)
	}
	request(nethttp.MethodPut, "/config", `{"led_enabled":true,"buzzer_enabled":true}`, 200)
	if store.config.Sound != "siren" {
		t.Fatalf("omitted sound changed the preset: %+v", store.config)
	}
	request(nethttp.MethodPut, "/config", `{"sound":"horn"}`, 400)
	request(nethttp.MethodPut, "/sensor", `{"warmup_s":10,"min_active_ms":200,"cooldown_s":null}`, 200)
	if timing := store.config.SensorTiming; *timing.WarmupS != 10 || *timing.MinActiveMs != 200 || timing.CooldownS != nil {
		t.Fatalf("unexpected sensor timing: %+v", timing)
	}
	request(nethttp.MethodPut, "/sensor", `{}`, 200)
	if store.config.WarmupS != nil {
		t.Fatalf("restoring defaults kept %+v", store.config.SensorTiming)
	}
	request(nethttp.MethodPut, "/sensor", `{"warmup_s":301}`, 400)
	request(nethttp.MethodPut, "/sensor", `{"min_active_ms":10}`, 400)
	request(nethttp.MethodPut, "/sensor", `{"cooldown_s":-1}`, 400)
	request(nethttp.MethodPost, "/arm", `{"delay_s":15}`, 204)
	request(nethttp.MethodPost, "/arm", `{"delay_s":0}`, 204)
	if len(store.armDelays) != 2 || store.armDelays[0] != 15 || store.armDelays[1] != 0 ||
		notifier.events[len(notifier.events)-1].Type != "device_state" {
		t.Fatalf("unexpected arm commands: %v %+v", store.armDelays, notifier.events)
	}
	request(nethttp.MethodPost, "/arm", `{}`, 400)
	request(nethttp.MethodPost, "/disarm", ``, 204)
	if store.disarmCalls != 1 || notifier.events[len(notifier.events)-1].Type != "device_state" {
		t.Fatalf("unexpected disarm: %d %+v", store.disarmCalls, notifier.events)
	}
	request(nethttp.MethodPost, "/arm", `{"delay_s":301}`, 400)
	request(nethttp.MethodPost, "/heartbeat", `{"alarm_active":true}`, 400)
	request(nethttp.MethodPost, "/heartbeat", `{"alarm_active":true,"alarm_revision":3}`, 200)
	if store.alarmReport == nil || !store.alarmReport.Active || store.alarmReport.Revision != 3 {
		t.Fatalf("unexpected report: %+v", store.alarmReport)
	}
	request(nethttp.MethodPost, "/heartbeat",
		`{"alarm_active":false,"alarm_revision":3,"warmup_remaining_s":57,"sensor_defaults":{"warmup_s":60,"min_active_ms":400,"cooldown_s":3}}`, 200)
	if store.alarmReport.WarmupRemaining != 57 || store.alarmReport.Defaults == nil ||
		*store.alarmReport.Defaults != (database.SensorDefaults{WarmupS: 60, MinActiveMs: 400, CooldownS: 3}) {
		t.Fatalf("unexpected warm-up report: %+v", store.alarmReport)
	}
	request(nethttp.MethodPost, "/heartbeat", `{"alarm_active":false,"alarm_revision":3,"warmup_remaining_s":-1}`, 400)
	request(nethttp.MethodPost, "/alarm/rearm", `{"alarm_revision":3}`, 204)
	if store.rearmRevision != 3 {
		t.Fatalf("requested revision = %d", store.rearmRevision)
	}
	store.rearmErr = database.ErrAlarmNotRearmable
	request(nethttp.MethodPost, "/alarm/rearm", `{"alarm_revision":3}`, 409)
	request(nethttp.MethodPost, "/detections", `{"ts":1234,"kind":"alarm_active"}`, 201)
	if event := notifier.events[len(notifier.events)-1]; event.Kind != database.KindAlarmActive {
		t.Fatalf("unexpected alarm update: %+v", event)
	}
	request(nethttp.MethodDelete, "/detections", ``, 204)
	if store.clearedDevice != "prototype" || notifier.events[len(notifier.events)-1].Type != "detections_cleared" {
		t.Fatalf("unexpected clear: %q %+v", store.clearedDevice, notifier.events)
	}
	unauthenticated := doRequest(t, router, nethttp.MethodDelete, path+"/detections", "", "")
	if unauthenticated.Code != nethttp.StatusUnauthorized {
		t.Fatalf("unauthenticated clear returned %d", unauthenticated.Code)
	}
}
