import { useEffect, useMemo, useRef, useState, type KeyboardEvent } from 'react';
import { Link, useNavigate, useParams } from 'react-router-dom';
import {
  ArrowLeft,
  ChevronLeft,
  ChevronRight,
  Copy,
  FilePlus2,
  GripVertical,
  Plus,
  Redo2,
  RotateCw,
  Trash2,
  Undo2,
} from 'lucide-react';
import type { PDFDocumentProxy } from 'pdfjs-dist';
import { api } from '@/lib/api';
import { useAsync, usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import { openPdf } from '@/lib/pdf';
import { useToast } from '@/lib/toast';
import type { Doc, Job } from '@/lib/types';
import {
  Alert,
  Badge,
  Button,
  ButtonLink,
  Card,
  Checkbox,
  Dialog,
  Field,
  Input,
  Spinner,
} from '@/components/ui';
import { PdfPageThumb } from '@/components/pdf-page';
import { cn } from '@/lib/utils';

interface PlanItem {
  id: string;
  documentId: string;
  source: number | null;
  rotate: number;
  crop: boolean;
}

interface CropMargins {
  top: number;
  bottom: number;
  left: number;
  right: number;
}

function newItem(documentId: string, source: number | null): PlanItem {
  return {
    id: crypto.randomUUID(),
    documentId,
    source,
    rotate: 0,
    crop: false,
  };
}

const MAX_HISTORY = 40;

export function OrganizePage() {
  const { id = '' } = useParams();
  const { t } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [doc, setDoc] = useState<Doc | null>(null);
  const [sources, setSources] = useState<Doc[]>([]);
  const [pdfs, setPdfs] = useState<Record<string, PDFDocumentProxy>>({});
  const [plan, setPlan] = useState<PlanItem[]>([]);
  const [selected, setSelected] = useState<Set<string>>(new Set());
  const [cropMargins, setCropMargins] = useState<CropMargins>({
    top: 5,
    bottom: 5,
    left: 5,
    right: 5,
  });
  const [blankCount, setBlankCount] = useState(1);
  const [blankWidth, setBlankWidth] = useState(0);
  const [blankHeight, setBlankHeight] = useState(0);
  const [confirm, setConfirm] = useState(false);
  const [busy, setBusy] = useState(false);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [addOpen, setAddOpen] = useState(false);
  const [draftRestored, setDraftRestored] = useState(false);
  const [undoStack, setUndoStack] = useState<PlanItem[][]>([]);
  const [redoStack, setRedoStack] = useState<PlanItem[][]>([]);
  const dragIndex = useRef<number | null>(null);
  const lastSelected = useRef<number | null>(null);
  usePageMeta({ title: `${t('page.organize')} — DocForge`, noindex: true });

  const library = useAsync(
    () => api<{ documents: Doc[] }>('/documents?limit=100&sort=name_asc'),
    [],
  );

  useEffect(() => {
    let active = true;
    setLoading(true);
    api<Doc>(`/documents/${id}`)
      .then((value) => {
        if (!active) return;
        setDoc(value);
        setSources([value]);
        setPlan(
          Array.from({ length: value.page_count }, (_, index) =>
            newItem(value.id, index + 1),
          ),
        );
        setError('');
        // Restore a server-side organizer draft when one exists.
        api<{ draft: { payload: { sources?: string[]; pages?: PlanItem[] } } }>(
          `/documents/${id}/organizer-draft`,
        )
          .then((draft) => {
            if (!active) return;
            const saved = draft.draft?.payload;
            if (saved?.pages?.length) {
              setPlan(saved.pages);
              setDraftRestored(true);
            }
            if (saved?.sources?.length) {
              Promise.all(
                saved.sources.map((sourceId) =>
                  api<Doc>(`/documents/${sourceId}`).catch(() => null),
                ),
              ).then((docs) => {
                if (!active) return;
                setSources((current) => {
                  const map = new Map(current.map((item) => [item.id, item]));
                  for (const item of docs) if (item) map.set(item.id, item);
                  return [...map.values()];
                });
              });
            }
          })
          .catch(() => undefined);
      })
      .catch((reason) => active && setError(errorMessage(t, reason)))
      .finally(() => active && setLoading(false));
    return () => {
      active = false;
    };
  }, [id, t]);

  useEffect(() => {
    let active = true;
    const missing = sources.filter((source) => !pdfs[source.id]);
    for (const source of missing) {
      const task = openPdf(source.download_url);
      task.promise
        .then((document) => {
          if (!active) {
            void (document as unknown as { destroy: () => Promise<void> }).destroy();
            return;
          }
          setPdfs((current) => ({ ...current, [source.id]: document }));
        })
        .catch(() => active && setError(t('organize.loadError')));
    }
    return () => {
      active = false;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [sources]);

  const pdfsRef = useRef<Record<string, PDFDocumentProxy>>({});
  useEffect(() => {
    pdfsRef.current = pdfs;
  }, [pdfs]);

  useEffect(
    () => () => {
      for (const document of Object.values(pdfsRef.current))
        void (document as unknown as { destroy: () => Promise<void> }).destroy();
    },
    [],
  );

  // Autosave the organizer plan, bounded and debounced.
  useEffect(() => {
    if (!doc || plan.length === 0) return;
    const timer = window.setTimeout(() => {
      void api(`/documents/${doc.id}/organizer-draft`, {
        method: 'PUT',
        json: {
          payload: {
            sources: [...new Set(plan.map((item) => item.documentId).filter(Boolean))],
            pages: plan,
          },
        },
      }).catch(() => undefined);
    }, 1500);
    return () => window.clearTimeout(timer);
  }, [doc, plan]);

  const signatures = useMemo(
    () => sources.flatMap((source) => source.analysis.signatures ?? []),
    [sources],
  );
  const cropped = plan.filter((item) => item.crop).length;
  const selectedItems = plan.filter((item) => selected.has(item.id));
  const sourceById = useMemo(
    () => new Map(sources.map((source) => [source.id, source])),
    [sources],
  );

  const commit = (next: PlanItem[]) => {
    setUndoStack((stack) => [...stack.slice(-MAX_HISTORY), plan]);
    setRedoStack([]);
    setPlan(next);
    setSelected((current) => {
      const ids = new Set(next.map((item) => item.id));
      return new Set([...current].filter((item) => ids.has(item)));
    });
  };

  const update = (index: number, patch: Partial<PlanItem>) => {
    commit(plan.map((item, itemIndex) => (itemIndex === index ? { ...item, ...patch } : item)));
  };

  const move = (from: number, to: number) => {
    if (to < 0 || to >= plan.length || from === to) return;
    const next = [...plan];
    const [moved] = next.splice(from, 1);
    next.splice(to, 0, moved);
    commit(next);
  };

  const toggleSelected = (index: number, event: React.MouseEvent) => {
    const item = plan[index];
    if (!item) return;
    if (event.shiftKey && lastSelected.current !== null) {
      const [start, end] = [lastSelected.current, index].sort((a, b) => a - b);
      setSelected(new Set(plan.slice(start, end + 1).map((entry) => entry.id)));
    } else {
      setSelected((current) => {
        const next = new Set(current);
        if (next.has(item.id)) next.delete(item.id);
        else next.add(item.id);
        return next;
      });
      lastSelected.current = index;
    }
  };

  const selectAll = () => setSelected(new Set(plan.map((item) => item.id)));
  const clearSelection = () => setSelected(new Set());

  const removeSelected = () => {
    const remove = selected.size > 0 ? selected : new Set([plan[plan.length - 1]?.id]);
    commit(plan.filter((item) => !remove.has(item.id)));
  };

  const duplicateSelected = () => {
    const targets =
      selected.size > 0 ? plan.filter((item) => selected.has(item.id)) : plan.slice(0, 1);
    const next: PlanItem[] = [];
    for (const item of plan) {
      next.push(item);
      if (targets.includes(item)) next.push({ ...item, id: crypto.randomUUID() });
    }
    commit(next);
  };

  const rotateSelected = () => {
    const targets = selected.size > 0 ? selected : new Set(plan.map((item) => item.id));
    commit(
      plan.map((item) =>
        targets.has(item.id)
          ? { ...item, rotate: (item.rotate + 90) % 360 }
          : item,
      ),
    );
  };

  const reverseSelected = () => {
    const indices = plan
      .map((item, index) => (selected.size === 0 || selected.has(item.id) ? index : -1))
      .filter((index) => index >= 0);
    const next = [...plan];
    const values = indices.map((index) => next[index]).reverse();
    indices.forEach((index, position) => {
      next[index] = values[position];
    });
    commit(next);
  };

  const keepSelected = () => {
    if (selected.size === 0) return;
    commit(plan.filter((item) => selected.has(item.id)));
  };

  const moveSelected = (delta: number) => {
    if (selected.size === 0) return;
    const next = [...plan];
    const indices = next
      .map((item, index) => (selected.has(item.id) ? index : -1))
      .filter((index) => index >= 0);
    const ordered = delta > 0 ? [...indices].reverse() : indices;
    for (const index of ordered) {
      const target = index + delta;
      if (target < 0 || target >= next.length) continue;
      if (selected.has(next[target].id)) continue;
      [next[index], next[target]] = [next[target], next[index]];
    }
    commit(next);
  };

  const addBlank = (afterIndex?: number) => {
    const target =
      afterIndex ?? (selected.size ? Math.max(...plan.map((item, index) => selected.has(item.id) ? index : -1)) : plan.length - 1);
    const blanks = Array.from({ length: Math.max(1, Math.min(20, blankCount)) }, () =>
      newItem('', null),
    );
    const next = [...plan];
    next.splice(target + 1, 0, ...blanks);
    commit(next);
  };

  const addSourcePages = (source: Doc) => {
    setSources((current) =>
      current.some((item) => item.id === source.id) ? current : [...current, source],
    );
    const next = [
      ...plan,
      ...Array.from({ length: source.page_count }, (_, index) =>
        newItem(source.id, index + 1),
      ),
    ];
    commit(next);
    setAddOpen(false);
  };

  const undo = () => {
    if (undoStack.length === 0) return;
    const previous = undoStack[undoStack.length - 1];
    setUndoStack(undoStack.slice(0, -1));
    setRedoStack((redo) => [...redo, plan]);
    setPlan(previous);
  };

  const redo = () => {
    if (redoStack.length === 0) return;
    const next = redoStack[redoStack.length - 1];
    setRedoStack(redoStack.slice(0, -1));
    setUndoStack((undoItems) => [...undoItems, plan]);
    setPlan(next);
  };

  const onKeyDown = (event: KeyboardEvent) => {
    const target = event.target as HTMLElement;
    if (
      target.tagName === 'INPUT' ||
      target.tagName === 'TEXTAREA' ||
      target.tagName === 'SELECT' ||
      target.isContentEditable ||
      document.querySelector('dialog[open]')
    ) return;
    if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'z') {
      event.preventDefault();
      if (event.shiftKey) redo();
      else undo();
    } else if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'y') {
      event.preventDefault();
      redo();
    } else if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'd') {
      event.preventDefault();
      duplicateSelected();
    } else if (event.key === 'Delete' || event.key === 'Backspace') {
      event.preventDefault();
      removeSelected();
    } else if (event.key === 'ArrowLeft') {
      event.preventDefault();
      moveSelected(-1);
    } else if (event.key === 'ArrowRight') {
      event.preventDefault();
      moveSelected(1);
    }
  };

  const run = async () => {
    if (!doc || plan.length === 0) return;
    if (signatures.length > 0 && !confirm) {
      toast.error(t('common.error'), t('organize.confirmRequired'));
      return;
    }
    setBusy(true);
    try {
      const pages = plan.map((item) => {
        if (item.source === null) {
          return {
            blank: true,
            ...(blankWidth > 0 ? { width_mm: blankWidth } : {}),
            ...(blankHeight > 0 ? { height_mm: blankHeight } : {}),
          };
        }
        const input = [...new Set(plan.map((entry) => entry.documentId).filter(Boolean))].indexOf(item.documentId) + 1;
        return {
          input: Math.max(1, input),
          source: item.source,
          ...(item.rotate ? { rotate: item.rotate } : {}),
          ...(item.crop
            ? {
                crop_top_mm: cropMargins.top,
                crop_bottom_mm: cropMargins.bottom,
                crop_left_mm: cropMargins.left,
                crop_right_mm: cropMargins.right,
              }
            : {}),
        };
      });
      const response = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: 'organize',
          document_ids: [...new Set(plan.map((item) => item.documentId).filter(Boolean))],
          params: { pages },
          confirm_signatures: confirm,
        },
      });
      navigate(`/app/jobs/${response.job.id}`);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBusy(false);
    }
  };

  if (loading) {
    return (
      <div className="flex min-h-96 items-center justify-center">
        <Spinner className="size-6" />
      </div>
    );
  }

  if (!doc || error) {
    return (
      <Alert tone="danger" title={t('common.error')}>
        {error || t('error.notFound')}
        <Button variant="ghost" size="sm" className="ml-2" onClick={() => navigate('/app/library')}>
          {t('viewer.backToLibrary')}
        </Button>
      </Alert>
    );
  }

  if (doc.mime !== 'application/pdf' || doc.status !== 'ready' || doc.analysis.encrypted) {
    return (
      <Alert tone="warning" title={t('organize.unavailable')}>
        {doc.analysis.encrypted ? t('viewer.encrypted') : t('organize.pdfOnly')}
        <div className="mt-3 flex gap-2">
          <ButtonLink to={`/app/documents/${doc.id}`} variant="outline" size="sm">
            {t('organize.openDocument')}
          </ButtonLink>
          {doc.analysis.encrypted && (
            <ButtonLink to={`/app/tools/decrypt?doc=${doc.id}`} size="sm">
              {t('viewer.unlock')}
            </ButtonLink>
          )}
        </div>
      </Alert>
    );
  }

  const otherPdfs = (library.data?.documents ?? []).filter(
    (item) =>
      item.id !== doc.id &&
      item.status === 'ready' &&
      !item.is_trashed &&
      item.mime === 'application/pdf' &&
      !item.analysis.encrypted &&
      !sources.some((source) => source.id === item.id),
  );
  const stem = doc.name.replace(/\.[^.]+$/, '');

  return (
    <div className="space-y-4" onKeyDown={onKeyDown} tabIndex={0}>
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <Link
            to={`/app/documents/${doc.id}`}
            className="inline-flex items-center gap-1.5 text-xs font-medium text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('organize.back')}
          </Link>
          <h1 className="mt-1 font-serif text-2xl font-semibold tracking-tight">
            {t('organize.title')}
          </h1>
          <p className="mt-1 max-w-2xl text-sm text-muted">
            {t('organize.subtitle', { name: doc.name })}
          </p>
        </div>
        <div className="flex flex-wrap items-center gap-2">
          <ButtonLink to={`/app/documents/${doc.id}`} variant="outline">
            {t('common.cancel')}
          </ButtonLink>
          <Button onClick={() => void run()} disabled={busy || plan.length === 0}>
            {busy ? <Spinner className="size-4" /> : null}
            {t('organize.run')}
          </Button>
        </div>
      </div>

      {draftRestored && (
        <Alert tone="info" title={t('organize.draftRestored')}>
          {t('organize.draftRestoredBody')}
        </Alert>
      )}

      {signatures.length > 0 && (
        <Alert tone="warning" title={t('viewer.signatures')}>
          <p>{t('organize.signatureWarning')}</p>
          <div className="mt-3">
            <Checkbox
              checked={confirm}
              onChange={setConfirm}
              label={t('organize.confirmSignatures')}
            />
          </div>
        </Alert>
      )}

      <div className="grid gap-4 lg:grid-cols-[1fr_300px]">
        <Card className="p-4">
          <div className="flex flex-wrap items-center justify-between gap-2">
            <div>
              <h2 className="font-serif text-lg font-semibold">{t('organize.pages')}</h2>
              <p className="mt-0.5 text-xs text-muted">
                {t('organize.summary', { pages: plan.length, cropped })}
              </p>
            </div>
            <div className="flex flex-wrap items-center gap-1.5">
              <Button variant="outline" size="sm" onClick={() => setAddOpen(true)}>
                <FilePlus2 className="size-3.5" />
                {t('organize.addSource')}
              </Button>
              <Button variant="outline" size="sm" onClick={() => addBlank()}>
                <Plus className="size-3.5" />
                {t('organize.addBlank')}
              </Button>
            </div>
          </div>

          <div className="mt-3 flex flex-wrap items-center gap-1.5">
            <Button variant="ghost" size="sm" onClick={selectAll}>
              {t('common.all')}
            </Button>
            <Button variant="ghost" size="sm" onClick={clearSelection}>
              {t('common.none')}
            </Button>
            <span className="mx-1 text-xs text-muted">
              {selectedItems.length} / {plan.length}
            </span>
            <Button variant="ghost" size="sm" aria-label={t('organize.moveSelectedLeft')} onClick={() => moveSelected(-1)} disabled={selected.size === 0}>
              <ChevronLeft className="size-3.5" />
              {t('organize.moveSelected')}
            </Button>
            <Button variant="ghost" size="sm" aria-label={t('organize.moveSelectedRight')} onClick={() => moveSelected(1)} disabled={selected.size === 0}>
              <ChevronRight className="size-3.5" />
            </Button>
            <Button variant="ghost" size="sm" onClick={duplicateSelected}>
              <Copy className="size-3.5" />
              {t('organize.duplicateSelected')}
            </Button>
            <Button variant="ghost" size="sm" onClick={rotateSelected}>
              <RotateCw className="size-3.5" />
              {t('organize.rotateSelected')}
            </Button>
            <Button variant="ghost" size="sm" onClick={reverseSelected}>
              {t('organize.reverseSelected')}
            </Button>
            <Button variant="ghost" size="sm" onClick={keepSelected} disabled={selected.size === 0}>
              {t('organize.keepSelected')}
            </Button>
            <Button variant="ghost" size="sm" className="text-danger" onClick={removeSelected}>
              <Trash2 className="size-3.5" />
              {t('organize.removeSelected')}
            </Button>
            <span className="mx-1" />
            <Button variant="ghost" size="icon" aria-label={t('organize.undo')} onClick={undo} disabled={undoStack.length === 0}>
              <Undo2 className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" aria-label={t('organize.redo')} onClick={redo} disabled={redoStack.length === 0}>
              <Redo2 className="size-4" />
            </Button>
          </div>

          {plan.length === 0 ? (
            <div className="mt-6 rounded-xl border border-dashed border-line p-8 text-center">
              <p className="text-sm text-muted">{t('organize.empty')}</p>
            </div>
          ) : (
            <div className="mt-4 grid grid-cols-2 gap-3 sm:grid-cols-3 md:grid-cols-4 xl:grid-cols-5">
              {plan.map((item, index) => {
                const source = sourceById.get(item.documentId);
                const pdf = item.documentId ? pdfs[item.documentId] : null;
                return (
                  <div
                    key={item.id}
                    draggable
                    tabIndex={0}
                    onClick={(event) => toggleSelected(index, event)}
                    onDragStart={() => {
                      dragIndex.current = index;
                    }}
                    onDragOver={(event) => event.preventDefault()}
                    onDrop={(event) => {
                      event.preventDefault();
                      if (dragIndex.current !== null) move(dragIndex.current, index);
                      dragIndex.current = null;
                    }}
                    className={cn(
                      'group relative rounded-xl border bg-surface-2/40 p-2 outline-none transition-colors',
                      selected.has(item.id)
                        ? 'border-accent ring-1 ring-accent/40'
                        : 'border-line',
                    )}
                  >
                    <div className="flex items-center justify-between gap-1">
                      <span className="inline-flex min-w-0 items-center gap-1 text-[10px] font-medium text-muted">
                        <GripVertical className="size-3 shrink-0 cursor-grab" />
                        <span className="truncate">
                          {item.source === null
                            ? t('organize.blank')
                            : t('organize.source', { page: item.source })}
                          {source && source.id !== doc.id ? ` · ${source.name}` : ''}
                        </span>
                      </span>
                      <div className="flex shrink-0 items-center gap-0.5">
                        {item.rotate > 0 && (
                          <span className="rounded bg-accent/10 px-1 text-[9px] font-semibold text-accent">
                            {item.rotate}°
                          </span>
                        )}
                        {item.crop && <Badge tone="warning">{t('organize.cropBadge')}</Badge>}
                      </div>
                    </div>
                    <div className="mt-1.5 overflow-hidden rounded-lg border border-line bg-white">
                      {item.source === null || !pdf ? (
                        <div className="flex aspect-[3/4] items-center justify-center bg-surface-2 text-xs text-muted">
                          {item.source === null ? t('organize.blank') : <Spinner />}
                        </div>
                      ) : (
                        <PdfPageThumb pdf={pdf} pageNumber={item.source} scale={0.2} />
                      )}
                    </div>
                    <div className="mt-2 flex flex-wrap items-center justify-between gap-1">
                      <div className="flex items-center gap-0.5">
                        <Button
                          variant="ghost"
                          size="icon"
                          className="size-7"
                          aria-label={t('organize.moveLeft')}
                          disabled={index === 0}
                          onClick={(event) => {
                            event.stopPropagation();
                            move(index, index - 1);
                          }}
                        >
                          <ChevronLeft className="size-3.5" />
                        </Button>
                        <Button
                          variant="ghost"
                          size="icon"
                          className="size-7"
                          aria-label={t('organize.moveRight')}
                          disabled={index === plan.length - 1}
                          onClick={(event) => {
                            event.stopPropagation();
                            move(index, index + 1);
                          }}
                        >
                          <ChevronRight className="size-3.5" />
                        </Button>
                      </div>
                      <div className="flex items-center gap-0.5">
                        <Button
                          variant="ghost"
                          size="icon"
                          className="size-7"
                          aria-label={t('organize.rotate')}
                          onClick={(event) => {
                            event.stopPropagation();
                            update(index, { rotate: (item.rotate + 90) % 360 });
                          }}
                        >
                          <RotateCw className="size-3.5" />
                        </Button>
                        <Button
                          variant="ghost"
                          size="icon"
                          className="size-7"
                          aria-label={t('organize.crop')}
                          onClick={(event) => {
                            event.stopPropagation();
                            update(index, { crop: !item.crop });
                          }}
                        >
                          <span className="text-[10px] font-semibold">⌗</span>
                        </Button>
                        <Button
                          variant="ghost"
                          size="icon"
                          className="size-7"
                          aria-label={t('organize.duplicate')}
                          onClick={(event) => {
                            event.stopPropagation();
                            const next = [...plan];
                            next.splice(index + 1, 0, { ...item, id: crypto.randomUUID() });
                            commit(next);
                          }}
                        >
                          <Copy className="size-3.5" />
                        </Button>
                        <Button
                          variant="ghost"
                          size="icon"
                          className="size-7 text-danger"
                          aria-label={t('organize.remove')}
                          onClick={(event) => {
                            event.stopPropagation();
                            commit(plan.filter((_, itemIndex) => itemIndex !== index));
                          }}
                        >
                          <Trash2 className="size-3.5" />
                        </Button>
                      </div>
                    </div>
                    <Button
                      variant="ghost"
                      size="icon"
                      aria-label={t('organize.insertAfter')}
                      className="absolute -right-2 top-1/2 hidden size-6 -translate-y-1/2 rounded-full border border-line bg-surface shadow-sm group-hover:flex"
                      onClick={(event) => {
                        event.stopPropagation();
                        addBlank(index);
                      }}
                    >
                      <FilePlus2 className="size-3" />
                    </Button>
                  </div>
                );
              })}
            </div>
          )}
        </Card>

        <div className="space-y-3">
          <Card className="p-4">
            <h2 className="font-serif text-lg font-semibold">{t('organize.options')}</h2>
            <div className="mt-3 space-y-3">
              <Field label={t('organize.cropMargin')}>
                <div className="grid grid-cols-2 gap-2">
                  {(['top', 'bottom', 'left', 'right'] as const).map((side) => (
                    <Field key={side} label={t(`organize.crop_${side}`)}>
                      <Input
                        type="number"
                        min={0}
                        max={200}
                        value={cropMargins[side]}
                        onChange={(event) =>
                          setCropMargins((current) => ({
                            ...current,
                            [side]: Math.max(0, Math.min(200, Number(event.target.value) || 0)),
                          }))
                        }
                      />
                    </Field>
                  ))}
                </div>
              </Field>
              <p className="text-xs leading-relaxed text-muted">{t('organize.cropHint')}</p>
              <Field label={t('organize.blankCount')}>
                <Input
                  type="number"
                  min={1}
                  max={20}
                  value={blankCount}
                  onChange={(event) =>
                    setBlankCount(Math.max(1, Math.min(20, Number(event.target.value) || 1)))
                  }
                />
              </Field>
              <div className="grid grid-cols-2 gap-2">
                <Field label={t('organize.blankWidth')}>
                  <Input
                    type="number"
                    min={0}
                    max={2000}
                    value={blankWidth}
                    onChange={(event) => setBlankWidth(Math.max(0, Number(event.target.value) || 0))}
                  />
                </Field>
                <Field label={t('organize.blankHeight')}>
                  <Input
                    type="number"
                    min={0}
                    max={2000}
                    value={blankHeight}
                    onChange={(event) => setBlankHeight(Math.max(0, Number(event.target.value) || 0))}
                  />
                </Field>
              </div>
              <p className="text-[11px] text-muted">{t('organize.blankHint')}</p>
              <div className="rounded-lg border border-line bg-surface-2/40 px-3 py-2 text-xs">
                <p className="font-medium">{t('organize.output')}</p>
                <p className="mt-0.5 break-all font-mono text-[11px] text-muted">
                  {stem}-organized.pdf
                </p>
              </div>
            </div>
          </Card>

          <Card className="p-4">
            <h2 className="font-serif text-lg font-semibold">{t('organize.how')}</h2>
            <ol className="mt-2 list-decimal space-y-1.5 pl-4 text-xs leading-relaxed text-muted">
              <li>{t('organize.how1')}</li>
              <li>{t('organize.how2')}</li>
              <li>{t('organize.how3')}</li>
            </ol>
            <p className="mt-3 text-[11px] text-muted">{t('organize.keyboardHint')}</p>
          </Card>

          <div className="flex gap-2">
            <Button
              variant="outline"
              className="flex-1"
              onClick={() =>
                commit(
                  Array.from({ length: doc.page_count }, (_, index) =>
                    newItem(doc.id, index + 1),
                  ),
                )
              }
            >
              {t('organize.reset')}
            </Button>
            <Button className="flex-1" onClick={() => void run()} disabled={busy || plan.length === 0}>
              {busy ? <Spinner className="size-4" /> : null}
              {t('organize.run')}
            </Button>
          </div>
        </div>
      </div>

      <Dialog
        open={addOpen}
        onClose={() => setAddOpen(false)}
        title={t('organize.addSourceTitle')}
        description={t('organize.addSourceHint')}
        footer={
          <Button variant="ghost" onClick={() => setAddOpen(false)}>
            {t('common.close')}
          </Button>
        }
      >
        <div className="max-h-80 space-y-1 overflow-y-auto">
          {otherPdfs.length === 0 ? (
            <p className="p-3 text-sm text-muted">{t('organize.noOtherDocs')}</p>
          ) : (
            otherPdfs.map((source) => (
              <button
                key={source.id}
                type="button"
                onClick={() => addSourcePages(source)}
                className="flex w-full items-center justify-between gap-2 rounded-lg border border-line px-3 py-2 text-left text-sm hover:border-accent/40 hover:bg-accent/5"
              >
                <span className="min-w-0">
                  <span className="block truncate">{source.name}</span>
                  <span className="text-xs text-muted">
                    {source.page_count} {t('common.pages')}
                  </span>
                </span>
                <span className="text-xs font-medium text-accent">{t('organize.addAllPages')}</span>
              </button>
            ))
          )}
        </div>
      </Dialog>
    </div>
  );
}
