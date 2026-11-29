import assert from 'node:assert/strict';
import test from 'node:test';

import { dashboardCopy, resolveLanguage } from '../src/language.ts';

test('prefers the saved dashboard language over the browser locale', () => {
  assert.equal(resolveLanguage('pt-BR', ['en-US']), 'pt-BR');
  assert.equal(resolveLanguage('en-US', ['pt-BR']), 'en-US');
});

test('uses the first supported browser language with a fallback to English', () => {
  assert.equal(resolveLanguage(null, ['fr-FR', 'pt-PT']), 'pt-BR');
  assert.equal(resolveLanguage('invalid', ['en-GB', 'pt-BR']), 'en-US');
  assert.equal(resolveLanguage(null, ['fr-FR']), 'en-US');
});

test('translates alarm actions and names in the clear history prompt', () => {
  assert.equal(dashboardCopy['pt-BR'].continuous, 'Detecção constante');
  assert.equal(dashboardCopy['en-US'].continuous, 'Continuous detection');
  assert.equal(dashboardCopy['pt-BR'].confirmClear('ESP32'), 'Apagar o histórico de ESP32?');
  assert.equal(dashboardCopy['en-US'].confirmClear('ESP32'), 'Clear the history for ESP32?');
});
