import { useEffect, useRef, useState } from 'react';
import { Link, useNavigate } from 'react-router-dom';
import {
  Download,
  Copy,
  FileImage,
  FileSpreadsheet,
  FileText,
  FileType,
  MoreHorizontal,
  Pencil,
  Star,
  Trash2,
  FolderInput,
  Info,
  Link2,
  Loader2,
  PenLine,
  ScanText,
  Lock,
} from 'lucide-react';
import { api, downloadDocument, uploadDocuments } from '@/lib/api';
import { useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import { errorMessage } from '@/lib/i18n';
import type { Doc, Folder } from '@/lib/types';
import { cn, formatBytes, formatDate } from '@/lib/utils';
import { ShareDialog } from '@/components/share-dialog';
import {
  Badge,
  Button,
  Dialog,
  Field,
  Input,
  Menu,
  MenuItem,
  Select,
  Spinner,
} from '@/components/ui';

export function documentIcon(doc: Doc) {
  if (doc.mime === 'application/pdf') return FileText;
  if (doc.mime.startsWith('image/')) return FileImage;
  if (doc.mime.includes('spreadsheet') || doc.mime.includes('excel'))
    return FileSpreadsheet;
  if (doc.mime.startsWith('text/')) return FileType;
  return FileText;
}

export function DocumentThumb({
  doc,
  className,
  large,
}: {
  doc: Doc;
  className?: string;
  large?: boolean;
}) {
  const [failed, setFailed] = useState(false);
  const Icon = documentIcon(doc);
  if (!doc.thumb_url || failed) {
    return (
      <div
        className={cn(
          'flex items-center justify-center bg-surface-2 text-muted/60',
          className,
        )}
      >
        <Icon className={large ? 'size-10' : 'size-6'} />
      </div>
    );
  }
  return (
    <img
      src={doc.thumb_url}
      alt=""
      loading="lazy"
      onError={() => setFailed(true)}
      className={cn('bg-white object-contain object-top', className)}
    />
  );
}

export function DocumentStatus({ doc }: { doc: Doc }) {
  const { t } = useI18n();
  if (doc.status === 'processing')
    return (
      <Badge tone="info">
        <Loader2 className="size-3 animate-spin" />
        {t('common.processing')}
      </Badge>
    );
  if (doc.status === 'error') return <Badge tone="danger">{t('common.failed')}</Badge>;
  if (doc.analysis.encrypted)
    return (
      <Badge tone="warning">
        <Lock className="size-3" />
        {t('viewer.encrypted')}
      </Badge>
    );
  return null;
}

export function DocumentCard({
  doc,
  folders,
  selected,
  onSelect,
  onChanged,
}: {
  doc: Doc;
  folders: Folder[];
  selected?: boolean;
  onSelect?: (selected: boolean) => void;
  onChanged: () => void;
}) {
  const { t, language } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [renameOpen, setRenameOpen] = useState(false);
  const [moveOpen, setMoveOpen] = useState(false);
  const [deleteOpen, setDeleteOpen] = useState(false);
  const [detailsOpen, setDetailsOpen] = useState(false);
  const [shareOpen, setShareOpen] = useState(false);
  const [name, setName] = useState(doc.name);
  const [folder, setFolder] = useState(doc.folder_id ?? '');
  const [busy, setBusy] = useState(false);
  const [details, setDetails] = useState<Record<string, unknown> | null>(null);

  useEffect(() => {
    setName(doc.name);
    setFolder(doc.folder_id ?? '');
  }, [doc]);

  useEffect(() => {
    if (!detailsOpen) return;
    setDetails(null);
    api<Record<string, unknown>>(`/documents/${doc.id}/metadata`)
      .then(setDetails)
      .catch(() => setDetails({ error: true }));
  }, [detailsOpen, doc.id]);

  const patch = async (payload: Record<string, unknown>): Promise<boolean> => {
    setBusy(true);
    try {
      await api(`/documents/${doc.id}`, { method: 'PATCH', json: payload });
      toast.success(t('library.saved'));
      onChanged();
      return true;
    } catch (error) {
      toast.error(t('common.error'), error instanceof Error ? error.message : undefined);
      return false;
    } finally {
      setBusy(false);
    }
  };

  const remove = async () => {
    setBusy(true);
    try {
      await api(`/documents/${doc.id}`, { method: 'DELETE' });
      toast.success(t('library.trashed'));
      setDeleteOpen(false);
      onChanged();
    } catch (error) {
      toast.error(t('common.error'), error instanceof Error ? error.message : undefined);
    } finally {
      setBusy(false);
    }
  };

  const analysis = doc.analysis ?? {};
  const signatures = analysis.signatures?.length ?? 0;
  const forms = analysis.form_fields?.length ?? 0;

  return (
    <>
      <article
        className={cn(
          'group relative flex flex-col overflow-hidden rounded-xl border border-line bg-surface transition-all hover:border-accent/40 hover:shadow-md',
          selected && 'border-accent ring-2 ring-accent/20',
        )}
      >
        {onSelect && (
          <label className="absolute left-2 top-2 z-10 flex size-5 items-center justify-center rounded border border-line bg-surface/90">
            <input
              type="checkbox"
              checked={Boolean(selected)}
              onChange={(event) => onSelect(event.target.checked)}
              className="size-4 accent-[var(--accent)]"
              aria-label={`${t('common.select')} ${doc.name}`}
            />
          </label>
        )}
        <Link
          to={`/app/documents/${doc.id}`}
          className="relative block aspect-[3/4] overflow-hidden bg-surface-2/60"
          aria-label={doc.name}
        >
          <DocumentThumb doc={doc} className="size-full" large />
          {doc.status === 'processing' && (
            <div className="absolute inset-0 flex flex-col items-center justify-center gap-2 bg-surface/70 backdrop-blur-[1px]">
              <Spinner />
              <span className="text-xs text-muted">{t('library.processingNote')}</span>
            </div>
          )}
          {doc.status === 'error' && (
            <div className="absolute inset-0 flex items-center justify-center bg-danger/5 p-4 text-center text-xs text-danger">
              {t('library.errorNote')}
            </div>
          )}
          <div className="absolute inset-x-0 bottom-0 flex flex-wrap gap-1 bg-gradient-to-t from-black/45 to-transparent p-2">
            <DocumentStatus doc={doc} />
            {doc.temporary && <Badge tone="warning">{t('common.temporary')}</Badge>}
            {signatures > 0 && (
              <Badge tone="warning">
                <PenLine className="size-3" />
                {signatures}
              </Badge>
            )}
          </div>
        </Link>
        <div className="flex flex-1 flex-col p-3">
          <div className="flex items-start justify-between gap-2">
            <div className="min-w-0">
              <Link
                to={`/app/documents/${doc.id}`}
                className="block truncate text-sm font-medium hover:text-accent"
                title={doc.name}
              >
                {doc.name}
              </Link>
              <p className="mt-0.5 text-[11px] text-muted">
                {doc.page_count > 0
                  ? `${doc.page_count} ${t('common.pages')} · `
                  : ''}
                {formatBytes(doc.size_bytes, language)} · {formatDate(doc.created_at, language)}
              </p>
            </div>
            <Menu
              trigger={
                <Button variant="ghost" size="icon" aria-label={t('common.more')}>
                  <MoreHorizontal className="size-4" />
                </Button>
              }
            >
              {(close) => (
                <>
                  <MenuItem
                    icon={<Pencil className="size-4" />}
                    onClick={() => {
                      close();
                      setRenameOpen(true);
                    }}
                  >
                    {t('common.rename')}
                  </MenuItem>
                  <MenuItem
                    icon={<FolderInput className="size-4" />}
                    onClick={() => {
                      close();
                      setMoveOpen(true);
                    }}
                  >
                    {t('library.moveTo')}
                  </MenuItem>
                  <MenuItem
                    icon={<Star className="size-4" />}
                    onClick={() => {
                      close();
                      void patch({ is_favorite: !doc.is_favorite });
                    }}
                  >
                    {doc.is_favorite ? t('library.removeFavorite') : t('library.favorites')}
                  </MenuItem>
                  <MenuItem
                    icon={<Download className="size-4" />}
                    onClick={() => {
                      close();
                      void downloadDocument(doc.id, doc.name).catch(() =>
                        toast.error(t('common.error')),
                      );
                    }}
                  >
                    {t('common.download')}
                  </MenuItem>
                  <MenuItem
                    icon={<Link2 className="size-4" />}
                    onClick={() => {
                      close();
                      setShareOpen(true);
                    }}
                  >
                    {t('share.menu')}
                  </MenuItem>
                  <MenuItem
                    icon={<Copy className="size-4" />}
                    onClick={() => {
                      close();
                      void api(`/documents/${doc.id}/duplicate`, { method: 'POST' })
                        .then(() => {
                          toast.success(t('library.duplicated'));
                          onChanged();
                        })
                        .catch((reason) =>
                          toast.error(t('common.error'), errorMessage(t, reason)),
                        );
                    }}
                  >
                    {t('library.duplicate')}
                  </MenuItem>
                  <MenuItem
                    icon={<Info className="size-4" />}
                    onClick={() => {
                      close();
                      setDetailsOpen(true);
                    }}
                  >
                    {t('common.details')}
                  </MenuItem>
                  <MenuItem
                    icon={<ScanText className="size-4" />}
                    onClick={() => {
                      close();
                      navigate(`/app/tools/ocr?doc=${encodeURIComponent(doc.id)}`);
                    }}
                  >
                    {t('tool.ocr')}
                  </MenuItem>
                  <div className="my-1 border-t border-line" />
                  <MenuItem
                    icon={<Trash2 className="size-4" />}
                    danger
                    onClick={() => {
                      close();
                      setDeleteOpen(true);
                    }}
                  >
                    {t('common.delete')}
                  </MenuItem>
                </>
              )}
            </Menu>
          </div>
          {doc.is_favorite && (
            <Star className="mt-2 size-3.5 fill-warn text-warn" aria-label={t('library.favorites')} />
          )}
        </div>
      </article>

      <Dialog
        open={renameOpen}
        onClose={() => setRenameOpen(false)}
        title={t('common.rename')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setRenameOpen(false)}>
              {t('common.cancel')}
            </Button>
            <Button
              loading={busy}
              onClick={async () => {
                if (!name.trim()) return;
                const ok = await patch({ name: name.trim() });
                if (ok) setRenameOpen(false);
              }}
            >
              {t('common.save')}
            </Button>
          </>
        }
      >
        <form
          onSubmit={async (event) => {
            event.preventDefault();
            if (!name.trim()) return;
            const ok = await patch({ name: name.trim() });
            if (ok) setRenameOpen(false);
          }}
        >
          <Field label={t('common.name')}>
            <Input value={name} onChange={(event) => setName(event.target.value)} autoFocus />
          </Field>
        </form>
      </Dialog>

      <Dialog
        open={moveOpen}
        onClose={() => setMoveOpen(false)}
        title={t('library.moveTo')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setMoveOpen(false)}>
              {t('common.cancel')}
            </Button>
            <Button
              loading={busy}
              onClick={async () => {
                const ok = await patch({ folder_id: folder || null });
                if (ok) setMoveOpen(false);
              }}
            >
              {t('common.save')}
            </Button>
          </>
        }
      >
        <Field label={t('library.folders')}>
          <Select value={folder} onChange={(event) => setFolder(event.target.value)}>
            <option value="">{t('library.rootFolder')}</option>
            {folders.map((item) => (
              <option key={item.id} value={item.id}>
                {item.name}
              </option>
            ))}
          </Select>
        </Field>
      </Dialog>

      <Dialog
        open={deleteOpen}
        onClose={() => setDeleteOpen(false)}
        title={t('library.deleteConfirm')}
        description={t('library.deleteBody')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setDeleteOpen(false)}>
              {t('common.cancel')}
            </Button>
            <Button variant="danger" loading={busy} onClick={() => void remove()}>
              {t('common.delete')}
            </Button>
          </>
        }
      >
        <p className="text-sm text-muted">{doc.name}</p>
      </Dialog>

      <ShareDialog
        documentId={doc.id}
        documentName={doc.name}
        open={shareOpen}
        onClose={() => setShareOpen(false)}
      />

      <Dialog
        open={detailsOpen}
        onClose={() => setDetailsOpen(false)}
        title={t('library.detailsTitle')}
        size="lg"
        footer={
          <Button variant="ghost" onClick={() => setDetailsOpen(false)}>
            {t('common.close')}
          </Button>
        }
      >
        <div className="space-y-4 text-sm">
          <div className="grid gap-3 sm:grid-cols-2">
            <Detail label={t('common.name')} value={doc.name} />
            <Detail label={t('common.size')} value={formatBytes(doc.size_bytes, language)} />
            <Detail label={t('common.pages')} value={String(doc.page_count)} />
            <Detail label={t('common.date')} value={formatDate(doc.created_at, language)} />
            <Detail label={t('common.status')} value={t(`common.${doc.status}`)} />
            <Detail
              label={t('common.expires')}
              value={doc.expires_at ? formatDate(doc.expires_at, language) : t('common.never')}
            />
          </div>
          {doc.tags.length > 0 && (
            <div className="flex flex-wrap gap-1.5">
              {doc.tags.map((tag) => (
                <Badge key={tag}>{tag}</Badge>
              ))}
            </div>
          )}
          {signatures > 0 && (
            <div className="rounded-lg border border-warn/30 bg-warn/5 p-3 text-xs leading-relaxed text-muted">
              <p className="font-medium text-ink">{t('viewer.signatures')}</p>
              <p className="mt-1">{t('viewer.signatureWarning')}</p>
            </div>
          )}
          {forms > 0 && (
            <div className="rounded-lg border border-line p-3">
              <p className="text-xs font-medium">{t('viewer.forms')}</p>
              <p className="mt-1 text-xs text-muted">
                {forms} {t('viewer.forms').toLowerCase()}
              </p>
            </div>
          )}
          {analysis.metadata && Object.keys(analysis.metadata).length > 0 && (
            <div className="rounded-lg border border-line p-3">
              <p className="text-xs font-medium">{t('viewer.metadata')}</p>
              <dl className="mt-1 grid gap-1 text-xs text-muted">
                {Object.entries(analysis.metadata)
                  .filter(([, value]) => value)
                  .map(([key, value]) => (
                    <div key={key} className="flex gap-2">
                      <dt className="w-28 shrink-0 font-mono text-[10px]">{key}</dt>
                      <dd className="min-w-0 break-words">{String(value)}</dd>
                    </div>
                  ))}
              </dl>
            </div>
          )}
          {details && !details.error && Array.isArray(details.form_fields) && details.form_fields.length > 0 && (
            <div className="rounded-lg border border-line p-3">
              <p className="text-xs font-medium">{t('viewer.forms')}</p>
              <p className="mt-1 text-xs text-muted">{details.form_fields.length}</p>
            </div>
          )}
          <div className="flex flex-wrap gap-2">
            <Link
              to={`/app/documents/${doc.id}`}
              className="inline-flex h-9 items-center rounded-lg border border-line px-3 text-xs font-medium hover:bg-surface-2"
            >
              {t('library.openViewer')}
            </Link>
            {doc.mime === 'application/pdf' && (
              <Link
                to={`/app/documents/${doc.id}/edit`}
                className="inline-flex h-9 items-center rounded-lg border border-line px-3 text-xs font-medium hover:bg-surface-2"
              >
                {t('library.edit')}
              </Link>
            )}
          </div>
        </div>
      </Dialog>
    </>
  );
}

function Detail({ label, value }: { label: string; value: string }) {
  return (
    <div className="rounded-lg border border-line bg-surface-2/40 px-3 py-2">
      <dt className="text-[10px] font-medium uppercase tracking-wide text-muted">{label}</dt>
      <dd className="mt-0.5 truncate text-sm" title={value}>
        {value}
      </dd>
    </div>
  );
}

export function UploadDialog({
  open,
  onClose,
  folders,
  initialFolder,
  initialFiles,
  maxBytes,
  onUploaded,
}: {
  open: boolean;
  onClose: () => void;
  folders: Folder[];
  initialFolder?: string;
  initialFiles?: File[];
  maxBytes?: number;
  onUploaded: () => void;
}) {
  const { t, language } = useI18n();
  const toast = useToast();
  const [files, setFiles] = useState<File[]>([]);
  const [temporary, setTemporary] = useState(false);
  const [folder, setFolder] = useState(initialFolder ?? '');
  const [progress, setProgress] = useState(0);
  const [busy, setBusy] = useState(false);
  const [dragging, setDragging] = useState(false);
  const inputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (open) {
      setFiles(initialFiles?.slice(0, 20) ?? []);
      setProgress(0);
      setBusy(false);
      setFolder(initialFolder ?? '');
    }
  }, [open, initialFolder, initialFiles]);

  const addFiles = (incoming: FileList | File[]) => {
    const list = Array.from(incoming);
    const allowed = list.filter((file) => {
      if (maxBytes && file.size > maxBytes) {
        toast.error(t('error.fileTooLarge'), file.name);
        return false;
      }
      return true;
    });
    setFiles((current) => {
      const combined = [...current, ...allowed];
      if (combined.length > 20) {
        toast.error(t('common.error'), t('library.maxUploadBatch'));
      }
      return combined.slice(0, 20);
    });
  };

  const upload = async () => {
    if (files.length === 0) return;
    setBusy(true);
    setProgress(0);
    try {
      const result = await uploadDocuments(files, {
        temporary,
        folderId: folder || undefined,
        onProgress: setProgress,
      });
      toast.success(t('library.uploaded'), `${result.documents.length} · ${t('common.processing')}`);
      onUploaded();
      onClose();
    } catch (error) {
      toast.error(t('library.uploadFailed'), error instanceof Error ? error.message : undefined);
    } finally {
      setBusy(false);
    }
  };

  return (
    <Dialog
      open={open}
      onClose={() => {
        if (!busy) onClose();
      }}
      title={t('library.upload')}
      description={t('library.dropBody')}
      size="lg"
      footer={
        <>
          <Button variant="ghost" onClick={onClose} disabled={busy}>
            {t('common.cancel')}
          </Button>
          <Button onClick={() => void upload()} loading={busy} disabled={files.length === 0}>
            {busy ? `${t('common.uploading')} ${progress}%` : t('common.upload')}
          </Button>
        </>
      }
    >
      <div
        onDragOver={(event) => {
          event.preventDefault();
          setDragging(true);
        }}
        onDragLeave={() => setDragging(false)}
        onDrop={(event) => {
          event.preventDefault();
          setDragging(false);
          addFiles(event.dataTransfer.files);
        }}
        className={cn(
          'rounded-xl border-2 border-dashed p-6 text-center transition-colors',
          dragging ? 'border-accent bg-accent/5' : 'border-line',
        )}
      >
        <p className="font-medium">{t('library.dropTitle')}</p>
        <p className="mt-1 text-xs text-muted">{t('library.dropBody')}</p>
        <Button
          variant="outline"
          size="sm"
          className="mt-4"
          onClick={() => inputRef.current?.click()}
        >
          {t('common.chooseFiles')}
        </Button>
        <input
          ref={inputRef}
          type="file"
          multiple
          className="hidden"
          accept=".pdf,.png,.jpg,.jpeg,.tif,.tiff,.webp,.doc,.docx,.xls,.xlsx,.ppt,.pptx,.odt,.ods,.odp,.txt,.rtf"
          onChange={(event) => {
            if (event.target.files) addFiles(event.target.files);
            event.target.value = '';
          }}
        />
      </div>
      {files.length > 0 && (
        <ul className="mt-4 divide-y divide-line rounded-lg border border-line">
          {files.map((file, index) => (
            <li key={`${file.name}-${index}`} className="flex items-center justify-between gap-3 px-3 py-2 text-sm">
              <span className="min-w-0 truncate">{file.name}</span>
              <span className="shrink-0 text-xs text-muted">{formatBytes(file.size, language)}</span>
              <button
                type="button"
                onClick={() => setFiles((current) => current.filter((_, i) => i !== index))}
                className="text-xs text-muted hover:text-danger"
              >
                {t('common.remove')}
              </button>
            </li>
          ))}
        </ul>
      )}
      {busy && (
        <div className="mt-4">
          <div className="h-2 overflow-hidden rounded-full bg-surface-2">
            <div className="h-full bg-accent transition-[width]" style={{ width: `${progress}%` }} />
          </div>
        </div>
      )}
      <div className="mt-4 grid gap-3 sm:grid-cols-2">
        <Field label={t('library.moveTo')}>
          <Select value={folder} onChange={(event) => setFolder(event.target.value)}>
            <option value="">{t('library.rootFolder')}</option>
            {folders.map((item) => (
              <option key={item.id} value={item.id}>
                {item.name}
              </option>
            ))}
          </Select>
        </Field>
        <Field label={t('common.temporary')} hint={t('common.optional')}>
          <label className="flex h-10 items-center gap-2 rounded-lg border border-line px-3 text-sm">
            <input
              type="checkbox"
              checked={temporary}
              onChange={(event) => setTemporary(event.target.checked)}
              className="size-4 accent-[var(--accent)]"
            />
            {t('tool.temporaryMode')}
          </label>
        </Field>
      </div>
    </Dialog>
  );
}
