import type { LogKind } from './eventLog';

export type Language = 'pt-BR' | 'en-US';

export const languageStorageKey = 'wallace.language';

const english = {
  pageTitle: 'WallAce · Motion security',
  description: 'WallAce motion alarm dashboard',
  home: 'WallAce home',
  language: 'Dashboard language',
  caption: 'MOTION SECURITY',
  yourSensors: 'YOUR SENSORS',
  devices: 'Devices',
  intro: 'Motion history and actuator controls for every connected sensor.',
  apiUnavailable: 'Unable to reach the API',
  gettingReady: 'GETTING READY',
  noSensors: 'No sensors connected yet.',
  setup:
    'Devices appear here after their first heartbeat. Flash the ESP32 firmware to get started.',
  footerName: 'WallAce Motion Security',
  footerCaption: 'Built for a little more peace of mind.',
  details: (name: string) => `Details for ${name}`,
  online: 'Online',
  offline: 'Offline',
  warmingUp: (seconds: number) => `Arming in ${seconds}s`,
  armed: 'Armed',
  disarmed: 'Disarmed',
  disarm: 'Disarm',
  disarmError: 'Unable to disarm the sensor.',
  alarmBanner: (name: string) => `Alarm sounding: ${name}`,
  armIn: (seconds: number) => `Arm in ${seconds} s`,
  armNow: 'Arm now',
  armError: 'Unable to arm the sensor.',
  settings: 'Device settings',
  cancel: 'Cancel',
  warmupHint: 'Ignores motion after power-on. 0–300 s.',
  minActiveHint: 'How long motion must last to count. 50–5000 ms.',
  cooldownHint: 'Minimum time between two detections. 0–60 s.',
  sensorTiming: 'Sensor timing',
  warmupLabel: 'Warm-up',
  minActiveLabel: 'Minimum motion',
  cooldownLabel: 'Interval between detections',
  boardDefault: 'default',
  boardDefaultValue: (value: number, unit: string) => `Board default: ${value} ${unit}`,
  customized: 'changed',
  save: 'Save',
  restoreDefaults: 'Restore defaults',
  timingNote: 'Changes reach the device within a few seconds.',
  timingInvalid: 'Use whole numbers: warm-up 0–300 s, motion 50–5000 ms, interval 0–60 s.',
  timingError: 'Unable to save the sensor timing.',
  clearHistory: 'Clear history',
  confirmClear: (name: string) => `Clear the history for ${name}?`,
  alarmActive: 'Alarm active',
  rearm: 'Rearm alarm',
  rearming: 'Rearming…',
  mode: 'Mode',
  normal: 'Normal',
  continuous: 'Continuous detection',
  buzzer: 'Buzzer',
  sound: 'Sound',
  sounds: { beep: 'Beep', siren: 'Siren', chime: 'Chime', two_tone: 'Two-tone' },
  lastHeartbeat: 'Last heartbeat',
  never: 'never',
  buzzerNote: 'The buzzer sounds when the alarm is active.',
  updateNote: 'Update the device firmware to enable Continuous detection.',
  reconnectNote: 'Settings apply when the device reconnects.',
  recentDetections: 'Recent detections',
  noDetections: 'No detections yet.',
  detection: 'Detection',
  saveError: 'Unable to save device settings.',
  renameError: 'Unable to rename the device.',
  clearError: 'Unable to clear the detection history.',
  rearmError: 'Unable to rearm the alarm.',
  tabs: 'Dashboard sections',
  eventLog: 'Event log',
  eventLogNote: 'Events this dashboard has seen since it opened, newest first.',
  noEvents: 'No events yet. Heartbeats arrive every 20 seconds.',
  logKinds: {
    heartbeat: 'Heartbeat',
    online: 'Came online',
    offline: 'Went offline',
    detection: 'Detection',
    alarm_active: 'Alarm active',
    history_cleared: 'History cleared',
    config: 'Settings changed',
    renamed: 'Renamed',
  } as Record<LogKind, string>,
};

export type DashboardCopy = typeof english;

export const dashboardCopy: Record<Language, DashboardCopy> = {
  'en-US': english,
  'pt-BR': {
    pageTitle: 'WallAce · Alarme de movimento',
    description: 'Painel do alarme de movimento WallAce',
    home: 'Página inicial do WallAce',
    language: 'Idioma do dashboard',
    caption: 'ALARME DE MOVIMENTO',
    yourSensors: 'SEUS SENSORES',
    devices: 'Dispositivos',
    intro: 'Histórico de detecções e controles de LED e buzzer para cada sensor conectado.',
    apiUnavailable: 'Não foi possível conectar à API',
    gettingReady: 'CONFIGURAÇÃO',
    noSensors: 'Nenhum sensor conectado.',
    setup:
      'Os dispositivos aparecem após enviar o primeiro sinal. Grave o firmware no ESP32 para começar.',
    footerName: 'WallAce · Alarme de movimento',
    footerCaption: 'Mais tranquilidade para o seu dia.',
    details: (name) => `Detalhes de ${name}`,
    online: 'Online',
    offline: 'Offline',
    warmingUp: (seconds) => `Armando em ${seconds}s`,
    armed: 'Armado',
    disarmed: 'Desarmado',
    disarm: 'Desarmar',
    disarmError: 'Não foi possível desarmar o sensor.',
    alarmBanner: (name) => `Alarme disparado: ${name}`,
    armIn: (seconds) => `Armar em ${seconds} s`,
    armNow: 'Armar agora',
    armError: 'Não foi possível armar o sensor.',
    settings: 'Configurações do dispositivo',
    cancel: 'Cancelar',
    warmupHint: 'Ignora movimento logo depois de ligar. 0–300 s.',
    minActiveHint: 'Quanto tempo o movimento precisa durar para contar. 50–5000 ms.',
    cooldownHint: 'Tempo mínimo entre duas detecções. 0–60 s.',
    sensorTiming: 'Tempo do sensor',
    warmupLabel: 'Aquecimento',
    minActiveLabel: 'Movimento mínimo',
    cooldownLabel: 'Intervalo entre detecções',
    boardDefault: 'padrão',
    boardDefaultValue: (value, unit) => `Padrão da placa: ${value} ${unit}`,
    customized: 'alterado',
    save: 'Salvar',
    restoreDefaults: 'Restaurar padrões',
    timingNote: 'As mudanças chegam ao dispositivo em alguns segundos.',
    timingInvalid:
      'Use números inteiros: aquecimento 0–300 s, movimento 50–5000 ms, intervalo 0–60 s.',
    timingError: 'Não foi possível salvar o tempo do sensor.',
    clearHistory: 'Limpar histórico',
    confirmClear: (name) => `Apagar o histórico de ${name}?`,
    alarmActive: 'Alarme ativo',
    rearm: 'Rearmar alarme',
    rearming: 'Rearmando…',
    mode: 'Modo',
    normal: 'Normal',
    continuous: 'Detecção constante',
    buzzer: 'Buzzer',
    sound: 'Som',
    sounds: { beep: 'Bipe', siren: 'Sirene', chime: 'Campainha', two_tone: 'Dois tons' },
    lastHeartbeat: 'Último sinal',
    never: 'nunca',
    buzzerNote: 'O buzzer toca quando o alarme está ativo.',
    updateNote: 'Atualize o firmware do dispositivo para habilitar a Detecção constante.',
    reconnectNote: 'As configurações serão aplicadas quando o dispositivo se reconectar.',
    recentDetections: 'Detecções recentes',
    noDetections: 'Nenhuma detecção registrada.',
    detection: 'Detecção',
    saveError: 'Não foi possível salvar as configurações do dispositivo.',
    renameError: 'Não foi possível renomear o dispositivo.',
    clearError: 'Não foi possível limpar o histórico de detecções.',
    rearmError: 'Não foi possível rearmar o alarme.',
    tabs: 'Seções do dashboard',
    eventLog: 'Log de eventos',
    eventLogNote:
      'Eventos recebidos desde que o dashboard foi aberto, do mais recente ao mais antigo.',
    noEvents: 'Nenhum evento ainda. O sinal do dispositivo chega a cada 20 segundos.',
    logKinds: {
      heartbeat: 'Sinal recebido',
      online: 'Ficou online',
      offline: 'Ficou offline',
      detection: 'Detecção',
      alarm_active: 'Alarme ativo',
      history_cleared: 'Histórico limpo',
      config: 'Configuração alterada',
      renamed: 'Renomeado',
    },
  },
};

export function resolveLanguage(
  saved: string | null,
  browserLanguages: readonly string[],
): Language {
  if (saved === 'pt-BR' || saved === 'en-US') return saved;
  for (const locale of browserLanguages) {
    const primary = locale.toLowerCase().split('-')[0];
    if (primary === 'pt') return 'pt-BR';
    if (primary === 'en') return 'en-US';
  }
  return 'en-US';
}

export function initialLanguage(): Language {
  let saved = null;
  try {
    saved = window.localStorage.getItem(languageStorageKey);
  } catch {
    // Storage can be unavailable in embedded or private sessions.
  }
  return resolveLanguage(saved, navigator.languages);
}
