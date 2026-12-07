import type { Detection, Device, DeviceConfig, DeviceConfigUpdate, SensorTiming } from './types';

const token = import.meta.env.VITE_API_TOKEN ?? '';

const headers: Record<string, string> = {
  'Content-Type': 'application/json',
};
if (token) {
  headers.Authorization = `Bearer ${token}`;
}

async function request<T>(path: string, init?: RequestInit): Promise<T> {
  const response = await fetch(path, { ...init, headers });
  if (!response.ok) {
    throw new Error(`request failed: ${response.status}`);
  }
  if (response.status === 204) return undefined as T;
  return response.json() as Promise<T>;
}

export function listDevices(): Promise<Device[]> {
  return request<Device[]>('/api/devices');
}

export function renameDevice(deviceId: string, name: string): Promise<Device> {
  return request<Device>(`/api/devices/${deviceId}`, {
    method: 'PATCH',
    body: JSON.stringify({ name }),
  });
}

export function updateConfig(deviceId: string, config: DeviceConfigUpdate): Promise<DeviceConfig> {
  return request<DeviceConfig>(`/api/devices/${deviceId}/config`, {
    method: 'PUT',
    body: JSON.stringify(config),
  });
}

export function updateSensorTiming(deviceId: string, timing: SensorTiming): Promise<DeviceConfig> {
  return request<DeviceConfig>(`/api/devices/${deviceId}/sensor`, {
    method: 'PUT',
    body: JSON.stringify(timing),
  });
}

export function armSensor(deviceId: string, delaySeconds: number): Promise<void> {
  return request<void>(`/api/devices/${deviceId}/arm`, {
    method: 'POST',
    body: JSON.stringify({ delay_s: delaySeconds }),
  });
}

export function listDetections(deviceId: string, signal?: AbortSignal): Promise<Detection[]> {
  return request<Detection[]>(`/api/devices/${deviceId}/detections`, { signal });
}

export function clearDetections(deviceId: string): Promise<void> {
  return request<void>(`/api/devices/${deviceId}/detections`, { method: 'DELETE' });
}

export function disarmSensor(deviceId: string): Promise<void> {
  return request<void>(`/api/devices/${deviceId}/disarm`, { method: 'POST' });
}

export function rearmAlarm(deviceId: string, revision: number): Promise<void> {
  return request<void>(`/api/devices/${deviceId}/alarm/rearm`, {
    method: 'POST',
    body: JSON.stringify({ alarm_revision: revision }),
  });
}

export function dashboardSocketURL(): string {
  const protocol = window.location.protocol === 'https:' ? 'wss' : 'ws';
  return `${protocol}://${window.location.host}/ws/dashboard`;
}

export function makeId(): string {
  return typeof crypto !== 'undefined' && 'randomUUID' in crypto
    ? crypto.randomUUID()
    : `${Date.now()}-${Math.random().toString(36).slice(2)}`;
}
