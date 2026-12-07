import { useEffect, useRef, useState } from 'react';
import type { DashboardCopy } from './language';
import { draftFromTiming, timingFromDraft } from './sensorTiming';
import type { TimingDraft } from './sensorTiming';
import type { SensorDefaults, SensorTiming } from './types';

interface SensorSettingsDialogProps {
  open: boolean;
  timing: SensorTiming;
  defaults: SensorDefaults | null;
  copy: DashboardCopy;
  onClose: () => void;
  onSave: (timing: SensorTiming) => Promise<void>;
}

const emptyTiming: SensorTiming = { warmup_s: null, min_active_ms: null, cooldown_s: null };

export default function SensorSettingsDialog({
  open,
  timing,
  defaults,
  copy,
  onClose,
  onSave,
}: SensorSettingsDialogProps) {
  const dialog = useRef<HTMLDialogElement>(null);
  const [draft, setDraft] = useState<TimingDraft>(() => draftFromTiming(timing, defaults));
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    const element = dialog.current;
    if (!element) return;
    if (open && !element.open) element.showModal();
    if (!open && element.open) element.close();
  }, [open]);

  const save = async (next: SensorTiming | null) => {
    if (next === null) {
      setError(copy.timingInvalid);
      return;
    }
    setSaving(true);
    setError(null);
    try {
      await onSave(next);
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
          void save(timingFromDraft(draft, defaults));
        }}
      >
        <h3>{copy.sensorTiming}</h3>
        {fields.map(([key, label, hint, unit]) => (
          <label key={key} className="settings-field">
            <span className="settings-label">
              {label}
              <small>{hint}</small>
              {defaults && (
                <small>
                  {copy.boardDefaultValue(defaults[key], unit)}
                  {timing[key] !== null && timing[key] !== defaults[key]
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
              setDraft(draftFromTiming(emptyTiming, defaults));
              void save(emptyTiming);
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
