import { useState } from 'react';
import { downsampleSeries, formatWibShort } from '../analytics.ts';
import type { TelemetryRecord, TimeWindow } from '../types.ts';

interface TrendChartProps {
  title: string;
  unit: string;
  color: string;
  records: TelemetryRecord[];
  window: TimeWindow;
  accessor: (r: TelemetryRecord) => number | null;
  decimals?: number;
  band?: { min: number; max: number; label: string };
  threshold?: { value: number; label: string };
}

interface Point {
  ts: number;
  val: number;
}

export function TrendChart({
  title,
  unit,
  color,
  records,
  window,
  accessor,
  decimals = 1,
  band,
  threshold,
}: TrendChartProps) {
  const [hoverIdx, setHoverIdx] = useState<number | null>(null);

  const rawPoints: Point[] = [];
  for (const r of records) {
    const v = accessor(r);
    if (v !== null) rawPoints.push({ ts: r.ts, val: v });
  }

  if (rawPoints.length === 0) {
    return (
      <section className="card chart-card">
        <div className="chart-head">
          <h3>{title}</h3>
          <span className="muted">Belum ada data pada rentang ini</span>
        </div>
        <div className="chart-empty">Menunggu pembacaan tersinkron...</div>
      </section>
    );
  }

  const pts = downsampleSeries(rawPoints, 200);
  const vals = rawPoints.map((p) => p.val);
  const minVal = Math.min(...vals);
  const maxVal = Math.max(...vals);
  const avgVal = vals.reduce((a, b) => a + b, 0) / vals.length;

  let yMin = minVal;
  let yMax = maxVal;
  if (band) {
    yMin = Math.min(yMin, band.min);
    yMax = Math.max(yMax, band.max);
  }
  if (threshold) {
    yMax = Math.max(yMax, threshold.value);
  }
  const pad = Math.max((yMax - yMin) * 0.12, 0.5);
  yMin -= pad;
  yMax += pad;

  const W = 560;
  const H = 180;
  const ML = 44;
  const MR = 12;
  const MT = 12;
  const MB = 26;
  const plotW = W - ML - MR;
  const plotH = H - MT - MB;

  const tMin = pts[0].ts;
  const tMax = pts[pts.length - 1].ts;
  const tSpan = Math.max(tMax - tMin, 1);
  const ySpan = Math.max(yMax - yMin, 1e-6);

  const toX = (ts: number) => ML + ((ts - tMin) / tSpan) * plotW;
  const toY = (v: number) => MT + (1 - (v - yMin) / ySpan) * plotH;

  const linePath = pts
    .map((p, i) => `${i === 0 ? 'M' : 'L'}${toX(p.ts).toFixed(1)},${toY(p.val).toFixed(1)}`)
    .join(' ');

  const areaPath = `${linePath} L${toX(pts[pts.length - 1].ts).toFixed(1)},${(MT + plotH).toFixed(1)} L${toX(pts[0].ts).toFixed(1)},${(MT + plotH).toFixed(1)} Z`;

  const yTicks = [yMin, (yMin + yMax) / 2, yMax];
  const includeDay = window === '7d';
  const hovered = hoverIdx !== null && pts[hoverIdx] ? pts[hoverIdx] : null;

  return (
    <section className="card chart-card">
      <div className="chart-head">
        <h3>{title}</h3>
        <div className="chart-stats">
          <span>Min {minVal.toFixed(decimals)}</span>
          <span>Rata {avgVal.toFixed(decimals)}</span>
          <span>Maks {maxVal.toFixed(decimals)} {unit}</span>
        </div>
      </div>

      <div className="chart-wrap">
        <svg
          viewBox={`0 0 ${W} ${H}`}
          className="chart-svg"
          onMouseLeave={() => setHoverIdx(null)}
          onMouseMove={(e) => {
            const rect = e.currentTarget.getBoundingClientRect();
            const relX = ((e.clientX - rect.left) / rect.width) * W;
            const clamped = Math.max(ML, Math.min(ML + plotW, relX));
            const targetTs = tMin + ((clamped - ML) / plotW) * tSpan;
            let best = 0;
            let bestDist = Infinity;
            for (let i = 0; i < pts.length; i++) {
              const d = Math.abs(pts[i].ts - targetTs);
              if (d < bestDist) {
                bestDist = d;
                best = i;
              }
            }
            setHoverIdx(best);
          }}
        >
          {yTicks.map((tick, idx) => {
            const y = toY(tick);
            return (
              <g key={idx}>
                <line x1={ML} y1={y} x2={ML + plotW} y2={y} className="grid-line" />
                <text x={ML - 6} y={y + 4} textAnchor="end" className="axis-label">
                  {tick.toFixed(decimals === 0 ? 0 : 1)}
                </text>
              </g>
            );
          })}

          {band && (
            <rect
              x={ML}
              y={toY(band.max)}
              width={plotW}
              height={Math.max(0, toY(band.min) - toY(band.max))}
              fill="#16a34a"
              fillOpacity={0.09}
            />
          )}

          {threshold && (
            <line
              x1={ML}
              y1={toY(threshold.value)}
              x2={ML + plotW}
              y2={toY(threshold.value)}
              stroke="#dc2626"
              strokeDasharray="4 4"
              strokeWidth={1.2}
            />
          )}

          <path d={areaPath} fill={color} fillOpacity={0.12} />
          <path d={linePath} fill="none" stroke={color} strokeWidth={2} strokeLinejoin="round" />

          <text x={ML} y={H - 6} textAnchor="start" className="axis-label">
            {formatWibShort(tMin, includeDay)}
          </text>
          <text x={ML + plotW / 2} y={H - 6} textAnchor="middle" className="axis-label">
            {formatWibShort(Math.round((tMin + tMax) / 2), includeDay)}
          </text>
          <text x={ML + plotW} y={H - 6} textAnchor="end" className="axis-label">
            {formatWibShort(tMax, includeDay)}
          </text>

          {hovered && (
            <g>
              <line
                x1={toX(hovered.ts)}
                y1={MT}
                x2={toX(hovered.ts)}
                y2={MT + plotH}
                stroke="#64748b"
                strokeDasharray="3 3"
                strokeWidth={1}
              />
              <circle
                cx={toX(hovered.ts)}
                cy={toY(hovered.val)}
                r={4}
                fill={color}
                stroke="#ffffff"
                strokeWidth={1.5}
              />
            </g>
          )}
        </svg>

        {hovered && (
          <div className="chart-tooltip">
            <strong>{hovered.val.toFixed(decimals)} {unit}</strong>
            <span>{formatWibShort(hovered.ts, true)} WIB</span>
          </div>
        )}
      </div>
    </section>
  );
}
