import { useState } from 'react';
import type { HeatmapCell } from '../types.ts';

const DAY_LABELS = ['Sen', 'Sel', 'Rab', 'Kam', 'Jum', 'Sab', 'Min'];

function cellColor(pct: number | null): string {
  if (pct === null) return '#F1F5F3';
  if (pct === 0) return '#E6EFEA';
  if (pct < 25) return '#A7F3D0';
  if (pct < 50) return '#34D399';
  if (pct < 75) return '#0F6B50';
  return '#0B4F3B';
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
          <span className="swatch" style={{ background: '#E6EFEA' }} />
          <span className="swatch" style={{ background: '#A7F3D0' }} />
          <span className="swatch" style={{ background: '#34D399' }} />
          <span className="swatch" style={{ background: '#0F6B50' }} />
          <span className="swatch" style={{ background: '#0B4F3B' }} />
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
