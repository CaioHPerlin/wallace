import assert from 'node:assert/strict';
import test from 'node:test';

import { groupTriggers } from '../src/history.ts';

const event = (id, ts, kind = 'alarm_active') => ({ id, ts, kind });

test('groups alarm updates into one trigger and separates later triggers', () => {
  const detections = [
    event('e', 200, 'detection'),
    event('d', 120),
    event('c', 115),
    event('b', 110),
    event('a', 100, 'detection'),
  ];
  assert.deepEqual(groupTriggers(detections), [
    { id: 'e', start: 200, end: 200 },
    { id: 'a', start: 100, end: 120 },
  ]);
  assert.deepEqual(groupTriggers([]), []);
});
