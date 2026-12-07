export type DetectionMode = 'normal' | 'continuous';
export type DetectionKind = 'detection' | 'alarm_active';
export type BuzzerSound =
  'beep' | 'siren' | 'chime' | 'two_tone' | 'chirp' | 'alarm_clock' | 'space_cat';

export const buzzerSounds: BuzzerSound[] = [
  'beep',
  'siren',
  'chime',
  'two_tone',
  'chirp',
  'alarm_clock',
  'space_cat',
];

export interface Device extends DeviceConfig {
  device_id: string;
  name: string;
  online: boolean;
  last_heartbeat: number | null;
  alarm_supported: boolean;
  alarm_active: boolean;
  rearm_pending: boolean;
  warmup_until: number | null;
  sensor_defaults: SensorDefaults | null;
}

export interface DeviceConfigUpdate {
  led_enabled: boolean;
  buzzer_enabled: boolean;
  mode?: DetectionMode;
  sound?: BuzzerSound;
}

export interface SensorDefaults {
  warmup_s: number;
  min_active_ms: number;
  cooldown_s: number;
}

export interface SensorTiming {
  warmup_s: number | null;
  min_active_ms: number | null;
  cooldown_s: number | null;
}

export interface DeviceConfig extends DeviceConfigUpdate, SensorTiming {
  mode: DetectionMode;
  sound: BuzzerSound;
  alarm_revision: number;
  armed: boolean;
  arm_revision: number;
  arm_delay_s: number;
}

export interface Detection {
  id: string;
  ts: number;
  kind: DetectionKind;
}

export interface DetectionEvent {
  type: 'detection';
  device_id: string;
  ts: number;
  id?: string;
  kind?: DetectionKind;
}

export type DashboardEvent =
  DetectionEvent | { type: 'detections_cleared' | 'device_state'; device_id: string };
