import { useCallback, useEffect, useId, useState, type DragEvent } from 'react';
import { ArrowDown, ArrowUp, Download, FileText, Image as ImageIcon, Lock, RotateCcw, Upload, X } from 'lucide-react';
import { useI18n } from '@/lib/i18n';
import {
  LOCAL_LIMITS,
  LocalToolError,
  checkInputSizes,
  countPages,
  imagesToPdf,
  mergePdfs,
  outputName,
  runPageTool,
  type LocalToolKind,
  type PageSize,
} from '@/lib/local-pdf';
import { cn, downloadBlobUrl, formatBytes } from '@/lib/utils';
import { Alert, Badge, Button, Card, Field, Input, Select, Spinner } from '@/components/ui';

interface Entry {
  id: number;
  file: File;
  pages?: number;
  error?: string;
}

const IMAGE_TYPES = ['image/png', 'image/jpeg', 'image/webp', 'image/gif', 'image/bmp'];
const IMAGE_EXT_RE = /\.(png|jpe?g|webp|gif|bmp)$/i;
// Tools that copy pages into a new file lose document-level structures.
const COPYING_KINDS: LocalToolKind[] = ['merge', 'extract_pages', 'remove_pages', 'reverse_pages', 'reorder_pages', 'odd_even'];

let nextId = 1;

export default function LocalToolPanel({ kind }: { kind: LocalToolKind }) {
  const { t, language } = useI18n();
  const inputId = useId();
  const images = kind === 'images_to_pdf';
  const multiple = images || kind === 'merge';
  const [entries, setEntries] = useState<Entry[]>([]);
  const [pages, setPages] = useState('');
  const [angle, setAngle] = useState<90 | 180 | 270>(90);
  const [parity, setParity] = useState<'odd' | 'even'>('odd');
  const [pageSize, setPageSize] = useState<PageSize>('a4');
  const [busy, setBusy] = useState(false);
  const [dragging, setDragging] = useState(false);
  const [notice, setNotice] = useState('');
  const [error, setError] = useState('');
  const [result, setResult] = useState<{ blob: Blob; name: string } | null>(null);

  const errorText = useCallback(
    (code: string) => {
      const key = `local.error.${code}`;
      const text = t(key);
      return text === key ? t('local.error.unknown') : text;
    },
    [t],
  );

  const addFiles = useCallback(
    (list: FileList | File[]) => {
      const all = Array.from(list);
      const accepted = all.filter((file) =>
        images
          ? IMAGE_TYPES.includes(file.type) || IMAGE_EXT_RE.test(file.name)
          : file.type === 'application/pdf' || /\.pdf$/i.test(file.name),
      );
      setNotice(accepted.length < all.length ? t('local.skipped') : '');
      setError('');
      setResult(null);
      if (!accepted.length) return;
      const added = accepted.map((file) => ({ id: nextId++, file }));
      setEntries((current) => (multiple ? [...current, ...added] : added.slice(0, 1)));
      if (images) return;
      for (const entry of multiple ? added : added.slice(0, 1)) {
        if (entry.file.size > LOCAL_LIMITS.maxFileBytes) {
          setEntries((current) => current.map((item) => (item.id === entry.id ? { ...item, error: 'too_large' } : item)));
          continue;
        }
        void entry.file
          .arrayBuffer()
          .then((buffer) => countPages(new Uint8Array(buffer)))
          .then(
            (count) => setEntries((current) => current.map((item) => (item.id === entry.id ? { ...item, pages: count } : item))),
            (reason: unknown) => {
              const code = reason instanceof LocalToolError ? reason.code : 'invalid_pdf';
              setEntries((current) => current.map((item) => (item.id === entry.id ? { ...item, error: code } : item)));
            },
          );
      }
    },
    [images, multiple, t],
  );

  const move = (index: number, delta: number) => {
    setEntries((current) => {
      const target = index + delta;
      if (target < 0 || target >= current.length) return current;
      const next = [...current];
      [next[index], next[target]] = [next[target], next[index]];
      return next;
    });
    setResult(null);
  };

  const remove = (id: number) => {
    setEntries((current) => current.filter((item) => item.id !== id));
    setResult(null);
  };

  const reset = () => {
    setEntries([]);
    setPages('');
    setResult(null);
    setError('');
    setNotice('');
  };

  useEffect(() => {
    setResult(null);
  }, [pages, angle, parity, pageSize]);

  const onDrop = (event: DragEvent) => {
    event.preventDefault();
    setDragging(false);
    if (event.dataTransfer.files.length) addFiles(event.dataTransfer.files);
  };

  const run = async () => {
    setError('');
    setResult(null);
    const broken = entries.find((entry) => entry.error);
    if (broken?.error) {
      setError(errorText(broken.error));
      return;
    }
    setBusy(true);
    try {
      checkInputSizes(entries.map((entry) => entry.file.size), images ? LOCAL_LIMITS.maxImages : LOCAL_LIMITS.maxFiles);
      let bytes: Uint8Array;
      if (images) {
        bytes = await imagesToPdf(entries.map((entry) => entry.file), pageSize);
      } else if (kind === 'merge') {
        if (entries.length < 2) throw new LocalToolError('missing_input');
        const buffers: Uint8Array[] = [];
        for (const entry of entries) {
          buffers.push(new Uint8Array(await entry.file.arrayBuffer()));
        }
        bytes = await mergePdfs(buffers);
      } else {
        const source = new Uint8Array(await entries[0].file.arrayBuffer());
        bytes = await runPageTool(kind, source, { pages, angle, parity });
      }
      const buffer =
        bytes.byteOffset === 0 && bytes.byteLength === bytes.buffer.byteLength
          ? (bytes.buffer as ArrayBuffer)
          : bytes.slice().buffer;
      const blob = new Blob([buffer], { type: 'application/pdf' });
      const name = outputName(kind, entries[0]?.file.name ?? 'document.pdf');
      setResult({ blob, name });
      downloadBlobUrl(blob, name);
    } catch (reason) {
      setError(errorText(reason instanceof LocalToolError ? reason.code : 'unknown'));
    } finally {
      setBusy(false);
    }
  };

  const needsPages = kind === 'extract_pages' || kind === 'remove_pages' || kind === 'rotate_pages' || kind === 'reorder_pages';
  const pagesHint =
    kind === 'remove_pages' ? t('local.removeHint') : kind === 'reorder_pages' ? t('local.reorderHint') : t('tool.pagesHint');
  const minimum = kind === 'merge' ? 2 : 1;
  const ready = entries.length >= minimum && !entries.some((entry) => !images && entry.pages === undefined && !entry.error);

  return (
    <Card as="section" className="overflow-hidden border-accent/30" id="try-in-browser">
      <div className="border-b border-line bg-accent/5 px-5 py-4">
        <div className="flex flex-wrap items-center gap-2">
          <h2 className="font-serif text-xl font-semibold">{t('local.title')}</h2>
          <Badge tone="success" className="gap-1">
            <Lock className="size-3" />
            {t('local.badge')}
          </Badge>
        </div>
        <p className="mt-1 text-sm text-muted">{t('local.body')}</p>
      </div>
      <div className="space-y-4 p-5">
        <label
          htmlFor={inputId}
          onDragOver={(event) => {
            event.preventDefault();
            setDragging(true);
          }}
          onDragLeave={() => setDragging(false)}
          onDrop={onDrop}
          className={cn(
            'flex cursor-pointer flex-col items-center justify-center gap-2 rounded-xl border-2 border-dashed border-line px-4 py-8 text-center transition-colors hover:border-accent/50 hover:bg-accent/5',
            dragging && 'border-accent bg-accent/10',
          )}
        >
          <Upload className="size-6 text-accent" />
          <span className="text-sm font-medium">
            {images ? t('local.dropImages') : multiple ? t('local.dropPdfs') : t('local.dropPdf')}
          </span>
          <span className="text-xs text-muted">
            {multiple
              ? t('local.limits', {
                  files: images ? LOCAL_LIMITS.maxImages : LOCAL_LIMITS.maxFiles,
                  size: formatBytes(LOCAL_LIMITS.maxFileBytes, language),
                })
              : t('local.limitsSingle', { size: formatBytes(LOCAL_LIMITS.maxFileBytes, language) })}
          </span>
          <input
            id={inputId}
            type="file"
            className="sr-only"
            multiple={multiple}
            accept={images ? IMAGE_TYPES.join(',') : 'application/pdf,.pdf'}
            onChange={(event) => {
              if (event.target.files) addFiles(event.target.files);
              event.target.value = '';
            }}
          />
        </label>

        {notice && <p className="text-xs text-warn">{notice}</p>}

        {entries.length > 0 && (
          <ul className="divide-y divide-line rounded-lg border border-line">
            {entries.map((entry, index) => (
              <li key={entry.id} className="flex items-center gap-2 px-3 py-2 text-sm">
                {images ? (
                  <ImageIcon className="size-4 shrink-0 text-muted" />
                ) : (
                  <FileText className="size-4 shrink-0 text-muted" />
                )}
                <div className="min-w-0 flex-1">
                  <p className="truncate font-medium" title={entry.file.name}>
                    {entry.file.name}
                  </p>
                  <p className={cn('text-xs', entry.error ? 'text-danger' : 'text-muted')}>
                    {formatBytes(entry.file.size, language)}
                    {' · '}
                    {entry.error
                      ? errorText(entry.error)
                      : images
                        ? t('local.image')
                        : entry.pages === undefined
                          ? t('local.reading')
                          : t('local.pageCount', { count: String(entry.pages) })}
                  </p>
                </div>
                {multiple && (
                  <>
                    <Button
                      variant="ghost"
                      size="icon"
                      disabled={index === 0 || busy}
                      onClick={() => move(index, -1)}
                      aria-label={t('local.moveUp', { name: entry.file.name })}
                    >
                      <ArrowUp className="size-4" />
                    </Button>
                    <Button
                      variant="ghost"
                      size="icon"
                      disabled={index === entries.length - 1 || busy}
                      onClick={() => move(index, 1)}
                      aria-label={t('local.moveDown', { name: entry.file.name })}
                    >
                      <ArrowDown className="size-4" />
                    </Button>
                  </>
                )}
                <Button
                  variant="ghost"
                  size="icon"
                  disabled={busy}
                  onClick={() => remove(entry.id)}
                  aria-label={t('local.remove', { name: entry.file.name })}
                >
                  <X className="size-4" />
                </Button>
              </li>
            ))}
          </ul>
        )}

        {needsPages && (
          <Field label={t('tool.pages')} hint={pagesHint}>
            <Input
              value={pages}
              onChange={(event) => setPages(event.target.value)}
              placeholder={kind === 'reorder_pages' ? '3, 1, 2' : kind === 'rotate_pages' ? '1-z' : '1-3, 5'}
              inputMode="text"
              autoComplete="off"
            />
          </Field>
        )}
        {kind === 'rotate_pages' && (
          <Field label={t('local.angle')}>
            <Select value={angle} onChange={(event) => setAngle(Number(event.target.value) as 90 | 180 | 270)}>
              <option value={90}>{t('local.angle90')}</option>
              <option value={180}>{t('local.angle180')}</option>
              <option value={270}>{t('local.angle270')}</option>
            </Select>
          </Field>
        )}
        {kind === 'odd_even' && (
          <Field label={t('local.parity')}>
            <Select value={parity} onChange={(event) => setParity(event.target.value as 'odd' | 'even')}>
              <option value="odd">{t('local.odd')}</option>
              <option value="even">{t('local.even')}</option>
            </Select>
          </Field>
        )}
        {images && (
          <Field label={t('local.pageSize')}>
            <Select value={pageSize} onChange={(event) => setPageSize(event.target.value as PageSize)}>
              <option value="a4">A4</option>
              <option value="letter">Letter</option>
              <option value="fit">{t('local.fitImage')}</option>
            </Select>
          </Field>
        )}

        {COPYING_KINDS.includes(kind) && <p className="text-xs text-muted">{t('local.fidelity')}</p>}

        {error && (
          <Alert tone="danger" className="text-sm">
            <span role="alert">{error}</span>
          </Alert>
        )}

        <div aria-live="polite">
          {result && (
            <Alert tone="success" title={t('local.done')}>
              <span className="break-all">
                {result.name} · {formatBytes(result.blob.size, language)}
              </span>
            </Alert>
          )}
        </div>

        <div className="flex flex-wrap gap-2">
          <Button onClick={() => void run()} disabled={!ready || busy} className="gap-2">
            {busy ? <Spinner className="text-current" /> : <Download className="size-4" />}
            {busy ? t('local.working') : t('local.run')}
          </Button>
          {result && (
            <Button variant="outline" onClick={() => downloadBlobUrl(result.blob, result.name)} className="gap-2">
              <Download className="size-4" />
              {t('local.downloadAgain')}
            </Button>
          )}
          {entries.length > 0 && (
            <Button variant="ghost" onClick={reset} disabled={busy} className="gap-2">
              <RotateCcw className="size-4" />
              {t('local.reset')}
            </Button>
          )}
        </div>
      </div>
    </Card>
  );
}
