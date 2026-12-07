import type { SensorDefaults, SensorTiming } from './types';

export const timingLimits: Record<keyof SensorTiming, [number, number]> = {
  warmup_s: [0, 300],
  min_active_ms: [50, 5000],
  cooldown_s: [0, 60],
};

export type TimingDraft = Record<keyof SensorTiming, string>;

const timingKeys = Object.keys(timingLimits) as (keyof SensorTiming)[];

// Shows the value in effect: the dashboard override, or the board default.
export function draftFromTiming(
  timing: SensorTiming,
  defaults: SensorDefaults | null = null,
): TimingDraft {
  const draft = {} as TimingDraft;
  for (const key of timingKeys) {
    draft[key] = (timing[key] ?? defaults?.[key])?.toString() ?? '';
  }
  return draft;
}

// An empty field or the board default stores no override; null means a value is invalid.
export function timingFromDraft(
  draft: TimingDraft,
  defaults: SensorDefaults | null = null,
): SensorTiming | null {
  const timing: SensorTiming = { warmup_s: null, min_active_ms: null, cooldown_s: null };
  for (const key of timingKeys) {
    const text = draft[key].trim();
    if (text === '') continue;
    const value = Number(text);
    const [low, high] = timingLimits[key];
    if (!Number.isInteger(value) || value < low || value > high) return null;
    timing[key] = value === defaults?.[key] ? null : value;
  }
  return timing;
}
