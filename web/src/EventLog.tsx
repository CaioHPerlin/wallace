import type { LogEntry } from './eventLog';
import type { DashboardCopy, Language } from './language';
import type { Device } from './types';
import './eventLog.css';

interface EventLogProps {
  entries: LogEntry[];
  devices: Device[];
  copy: DashboardCopy;
  language: Language;
}

export default function EventLog({ entries, devices, copy, language }: EventLogProps) {
  const names = new Map(devices.map((device) => [device.device_id, device.name]));
  const time = new Intl.DateTimeFormat(language, {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
  });

  return (
    <div className="event-log">
      <p className="event-log-note">{copy.eventLogNote}</p>
      {entries.length === 0 ? (
        <p className="event-log-empty">{copy.noEvents}</p>
      ) : (
        <ol>
          {entries.map((entry) => (
            <li key={entry.id} className={`event-${entry.kind}`}>
              <time dateTime={new Date(entry.ts).toISOString()}>{time.format(entry.ts)}</time>
              <span className="event-device">{names.get(entry.device_id) || entry.device_id}</span>
              <span className="event-kind">{copy.logKinds[entry.kind]}</span>
              {entry.detail && <span className="event-detail">{entry.detail}</span>}
            </li>
          ))}
        </ol>
      )}
    </div>
  );
}
