import { useState } from 'react';
import type { HeatmapCell } from '../types.ts';

const DAY_LABELS = ['Sen', 'Sel', 'Rab', 'Kam', 'Jum', 'Sab', 'Min'];

function cellColor(pct: number | null): string {
  if (pct === null) return '#f1f5f9';
  if (pct === 0) return '#e2e8f0';
  if (pct < 25) return '#bfdbfe';
  if (pct < 50) return '#60a5fa';
  if (pct < 75) return '#2563eb';
  return '#1e40af';
}

export function OccupancyHeatmap({ grid }: { grid: HeatmapCell[][] }) {
  const [hover, setHover] = useState<HeatmapCell | null>(null);

  return (
    <section className="card heatmap-card">
      <div className="chart-head">
        <div>
          <h3>Heatmap Jam Tersibuk (7h · WIB)</h3>
          <p className="muted small">Persentase pembacaan ruangan terisi berdasarkan hari dan jam</p>
        </div>
        <div className="heatmap-legend">
          <span className="muted small">Kosong</span>
          <span className="swatch" style={{ background: '#e2e8f0' }} />
          <span className="swatch" style={{ background: '#bfdbfe' }} />
          <span className="swatch" style={{ background: '#60a5fa' }} />
          <span className="swatch" style={{ background: '#2563eb' }} />
          <span className="swatch" style={{ background: '#1e40af' }} />
          <span className="muted small">100%</span>
        </div>
      </div>

      <div className="heatmap-scroll">
        <div className="heatmap-grid">
          <div className="hm-corner" />
          {Array.from({ length: 24 }, (_, h) => (
            <div key={h} className="hm-hour-label">
              {h % 3 === 0 ? String(h).padStart(2, '0') : ''}
            </div>
          ))}

          {grid.map((row, dayIdx) => (
            <div key={dayIdx} className="hm-row">
              <div className="hm-day-label">{DAY_LABELS[dayIdx]}</div>
              {row.map((cell) => (
                <div
                  key={cell.hour}
                  className="hm-cell"
                  style={{ backgroundColor: cellColor(cell.pct) }}
                  onMouseEnter={() => setHover(cell)}
                  onMouseLeave={() => setHover(null)}
                  title={`${DAY_LABELS[cell.day]} ${String(cell.hour).padStart(2, '0')}:00 — ${
                    cell.pct === null ? 'Tidak ada data' : `${cell.pct}% (${cell.occupied}/${cell.total})`
                  }`}
                />
              ))}
            </div>
          ))}
        </div>
      </div>

      <div className="heatmap-footer">
        {hover ? (
          <span>
            <strong>
              {DAY_LABELS[hover.day]} {String(hover.hour).padStart(2, '0')}:00–
              {String(hover.hour).padStart(2, '0')}:59 WIB:
            </strong>{' '}
            {hover.pct === null
              ? 'Belum ada data tercatat'
              : `${hover.pct}% terisi (${hover.occupied} dari ${hover.total} sampel)`}
          </span>
        ) : (
          <span className="muted">Arahkan kursor ke sel untuk melihat detail per jam</span>
        )}
      </div>
    </section>
  );
}
