import assert from 'node:assert/strict';
import test from 'node:test';

import { draftFromTiming, timingFromDraft } from '../src/sensorTiming.ts';

test('empty timing fields restore the board defaults', () => {
  const draft = draftFromTiming({ warmup_s: 30, min_active_ms: null, cooldown_s: 0 });
  assert.deepEqual(draft, { warmup_s: '30', min_active_ms: '', cooldown_s: '0' });
  assert.deepEqual(timingFromDraft(draft), { warmup_s: 30, min_active_ms: null, cooldown_s: 0 });
});

test('rejects timing outside the device limits', () => {
  const valid = { warmup_s: '', min_active_ms: '', cooldown_s: '' };
  assert.equal(timingFromDraft({ ...valid, warmup_s: '301' }), null);
  assert.equal(timingFromDraft({ ...valid, min_active_ms: '10' }), null);
  assert.equal(timingFromDraft({ ...valid, cooldown_s: '1.5' }), null);
  assert.equal(timingFromDraft({ ...valid, cooldown_s: 'abc' }), null);
});

test('fills board defaults and saves them as no override', () => {
  const defaults = { warmup_s: 60, min_active_ms: 400, cooldown_s: 3 };
  const draft = draftFromTiming({ warmup_s: 10, min_active_ms: null, cooldown_s: null }, defaults);
  assert.deepEqual(draft, { warmup_s: '10', min_active_ms: '400', cooldown_s: '3' });
  assert.deepEqual(timingFromDraft({ ...draft, cooldown_s: '5' }, defaults), {
    warmup_s: 10,
    min_active_ms: null,
    cooldown_s: 5,
  });
});
