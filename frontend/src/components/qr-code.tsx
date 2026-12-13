import { useMemo } from 'react';
import qrcode from 'qrcode-generator';

/** Renders a QR code as a single SVG path; no markup strings are injected. */
export function QrCode({
  value,
  size = 176,
  label,
}: {
  value: string;
  size?: number;
  label: string;
}) {
  const { path, count } = useMemo(() => {
    const qr = qrcode(0, 'M');
    qr.addData(value);
    qr.make();
    const modules = qr.getModuleCount();
    let d = '';
    for (let row = 0; row < modules; row += 1) {
      for (let col = 0; col < modules; col += 1) {
        if (qr.isDark(row, col)) d += `M${col + 4},${row + 4}h1v1h-1z`;
      }
    }
    return { path: d, count: modules + 8 };
  }, [value]);

  return (
    <svg
      role="img"
      aria-label={label}
      width={size}
      height={size}
      viewBox={`0 0 ${count} ${count}`}
      shapeRendering="crispEdges"
      className="rounded-lg"
    >
      {/* QR codes need a light quiet zone in both themes to stay scannable. */}
      <rect width={count} height={count} fill="#ffffff" />
      <path d={path} fill="#111111" />
    </svg>
  );
}
