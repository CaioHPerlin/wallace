import assert from 'node:assert/strict';
import test from 'node:test';

import { alertingDevices } from '../src/alerts.ts';

const device = (id, extra = {}) => ({
  device_id: id,
  mode: 'normal',
  alarm_active: false,
  armed: true,
  ...extra,
});

test('alerts for active continuous alarms and recent detections only', () => {
  const devices = [
    device('siren', { mode: 'continuous', alarm_active: true }),
    device('recent'),
    device('old'),
    device('quiet'),
    device('disarmed', { armed: false, mode: 'continuous', alarm_active: true }),
  ];
  const ringing = { recent: 2000, old: 500, disarmed: 2000 };
  const ids = alertingDevices(devices, ringing, 1000).map((d) => d.device_id);
  assert.deepEqual(ids, ['siren', 'recent']);
});
