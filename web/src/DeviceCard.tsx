import { useEffect, useState } from 'react';
import { dashboardCopy } from './language';
import type { Language } from './language';
import { buzzerSounds } from './types';
import { warmupSecondsLeft } from './warmup';
import SensorSettingsDialog from './SensorSettingsDialog';
import type {
  BuzzerSound,
  Detection,
  DetectionMode,
  Device,
  DeviceConfigUpdate,
  SensorTiming,
} from './types';

interface DeviceCardProps {
  device: Device;
  language: Language;
  detections: Detection[];
  selected: boolean;
  onSelect: (deviceId: string) => void;
  onRename: (deviceId: string, name: string) => Promise<void>;
  onUpdateConfig: (deviceId: string, config: DeviceConfigUpdate) => Promise<void>;
  onClearHistory: (deviceId: string) => Promise<void>;
  onDisarm: (deviceId: string) => Promise<void>;
  alerting: boolean;
  onUpdateSensorTiming: (deviceId: string, timing: SensorTiming) => Promise<void>;
  onArm: (deviceId: string, delaySeconds: number) => Promise<void>;
}

type ActionError = 'saveError' | 'renameError' | 'clearError' | 'disarmError' | 'armError';

// Long enough to walk out of the room after pressing the button.
const armDelaySeconds = 15;

export default function DeviceCard({
  device,
  language,
  detections,
  selected,
  onSelect,
  onRename,
  onUpdateConfig,
  onClearHistory,
  onDisarm,
  alerting,
  onUpdateSensorTiming,
  onArm,
}: DeviceCardProps) {
  const [editing, setEditing] = useState(false);
  const [draft, setDraft] = useState(device.name);
  const [savingConfig, setSavingConfig] = useState(false);
  const [clearing, setClearing] = useState(false);
  const [arming, setArming] = useState(false);
  const [settingsOpen, setSettingsOpen] = useState(false);
  const [actionError, setActionError] = useState<ActionError | null>(null);
  const [now, setNow] = useState(() => Date.now());

  const warmupUntil = device.online ? device.warmup_until : null;
  const warmupLeft = warmupSecondsLeft(warmupUntil, now);
  useEffect(() => {
    if (warmupUntil === null) return;
    const tick = () => setNow(Date.now());
    const first = window.setTimeout(tick, 0);
    const timer = window.setInterval(tick, 1000);
    return () => {
      window.clearTimeout(first);
      window.clearInterval(timer);
    };
  }, [warmupUntil]);

  const copy = dashboardCopy[language];
  const displayName = device.name || device.device_id;
  const continuous = device.mode === 'continuous';
  const armed = device.armed !== false;
  const formatTimestamp = (ts: number | null) =>
    ts === null ? copy.never : new Date(ts * 1000).toLocaleTimeString(language);

  const submitRename = async () => {
    setEditing(false);
    const next = draft.trim();
    if (next === displayName || next === '') return;
    setActionError(null);
    try {
      await onRename(device.device_id, next);
    } catch {
      setActionError('renameError');
    }
  };

  const saveConfig = async (changes: Partial<DeviceConfigUpdate>) => {
    setSavingConfig(true);
    setActionError(null);
    try {
      await onUpdateConfig(device.device_id, {
        led_enabled: device.led_enabled,
        buzzer_enabled: device.buzzer_enabled,
        ...changes,
      });
    } catch {
      setActionError('saveError');
    } finally {
      setSavingConfig(false);
    }
  };

  const clearHistory = async () => {
    if (!window.confirm(copy.confirmClear(displayName))) return;
    setClearing(true);
    setActionError(null);
    try {
      await onClearHistory(device.device_id);
    } catch {
      setActionError('clearError');
    } finally {
      setClearing(false);
    }
  };

  const arm = async (delaySeconds: number) => {
    setArming(true);
    setActionError(null);
    try {
      await onArm(device.device_id, delaySeconds);
    } catch {
      setActionError('armError');
    } finally {
      setArming(false);
    }
  };

  const disarm = async () => {
    setArming(true);
    setActionError(null);
    try {
      await onDisarm(device.device_id);
    } catch {
      setActionError('disarmError');
    } finally {
      setArming(false);
    }
  };

  return (
    <article
      className={`device-card${selected ? ' is-selected' : ''}${alerting ? ' is-alerting' : ''}`}
    >
      <div className="device-main" onClick={() => onSelect(device.device_id)}>
        <span className={`status-dot ${device.online ? 'status-online' : 'status-offline'}`} />
        <span className="device-identity">
          {editing ? (
            <input
              className="device-name-input"
              autoFocus
              value={draft}
              onChange={(event) => setDraft(event.target.value)}
              onClick={(event) => event.stopPropagation()}
              onBlur={() => void submitRename()}
              onKeyDown={(event) => {
                if (event.key === 'Enter') {
                  event.preventDefault();
                  void submitRename();
                } else if (event.key === 'Escape') {
                  setEditing(false);
                }
              }}
            />
          ) : (
            <>
              <button
                type="button"
                className="device-name"
                onClick={(event) => {
                  event.stopPropagation();
                  setDraft(displayName);
                  setEditing(true);
                }}
              >
                {displayName}
              </button>
              <button
                type="button"
                className="device-id device-select"
                aria-expanded={selected}
                aria-label={copy.details(displayName)}
                onClick={(event) => {
                  event.stopPropagation();
                  onSelect(device.device_id);
                }}
              >
                {device.device_id}
              </button>
            </>
          )}
        </span>
        <div className="device-actions">
          <span className={`device-state ${device.online ? 'is-online' : 'is-offline'}`}>
            {device.online ? copy.online : copy.offline}
          </span>
          <button
            type="button"
            className="history-clear"
            aria-label={copy.settings}
            title={copy.settings}
            onClick={(event) => {
              event.stopPropagation();
              setSettingsOpen(true);
            }}
          >
            <svg viewBox="0 0 24 24" fill="none" aria-hidden="true">
              <circle cx="12" cy="12" r="3" />
              <path d="M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z" />
            </svg>
          </button>
          <button
            type="button"
            className="history-clear"
            aria-label={copy.clearHistory}
            title={copy.clearHistory}
            disabled={clearing}
            onClick={(event) => {
              event.stopPropagation();
              void clearHistory();
            }}
          >
            <svg viewBox="0 0 24 24" fill="none" aria-hidden="true">
              <path d="M4 11a8 8 0 1 1 2 6m-2-6V5m0 6h6" />
            </svg>
          </button>
        </div>
      </div>

      {settingsOpen && (
        <SensorSettingsDialog
          open
          timing={device}
          defaults={device.sensor_defaults ?? null}
          copy={copy}
          onClose={() => setSettingsOpen(false)}
          onSave={(timing) => onUpdateSensorTiming(device.device_id, timing)}
        />
      )}
      <div className={`device-alarm ${alerting ? 'is-sounding' : 'is-warmup'}`}>
        {alerting ? (
          <span className="alarm-status" role="alert">
            {copy.alarmActive}
          </span>
        ) : !armed ? (
          <span>{copy.disarmed}</span>
        ) : warmupLeft > 0 ? (
          <span className="warmup-status" role="status">
            <span className="spinner" aria-hidden="true" />
            {copy.warmingUp(warmupLeft)}
          </span>
        ) : (
          <span className="armed-status">{copy.armed}</span>
        )}
        <span className="arm-actions">
          {!armed && (
            <button type="button" disabled={arming} onClick={() => void arm(armDelaySeconds)}>
              {copy.armIn(armDelaySeconds)}
            </button>
          )}
          {(!armed || warmupLeft > 0) && (
            <button type="button" disabled={arming} onClick={() => void arm(0)}>
              {copy.armNow}
            </button>
          )}
          {armed && (
            <button
              type="button"
              className="disarm-button"
              disabled={arming}
              onClick={() => void disarm()}
            >
              {copy.disarm}
            </button>
          )}
        </span>
      </div>
      {actionError && (
        <p className="device-action-error" role="alert">
          {copy[actionError]}
        </p>
      )}

      {selected && (
        <div className="device-details">
          <div className="device-controls">
            <label className="device-mode">
              <span>{copy.mode}</span>
              <select
                value={device.mode ?? 'normal'}
                disabled={!device.alarm_supported || savingConfig}
                onChange={(event) => void saveConfig({ mode: event.target.value as DetectionMode })}
              >
                <option value="normal">{copy.normal}</option>
                <option value="continuous">{copy.continuous}</option>
              </select>
            </label>
            <label className="device-mode">
              <span>{copy.sound}</span>
              <select
                value={device.sound ?? 'beep'}
                disabled={savingConfig}
                onChange={(event) => void saveConfig({ sound: event.target.value as BuzzerSound })}
              >
                {buzzerSounds.map((sound) => (
                  <option key={sound} value={sound}>
                    {copy.sounds[sound]}
                  </option>
                ))}
              </select>
            </label>
            <label className="toggle">
              <input
                type="checkbox"
                checked={device.led_enabled}
                disabled={savingConfig}
                onChange={() => void saveConfig({ led_enabled: !device.led_enabled })}
              />
              <span>LED</span>
            </label>
            <label className="toggle">
              <input
                type="checkbox"
                checked={device.buzzer_enabled}
                disabled={savingConfig || continuous}
                onChange={() => void saveConfig({ buzzer_enabled: !device.buzzer_enabled })}
              />
              <span>{copy.buzzer}</span>
            </label>
            <span className="device-heartbeat">
              {copy.lastHeartbeat}: {formatTimestamp(device.last_heartbeat)}
            </span>
          </div>
          {continuous && <p className="device-mode-note">{copy.buzzerNote}</p>}
          {!device.alarm_supported && <p className="device-mode-note">{copy.updateNote}</p>}
          {!device.online && <p className="device-mode-note">{copy.reconnectNote}</p>}

          <div className="detection-list">
            <h3>{copy.recentDetections}</h3>
            {detections.length === 0 ? (
              <p className="empty">{copy.noDetections}</p>
            ) : (
              <ul>
                {detections.map((detection) => (
                  <li key={detection.id}>
                    <span>
                      {detection.kind === 'alarm_active' ? copy.alarmActive : copy.detection}
                    </span>
                    <time dateTime={new Date(detection.ts * 1000).toISOString()}>
                      {formatTimestamp(detection.ts)}
                    </time>
                  </li>
                ))}
              </ul>
            )}
          </div>
        </div>
      )}
    </article>
  );
}
