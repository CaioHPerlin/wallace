import { useCallback, useEffect, useRef, useState } from 'react';
import type { DashboardEvent, Detection, Device, DeviceConfigUpdate, SensorTiming } from './types';
import {
  clearDetections,
  dashboardSocketURL,
  listDetections,
  listDevices,
  makeId,
  disarmSensor,
  renameDevice,
  updateConfig,
  updateSensorTiming,
  armSensor,
} from './api';
import { mergeDetections } from './history';
import { dashboardCopy, initialLanguage, languageStorageKey } from './language';
import DeviceCard from './DeviceCard';
import { alertingDevices, detectionAlertMs } from './alerts';
import EventLog from './EventLog';
import { appendLog, deviceChanges, type LogEntry } from './eventLog';

export default function App() {
  const [devices, setDevices] = useState<Device[]>([]);
  const [ringingUntil, setRingingUntil] = useState<Record<string, number>>({});
  // Advances when a detection alert expires so the banner can drop it.
  const [alertClock, setAlertClock] = useState(() => Date.now());
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [detections, setDetections] = useState<Record<string, Detection[]>>({});
  const [apiUnavailable, setApiUnavailable] = useState(false);
  const [language, setLanguage] = useState(initialLanguage);
  const [tab, setTab] = useState<'devices' | 'log'>('devices');
  const [log, setLog] = useState<LogEntry[]>([]);
  const lastPoll = useRef<Device[]>([]);
  const copy = dashboardCopy[language];
  const deviceRequest = useRef(0);
  const selectedDevice = useRef<string | null>(null);
  const historyRequests = useRef(
    new Map<string, { controller: AbortController; latest: Detection[] }>(),
  );

  const refreshDevices = useCallback(async () => {
    const request = ++deviceRequest.current;
    try {
      const next = await listDevices();
      if (request !== deviceRequest.current) return;
      const changes = deviceChanges(lastPoll.current, next, Date.now());
      lastPoll.current = next;
      setLog((prev) => appendLog(prev, changes));
      setDevices(next);
      setApiUnavailable(false);
    } catch {
      if (request === deviceRequest.current) setApiUnavailable(true);
    }
  }, []);

  useEffect(() => {
    document.documentElement.lang = language;
    document.title = copy.pageTitle;
    document.querySelector('meta[name="description"]')?.setAttribute('content', copy.description);
    try {
      window.localStorage.setItem(languageStorageKey, language);
    } catch {
      // The selected language still applies for the current page.
    }
  }, [language, copy]);

  const refreshHistory = useCallback(async (id: string, cleared = false) => {
    const request = { controller: new AbortController(), latest: [] as Detection[] };
    historyRequests.current.get(id)?.controller.abort();
    historyRequests.current.set(id, request);
    try {
      const history = await listDetections(id, request.controller.signal);
      if (historyRequests.current.get(id) !== request) return;
      const merged = mergeDetections(request.latest, history);
      setDetections((prev) => ({ ...prev, [id]: merged }));
    } catch {
      if (cleared && historyRequests.current.get(id) === request) {
        const merged = mergeDetections(request.latest, []);
        setDetections((prev) => ({ ...prev, [id]: merged }));
      }
    } finally {
      if (historyRequests.current.get(id) === request) historyRequests.current.delete(id);
    }
  }, []);

  useEffect(() => {
    void refreshDevices();
    const interval = window.setInterval(refreshDevices, 5000);
    return () => window.clearInterval(interval);
  }, [refreshDevices]);

  useEffect(() => {
    let socket: WebSocket;
    let retry: number | undefined;
    let stopped = false;
    const connect = () => {
      socket = new WebSocket(dashboardSocketURL());
      socket.onopen = () => {
        if (selectedDevice.current) void refreshHistory(selectedDevice.current);
      };
      socket.onclose = () => {
        if (!stopped) retry = window.setTimeout(connect, 2000);
      };
      socket.onmessage = ({ data }) => {
        const event = JSON.parse(data) as DashboardEvent;
        const id = event.device_id;
        if (event.type === 'device_state') {
          void refreshDevices();
        } else if (event.type === 'detections_cleared') {
          historyRequests.current.get(id)?.controller.abort();
          historyRequests.current.delete(id);
          setDetections((prev) => ({ ...prev, [id]: [] }));
          const entry = {
            id: makeId(),
            ts: Date.now(),
            device_id: id,
            kind: 'history_cleared' as const,
          };
          setLog((prev) => appendLog(prev, [entry]));
        } else if (event.type === 'detection') {
          const detection = {
            id: event.id ?? makeId(),
            ts: event.ts,
            kind: event.kind ?? 'detection',
          };
          const entry = {
            id: detection.id,
            ts: detection.ts * 1000,
            device_id: id,
            kind: detection.kind,
          };
          setLog((prev) => appendLog(prev, [entry]));
          if (detection.kind === 'detection') {
            setRingingUntil((prev) => ({ ...prev, [id]: Date.now() + detectionAlertMs }));
          }
          const pending = historyRequests.current.get(id);
          if (pending) pending.latest = mergeDetections([detection], pending.latest);
          setDetections((prev) => ({
            ...prev,
            [id]: mergeDetections([detection], prev[id] ?? []),
          }));
        }
      };
    };
    connect();
    return () => {
      stopped = true;
      window.clearTimeout(retry);
      socket.close();
    };
  }, [refreshDevices, refreshHistory]);

  const selectDevice = useCallback(
    (id: string) => {
      const next = selectedDevice.current === id ? null : id;
      selectedDevice.current = next;
      setSelectedId(next);
      if (next) void refreshHistory(next);
    },
    [refreshHistory],
  );

  const handleRename = useCallback(async (id: string, name: string) => {
    const updated = await renameDevice(id, name);
    setDevices((prev) =>
      prev.map((device) => (device.device_id === id ? { ...device, name: updated.name } : device)),
    );
  }, []);

  const handleUpdateConfig = useCallback(async (id: string, config: DeviceConfigUpdate) => {
    const updated = await updateConfig(id, config);
    ++deviceRequest.current;
    setDevices((prev) =>
      prev.map((device) => {
        if (device.device_id !== id) return device;
        const alarm =
          device.mode === updated.mode ? {} : { alarm_active: false, rearm_pending: false };
        return { ...device, ...updated, ...alarm };
      }),
    );
  }, []);

  const handleClear = useCallback(
    async (id: string) => {
      await clearDetections(id);
      await refreshHistory(id, true);
    },
    [refreshHistory],
  );

  const handleUpdateSensorTiming = useCallback(async (id: string, timing: SensorTiming) => {
    const updated = await updateSensorTiming(id, timing);
    ++deviceRequest.current;
    setDevices((prev) =>
      prev.map((device) => (device.device_id === id ? { ...device, ...updated } : device)),
    );
  }, []);

  const handleArm = useCallback(async (id: string, delaySeconds: number) => {
    await armSensor(id, delaySeconds);
    ++deviceRequest.current;
    const warmupUntil = delaySeconds > 0 ? Math.floor(Date.now() / 1000) + delaySeconds : null;
    setDevices((prev) =>
      prev.map((device) =>
        device.device_id === id ? { ...device, warmup_until: warmupUntil } : device,
      ),
    );
  }, []);

  const handleDisarm = useCallback(
    async (id: string) => {
      await disarmSensor(id);
      ++deviceRequest.current;
      setRingingUntil((prev) => ({ ...prev, [id]: 0 }));
      setDevices((prev) =>
        prev.map((device) =>
          device.device_id === id
            ? { ...device, armed: false, alarm_active: false, warmup_until: null }
            : device,
        ),
      );
      await refreshDevices();
    },
    [refreshDevices],
  );

  useEffect(() => {
    const pending = Object.values(ringingUntil).filter((until) => until > alertClock);
    if (pending.length === 0) return;
    const delay = Math.max(0, Math.min(...pending) - Date.now());
    const timer = window.setTimeout(() => setAlertClock(Date.now()), delay);
    return () => window.clearTimeout(timer);
  }, [ringingUntil, alertClock]);

  const alerting = alertingDevices(devices, ringingUntil, alertClock);
  const alertingIds = new Set(alerting.map((device) => device.device_id));

  return (
    <main className="page-shell">
      {alerting.length > 0 && (
        <div className="alarm-banner" role="alert">
          {alerting.map((device) => (
            <div key={device.device_id} className="alarm-banner-item">
              <span className="alarm-banner-icon" aria-hidden="true">
                !
              </span>
              <strong>{copy.alarmBanner(device.name || device.device_id)}</strong>
              <button type="button" onClick={() => void handleDisarm(device.device_id)}>
                {copy.disarm}
              </button>
            </div>
          ))}
        </div>
      )}
      <header className="topbar">
        <a className="brand" href="/" aria-label={copy.home}>
          <span className="brand-mark" aria-hidden="true">
            W
          </span>
          <span>WallAce</span>
        </a>
        <div className="topbar-actions">
          <span className="topbar-caption">{copy.caption}</span>
          <div
            className={`language-switch${language === 'en-US' ? ' is-english' : ''}`}
            role="group"
            aria-label={copy.language}
          >
            <button
              type="button"
              lang="pt-BR"
              aria-pressed={language === 'pt-BR'}
              onClick={() => setLanguage('pt-BR')}
            >
              Português
            </button>
            <button
              type="button"
              lang="en-US"
              aria-pressed={language === 'en-US'}
              onClick={() => setLanguage('en-US')}
            >
              English
            </button>
          </div>
        </div>
      </header>

      <section className="devices" aria-labelledby="devices-title">
        <div className="section-heading">
          <p className="eyebrow">{copy.yourSensors}</p>
          <h1 id="devices-title">{copy.devices}</h1>
          <p className="intro">{copy.intro}</p>
        </div>

        {apiUnavailable && <p className="error-banner">{copy.apiUnavailable}</p>}

        <div className="section-tabs" role="tablist" aria-label={copy.tabs}>
          <button
            type="button"
            role="tab"
            aria-selected={tab === 'devices'}
            onClick={() => setTab('devices')}
          >
            {copy.devices}
          </button>
          <button
            type="button"
            role="tab"
            aria-selected={tab === 'log'}
            onClick={() => setTab('log')}
          >
            {copy.eventLog}
          </button>
        </div>

        {tab === 'log' ? (
          <EventLog entries={log} devices={devices} copy={copy} language={language} />
        ) : devices.length === 0 ? (
          <div className="setup-card">
            <div className="setup-icon" aria-hidden="true">
              <svg viewBox="0 0 24 24" fill="none">
                <path d="M12 3v3m0 12v3M3 12h3m12 0h3M5.64 5.64l2.12 2.12m8.48 8.48 2.12 2.12m0-12.72-2.12 2.12m-8.48 8.48-2.12 2.12" />
                <circle cx="12" cy="12" r="4" />
              </svg>
            </div>
            <div>
              <p className="eyebrow">{copy.gettingReady}</p>
              <h2>{copy.noSensors}</h2>
              <p className="setup-description">{copy.setup}</p>
            </div>
          </div>
        ) : (
          <div className="device-list">
            {devices.map((device) => (
              <DeviceCard
                key={device.device_id}
                device={device}
                language={language}
                detections={detections[device.device_id] ?? []}
                selected={selectedId === device.device_id}
                onSelect={selectDevice}
                onRename={handleRename}
                onUpdateConfig={handleUpdateConfig}
                onClearHistory={handleClear}
                onDisarm={handleDisarm}
                alerting={alertingIds.has(device.device_id)}
                onUpdateSensorTiming={handleUpdateSensorTiming}
                onArm={handleArm}
              />
            ))}
          </div>
        )}
      </section>

      <footer className="footer">
        <span>{copy.footerName}</span>
        <span>{copy.footerCaption}</span>
      </footer>
    </main>
  );
}
