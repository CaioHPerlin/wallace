import assert from 'node:assert/strict';
import test from 'node:test';

import { appendLog, deviceChanges, logLimit } from '../src/eventLog.ts';

const device = {
  device_id: 'AA:BB',
  name: 'Hall',
  online: true,
  last_heartbeat: 1700000000,
  mode: 'normal',
  led_enabled: true,
  buzzer_enabled: true,
  alarm_revision: 0,
  alarm_supported: true,
  alarm_active: false,
  rearm_pending: false,
};
const kinds = (entries) => entries.map((entry) => entry.kind);

test('logs a new heartbeat only when the timestamp changes', () => {
  assert.deepEqual(kinds(deviceChanges([], [device], 0)), ['heartbeat']);
  assert.deepEqual(deviceChanges([device], [device], 0), []);
  const next = { ...device, last_heartbeat: 1700000020 };
  const [entry] = deviceChanges([device], [next], 0);
  assert.equal(entry.ts, 1700000020000);
});

test('logs connectivity, settings, and name changes', () => {
  const next = { ...device, online: false, led_enabled: false, name: 'Door' };
  const entries = deviceChanges([device], [next], 5);
  assert.deepEqual(kinds(entries), ['offline', 'config', 'renamed']);
  assert.equal(entries[1].detail, 'mode=normal led=off buzzer=on');
});

test('keeps the newest entries first within the limit', () => {
  const entry = (ts) => ({ id: String(ts), ts, device_id: 'AA:BB', kind: 'detection' });
  const log = appendLog([entry(1)], [entry(3), entry(2)]);
  assert.deepEqual(
    log.map((item) => item.ts),
    [3, 2, 1],
  );
  const full = Array.from({ length: logLimit + 5 }, (_, index) => entry(index));
  assert.equal(appendLog([], full).length, logLimit);
});
