package http

import (
	"context"
	"crypto/subtle"
	"encoding/json"
	"errors"
	"io"
	nethttp "net/http"
	"slices"
	"strconv"
	"strings"
	"sync"

	"github.com/go-chi/chi/v5"

	"github.com/caiohperlin/wallace/api/internal/database"
)

type DeviceStore interface {
	ListDevices(context.Context) ([]database.Device, error)
	RenameDevice(context.Context, string, string) (database.Device, error)
	GetConfig(context.Context, string) (database.DeviceConfig, error)
	UpdateConfig(context.Context, string, database.DeviceConfig) (database.DeviceConfig, error)
	UpdateSensorTiming(context.Context, string, database.SensorTiming) (database.DeviceConfig, error)
	ArmAfter(context.Context, string, int64) error
	Disarm(context.Context, string) error
	RecordHeartbeat(context.Context, string, *database.AlarmReport) error
	RearmAlarm(context.Context, string, int64) error
	GetStatus(context.Context, string) (database.DeviceStatus, error)
	ListDetections(context.Context, string, int, int) ([]database.Detection, error)
	CreateDetection(context.Context, string, int64, string) (database.Detection, error)
	ClearDetections(context.Context, string) error
}

type DeviceHandler struct {
	store     DeviceStore
	token     string
	notifier  DetectionNotifier
	historyMu sync.Mutex
}

func NewDeviceHandler(store DeviceStore, token string, notifier DetectionNotifier) *DeviceHandler {
	return &DeviceHandler{store: store, token: token, notifier: notifier}
}

func (h *DeviceHandler) Routes() chi.Router {
	r := chi.NewRouter()
	r.Use(requireToken(h.token))

	r.Get("/", h.list)
	r.Route("/{deviceID}", func(r chi.Router) {
		r.Patch("/", h.rename)
		r.Get("/config", h.getConfig)
		r.Put("/config", h.updateConfig)
		r.Put("/sensor", h.updateSensorTiming)
		r.Post("/arm", h.arm)
		r.Post("/disarm", h.disarm)
		r.Post("/heartbeat", h.heartbeat)
		r.Post("/alarm/rearm", h.rearmAlarm)
		r.Get("/status", h.status)
		r.Get("/detections", h.listDetections)
		r.Post("/detections", h.createDetection)
		r.Delete("/detections", h.clearDetections)
	})
	return r
}

func (h *DeviceHandler) list(w nethttp.ResponseWriter, r *nethttp.Request) {
	devices, err := h.store.ListDevices(r.Context())
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "list devices")
		return
	}
	writeJSON(w, nethttp.StatusOK, devices)
}

func (h *DeviceHandler) rename(w nethttp.ResponseWriter, r *nethttp.Request) {
	var body struct {
		Name string `json:"name"`
	}
	if err := json.NewDecoder(r.Body).Decode(&body); err != nil {
		writeError(w, nethttp.StatusBadRequest, "invalid request body")
		return
	}

	device, err := h.store.RenameDevice(r.Context(), chi.URLParam(r, "deviceID"), body.Name)
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "rename device")
		return
	}
	writeJSON(w, nethttp.StatusOK, device)
}

func (h *DeviceHandler) getConfig(w nethttp.ResponseWriter, r *nethttp.Request) {
	cfg, err := h.store.GetConfig(r.Context(), chi.URLParam(r, "deviceID"))
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "get device config")
		return
	}
	writeJSON(w, nethttp.StatusOK, cfg)
}

func (h *DeviceHandler) updateConfig(w nethttp.ResponseWriter, r *nethttp.Request) {
	var body struct {
		LEDEnabled    bool    `json:"led_enabled"`
		BuzzerEnabled bool    `json:"buzzer_enabled"`
		Mode          *string `json:"mode"`
		Sound         *string `json:"sound"`
	}
	if err := json.NewDecoder(r.Body).Decode(&body); err != nil {
		writeError(w, nethttp.StatusBadRequest, "invalid request body")
		return
	}

	config := database.DeviceConfig{LEDEnabled: body.LEDEnabled, BuzzerEnabled: body.BuzzerEnabled}
	if body.Mode != nil {
		if *body.Mode != database.ModeNormal && *body.Mode != database.ModeContinuous {
			writeError(w, nethttp.StatusBadRequest, "invalid detection mode")
			return
		}
		config.Mode = *body.Mode
	}
	if body.Sound != nil {
		if !slices.Contains(database.Sounds, *body.Sound) {
			writeError(w, nethttp.StatusBadRequest, "invalid sound")
			return
		}
		config.Sound = *body.Sound
	}
	cfg, err := h.store.UpdateConfig(r.Context(), chi.URLParam(r, "deviceID"), config)
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "update device config")
		return
	}
	writeJSON(w, nethttp.StatusOK, cfg)
}

// Sensor timing limits keep a typo from disabling detection for a long time.
const (
	maxWarmupS           = 300
	minMinimumActiveMs   = 50
	maxMinimumActiveMs   = 5000
	maxDetectionCooldown = 60
)

func (h *DeviceHandler) updateSensorTiming(w nethttp.ResponseWriter, r *nethttp.Request) {
	var timing database.SensorTiming
	if err := json.NewDecoder(r.Body).Decode(&timing); err != nil {
		writeError(w, nethttp.StatusBadRequest, "invalid request body")
		return
	}
	if !inRange(timing.WarmupS, 0, maxWarmupS) ||
		!inRange(timing.MinActiveMs, minMinimumActiveMs, maxMinimumActiveMs) ||
		!inRange(timing.CooldownS, 0, maxDetectionCooldown) {
		writeError(w, nethttp.StatusBadRequest, "sensor timing out of range")
		return
	}
	cfg, err := h.store.UpdateSensorTiming(r.Context(), chi.URLParam(r, "deviceID"), timing)
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "update sensor timing")
		return
	}
	writeJSON(w, nethttp.StatusOK, cfg)
}

func inRange(value *int64, low, high int64) bool {
	return value == nil || (*value >= low && *value <= high)
}

func (h *DeviceHandler) arm(w nethttp.ResponseWriter, r *nethttp.Request) {
	var body struct {
		DelayS *int64 `json:"delay_s"`
	}
	if err := json.NewDecoder(r.Body).Decode(&body); err != nil || body.DelayS == nil ||
		!inRange(body.DelayS, 0, maxWarmupS) {
		writeError(w, nethttp.StatusBadRequest, "delay_s must be between 0 and 300")
		return
	}
	deviceID := chi.URLParam(r, "deviceID")
	if err := h.store.ArmAfter(r.Context(), deviceID, *body.DelayS); err != nil {
		writeError(w, nethttp.StatusInternalServerError, "arm sensor")
		return
	}
	h.notifier.Broadcast(DashboardEvent{Type: "device_state", DeviceID: deviceID})
	w.WriteHeader(nethttp.StatusNoContent)
}

func (h *DeviceHandler) disarm(w nethttp.ResponseWriter, r *nethttp.Request) {
	deviceID := chi.URLParam(r, "deviceID")
	if err := h.store.Disarm(r.Context(), deviceID); err != nil {
		writeError(w, nethttp.StatusInternalServerError, "disarm sensor")
		return
	}
	h.notifier.Broadcast(DashboardEvent{Type: "device_state", DeviceID: deviceID})
	w.WriteHeader(nethttp.StatusNoContent)
}

func (h *DeviceHandler) heartbeat(w nethttp.ResponseWriter, r *nethttp.Request) {
	var body struct {
		Active   *bool                    `json:"alarm_active"`
		Revision *int64                   `json:"alarm_revision"`
		Warmup   int64                    `json:"warmup_remaining_s"`
		Defaults *database.SensorDefaults `json:"sensor_defaults"`
	}
	var alarm *database.AlarmReport
	if err := json.NewDecoder(r.Body).Decode(&body); !errors.Is(err, io.EOF) {
		if err != nil || body.Active == nil || body.Revision == nil || *body.Revision < 0 || body.Warmup < 0 {
			writeError(w, nethttp.StatusBadRequest, "invalid alarm report")
			return
		}
		alarm = &database.AlarmReport{Active: *body.Active, Revision: *body.Revision,
			WarmupRemaining: body.Warmup, Defaults: body.Defaults}
	}
	deviceID := chi.URLParam(r, "deviceID")
	if err := h.store.RecordHeartbeat(r.Context(), deviceID, alarm); err != nil {
		writeError(w, nethttp.StatusInternalServerError, "record heartbeat")
		return
	}
	if alarm != nil {
		h.notifier.Broadcast(DashboardEvent{Type: "device_state", DeviceID: deviceID})
	}
	w.WriteHeader(nethttp.StatusOK)
}

func (h *DeviceHandler) rearmAlarm(w nethttp.ResponseWriter, r *nethttp.Request) {
	var body struct {
		Revision *int64 `json:"alarm_revision"`
	}
	if err := json.NewDecoder(r.Body).Decode(&body); err != nil || body.Revision == nil || *body.Revision < 0 {
		writeError(w, nethttp.StatusBadRequest, "invalid alarm revision")
		return
	}
	deviceID := chi.URLParam(r, "deviceID")
	if err := h.store.RearmAlarm(r.Context(), deviceID, *body.Revision); err != nil {
		if errors.Is(err, database.ErrAlarmNotRearmable) {
			writeError(w, nethttp.StatusConflict, "alarm is no longer rearmable")
			return
		}
		writeError(w, nethttp.StatusInternalServerError, "rearm alarm")
		return
	}
	h.notifier.Broadcast(DashboardEvent{Type: "device_state", DeviceID: deviceID})
	w.WriteHeader(nethttp.StatusNoContent)
}

func (h *DeviceHandler) status(w nethttp.ResponseWriter, r *nethttp.Request) {
	status, err := h.store.GetStatus(r.Context(), chi.URLParam(r, "deviceID"))
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "get device status")
		return
	}
	writeJSON(w, nethttp.StatusOK, status)
}

func (h *DeviceHandler) listDetections(w nethttp.ResponseWriter, r *nethttp.Request) {
	limit, offset, err := pagination(r)
	if err != nil {
		writeError(w, nethttp.StatusBadRequest, "invalid pagination")
		return
	}

	detections, err := h.store.ListDetections(r.Context(), chi.URLParam(r, "deviceID"), limit, offset)
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "list detections")
		return
	}
	writeJSON(w, nethttp.StatusOK, detections)
}

func (h *DeviceHandler) createDetection(w nethttp.ResponseWriter, r *nethttp.Request) {
	var body struct {
		TS   int64   `json:"ts"`
		Kind *string `json:"kind"`
	}
	if err := json.NewDecoder(r.Body).Decode(&body); err != nil {
		writeError(w, nethttp.StatusBadRequest, "invalid request body")
		return
	}
	if body.TS <= 0 {
		writeError(w, nethttp.StatusBadRequest, "ts must be a positive unix timestamp")
		return
	}
	kind := database.KindDetection
	if body.Kind != nil {
		kind = *body.Kind
		if kind != database.KindDetection && kind != database.KindAlarmActive {
			writeError(w, nethttp.StatusBadRequest, "invalid detection kind")
			return
		}
	}

	deviceID := chi.URLParam(r, "deviceID")
	detection, err := h.recordDetection(r.Context(), deviceID, body.TS, kind)
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "record detection")
		return
	}

	writeJSON(w, nethttp.StatusCreated, detection)
}

// Commit and publish history changes in the same order for every dashboard.
func (h *DeviceHandler) recordDetection(ctx context.Context, deviceID string, ts int64, kind string) (database.Detection, error) {
	h.historyMu.Lock()
	defer h.historyMu.Unlock()
	detection, err := h.store.CreateDetection(ctx, deviceID, ts, kind)
	if err == nil {
		h.notifier.Broadcast(DashboardEvent{Type: "detection", DeviceID: deviceID, ID: detection.ID, TS: detection.TS, Kind: detection.Kind})
	}
	return detection, err
}

func (h *DeviceHandler) clearDetections(w nethttp.ResponseWriter, r *nethttp.Request) {
	deviceID := chi.URLParam(r, "deviceID")
	h.historyMu.Lock()
	err := h.store.ClearDetections(r.Context(), deviceID)
	if err == nil {
		h.notifier.Broadcast(DashboardEvent{Type: "detections_cleared", DeviceID: deviceID})
	}
	h.historyMu.Unlock()
	if err != nil {
		writeError(w, nethttp.StatusInternalServerError, "clear detections")
		return
	}
	w.WriteHeader(nethttp.StatusNoContent)
}

func pagination(r *nethttp.Request) (int, int, error) {
	limit, offset := 50, 0

	if v := r.URL.Query().Get("limit"); v != "" {
		n, err := strconv.Atoi(v)
		if err != nil || n < 1 {
			return 0, 0, errors.New("invalid limit")
		}
		limit = n
	}
	if v := r.URL.Query().Get("offset"); v != "" {
		n, err := strconv.Atoi(v)
		if err != nil || n < 0 {
			return 0, 0, errors.New("invalid offset")
		}
		offset = n
	}

	return limit, offset, nil
}

func requireToken(token string) func(nethttp.Handler) nethttp.Handler {
	return func(next nethttp.Handler) nethttp.Handler {
		return nethttp.HandlerFunc(func(w nethttp.ResponseWriter, r *nethttp.Request) {
			if !validToken(r, token) {
				w.Header().Set("WWW-Authenticate", `Bearer realm="wallace"`)
				writeError(w, nethttp.StatusUnauthorized, "unauthorized")
				return
			}
			next.ServeHTTP(w, r)
		})
	}
}

func validToken(r *nethttp.Request, token string) bool {
	const prefix = "Bearer "
	auth := r.Header.Get("Authorization")
	if len(auth) <= len(prefix) || !strings.EqualFold(auth[:len(prefix)], prefix) {
		return false
	}
	return subtle.ConstantTimeCompare([]byte(auth[len(prefix):]), []byte(token)) == 1
}
