import type { Detection } from './types';

export function mergeDetections(recent: Detection[], history: Detection[]): Detection[] {
  const unique = new Map([...history, ...recent].map((detection) => [detection.id, detection]));
  return [...unique.values()].sort((a, b) => b.ts - a.ts || a.id.localeCompare(b.id)).slice(0, 50);
}

export interface Trigger {
  id: string;
  start: number;
  end: number;
}

// Alarm updates arrive every 5 s while an alarm sounds, so events closer than
// this belong to the same trigger.
const triggerGapSeconds = 10;

export function groupTriggers(detections: Detection[]): Trigger[] {
  const ascending = [...detections].sort((a, b) => a.ts - b.ts);
  const triggers: Trigger[] = [];
  for (const detection of ascending) {
    const last = triggers.at(-1);
    if (last && detection.ts - last.end <= triggerGapSeconds) {
      last.end = detection.ts;
    } else {
      triggers.push({ id: detection.id, start: detection.ts, end: detection.ts });
    }
  }
  return triggers.reverse();
}
