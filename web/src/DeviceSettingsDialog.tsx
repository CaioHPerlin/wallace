import { useEffect, useRef, useState } from 'react';
import type { DashboardCopy } from './language';
import { draftFromTiming, timingFromDraft } from './sensorTiming';
import type { TimingDraft } from './sensorTiming';
import { buzzerSounds } from './types';
import type { BuzzerSound, DetectionMode, Device, DeviceConfigUpdate, SensorTiming } from './types';

interface DeviceSettingsDialogProps {
  device: Device;
  copy: DashboardCopy;
  onClose: () => void;
  onSave: (config: DeviceConfigUpdate, timing: SensorTiming) => Promise<void>;
}

const factoryConfig: Required<DeviceConfigUpdate> = {
  led_enabled: true,
  buzzer_enabled: true,
  mode: 'continuous',
  sound: 'beep',
};
const factoryTiming: SensorTiming = { warmup_s: null, min_active_ms: null, cooldown_s: null };

export default function DeviceSettingsDialog({
  device,
  copy,
  onClose,
  onSave,
}: DeviceSettingsDialogProps) {
  const dialog = useRef<HTMLDialogElement>(null);
  const defaults = device.sensor_defaults ?? null;
  const [config, setConfig] = useState<Required<DeviceConfigUpdate>>(() => ({
    led_enabled: device.led_enabled,
    buzzer_enabled: device.buzzer_enabled,
    mode: device.mode ?? 'normal',
    sound: device.sound ?? 'beep',
  }));
  const [draft, setDraft] = useState<TimingDraft>(() => draftFromTiming(device, defaults));
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    const element = dialog.current;
    if (element && !element.open) element.showModal();
  }, []);

  const save = async (nextConfig: Required<DeviceConfigUpdate>, timing: SensorTiming | null) => {
    if (timing === null) {
      setError(copy.timingInvalid);
      return;
    }
    setSaving(true);
    setError(null);
    try {
      await onSave(nextConfig, timing);
      onClose();
    } catch {
      setError(copy.timingError);
    } finally {
      setSaving(false);
    }
  };

  const fields: [keyof SensorTiming, string, string, string][] = [
    ['warmup_s', copy.warmupLabel, copy.warmupHint, 's'],
    ['min_active_ms', copy.minActiveLabel, copy.minActiveHint, 'ms'],
    ['cooldown_s', copy.cooldownLabel, copy.cooldownHint, 's'],
  ];

  return (
    <dialog ref={dialog} className="settings-dialog" onClose={onClose}>
      <form
        method="dialog"
        onSubmit={(event) => {
          event.preventDefault();
          void save(config, timingFromDraft(draft, defaults));
        }}
      >
        <h3>{copy.alarmSettings}</h3>
        <label className="settings-field">
          <span className="settings-label">
            {copy.mode}
            <small>{copy.modeHint}</small>
          </span>
          <select
            value={config.mode}
            disabled={saving || !device.alarm_supported}
            onChange={(event) =>
              setConfig({ ...config, mode: event.target.value as DetectionMode })
            }
          >
            <option value="continuous">{copy.continuous}</option>
            <option value="normal">{copy.normal}</option>
          </select>
        </label>
        <label className="settings-field">
          <span className="settings-label">{copy.sound}</span>
          <select
            value={config.sound}
            disabled={saving}
            onChange={(event) => setConfig({ ...config, sound: event.target.value as BuzzerSound })}
          >
            {buzzerSounds.map((sound) => (
              <option key={sound} value={sound}>
                {copy.sounds[sound]}
              </option>
            ))}
          </select>
        </label>
        <label className="settings-field is-toggle">
          <span className="settings-label">LED</span>
          <input
            type="checkbox"
            checked={config.led_enabled}
            disabled={saving}
            onChange={() => setConfig({ ...config, led_enabled: !config.led_enabled })}
          />
        </label>
        <label className="settings-field is-toggle">
          <span className="settings-label">{copy.buzzer}</span>
          <input
            type="checkbox"
            checked={config.buzzer_enabled}
            disabled={saving}
            onChange={() => setConfig({ ...config, buzzer_enabled: !config.buzzer_enabled })}
          />
        </label>

        <h3 className="settings-section">{copy.sensorTiming}</h3>
        {fields.map(([key, label, hint, unit]) => (
          <label key={key} className="settings-field">
            <span className="settings-label">
              {label}
              <small>{hint}</small>
              {defaults && (
                <small>
                  {copy.boardDefaultValue(defaults[key], unit)}
                  {device[key] !== null && device[key] !== defaults[key]
                    ? ` · ${copy.customized}`
                    : ''}
                </small>
              )}
            </span>
            <span className="settings-input">
              <input
                type="text"
                inputMode="numeric"
                pattern="[0-9]*"
                placeholder={copy.boardDefault}
                value={draft[key]}
                disabled={saving}
                onChange={(event) => setDraft({ ...draft, [key]: event.target.value })}
              />
              <span>{unit}</span>
            </span>
          </label>
        ))}
        <p className="device-mode-note">{copy.timingNote}</p>
        {error && (
          <p className="device-timing-error" role="alert">
            {error}
          </p>
        )}
        <div className="settings-actions">
          <button
            type="button"
            className="settings-secondary"
            disabled={saving}
            onClick={() => {
              setConfig(factoryConfig);
              setDraft(draftFromTiming(factoryTiming, defaults));
              void save(factoryConfig, factoryTiming);
            }}
          >
            {copy.restoreDefaults}
          </button>
          <span className="settings-spacer" />
          <button type="button" className="settings-secondary" onClick={onClose}>
            {copy.cancel}
          </button>
          <button type="submit" className="settings-primary" disabled={saving}>
            {copy.save}
          </button>
        </div>
      </form>
    </dialog>
  );
}
