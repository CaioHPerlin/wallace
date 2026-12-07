import { useState } from 'react';
import type { DashboardCopy } from './language';
import { draftFromTiming, timingFromDraft, timingLimits } from './sensorTiming';
import type { TimingDraft } from './sensorTiming';
import type { SensorTiming } from './types';

interface SensorTimingFormProps {
  timing: SensorTiming;
  copy: DashboardCopy;
  onSave: (timing: SensorTiming) => Promise<void>;
}

const emptyTiming: SensorTiming = { warmup_s: null, min_active_ms: null, cooldown_s: null };

export default function SensorTimingForm({ timing, copy, onSave }: SensorTimingFormProps) {
  const [draft, setDraft] = useState<TimingDraft>(() => draftFromTiming(timing));
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const save = async (next: SensorTiming | null) => {
    if (next === null) {
      setError(copy.timingInvalid);
      return;
    }
    setSaving(true);
    setError(null);
    try {
      await onSave(next);
    } catch {
      setError(copy.timingError);
    } finally {
      setSaving(false);
    }
  };

  const fields: [keyof SensorTiming, string][] = [
    ['warmup_s', copy.warmupLabel],
    ['min_active_ms', copy.minActiveLabel],
    ['cooldown_s', copy.cooldownLabel],
  ];

  return (
    <form
      className="sensor-timing"
      onSubmit={(event) => {
        event.preventDefault();
        void save(timingFromDraft(draft));
      }}
    >
      <h3>{copy.sensorTiming}</h3>
      <div className="device-controls">
        {fields.map(([key, label]) => (
          <label key={key} className="device-mode">
            <span>{label}</span>
            <input
              type="number"
              inputMode="numeric"
              min={timingLimits[key][0]}
              max={timingLimits[key][1]}
              placeholder={copy.boardDefault}
              value={draft[key]}
              disabled={saving}
              onChange={(event) => setDraft({ ...draft, [key]: event.target.value })}
            />
          </label>
        ))}
        <button type="submit" disabled={saving}>
          {copy.save}
        </button>
        <button
          type="button"
          disabled={saving}
          onClick={() => {
            setDraft(draftFromTiming(emptyTiming));
            void save(emptyTiming);
          }}
        >
          {copy.restoreDefaults}
        </button>
      </div>
      <p className="device-mode-note">{copy.timingNote}</p>
      {error && (
        <p className="device-mode-note device-timing-error" role="alert">
          {error}
        </p>
      )}
    </form>
  );
}
