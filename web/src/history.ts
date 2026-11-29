import type { Detection } from './types';

export function mergeDetections(recent: Detection[], history: Detection[]): Detection[] {
  const unique = new Map([...history, ...recent].map((detection) => [detection.id, detection]));
  return [...unique.values()].sort((a, b) => b.ts - a.ts || a.id.localeCompare(b.id)).slice(0, 50);
}
