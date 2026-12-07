import type { Device } from './types';

export type LogKind =
  | 'heartbeat'
  | 'online'
  | 'offline'
  | 'detection'
  | 'alarm_active'
  | 'history_cleared'
  | 'config'
  | 'renamed';

export interface LogEntry {
  id: string;
  ts: number;
  device_id: string;
  kind: LogKind;
  detail?: string;
}

export const logLimit = 200;

export function appendLog(log: LogEntry[], entries: LogEntry[]): LogEntry[] {
  if (entries.length === 0) return log;
  return [...entries, ...log].sort((a, b) => b.ts - a.ts).slice(0, logLimit);
}

function configDetail(device: Device): string {
  return `mode=${device.mode ?? 'normal'} led=${device.led_enabled ? 'on' : 'off'} buzzer=${
    device.buzzer_enabled ? 'on' : 'off'
  }`;
}

// The API keeps only each device's latest state, so heartbeats, connectivity changes, and
// settings changes are inferred by comparing consecutive device polls.
export function deviceChanges(previous: Device[], next: Device[], now: number): LogEntry[] {
  const before = new Map(previous.map((device) => [device.device_id, device]));
  const entries: LogEntry[] = [];
  const add = (device: Device, kind: LogKind, ts = now, detail?: string) =>
    entries.push({
      id: `${device.device_id}-${kind}-${ts}-${entries.length}`,
      ts,
      device_id: device.device_id,
      kind,
      detail,
    });

  for (const device of next) {
    const old = before.get(device.device_id);
    if (device.last_heartbeat !== null && device.last_heartbeat !== old?.last_heartbeat) {
      add(device, 'heartbeat', device.last_heartbeat * 1000);
    }
    if (old && old.online !== device.online) add(device, device.online ? 'online' : 'offline');
    if (old && configDetail(old) !== configDetail(device)) {
      add(device, 'config', now, configDetail(device));
    }
    if (old && old.name !== device.name) add(device, 'renamed', now, device.name);
  }
  return entries;
}
