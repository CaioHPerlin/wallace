import type { Device } from './types';

// A normal-mode alert sounds for one second; the banner stays a little longer so
// it is noticed from across the room.
export const detectionAlertMs = 5000;

export function alertingDevices(
  devices: Device[],
  ringingUntil: Record<string, number>,
  nowMs: number,
): Device[] {
  return devices.filter(
    (device) =>
      device.armed !== false &&
      ((device.mode === 'continuous' && device.alarm_active) ||
        (ringingUntil[device.device_id] ?? 0) > nowMs),
  );
}
