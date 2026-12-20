import { useId, useState, type DragEvent } from 'react';
import { Link } from 'react-router-dom';
import { ArrowRight, FileText, Lock, ShieldCheck, Upload } from 'lucide-react';
import { useI18n } from '@/lib/i18n';
import { toolPath } from '@/lib/seo';
import { formatBytes } from '@/lib/utils';
import { Badge, Spinner } from '@/components/ui';
import type { LocalPdfInspection } from '@/lib/local-pdf';

export default function HeroInspector() {
  const { language } = useI18n();
  const inputId = useId();
  const [dragging, setDragging] = useState(false);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState('');
  const [fileInfo, setFileInfo] = useState<{
    name: string;
    size: number;
    info: LocalPdfInspection;
  } | null>(null);

  const inspect = async (file: File) => {
    setError('');
    setFileInfo(null);
    if (file.type !== 'application/pdf' && !/\.pdf$/i.test(file.name)) {
      setError(language === 'ro' ? 'Alege un fișier PDF.' : 'Please choose a PDF file.');
      return;
    }
    if (file.size > 100 * 1024 * 1024) {
      setError(language === 'ro' ? 'Fișierul depășește 100 MB.' : 'File exceeds 100 MB.');
      return;
    }
    setLoading(true);
    try {
      const { inspectLocalPdf } = await import('@/lib/local-pdf');
      const info = await inspectLocalPdf(new Uint8Array(await file.arrayBuffer()));
      setFileInfo({ name: file.name, size: file.size, info });
    } catch {
      setError(language === 'ro' ? 'PDF invalid sau corupt.' : 'Invalid or corrupted PDF.');
    } finally {
      setLoading(false);
    }
  };

  const onDrop = (event: DragEvent) => {
    event.preventDefault();
    setDragging(false);
    const file = event.dataTransfer.files?.[0];
    if (file) void inspect(file);
  };

  const quickTools = [
    { slug: 'merge-pdf', en: 'Merge', ro: 'Combină' },
    { slug: 'extract-pages', en: 'Extract', ro: 'Extrage' },
    { slug: 'rotate-pdf', en: 'Rotate', ro: 'Rotește' },
    { slug: 'watermark-pdf', en: 'Watermark', ro: 'Watermark' },
    { slug: 'add-page-numbers', en: 'Number', ro: 'Numerotează' },
    { slug: 'remove-pdf-metadata', en: 'Clean meta', ro: 'Curăță meta' },
  ];

  return (
    <div className="rounded-xl border border-line bg-surface/95 p-4 shadow-sm">
      <div className="flex flex-wrap items-center justify-between gap-2">
        <p className="inline-flex items-center gap-1.5 text-xs font-semibold text-ink">
          <Lock className="size-3.5 text-accent" />
          {language === 'ro' ? 'Inspector PDF instant (fără upload)' : 'Instant PDF inspector (zero upload)'}
        </p>
        <Badge tone="success">
          <ShieldCheck className="size-3" />
          {language === 'ro' ? '100% local' : '100% local'}
        </Badge>
      </div>
      <label
        htmlFor={inputId}
        onDragOver={(event) => {
          event.preventDefault();
          setDragging(true);
        }}
        onDragLeave={() => setDragging(false)}
        onDrop={onDrop}
        className={`mt-3 flex cursor-pointer items-center justify-center gap-2 rounded-lg border border-dashed px-3 py-3 text-center text-xs transition-colors ${
          dragging ? 'border-accent bg-accent/10 text-accent' : 'border-line text-muted hover:border-accent/50 hover:bg-surface-2/60'
        }`}
      >
        {loading ? <Spinner className="size-4" /> : <Upload className="size-4 text-accent" />}
        <span>
          {language === 'ro'
            ? 'Trage un PDF aici sau apasă pentru verificare rapidă'
            : 'Drop a PDF here or click for an instant local check'}
        </span>
        <input
          id={inputId}
          type="file"
          accept=".pdf,application/pdf"
          className="sr-only"
          onChange={(event) => {
            const file = event.target.files?.[0];
            if (file) void inspect(file);
            event.target.value = '';
          }}
        />
      </label>
      {error && <p className="mt-2 text-xs text-danger">{error}</p>}
      {fileInfo && (
        <div className="mt-3 space-y-2.5 rounded-lg border border-line bg-surface-2/40 p-3 text-xs">
          <div className="flex items-start gap-2">
            <FileText className="mt-0.5 size-4 shrink-0 text-accent" />
            <div className="min-w-0 flex-1">
              <p className="truncate font-medium text-ink" title={fileInfo.name}>
                {fileInfo.name}
              </p>
              <p className="mt-0.5 text-muted">
                {formatBytes(fileInfo.size, language)}
                {fileInfo.info.encrypted
                  ? ` · ${language === 'ro' ? 'Criptat' : 'Encrypted'}`
                  : ` · ${fileInfo.info.pageCount} ${language === 'ro' ? 'pag.' : 'pages'}`}
                {fileInfo.info.firstPageSize
                  ? ` · ${fileInfo.info.firstPageSize.widthPt}×${fileInfo.info.firstPageSize.heightPt}pt`
                  : ''}
              </p>
              {(fileInfo.info.title || fileInfo.info.author || fileInfo.info.producer) && (
                <p className="mt-1 truncate text-[11px] text-muted">
                  {[fileInfo.info.title, fileInfo.info.author, fileInfo.info.producer].filter(Boolean).join(' · ')}
                </p>
              )}
            </div>
          </div>
          <div className="flex flex-wrap gap-1.5">
            {quickTools.map((item) => (
              <Link
                key={item.slug}
                to={toolPath(item.slug, language)}
                className="inline-flex items-center gap-1 rounded-md border border-line bg-surface px-2 py-1 text-[11px] font-medium hover:border-accent/50 hover:text-accent"
              >
                {language === 'ro' ? item.ro : item.en}
                <ArrowRight className="size-3" />
              </Link>
            ))}
          </div>
        </div>
      )}
    </div>
  );
}
