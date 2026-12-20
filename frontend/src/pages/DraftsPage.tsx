import { useEffect, useState } from 'react';

import {
  Copy,
  FilePenLine,
  MoreHorizontal,
  Pencil,
  Trash2,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { useToast } from '@/lib/toast';
import type { DraftSummary } from '@/lib/types';
import {
  Alert,
  Button,
  ButtonLink,
  Card,
  Dialog,
  EmptyState,
  Field,
  Input,
  Menu,
  MenuItem,
  Spinner,
} from '@/components/ui';
import { formatBytes, formatDateTime } from '@/lib/utils';

export function DraftsPage() {
  const { t, language } = useI18n();
  const toast = useToast();
  const [drafts, setDrafts] = useState<DraftSummary[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [rename, setRename] = useState<DraftSummary | null>(null);
  const [deleteDraft, setDeleteDraft] = useState<DraftSummary | null>(null);
  const [name, setName] = useState('');
  usePageMeta({ title: `${t('page.drafts')} — DocForge`, noindex: true });

  const load = () =>
    api<{ drafts: DraftSummary[] }>('/drafts')
      .then((response) => {
        setDrafts(response.drafts);
        setError('');
      })
      .catch((reason) => setError(errorMessage(t, reason)))
      .finally(() => setLoading(false));

  useEffect(() => {
    void load();
  }, []);

  const saveRename = async () => {
    if (!rename) return;
    try {
      await api(`/drafts/${rename.id}`, {
        method: 'PATCH',
        json: { name, version: rename.version },
      });
      toast.success(t('library.saved'));
      setRename(null);
      void load();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  return (
    <div className="space-y-5">
      <div>
        <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
          {t('drafts.title')}
        </h1>
        <p className="mt-1 text-sm text-muted">{t('drafts.subtitle')}</p>
      </div>
      {error && <Alert tone="danger">{error}</Alert>}

      {loading ? (
        <div className="flex justify-center py-20">
          <Spinner />
        </div>
      ) : drafts.length === 0 ? (
        <EmptyState
          icon={<FilePenLine className="size-6" />}
          title={t('drafts.empty')}
          action={
            <ButtonLink to="/app/library" size="sm">
              {t('app.openLibrary')}
            </ButtonLink>
          }
        />
      ) : (
        <div className="grid gap-3 sm:grid-cols-2 xl:grid-cols-3">
          {drafts.map((draft) => (
            <Card key={draft.id} className="group p-4">
              <div className="flex items-start justify-between gap-2">
                <div className="flex size-9 items-center justify-center rounded-lg bg-accent/10 text-accent">
                  <FilePenLine className="size-4" />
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
                          setRename(draft);
                          setName(draft.name);
                        }}
                      >
                        {t('drafts.rename')}
                      </MenuItem>
                      <MenuItem
                        icon={<Copy className="size-4" />}
                        onClick={() => {
                          close();
                          void api(`/drafts/${draft.id}/duplicate`, {
                            method: 'POST',
                          })
                            .then(() => {
                              toast.success(t('drafts.duplicated'));
                              void load();
                            })
                            .catch((reason) =>
                              toast.error(t('common.error'), errorMessage(t, reason)),
                            );
                        }}
                      >
                        {t('editor.duplicate')}
                      </MenuItem>
                      <MenuItem
                        icon={<Trash2 className="size-4" />}
                        danger
                        onClick={() => {
                          close();
                          setDeleteDraft(draft);
                        }}
                      >
                        {t('common.delete')}
                      </MenuItem>
                    </>
                  )}
                </Menu>
              </div>
              <h2 className="mt-3 truncate text-sm font-semibold" title={draft.name}>
                {draft.name}
              </h2>
              <p className="mt-1 truncate text-xs text-muted" title={draft.document_name}>
                {draft.document_name}
              </p>
              <div className="mt-2 flex flex-wrap items-center gap-2 text-[10px] text-muted">
                <span>{t('drafts.pages', { count: draft.page_count })}</span>
                <span>·</span>
                <span>{formatBytes(draft.payload_bytes, language)}</span>
              </div>
              <p className="mt-1 text-[10px] text-muted">
                {t('drafts.updated', { time: formatDateTime(draft.updated_at, language) })}
              </p>
              <ButtonLink
                to={`/app/documents/${draft.document_id}/edit?draft=${draft.id}`}
                size="sm"
                variant="outline"
                className="mt-3 w-full"
              >
                {t('drafts.openEditor')}
              </ButtonLink>
            </Card>
          ))}
        </div>
      )}

      <Dialog
        open={Boolean(rename)}
        onClose={() => setRename(null)}
        title={t('drafts.rename')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setRename(null)}>
              {t('common.cancel')}
            </Button>
            <Button onClick={() => void saveRename()} disabled={!name.trim()}>
              {t('common.save')}
            </Button>
          </>
        }
      >
        <Field label={t('common.name')}>
          <Input value={name} onChange={(event) => setName(event.target.value)} autoFocus />
        </Field>
      </Dialog>

      <Dialog
        open={Boolean(deleteDraft)}
        onClose={() => setDeleteDraft(null)}
        title={t('common.delete')}
        description={t('drafts.deleteBody')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setDeleteDraft(null)}>
              {t('common.cancel')}
            </Button>
            <Button
              variant="danger"
              onClick={() => {
                if (!deleteDraft) return;
                void api(`/drafts/${deleteDraft.id}`, { method: 'DELETE' })
                  .then(() => {
                    toast.success(t('drafts.deleted'));
                    setDeleteDraft(null);
                    void load();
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
        <p className="text-sm text-muted">{deleteDraft?.name}</p>
      </Dialog>
    </div>
  );
}
