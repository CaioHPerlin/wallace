export type DetectionMode = 'normal' | 'continuous';
export type DetectionKind = 'detection' | 'alarm_active';

export interface Device extends DeviceConfig {
  device_id: string;
  name: string;
  online: boolean;
  last_heartbeat: number | null;
  alarm_supported: boolean;
  alarm_active: boolean;
  rearm_pending: boolean;
}

export interface DeviceConfigUpdate {
  led_enabled: boolean;
  buzzer_enabled: boolean;
  mode?: DetectionMode;
}

export interface DeviceConfig extends DeviceConfigUpdate {
  mode: DetectionMode;
  alarm_revision: number;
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
