import { useCallback, useEffect, useMemo, useState } from 'react';
import {
  buildOccupancyHeatmap,
  computeComfortPct,
  computeLightOnEmptyMinutes,
  evaluateComfort,
  filterByWindow,
  formatWibDateTime,
  normalizeRecord,
  parseReadingsMap,
} from './analytics.ts';
import { OccupancyHeatmap } from './components/OccupancyHeatmap.tsx';
import { TrendChart } from './components/TrendChart.tsx';
import {
  DEFAULT_COMFORT_CONFIG,
  type ComfortConfig,
  type TelemetryRecord,
  type TimeWindow,
} from './types.ts';

const RTDB_URL = (import.meta.env.VITE_FIREBASE_RTDB_URL ?? '').replace(/\/+$/, '');
const COMFORT_STORAGE_KEY = 'echoroom.comfort.v1';

function loadComfortConfig(): ComfortConfig {
  try {
    const raw = localStorage.getItem(COMFORT_STORAGE_KEY);
    if (!raw) return DEFAULT_COMFORT_CONFIG;
    const parsed = JSON.parse(raw) as Partial<ComfortConfig>;
    if (
      typeof parsed.tempMin === 'number' &&
      typeof parsed.tempMax === 'number' &&
      typeof parsed.humMin === 'number' &&
      typeof parsed.humMax === 'number'
    ) {
      return parsed as ComfortConfig;
    }
  } catch {
    // ignore malformed storage
  }
  return DEFAULT_COMFORT_CONFIG;
}

export default function App() {
  const [latest, setLatest] = useState<TelemetryRecord | null>(null);
  const [readings7d, setReadings7d] = useState<TelemetryRecord[]>([]);
  const [window, setWindow] = useState<TimeWindow>('24h');
  const [comfortCfg, setComfortCfg] = useState<ComfortConfig>(loadComfortConfig);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);
  const [nowMs, setNowMs] = useState<number>(Date.now());

  useEffect(() => {
    localStorage.setItem(COMFORT_STORAGE_KEY, JSON.stringify(comfortCfg));
  }, [comfortCfg]);

  const applyLatestRecord = useCallback((raw: unknown) => {
    const rec = normalizeRecord(raw);
    setLatest(rec);
    setNowMs(Date.now());
    setError(null);
    if (rec && rec.ts_synced && rec.ts >= 1_700_000_000) {
      const cutoff = Math.floor(Date.now() / 1000) - 7 * 24 * 3600;
      setReadings7d((prev) => {
        if (prev.some((r) => r.ts === rec.ts)) return prev;
        return [...prev.filter((r) => r.ts >= cutoff), rec].sort((a, b) => a.ts - b.ts);
      });
    }
  }, []);

  const fetchLatest = useCallback(async () => {
    if (!RTDB_URL) return;
    try {
      const res = await fetch(`${RTDB_URL}/latest.json`);
      if (!res.ok) throw new Error(`HTTP ${res.status} on /latest.json`);
      const data = await res.json();
      applyLatestRecord(data);
    } catch (err) {
      setError(err instanceof Error ? err.message : 'Gagal mengambil data telemetri terbaru');
    }
  }, [applyLatestRecord]);

  const fetchHistory = useCallback(async () => {
    if (!RTDB_URL) return;
    try {
      const startAt = Math.floor(Date.now() / 1000) - 7 * 24 * 3600;
      const res = await fetch(
        `${RTDB_URL}/readings.json?orderBy=%22ts%22&startAt=${startAt}`
      );
      if (!res.ok) throw new Error(`HTTP ${res.status} on /readings.json`);
      const data = await res.json();
      setReadings7d(parseReadingsMap(data));
      setError(null);
    } catch (err) {
      setError(err instanceof Error ? err.message : 'Gagal mengambil riwayat pembacaan 7 hari');
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    if (!RTDB_URL) {
      setLoading(false);
      return;
    }
    fetchHistory();

    // Stream /latest.json via Firebase RTDB Server-Sent Events for instant updates
    const es = new EventSource(`${RTDB_URL}/latest.json`);

    es.addEventListener('put', (ev) => {
      try {
        const msg = JSON.parse((ev as MessageEvent).data) as { path?: string; data?: unknown };
        if (msg.path === '/') {
          applyLatestRecord(msg.data);
        }
      } catch {
        // ignore malformed SSE payload
      }
    });

    es.addEventListener('patch', (ev) => {
      try {
        const msg = JSON.parse((ev as MessageEvent).data) as {
          path?: string;
          data?: Record<string, unknown>;
        };
        if (msg.path === '/' && msg.data && typeof msg.data === 'object') {
          setLatest((prev) => {
            const merged = prev ? { ...prev, ...msg.data } : msg.data;
            const rec = normalizeRecord(merged);
            setNowMs(Date.now());
            setError(null);
            return rec;
          });
        }
      } catch {
        // ignore malformed SSE payload
      }
    });

    es.addEventListener('cancel', () => {
      setError('Stream Firebase RTDB dibatalkan');
    });

    es.addEventListener('auth_revoked', () => {
      setError('Autentikasi stream Firebase RTDB dicabut');
    });

    es.onerror = () => {
      if (es.readyState === EventSource.CLOSED) {
        setError('Stream Firebase RTDB terputus');
      }
    };

    const historyTimer = setInterval(fetchHistory, 60_000);
    const staleTimer = setInterval(() => setNowMs(Date.now()), 15_000);
    return () => {
      es.close();
      clearInterval(historyTimer);
      clearInterval(staleTimer);
    };
  }, [applyLatestRecord, fetchHistory]);

  const windowRecords = useMemo(
    () => filterByWindow(readings7d, window),
    [readings7d, window]
  );

  const comfortNow = useMemo(
    () => evaluateComfort(latest?.temp ?? null, latest?.hum ?? null, comfortCfg),
    [latest, comfortCfg]
  );

  const comfortPct = useMemo(
    () => computeComfortPct(windowRecords, comfortCfg),
    [windowRecords, comfortCfg]
  );

  const lightOnEmptyMins = useMemo(
    () => computeLightOnEmptyMinutes(windowRecords),
    [windowRecords]
  );

  const heatmapGrid = useMemo(
    () => buildOccupancyHeatmap(readings7d),
    [readings7d]
  );

  const isStale = latest
    ? Math.floor(nowMs / 1000) - latest.ts > 180
    : false;

  if (!RTDB_URL) {
    return (
      <main className="container">
        <div className="card setup-card">
          <h2>URL Firebase RTDB belum dikonfigurasi</h2>
          <p>
            Buat file <code>dashboard/.env.local</code> berisi{' '}
            <code>VITE_FIREBASE_RTDB_URL=https://&lt;your-project&gt;.firebasedatabase.app</code>{' '}
            lalu muat ulang server dev.
          </p>
        </div>
      </main>
    );
  }

  return (
    <main className="container">
      <header className="topbar">
        <div>
          <h1>EchoRoom</h1>
          <p className="muted small">
            {latest
              ? `Pembacaan terakhir: ${formatWibDateTime(latest.ts)}${latest.buffered ? ' (buffer)' : ''}`
              : loading
              ? 'Menghubungkan ke Firebase RTDB...'
              : 'Belum ada pembacaan langsung'}
          </p>
        </div>

        <div className="topbar-controls">
          <span className={`pill ${isStale ? 'pill-warn' : latest ? 'pill-ok' : 'pill-muted'}`}>
            {isStale ? 'Usang (>3m)' : latest ? 'Langsung' : 'Menunggu'}
          </span>
          <div className="segmented" role="group" aria-label="Rentang waktu">
            <button
              className={window === '24h' ? 'active' : ''}
              onClick={() => setWindow('24h')}
            >
              24j
            </button>
            <button
              className={window === '7d' ? 'active' : ''}
              onClick={() => setWindow('7d')}
            >
              7h
            </button>
          </div>
          <button
            className="btn-secondary"
            onClick={() => {
              fetchLatest();
              fetchHistory();
            }}
          >
            Muat Ulang
          </button>
        </div>
      </header>

      {error && <div className="banner-error">{error}</div>}

      <section className="live-grid">
        <div className={`card metric-card ${latest?.temp_alarm ? 'card-alert' : ''}`}>
          <span className="metric-label">Suhu</span>
          <div className="metric-value">
            {latest?.temp !== null && latest?.temp !== undefined ? `${latest.temp.toFixed(1)} °C` : '—'}
          </div>
          <span className="metric-sub">
            {latest?.temp_alarm ? 'Alarm suhu tinggi' : `Target ${comfortCfg.tempMin}–${comfortCfg.tempMax} °C`}
          </span>
        </div>

        <div className="card metric-card">
          <span className="metric-label">Kelembapan</span>
          <div className="metric-value">
            {latest?.hum !== null && latest?.hum !== undefined ? `${latest.hum.toFixed(1)} %` : '—'}
          </div>
          <span className="metric-sub">
            Target {comfortCfg.humMin}–{comfortCfg.humMax} %RH
          </span>
        </div>

        <div className={`card metric-card ${latest?.light_on_empty ? 'card-warn' : ''}`}>
          <span className="metric-label">Intensitas Cahaya</span>
          <div className="metric-value">
            {latest?.lux !== null && latest?.lux !== undefined ? `${Math.round(latest.lux)} lx` : '—'}
          </div>
          <span className="metric-sub">
            {latest?.light_on_empty ? 'Lampu menyala saat kosong' : 'Normal'}
          </span>
        </div>

        <div className={`card metric-card ${latest?.aq_alarm ? 'card-alert' : ''}`}>
          <span className="metric-label">Rasio Gas / Asap</span>
          <div className="metric-value">
            {latest?.aq_index !== null && latest?.aq_index !== undefined
              ? `${latest.aq_index.toFixed(2)}×`
              : 'Pemanasan'}
          </div>
          <span className="metric-sub">
            {latest?.aq_alarm ? 'Alarm gas / asap' : 'Relatif terhadap baseline'}
          </span>
        </div>

        <div className="card metric-card">
          <span className="metric-label">Keberadaan</span>
          <div className="metric-value">
            {latest ? (latest.occupied ? 'Ada Orang' : 'Kosong') : '—'}
          </div>
          <span className="metric-sub">
            WiFi {latest?.rssi !== null && latest?.rssi !== undefined ? `${latest.rssi} dBm` : '—'}
          </span>
        </div>
      </section>

      <section className="summary-grid">
        <div className="card comfort-card">
          <div className="comfort-head">
            <div>
              <h3>Indeks Kenyamanan</h3>
              <p className="muted small">
                Saat ini: <strong className={comfortNow.comfortable ? 'text-ok' : 'text-warn'}>{comfortNow.label}</strong>
                {' · '}
                Dalam zona ({window === '24h' ? '24j' : '7h'}): <strong>{comfortPct !== null ? `${comfortPct}%` : '—'}</strong>
              </p>
            </div>
            <button
              className="btn-link"
              onClick={() => setComfortCfg(DEFAULT_COMFORT_CONFIG)}
            >
              Reset bawaan
            </button>
          </div>

          <div className="comfort-inputs">
            <label>
              <span>Suhu Min (°C)</span>
              <input
                type="number"
                step="0.5"
                value={comfortCfg.tempMin}
                onChange={(e) =>
                  setComfortCfg((c) => ({ ...c, tempMin: Number(e.target.value) }))
                }
              />
            </label>
            <label>
              <span>Suhu Maks (°C)</span>
              <input
                type="number"
                step="0.5"
                value={comfortCfg.tempMax}
                onChange={(e) =>
                  setComfortCfg((c) => ({ ...c, tempMax: Number(e.target.value) }))
                }
              />
            </label>
            <label>
              <span>Kelembapan Min (%)</span>
              <input
                type="number"
                step="1"
                value={comfortCfg.humMin}
                onChange={(e) =>
                  setComfortCfg((c) => ({ ...c, humMin: Number(e.target.value) }))
                }
              />
            </label>
            <label>
              <span>Kelembapan Maks (%)</span>
              <input
                type="number"
                step="1"
                value={comfortCfg.humMax}
                onChange={(e) =>
                  setComfortCfg((c) => ({ ...c, humMax: Number(e.target.value) }))
                }
              />
            </label>
          </div>
        </div>

        <div className="card waste-card">
          <span className="metric-label">Lampu Menyala Saat Kosong ({window === '24h' ? '24j' : '7h'})</span>
          <div className="metric-value">{lightOnEmptyMins} mnt</div>
          <span className="metric-sub">
            Dihitung dari {windowRecords.length} pembacaan tersinkron dalam {window === '24h' ? '24 jam' : '7 hari'} terakhir
          </span>
        </div>
      </section>

      <section className="charts-grid">
        <TrendChart
          title="Suhu"
          unit="°C"
          color="#ea580c"
          records={windowRecords}
          window={window}
          accessor={(r) => r.temp}
          band={{ min: comfortCfg.tempMin, max: comfortCfg.tempMax, label: 'Nyaman' }}
          threshold={{ value: 32, label: 'Alarm' }}
        />
        <TrendChart
          title="Kelembapan"
          unit="%RH"
          color="#0284c7"
          records={windowRecords}
          window={window}
          accessor={(r) => r.hum}
          band={{ min: comfortCfg.humMin, max: comfortCfg.humMax, label: 'Nyaman' }}
        />
        <TrendChart
          title="Intensitas Cahaya"
          unit="lx"
          color="#ca8a04"
          records={windowRecords}
          window={window}
          accessor={(r) => r.lux}
          decimals={0}
        />
        <TrendChart
          title="Rasio Gas / Asap (Relatif)"
          unit="×"
          color="#7c3aed"
          records={windowRecords}
          window={window}
          accessor={(r) => r.aq_index}
          decimals={2}
          threshold={{ value: 1.5, label: 'Alarm' }}
        />
      </section>

      <OccupancyHeatmap grid={heatmapGrid} />
    </main>
  );
}
