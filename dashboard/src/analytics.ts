import type { ComfortConfig, HeatmapCell, TelemetryRecord, TimeWindow } from './types.ts';

const MIN_VALID_EPOCH = 1_700_000_000;
const WIB_OFFSET_SEC = 7 * 3600;

export function normalizeRecord(raw: unknown): TelemetryRecord | null {
  if (!raw || typeof raw !== 'object') return null;
  const r = raw as Record<string, unknown>;
  if (typeof r.ts !== 'number' || !Number.isFinite(r.ts)) return null;
  return {
    ts: r.ts,
    ts_synced: Boolean(r.ts_synced),
    temp: typeof r.temp === 'number' && Number.isFinite(r.temp) ? r.temp : null,
    hum: typeof r.hum === 'number' && Number.isFinite(r.hum) ? r.hum : null,
    lux: typeof r.lux === 'number' && Number.isFinite(r.lux) ? r.lux : null,
    aq_index: typeof r.aq_index === 'number' && Number.isFinite(r.aq_index) ? r.aq_index : null,
    occupied: Boolean(r.occupied),
    light_on_empty: Boolean(r.light_on_empty),
    aq_alarm: Boolean(r.aq_alarm),
    temp_alarm: Boolean(r.temp_alarm),
    rssi: typeof r.rssi === 'number' && Number.isFinite(r.rssi) ? r.rssi : null,
    buffered: Boolean(r.buffered),
  };
}

export function parseReadingsMap(raw: unknown): TelemetryRecord[] {
  if (!raw || typeof raw !== 'object') return [];
  const out: TelemetryRecord[] = [];
  for (const val of Object.values(raw as Record<string, unknown>)) {
    const rec = normalizeRecord(val);
    if (rec && rec.ts_synced && rec.ts >= MIN_VALID_EPOCH) {
      out.push(rec);
    }
  }
  out.sort((a, b) => a.ts - b.ts);
  return out;
}

export function filterByWindow(
  records: TelemetryRecord[],
  window: TimeWindow,
  nowSec: number = Math.floor(Date.now() / 1000)
): TelemetryRecord[] {
  const spanSec = window === '24h' ? 24 * 3600 : 7 * 24 * 3600;
  const cutoff = nowSec - spanSec;
  return records.filter((r) => r.ts >= cutoff);
}

/**
 * Estimates total minutes with light_on_empty=true.
 * Uses delta from previous sample capped at 120s (firmware interval is 60s)
 * so network outages do not inflate the total.
 */
export function computeLightOnEmptyMinutes(records: TelemetryRecord[]): number {
  let totalSec = 0;
  for (let i = 0; i < records.length; i++) {
    if (!records[i].light_on_empty) continue;
    const dt = i > 0 ? records[i].ts - records[i - 1].ts : 60;
    totalSec += dt > 0 && dt <= 120 ? dt : 60;
  }
  return Math.round(totalSec / 60);
}

export function evaluateComfort(
  temp: number | null,
  hum: number | null,
  cfg: ComfortConfig
): { comfortable: boolean; label: string } {
  if (temp === null || hum === null) {
    return { comfortable: false, label: 'Data sensor belum ada' };
  }
  const issues: string[] = [];
  if (temp < cfg.tempMin) issues.push('Terlalu Dingin');
  else if (temp > cfg.tempMax) issues.push('Terlalu Panas');
  if (hum < cfg.humMin) issues.push('Kering');
  else if (hum > cfg.humMax) issues.push('Lembap');

  return issues.length === 0
    ? { comfortable: true, label: 'Nyaman' }
    : { comfortable: false, label: issues.join(' · ') };
}

export function computeComfortPct(records: TelemetryRecord[], cfg: ComfortConfig): number | null {
  let valid = 0;
  let ok = 0;
  for (const r of records) {
    if (r.temp === null || r.hum === null) continue;
    valid++;
    if (
      r.temp >= cfg.tempMin &&
      r.temp <= cfg.tempMax &&
      r.hum >= cfg.humMin &&
      r.hum <= cfg.humMax
    ) {
      ok++;
    }
  }
  return valid === 0 ? null : Math.round((ok / valid) * 100);
}

export function buildOccupancyHeatmap(records: TelemetryRecord[]): HeatmapCell[][] {
  const counts = Array.from({ length: 7 }, () =>
    Array.from({ length: 24 }, () => ({ total: 0, occupied: 0 }))
  );

  for (const r of records) {
    const wib = new Date((r.ts + WIB_OFFSET_SEC) * 1000);
    // getUTCDay: 0=Sun..6=Sat -> map to 0=Mon..6=Sun
    const day = (wib.getUTCDay() + 6) % 7;
    const hour = wib.getUTCHours();
    counts[day][hour].total += 1;
    if (r.occupied) counts[day][hour].occupied += 1;
  }

  return counts.map((row, day) =>
    row.map((cell, hour) => ({
      day,
      hour,
      total: cell.total,
      occupied: cell.occupied,
      pct: cell.total === 0 ? null : Math.round((cell.occupied / cell.total) * 100),
    }))
  );
}

export function downsampleSeries<T>(items: T[], maxPoints = 220): T[] {
  if (items.length <= maxPoints || maxPoints < 2) return items;
  const result: T[] = [];
  const step = (items.length - 1) / (maxPoints - 1);
  for (let i = 0; i < maxPoints; i++) {
    result.push(items[Math.round(i * step)]);
  }
  return result;
}

export function formatWibDateTime(tsSec: number): string {
  const d = new Date((tsSec + WIB_OFFSET_SEC) * 1000);
  const yyyy = d.getUTCFullYear();
  const mm = String(d.getUTCMonth() + 1).padStart(2, '0');
  const dd = String(d.getUTCDate()).padStart(2, '0');
  const hh = String(d.getUTCHours()).padStart(2, '0');
  const min = String(d.getUTCMinutes()).padStart(2, '0');
  return `${yyyy}-${mm}-${dd} ${hh}:${min} WIB`;
}

export function formatWibShort(tsSec: number, includeDay: boolean): string {
  const d = new Date((tsSec + WIB_OFFSET_SEC) * 1000);
  const hh = String(d.getUTCHours()).padStart(2, '0');
  const min = String(d.getUTCMinutes()).padStart(2, '0');
  if (!includeDay) return `${hh}:${min}`;
  const days = ['Min', 'Sen', 'Sel', 'Rab', 'Kam', 'Jum', 'Sab'];
  return `${days[d.getUTCDay()]} ${hh}:${min}`;
}
