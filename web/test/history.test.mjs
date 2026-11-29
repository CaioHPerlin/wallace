import assert from 'node:assert/strict';
import test from 'node:test';

import { mergeDetections } from '../src/history.ts';

const older = { id: 'old', ts: 1700000000, kind: 'detection' };
const newer = { id: 'new', ts: 1700000001, kind: 'alarm_active' };

test('merges a live event with a matching history entry by server ID', () => {
  assert.deepEqual(mergeDetections([newer], [older, { ...newer }]), [newer, older]);
});

test('preserves new events that arrive while loading a cleared history', () => {
  assert.deepEqual(mergeDetections([newer], []), [newer]);
});

test('keeps only the latest 50 events during continuous alarms', () => {
  const updates = Array.from({ length: 60 }, (_, ts) => ({ ...newer, id: String(ts), ts }));
  assert.deepEqual(mergeDetections([], updates), updates.slice(-50).reverse());
});
