import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import {
  buildOccupancyHeatmap,
  computeComfortPct,
  computeLightOnEmptyMinutes,
  downsampleSeries,
  evaluateComfort,
  filterByWindow,
  parseReadingsMap,
} from './analytics.ts';
import { DEFAULT_COMFORT_CONFIG, type TelemetryRecord } from './types.ts';

function makeRec(overrides: Partial<TelemetryRecord>): TelemetryRecord {
  return {
    ts: 1795870000,
    ts_synced: true,
    temp: 25.0,
    hum: 50.0,
    lux: 40,
    aq_index: 1.0,
    occupied: false,
    light_on_empty: false,
    aq_alarm: false,
    temp_alarm: false,
    rssi: -60,
    buffered: false,
    ...overrides,
  };
}

describe('analytics', () => {
  it('parses Firebase map, filters unsynced/old records, and sorts by ts', () => {
    const map = {
      b: { ts: 1795870120, ts_synced: true, temp: 26, hum: 55, lux: 100 },
      bad: { ts: 120, ts_synced: false, temp: 25 },
      a: { ts: 1795870060, ts_synced: true, temp: 25, hum: 52, lux: 80 },
    };
    const parsed = parseReadingsMap(map);
    assert.equal(parsed.length, 2);
    assert.equal(parsed[0].ts, 1795870060);
    assert.equal(parsed[1].ts, 1795870120);
  });

  it('filters 24h vs 7d windows', () => {
    const now = 1795900000;
    const records = [
      makeRec({ ts: now - 3 * 24 * 3600 }),
      makeRec({ ts: now - 12 * 3600 }),
    ];
    assert.equal(filterByWindow(records, '24h', now).length, 1);
    assert.equal(filterByWindow(records, '7d', now).length, 2);
  });

  it('computes light_on_empty minutes with gap capping', () => {
    const records = [
      makeRec({ ts: 1795870000, light_on_empty: true }), // +60s
      makeRec({ ts: 1795870060, light_on_empty: true }), // +60s
      makeRec({ ts: 1795870660, light_on_empty: true }), // 600s gap -> capped to 60s
      makeRec({ ts: 1795870720, light_on_empty: false }),
    ];
    assert.equal(computeLightOnEmptyMinutes(records), 3);
  });

  it('evaluates comfort status and percentage', () => {
    assert.deepEqual(evaluateComfort(25, 50, DEFAULT_COMFORT_CONFIG), {
      comfortable: true,
      label: 'Nyaman',
    });
    assert.deepEqual(evaluateComfort(29, 72, DEFAULT_COMFORT_CONFIG), {
      comfortable: false,
      label: 'Terlalu Panas · Lembap',
    });

    const pct = computeComfortPct(
      [
        makeRec({ temp: 25, hum: 50 }),
        makeRec({ temp: 30, hum: 50 }),
        makeRec({ temp: null, hum: 50 }),
      ],
      DEFAULT_COMFORT_CONFIG
    );
    assert.equal(pct, 50);
  });

  it('builds 7x24 WIB occupancy heatmap', () => {
    // 2026-11-28 20:00:00 WIB = Saturday (day index 5), hour 20
    const sat20Wib = Math.floor(Date.UTC(2026, 10, 28, 13, 0, 0) / 1000);
    const grid = buildOccupancyHeatmap([
      makeRec({ ts: sat20Wib, occupied: true }),
      makeRec({ ts: sat20Wib + 60, occupied: false }),
    ]);
    assert.equal(grid.length, 7);
    assert.equal(grid[0].length, 24);
    assert.equal(grid[5][20].total, 2);
    assert.equal(grid[5][20].occupied, 1);
    assert.equal(grid[5][20].pct, 50);
    assert.equal(grid[0][0].pct, null);
  });

  it('downsamples large series preserving endpoints', () => {
    const arr = Array.from({ length: 500 }, (_, i) => i);
    const sampled = downsampleSeries(arr, 50);
    assert.equal(sampled.length, 50);
    assert.equal(sampled[0], 0);
    assert.equal(sampled[49], 499);
  });
});
