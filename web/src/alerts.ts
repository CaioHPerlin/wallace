import type { Device } from './types';

// Matches TestAlertMs in firmware/wallace/AlarmState.h, so the card lights up for
// as long as the LED and buzzer in Test mode.
export const detectionAlertMs = 3000;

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
