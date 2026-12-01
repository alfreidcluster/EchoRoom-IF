export interface TelemetryRecord {
  ts: number;
  ts_synced: boolean;
  temp: number | null;
  hum: number | null;
  lux: number | null;
  aq_index: number | null;
  occupied: boolean;
  light_on_empty: boolean;
  aq_alarm: boolean;
  temp_alarm: boolean;
  rssi: number | null;
  buffered: boolean;
}

export interface ComfortConfig {
  tempMin: number;
  tempMax: number;
  humMin: number;
  humMax: number;
}

export type TimeWindow = '24h' | '7d';

export interface HeatmapCell {
  day: number; // 0 = Mon .. 6 = Sun
  hour: number; // 0 .. 23 (WIB UTC+7)
  total: number;
  occupied: number;
  pct: number | null;
}

export const DEFAULT_COMFORT_CONFIG: ComfortConfig = {
  tempMin: 23,
  tempMax: 27,
  humMin: 40,
  humMax: 60,
};
