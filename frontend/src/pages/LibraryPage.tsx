import { useEffect, useMemo, useRef, useState } from 'react';
import { useNavigate, useSearchParams } from 'react-router-dom';
import {
  Download,
  FilePlus2,
  FolderPlus,
  Grid2X2,
  Pencil,
  List,
  RefreshCw,
  Search,
  Star,
  Trash2,
  Upload,
  X,
  FolderOpen,
} from 'lucide-react';
import { api, downloadDocuments } from '@/lib/api';
import { useAuth } from '@/lib/auth';
import { usePageMeta } from '@/lib/hooks';
import { useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import { errorMessage } from '@/lib/i18n';
import type { Capabilities, Doc, DocumentListResponse, Folder } from '@/lib/types';
import {
  Button,
  Dialog,
  EmptyState,
  Field,
  Input,
  Select,
  Spinner,
} from '@/components/ui';
import {
  DocumentCard,
  UploadDialog,
} from '@/components/documents';
import { cn, formatBytes, useDebouncedValue } from '@/lib/utils';

export function LibraryPage() {
  const { t, language } = useI18n();
  const { refresh: refreshAuth } = useAuth();
  const toast = useToast();
  const navigate = useNavigate();
  const [params, setParams] = useSearchParams();
  const [documents, setDocuments] = useState<Doc[]>([]);
  const [total, setTotal] = useState(0);
  const [folders, setFolders] = useState<Folder[]>([]);
  const [capabilities, setCapabilities] = useState<Capabilities | null>(null);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [query, setQuery] = useState('');
  const debouncedQuery = useDebouncedValue(query, 300);
  const [folder, setFolder] = useState<string>('all');
  const [sort, setSort] = useState('created_desc');
  const [favorite, setFavorite] = useState(false);
  const [view, setView] = useState<'grid' | 'list'>('grid');
  const [selected, setSelected] = useState<Set<string>>(new Set());
  const [uploadOpen, setUploadOpen] = useState(false);
  const [droppedFiles, setDroppedFiles] = useState<File[]>([]);
  const [dragActive, setDragActive] = useState(false);
  const [folderDialog, setFolderDialog] = useState(false);
  const [folderName, setFolderName] = useState('');
  const [folderEdit, setFolderEdit] = useState<{ id: string; name: string } | null>(null);
  const [folderDelete, setFolderDelete] = useState<Folder | null>(null);
  const [bulkDelete, setBulkDelete] = useState(false);
  const [bulkBusy, setBulkBusy] = useState(false);
  const [bulkFolder, setBulkFolder] = useState('');
  const [bulkTag, setBulkTag] = useState('');
  const [limit, setLimit] = useState(60);
  const loadSeqRef = useRef(0);
  usePageMeta({ title: `${t('page.library')} — DocForge`, noindex: true });

  // React to "?upload=1" on every navigation, not only on mount, so the
  // mobile upload shortcut also works while the library is already open.
  const uploadRequested = params.get('upload') === '1';
  useEffect(() => {
    if (!uploadRequested) return;
    setUploadOpen(true);
    const next = new URLSearchParams(params);
    next.delete('upload');
    setParams(next, { replace: true });
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [uploadRequested]);

  useEffect(() => {
    const presetFolder = params.get('folder');
    if (presetFolder) setFolder(presetFolder);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  const load = async (silent = false) => {
    const seq = ++loadSeqRef.current;
    if (!silent) setLoading(true);
    setError('');
    try {
      const search = new URLSearchParams();
      if (debouncedQuery.trim()) search.set('q', debouncedQuery.trim());
      if (folder !== 'all' && folder !== 'favorites') search.set('folder', folder);
      if (favorite) search.set('favorite', 'true');
      search.set('sort', sort);
      search.set('limit', String(limit));
      const response = await api<DocumentListResponse>(`/documents?${search.toString()}`);
      if (seq !== loadSeqRef.current) return;
      setDocuments(response.documents);
      setTotal(response.total);
      if (!silent) void refreshAuth();
    } catch (reason) {
      if (seq !== loadSeqRef.current) return;
      setError(reason instanceof Error ? reason.message : t('common.error'));
    } finally {
      if (seq === loadSeqRef.current) setLoading(false);
    }
  };

  const loadFolders = () =>
    api<{ folders: Folder[] }>('/folders')
      .then((response) => setFolders(response.folders))
      .catch(() => undefined);

  useEffect(() => {
    setSelected(new Set());
    void load();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [debouncedQuery, folder, sort, favorite, limit]);

  useEffect(() => {
    void loadFolders();
    api<Capabilities>('/capabilities').then(setCapabilities).catch(() => undefined);
  }, []);

  useEffect(() => {
    if (!documents.some((doc) => doc.status === 'processing')) return;
    const timer = window.setInterval(() => {
      void load(true);
    }, 2000);
    return () => window.clearInterval(timer);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [documents]);

  const allSelected = documents.length > 0 && selected.size === documents.length;
  const selectedDocs = useMemo(
    () => documents.filter((doc) => selected.has(doc.id)),
    [documents, selected],
  );

  const toggleAll = () => {
    if (allSelected) setSelected(new Set());
    else setSelected(new Set(documents.map((doc) => doc.id)));
  };

  const createFolder = async () => {
    if (!folderName.trim()) return;
    try {
      await api('/folders', { method: 'POST', json: { name: folderName.trim() } });
      toast.success(t('library.folderCreated'));
      setFolderDialog(false);
      setFolderName('');
      void loadFolders();
    } catch (reason) {
      toast.error(t('common.error'), reason instanceof Error ? reason.message : undefined);
    }
  };

  const bulkMove = async () => {
    if (!bulkFolder || selectedDocs.length === 0) return;
    setBulkBusy(true);
    try {
      for (const doc of selectedDocs) {
        await api(`/documents/${doc.id}`, {
          method: 'PATCH',
          json: { folder_id: bulkFolder === 'root' ? null : bulkFolder },
        });
      }
      toast.success(t('library.bulkUpdated'));
      setSelected(new Set());
      void load(true);
      void loadFolders();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBulkBusy(false);
    }
  };

  const bulkAddTag = async () => {
    const tag = bulkTag.trim();
    if (!tag || selectedDocs.length === 0) return;
    setBulkBusy(true);
    try {
      for (const doc of selectedDocs) {
        const tags = [...new Set([...(doc.tags ?? []), tag])];
        await api(`/documents/${doc.id}`, { method: 'PATCH', json: { tags } });
      }
      toast.success(t('library.bulkUpdated'));
      setBulkTag('');
      void load(true);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBulkBusy(false);
    }
  };

  const bulkDownload = async () => {
    if (selectedDocs.length === 0) return;
    setBulkBusy(true);
    try {
      await downloadDocuments(
        selectedDocs.map((doc) => doc.id),
        'docforge-documents.zip',
      );
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBulkBusy(false);
    }
  };

  const deleteSelected = async () => {
    setBulkBusy(true);
    let removed = 0;
    let failed = 0;
    for (const doc of selectedDocs) {
      try {
        await api(`/documents/${doc.id}`, { method: 'DELETE' });
        removed += 1;
      } catch {
        failed += 1;
      }
    }
    setBulkBusy(false);
    setBulkDelete(false);
    setSelected(new Set());
    if (failed > 0) {
      toast.error(t('common.error'), `${removed} deleted, ${failed} failed.`);
    } else {
      toast.success(t('library.deleted'), `${removed}`);
    }
    void load(true);
  };

  const folderList = [
    { id: 'all', name: t('library.allFiles'), count: total },
    ...folders.map((item) => ({
      id: item.id,
      name: item.name,
      count: item.document_count,
    })),
  ];

  return (
    <div className="space-y-5">
      <div className="flex flex-wrap items-end justify-between gap-3">
        <div>
          <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
            {t('library.title')}
          </h1>
          <p className="mt-1 text-sm text-muted">{t('library.subtitle')}</p>
        </div>
        <div className="flex flex-wrap gap-2">
          <Button variant="outline" onClick={() => setFolderDialog(true)}>
            <FolderPlus className="size-4" />
            {t('library.newFolder')}
          </Button>
          <Button onClick={() => setUploadOpen(true)}>
            <Upload className="size-4" />
            {t('library.upload')}
          </Button>
        </div>
      </div>

      <div className="grid gap-5 lg:grid-cols-[220px_1fr]">
        <aside className="min-w-0 space-y-3">
          {/* Folders render as a horizontally scrolling chip row on small screens. */}
          <div className="-mx-4 flex gap-2 overflow-x-auto px-4 pb-1 sm:-mx-6 sm:px-6 lg:mx-0 lg:block lg:rounded-xl lg:border lg:border-line lg:bg-surface lg:p-2">
            <button
              type="button"
              onClick={() => {
                setFolder('all');
                setFavorite(false);
              }}
              className={cn(
                'flex shrink-0 items-center justify-between gap-2 rounded-full border border-line bg-surface px-3 py-1.5 text-sm lg:w-full lg:rounded-lg lg:border-0 lg:bg-transparent lg:py-2',
                folder === 'all' && !favorite ? 'border-accent/40 bg-surface-2 font-medium lg:bg-surface-2' : 'text-muted hover:bg-surface-2',
              )}
            >
              <span className="inline-flex items-center gap-2">
                <FolderOpen className="size-4" />
                {t('library.allFiles')}
              </span>
              <span className="text-xs">{total}</span>
            </button>
            <button
              type="button"
              onClick={() => {
                setFavorite(true);
                setFolder('all');
              }}
              className={cn(
                'flex shrink-0 items-center justify-between gap-2 rounded-full border border-line bg-surface px-3 py-1.5 text-sm lg:w-full lg:rounded-lg lg:border-0 lg:bg-transparent lg:py-2',
                favorite ? 'border-accent/40 bg-surface-2 font-medium lg:bg-surface-2' : 'text-muted hover:bg-surface-2',
              )}
            >
              <span className="inline-flex items-center gap-2">
                <Star className="size-4" />
                {t('library.favorites')}
              </span>
            </button>
            <div className="my-2 hidden border-t border-line lg:block" />
            <p className="hidden px-3 py-1 text-[10px] font-semibold uppercase tracking-wider text-muted lg:block">
              {t('library.folders')}
            </p>
            {folderList.slice(1).map((item) => (
              <div
                key={item.id}
                className={cn(
                  'group flex max-w-56 shrink-0 items-center gap-1 rounded-full border border-line bg-surface px-1 text-sm lg:max-w-none lg:rounded-lg lg:border-0 lg:bg-transparent',
                  folder === item.id ? 'border-accent/40 bg-surface-2 font-medium lg:bg-surface-2' : 'text-muted hover:bg-surface-2',
                )}
              >
                <button
                  type="button"
                  onClick={() => {
                    setFolder(item.id);
                    setFavorite(false);
                  }}
                  className="flex min-w-0 flex-1 items-center justify-between gap-2 px-2 py-1.5 text-left lg:py-2"
                >
                  <span className="min-w-0 truncate">{item.name}</span>
                  <span className="shrink-0 text-xs">{item.count}</span>
                </button>
                <div className="hidden shrink-0 items-center group-hover:flex focus-within:flex pointer-coarse:flex">
                  <button
                    type="button"
                    className="rounded p-1 hover:bg-surface hover:text-ink"
                    aria-label={t('library.renameFolder')}
                    onClick={(event) => {
                      event.stopPropagation();
                      setFolderEdit({ id: item.id, name: item.name });
                    }}
                  >
                    <Pencil className="size-3" />
                  </button>
                  <button
                    type="button"
                    className="rounded p-1 hover:bg-surface hover:text-danger"
                    aria-label={t('library.deleteFolder')}
                    onClick={(event) => {
                      event.stopPropagation();
                      const found = folders.find((entry) => entry.id === item.id);
                      if (found) setFolderDelete(found);
                    }}
                  >
                    <Trash2 className="size-3" />
                  </button>
                </div>
              </div>
            ))}
            {folderList.length === 1 && (
              <p className="hidden px-3 py-2 text-xs text-muted lg:block">{t('library.noFolder')}</p>
            )}
          </div>
          {capabilities && (
            <div className="hidden rounded-xl border border-line bg-surface p-3 text-xs text-muted lg:block">
              <p className="font-medium text-ink">{t('library.storage')}</p>
              <p className="mt-1">{formatBytes(capabilities.user_quota_bytes, language)}</p>
              <p className="mt-2 leading-relaxed">{t('landing.privacyPoint1')}</p>
            </div>
          )}
        </aside>

        <div className="min-w-0">
          <div className="flex flex-wrap items-center gap-2">
            <div className="relative min-w-48 flex-1">
              <Search className="pointer-events-none absolute left-3 top-1/2 size-4 -translate-y-1/2 text-muted" />
              <Input
                value={query}
                onChange={(event) => setQuery(event.target.value)}
                placeholder={t('library.searchPlaceholder')}
                className="pl-9"
                aria-label={t('library.searchPlaceholder')}
              />
            </div>
            <div className="flex items-center gap-1">
              <Select
                value={sort}
                onChange={(event) => setSort(event.target.value)}
                className="w-44"
                aria-label={t('common.date')}
              >
                <option value="created_desc">{t('library.sortNewest')}</option>
                <option value="created_asc">{t('library.sortOldest')}</option>
                <option value="name_asc">{t('library.sortNameAsc')}</option>
                <option value="name_desc">{t('library.sortNameDesc')}</option>
                <option value="size_desc">{t('library.sortSizeDesc')}</option>
                <option value="size_asc">{t('library.sortSizeAsc')}</option>
              </Select>
              <div className="flex rounded-lg border border-line p-0.5">
                <Button
                  variant={view === 'grid' ? 'secondary' : 'ghost'}
                  size="icon"
                  onClick={() => setView('grid')}
                  aria-label="Grid view"
                >
                  <Grid2X2 className="size-4" />
                </Button>
                <Button
                  variant={view === 'list' ? 'secondary' : 'ghost'}
                  size="icon"
                  onClick={() => setView('list')}
                  aria-label="List view"
                >
                  <List className="size-4" />
                </Button>
              </div>
              <Button variant="ghost" size="icon" onClick={() => void load()} aria-label={t('common.refresh')}>
                <RefreshCw className="size-4" />
              </Button>
            </div>
          </div>

          {selected.size > 0 && (
            <div className="mt-3 flex flex-wrap items-center gap-2 rounded-lg border border-accent/30 bg-accent/5 px-3 py-2 text-sm">
              <span className="font-medium">
                {selected.size} {t('common.selected')}
              </span>
              <Button variant="ghost" size="sm" onClick={toggleAll}>
                {allSelected ? t('common.none') : t('common.all')}
              </Button>
              <Button variant="ghost" size="sm" onClick={() => setSelected(new Set())}>
                <X className="size-3.5" /> {t('common.cancel')}
              </Button>
              <div className="ml-auto flex flex-wrap items-center gap-1">
                <Select
                  value={bulkFolder}
                  onChange={(event) => setBulkFolder(event.target.value)}
                  className="h-8 w-36 text-xs"
                  aria-label={t('library.moveTo')}
                >
                  <option value="">{t('library.moveTo')}</option>
                  <option value="root">{t('library.rootFolder')}</option>
                  {folders.map((item) => (
                    <option key={item.id} value={item.id}>
                      {item.name}
                    </option>
                  ))}
                </Select>
                <Button
                  variant="outline"
                  size="sm"
                  disabled={!bulkFolder || bulkBusy}
                  onClick={() => void bulkMove()}
                >
                  {t('library.move')}
                </Button>
                <Input
                  value={bulkTag}
                  onChange={(event) => setBulkTag(event.target.value)}
                  placeholder={t('library.tagPlaceholder')}
                  className="h-8 w-28 text-xs"
                  aria-label={t('library.addTag')}
                />
                <Button
                  variant="outline"
                  size="sm"
                  disabled={!bulkTag.trim() || bulkBusy}
                  onClick={() => void bulkAddTag()}
                >
                  {t('library.addTag')}
                </Button>
                <Button variant="outline" size="sm" disabled={bulkBusy} onClick={() => void bulkDownload()}>
                  <Download className="size-3.5" /> {t('library.downloadSelected')}
                </Button>
                <Button variant="danger" size="sm" onClick={() => setBulkDelete(true)}>
                  <Trash2 className="size-3.5" /> {t('common.delete')}
                </Button>
              </div>
            </div>
          )}

          <div
            className={cn('relative mt-3 min-h-72', dragActive && 'rounded-xl ring-2 ring-accent/40')}
            onDragOver={(event) => {
              if (event.dataTransfer.types.includes('Files')) {
                event.preventDefault();
                setDragActive(true);
              }
            }}
            onDragLeave={(event) => {
              if (event.currentTarget === event.target) setDragActive(false);
            }}
            onDrop={(event) => {
              event.preventDefault();
              setDragActive(false);
              if (event.dataTransfer.files.length) {
                setDroppedFiles(Array.from(event.dataTransfer.files));
                setUploadOpen(true);
              }
            }}
          >
            {dragActive && (
              <div className="absolute inset-0 z-20 flex flex-col items-center justify-center gap-2 rounded-xl bg-accent/10 backdrop-blur-[1px]">
                <FilePlus2 className="size-8 text-accent" />
                <p className="text-sm font-medium text-accent">{t('library.dropTitle')}</p>
              </div>
            )}
            {loading ? (
              <div className="flex items-center justify-center py-24">
                <Spinner className="size-6" />
              </div>
            ) : error ? (
              <div className="rounded-xl border border-danger/30 bg-danger/5 px-4 py-6 text-sm text-danger">
                {error}
                <Button variant="ghost" size="sm" onClick={() => void load()} className="ml-2">
                  {t('common.retry')}
                </Button>
              </div>
            ) : documents.length === 0 ? (
              <EmptyState
                icon={<FilePlus2 className="size-6" />}
                title={t('library.emptyTitle')}
                description={t('library.emptyBody')}
                action={
                  <Button onClick={() => setUploadOpen(true)}>
                    <Upload className="size-4" />
                    {t('library.upload')}
                  </Button>
                }
              />
            ) : view === 'grid' ? (
              <div className="grid grid-cols-2 gap-3 md:grid-cols-3 xl:grid-cols-4">
                {documents.map((doc) => (
                  <DocumentCard
                    key={doc.id}
                    doc={doc}
                    folders={folders}
                    selected={selected.has(doc.id)}
                    onSelect={(checked) => {
                      setSelected((current) => {
                        const next = new Set(current);
                        if (checked) next.add(doc.id);
                        else next.delete(doc.id);
                        return next;
                      });
                    }}
                    onChanged={() => void load(true)}
                  />
                ))}
              </div>
            ) : (
              <div className="overflow-hidden rounded-xl border border-line bg-surface">
                <div className="hidden grid-cols-[2rem_1fr_7rem_6rem_7rem_9rem] gap-3 border-b border-line bg-surface-2/50 px-3 py-2 text-[10px] font-semibold uppercase tracking-wide text-muted sm:grid">
                  <span />
                  <span>{t('common.name')}</span>
                  <span>{t('common.size')}</span>
                  <span>{t('common.pages')}</span>
                  <span>{t('common.date')}</span>
                  <span className="text-right">{t('common.actions')}</span>
                </div>
                {documents.map((doc) => (
                  <div
                    key={doc.id}
                    className="grid grid-cols-[2rem_1fr_auto] items-center gap-3 border-b border-line px-3 py-2 text-sm last:border-0 sm:grid-cols-[2rem_1fr_7rem_6rem_7rem_9rem]"
                  >
                    <input
                      type="checkbox"
                      checked={selected.has(doc.id)}
                      onChange={(event) => {
                        setSelected((current) => {
                          const next = new Set(current);
                          if (event.target.checked) next.add(doc.id);
                          else next.delete(doc.id);
                          return next;
                        });
                      }}
                      className="size-4 accent-[var(--accent)]"
                      aria-label={`${t('common.select')} ${doc.name}`}
                    />
                    <button
                      type="button"
                      onClick={() => navigate(`/app/documents/${doc.id}`)}
                      className="min-w-0 truncate text-left font-medium hover:text-accent"
                    >
                      {doc.name}
                      {doc.status === 'processing' && (
                        <span className="ml-2 text-[10px] text-muted">{t('common.processing')}</span>
                      )}
                    </button>
                    <span className="hidden text-xs text-muted sm:block">
                      {formatBytes(doc.size_bytes, language)}
                    </span>
                    <span className="hidden text-xs text-muted sm:block">
                      {doc.page_count || '—'}
                    </span>
                    <span className="hidden text-xs text-muted sm:block">
                      {new Date(doc.created_at).toLocaleDateString(language === 'ro' ? 'ro-RO' : 'en-GB')}
                    </span>
                    <span className="flex justify-end gap-1">
                      <Button
                        variant="ghost"
                        size="sm"
                        onClick={() => navigate(`/app/documents/${doc.id}`)}
                      >
                        {t('common.open')}
                      </Button>
                      {doc.mime === 'application/pdf' && (
                        <Button
                          variant="ghost"
                          size="sm"
                          className="hidden sm:inline-flex"
                          onClick={() => navigate(`/app/documents/${doc.id}/edit`)}
                        >
                          {t('common.edit')}
                        </Button>
                      )}
                    </span>
                  </div>
                ))}
              </div>
            )}
            {documents.length < total && !loading && (
              <div className="mt-4 flex justify-center">
                <Button variant="outline" onClick={() => setLimit((current) => current + 60)}>
                  {t('common.loadMore', { loaded: documents.length, total })}
                </Button>
              </div>
            )}
          </div>
        </div>
      </div>

      <UploadDialog
        open={uploadOpen}
        onClose={() => {
          setUploadOpen(false);
          setDroppedFiles([]);
        }}
        folders={folders}
        initialFolder={folder !== 'all' && folder !== 'favorites' ? folder : undefined}
        initialFiles={droppedFiles}
        maxBytes={capabilities?.max_upload_bytes}
        onUploaded={() => void load(true)}
      />

      <Dialog
        open={folderDialog}
        onClose={() => setFolderDialog(false)}
        title={t('library.newFolder')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setFolderDialog(false)}>
              {t('common.cancel')}
            </Button>
            <Button onClick={() => void createFolder()} disabled={!folderName.trim()}>
              {t('common.create')}
            </Button>
          </>
        }
      >
        <Field label={t('library.folderName')}>
          <Input
            value={folderName}
            onChange={(event) => setFolderName(event.target.value)}
            autoFocus
            maxLength={64}
          />
        </Field>
      </Dialog>

      <Dialog
        open={Boolean(folderEdit)}
        onClose={() => setFolderEdit(null)}
        title={t('library.renameFolder')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setFolderEdit(null)}>
              {t('common.cancel')}
            </Button>
            <Button
              onClick={() => {
                if (!folderEdit) return;
                void api(`/folders/${folderEdit.id}`, {
                  method: 'PATCH',
                  json: { name: folderEdit.name },
                })
                  .then(() => {
                    toast.success(t('library.folderRenamed'));
                    setFolderEdit(null);
                    void loadFolders();
                  })
                  .catch((reason) =>
                    toast.error(t('common.error'), errorMessage(t, reason)),
                  );
              }}
              disabled={!folderEdit?.name.trim()}
            >
              {t('common.save')}
            </Button>
          </>
        }
      >
        <Field label={t('library.folderName')}>
          <Input
            value={folderEdit?.name ?? ''}
            onChange={(event) =>
              setFolderEdit((current) =>
                current ? { ...current, name: event.target.value } : current,
              )
            }
            autoFocus
            maxLength={64}
          />
        </Field>
      </Dialog>

      <Dialog
        open={Boolean(folderDelete)}
        onClose={() => setFolderDelete(null)}
        title={t('library.deleteFolder')}
        description={t('library.deleteFolderBody')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setFolderDelete(null)}>
              {t('common.cancel')}
            </Button>
            <Button
              variant="danger"
              onClick={() => {
                if (!folderDelete) return;
                void api(`/folders/${folderDelete.id}`, { method: 'DELETE' })
                  .then(() => {
                    toast.success(t('library.folderDeleted'));
                    if (folder === folderDelete.id) setFolder('all');
                    setFolderDelete(null);
                    void loadFolders();
                    void load(true);
                  })
                  .catch((reason) =>
                    toast.error(t('common.error'), errorMessage(t, reason)),
                  );
              }}
            >
              {t('common.delete')}
            </Button>
          </>
        }
      >
        <p className="text-sm text-muted">{folderDelete?.name}</p>
      </Dialog>

      <Dialog
        open={bulkDelete}
        onClose={() => setBulkDelete(false)}
        title={t('library.deleteConfirm')}
        description={t('library.deleteBody')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setBulkDelete(false)}>
              {t('common.cancel')}
            </Button>
            <Button variant="danger" loading={bulkBusy} onClick={() => void deleteSelected()}>
              {t('common.delete')} ({selected.size})
            </Button>
          </>
        }
      >
        <ul className="max-h-48 space-y-1 overflow-y-auto text-sm text-muted">
          {selectedDocs.map((doc) => (
            <li key={doc.id} className="truncate">{doc.name}</li>
          ))}
        </ul>
      </Dialog>
    </div>
  );
}
