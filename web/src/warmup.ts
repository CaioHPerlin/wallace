export function warmupSecondsLeft(warmupUntil: number | null, nowMs: number): number {
  if (warmupUntil === null) return 0;
  return Math.max(0, Math.ceil(warmupUntil - nowMs / 1000));
}
