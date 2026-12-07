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
  assert.equal(dashboardCopy['pt-BR'].continuous, 'Normal');
  assert.equal(dashboardCopy['pt-BR'].normal, 'Teste');
  assert.equal(dashboardCopy['en-US'].normal, 'Test');
  assert.equal(dashboardCopy['pt-BR'].confirmClear('ESP32'), 'Apagar o histórico de ESP32?');
  assert.equal(dashboardCopy['en-US'].confirmClear('ESP32'), 'Clear the history for ESP32?');
});

test('labels every buzzer sound preset in both languages', async () => {
  const { buzzerSounds } = await import('../src/types.ts');
  for (const language of ['pt-BR', 'en-US']) {
    for (const sound of buzzerSounds) {
      assert.ok(dashboardCopy[language].sounds[sound], `${language} ${sound}`);
    }
  }
  assert.equal(dashboardCopy['pt-BR'].sounds.siren, 'Sirene');
});

test('counts the sensor warm-up down from the reported deadline', async () => {
  const { warmupSecondsLeft } = await import('../src/warmup.ts');
  assert.equal(warmupSecondsLeft(null, 0), 0);
  assert.equal(warmupSecondsLeft(160, 100_000), 60);
  assert.equal(warmupSecondsLeft(160, 159_200), 1);
  assert.equal(warmupSecondsLeft(160, 161_000), 0);
  assert.equal(dashboardCopy['pt-BR'].warmingUp(42), 'Armando em 42s');
  assert.equal(dashboardCopy['pt-BR'].armIn(15), 'Armar em 15 s');
});
