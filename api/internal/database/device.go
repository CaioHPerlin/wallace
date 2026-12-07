package database

import (
	"context"
	"errors"
	"time"
)

const onlineWindow = 60 * time.Second

const (
	ModeNormal      = "normal"
	ModeContinuous  = "continuous"
	KindDetection   = "detection"
	KindAlarmActive = "alarm_active"
	SoundBeep       = "beep"
)

// Sounds lists the passive buzzer presets the firmware can play.
var Sounds = []string{SoundBeep, "siren", "chime", "two_tone", "chirp", "alarm_clock", "space_cat"}

var ErrAlarmNotRearmable = errors.New("alarm is not rearmable at this revision")

type Device struct {
	ID   string `json:"device_id"`
	Name string `json:"name"`
	DeviceStatus
}

type DeviceConfig struct {
	LEDEnabled    bool   `json:"led_enabled"`
	BuzzerEnabled bool   `json:"buzzer_enabled"`
	Mode          string `json:"mode"`
	Sound         string `json:"sound"`
	AlarmRevision int64  `json:"alarm_revision"`
	SensorTiming
	Armed       bool  `json:"armed"`
	ArmRevision int64 `json:"arm_revision"`
	ArmDelayS   int64 `json:"arm_delay_s"`
}

// SensorTiming overrides the board's detection filter; nil keeps the board default.
type SensorTiming struct {
	WarmupS     *int64 `json:"warmup_s"`
	MinActiveMs *int64 `json:"min_active_ms"`
	CooldownS   *int64 `json:"cooldown_s"`
}

const configColumns = `led_enabled, buzzer_enabled, mode, sound, alarm_revision,
	warmup_s, min_active_ms, cooldown_s, armed, arm_revision, arm_delay_s`

func (c *DeviceConfig) scanFields() []any {
	return []any{&c.LEDEnabled, &c.BuzzerEnabled, &c.Mode, &c.Sound, &c.AlarmRevision,
		&c.WarmupS, &c.MinActiveMs, &c.CooldownS, &c.Armed, &c.ArmRevision, &c.ArmDelayS}
}

type DeviceStatus struct {
	DeviceConfig
	Online         bool   `json:"online"`
	LastHeartbeat  *int64 `json:"last_heartbeat"`
	AlarmSupported bool   `json:"alarm_supported"`
	AlarmActive    bool   `json:"alarm_active"`
	RearmPending   bool   `json:"rearm_pending"`
	WarmupUntil    *int64 `json:"warmup_until"`
	// SensorDefaults is the timing compiled into the device, from its heartbeats.
	SensorDefaults *SensorDefaults `json:"sensor_defaults"`
}

type AlarmReport struct {
	Active   bool
	Revision int64
	// WarmupRemaining is how many seconds the sensor still ignores detections after boot.
	WarmupRemaining int64
	Defaults        *SensorDefaults
}

type SensorDefaults struct {
	WarmupS     int64 `json:"warmup_s"`
	MinActiveMs int64 `json:"min_active_ms"`
	CooldownS   int64 `json:"cooldown_s"`
}

type Detection struct {
	ID   string `json:"id"`
	TS   int64  `json:"ts"`
	Kind string `json:"kind"`
}

const statusColumns = configColumns + `, last_heartbeat,
	applied_alarm_revision IS NOT NULL, alarm_active,
	COALESCE(alarm_active AND applied_alarm_revision <> alarm_revision, false), warmup_until,
	sensor_defaults`

func (s *DeviceStatus) scanFields() []any {
	return append(s.DeviceConfig.scanFields(),
		&s.LastHeartbeat, &s.AlarmSupported, &s.AlarmActive, &s.RearmPending, &s.WarmupUntil,
		&s.SensorDefaults)
}

func (p *Postgres) ListDevices(ctx context.Context) ([]Device, error) {
	rows, err := p.pool.Query(ctx, `
		SELECT id, name, `+statusColumns+`
		FROM devices
		ORDER BY created_at, id`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	devices := []Device{}
	for rows.Next() {
		var d Device
		if err := rows.Scan(append([]any{&d.ID, &d.Name}, d.scanFields()...)...); err != nil {
			return nil, err
		}
		d.Online = isOnline(d.LastHeartbeat)
		devices = append(devices, d)
	}
	return devices, rows.Err()
}

func (p *Postgres) RenameDevice(ctx context.Context, id, name string) (Device, error) {
	if err := p.ensureDevice(ctx, id); err != nil {
		return Device{}, err
	}

	var d Device
	err := p.pool.QueryRow(ctx, `
		UPDATE devices SET name = $2, updated_at = now()
		WHERE id = $1
		RETURNING id, name, `+statusColumns, id, name).
		Scan(append([]any{&d.ID, &d.Name}, d.scanFields()...)...)
	if err != nil {
		return Device{}, err
	}
	d.Online = isOnline(d.LastHeartbeat)
	return d, nil
}

func (p *Postgres) GetConfig(ctx context.Context, id string) (DeviceConfig, error) {
	if err := p.ensureDevice(ctx, id); err != nil {
		return DeviceConfig{}, err
	}

	var c DeviceConfig
	err := p.pool.QueryRow(ctx, `SELECT `+configColumns+` FROM devices WHERE id = $1`, id).
		Scan(c.scanFields()...)
	if err != nil {
		return DeviceConfig{}, err
	}
	return c, nil
}

func (p *Postgres) UpdateConfig(ctx context.Context, id string, cfg DeviceConfig) (DeviceConfig, error) {
	err := p.pool.QueryRow(ctx, `
		INSERT INTO devices (id, led_enabled, buzzer_enabled, mode, alarm_revision, sound)
		VALUES ($1, $2, $3, COALESCE(NULLIF($4, ''), 'continuous'), CASE WHEN $4 = 'normal' THEN 0 ELSE 1 END,
		        COALESCE(NULLIF($5, ''), 'beep'))
		ON CONFLICT (id) DO UPDATE
		SET led_enabled = EXCLUDED.led_enabled,
		    buzzer_enabled = EXCLUDED.buzzer_enabled,
		    alarm_active = CASE WHEN $4 <> '' AND devices.mode <> $4 THEN false ELSE devices.alarm_active END,
		    alarm_revision = devices.alarm_revision + CASE WHEN $4 <> '' AND devices.mode <> $4 THEN 1 ELSE 0 END,
		    mode = COALESCE(NULLIF($4, ''), devices.mode),
		    sound = COALESCE(NULLIF($5, ''), devices.sound),
		    updated_at = now()
		RETURNING `+configColumns,
		id, cfg.LEDEnabled, cfg.BuzzerEnabled, cfg.Mode, cfg.Sound).
		Scan(cfg.scanFields()...)
	if err != nil {
		return DeviceConfig{}, err
	}
	return cfg, nil
}

func (p *Postgres) UpdateSensorTiming(ctx context.Context, id string, timing SensorTiming) (DeviceConfig, error) {
	if err := p.ensureDevice(ctx, id); err != nil {
		return DeviceConfig{}, err
	}

	var c DeviceConfig
	err := p.pool.QueryRow(ctx, `
		UPDATE devices SET warmup_s = $2, min_active_ms = $3, cooldown_s = $4, updated_at = now()
		WHERE id = $1
		RETURNING `+configColumns, id, timing.WarmupS, timing.MinActiveMs, timing.CooldownS).
		Scan(c.scanFields()...)
	if err != nil {
		return DeviceConfig{}, err
	}
	return c, nil
}

// ArmAfter queues an arm command for the device's next config poll and sets the
// expected deadline so dashboards start the countdown right away.
func (p *Postgres) ArmAfter(ctx context.Context, id string, delayS int64) error {
	if err := p.ensureDevice(ctx, id); err != nil {
		return err
	}
	_, err := p.pool.Exec(ctx, `UPDATE devices
		SET armed = true, arm_revision = arm_revision + 1, arm_delay_s = $2,
		    warmup_until = CASE WHEN $2 > 0 THEN $3 + $2 END, updated_at = now()
		WHERE id = $1`, id, delayS, time.Now().Unix())
	return err
}

// Disarm stops reacting to motion. In continuous mode it also advances the alarm
// revision, so the device ends an alarm the server may not have heard about yet.
func (p *Postgres) Disarm(ctx context.Context, id string) error {
	if err := p.ensureDevice(ctx, id); err != nil {
		return err
	}
	_, err := p.pool.Exec(ctx, `UPDATE devices
		SET armed = false, warmup_until = NULL,
		    alarm_revision = alarm_revision + CASE WHEN mode = 'continuous' THEN 1 ELSE 0 END,
		    alarm_active = false, updated_at = now()
		WHERE id = $1`, id)
	return err
}

func (p *Postgres) RecordHeartbeat(ctx context.Context, id string, alarm *AlarmReport) error {
	var revision *int64
	var active bool
	var warmup int64
	var defaults *SensorDefaults
	if alarm != nil {
		revision = &alarm.Revision
		active = alarm.Active
		warmup = alarm.WarmupRemaining
		defaults = alarm.Defaults
	}
	_, err := p.pool.Exec(ctx, `
		INSERT INTO devices (id, last_heartbeat, applied_alarm_revision, warmup_until, sensor_defaults)
		VALUES ($1, $2, CASE WHEN $3::bigint = 0 THEN $3 END, CASE WHEN $5::bigint > 0 THEN $2 + $5 END, $6::jsonb)
		ON CONFLICT (id) DO UPDATE
		SET last_heartbeat = EXCLUDED.last_heartbeat,
		    applied_alarm_revision = CASE WHEN $3 = devices.alarm_revision THEN $3 ELSE devices.applied_alarm_revision END,
		    alarm_active = CASE WHEN $3 = devices.alarm_revision THEN devices.mode = 'continuous' AND $4 ELSE devices.alarm_active END,
		    warmup_until = EXCLUDED.warmup_until,
		    sensor_defaults = COALESCE(EXCLUDED.sensor_defaults, devices.sensor_defaults),
		    updated_at = now()`, id, time.Now().Unix(), revision, active, warmup, defaults)
	return err
}

func (p *Postgres) RearmAlarm(ctx context.Context, id string, revision int64) error {
	result, err := p.pool.Exec(ctx, `UPDATE devices SET alarm_revision = alarm_revision + 1, updated_at = now()
		WHERE id = $1 AND mode = 'continuous' AND alarm_active AND alarm_revision = $2
		AND applied_alarm_revision = alarm_revision AND last_heartbeat >= $3`,
		id, revision, time.Now().Add(-onlineWindow).Unix())
	if err == nil && result.RowsAffected() == 0 {
		return ErrAlarmNotRearmable
	}
	return err
}

func (p *Postgres) GetStatus(ctx context.Context, id string) (DeviceStatus, error) {
	if err := p.ensureDevice(ctx, id); err != nil {
		return DeviceStatus{}, err
	}

	var s DeviceStatus
	err := p.pool.QueryRow(ctx, `SELECT `+statusColumns+` FROM devices WHERE id = $1`, id).
		Scan(s.scanFields()...)
	if err != nil {
		return DeviceStatus{}, err
	}
	s.Online = isOnline(s.LastHeartbeat)
	return s, nil
}

func (p *Postgres) ListDetections(ctx context.Context, id string, limit, offset int) ([]Detection, error) {
	if err := p.ensureDevice(ctx, id); err != nil {
		return nil, err
	}

	rows, err := p.pool.Query(ctx, `
		SELECT id::text, ts, kind
		FROM detections
		WHERE device_id = $1
		ORDER BY ts DESC, id
		LIMIT $2 OFFSET $3`, id, limit, offset)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	detections := []Detection{}
	for rows.Next() {
		var d Detection
		if err := rows.Scan(&d.ID, &d.TS, &d.Kind); err != nil {
			return nil, err
		}
		detections = append(detections, d)
	}
	return detections, rows.Err()
}

func (p *Postgres) CreateDetection(ctx context.Context, id string, ts int64, kind string) (Detection, error) {
	if err := p.ensureDevice(ctx, id); err != nil {
		return Detection{}, err
	}

	var d Detection
	err := p.pool.QueryRow(ctx, `
		INSERT INTO detections (device_id, ts, kind)
		VALUES ($1, $2, $3)
		RETURNING id::text, ts, kind`, id, ts, kind).Scan(&d.ID, &d.TS, &d.Kind)
	if err != nil {
		return Detection{}, err
	}
	return d, nil
}

func (p *Postgres) ClearDetections(ctx context.Context, id string) error {
	_, err := p.pool.Exec(ctx, `DELETE FROM detections WHERE device_id = $1`, id)
	return err
}

func (p *Postgres) ensureDevice(ctx context.Context, id string) error {
	_, err := p.pool.Exec(ctx, `INSERT INTO devices (id) VALUES ($1) ON CONFLICT (id) DO NOTHING`, id)
	return err
}

func isOnline(last *int64) bool {
	if last == nil {
		return false
	}
	return time.Now().Unix()-*last <= int64(onlineWindow/time.Second)
}
