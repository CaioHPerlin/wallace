import type { SensorTiming } from './types';

export const timingLimits: Record<keyof SensorTiming, [number, number]> = {
  warmup_s: [0, 300],
  min_active_ms: [50, 5000],
  cooldown_s: [0, 60],
};

export type TimingDraft = Record<keyof SensorTiming, string>;

export function draftFromTiming(timing: SensorTiming): TimingDraft {
  return {
    warmup_s: timing.warmup_s?.toString() ?? '',
    min_active_ms: timing.min_active_ms?.toString() ?? '',
    cooldown_s: timing.cooldown_s?.toString() ?? '',
  };
}

// An empty field restores the board default; null means a value is invalid.
export function timingFromDraft(draft: TimingDraft): SensorTiming | null {
  const timing: SensorTiming = { warmup_s: null, min_active_ms: null, cooldown_s: null };
  for (const key of Object.keys(timingLimits) as (keyof SensorTiming)[]) {
    const text = draft[key].trim();
    if (text === '') continue;
    const value = Number(text);
    const [low, high] = timingLimits[key];
    if (!Number.isInteger(value) || value < low || value > high) return null;
    timing[key] = value;
  }
  return timing;
}
