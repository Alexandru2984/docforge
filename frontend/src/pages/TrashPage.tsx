import { useEffect, useState } from 'react';
import { Link } from 'react-router-dom';
import { RotateCcw, Trash2 } from 'lucide-react';
import { api } from '@/lib/api';
import { errorMessage, useI18n } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { useToast } from '@/lib/toast';
import type { Doc, DocumentListResponse } from '@/lib/types';
import {
  Alert,
  Button,
  ButtonLink,
  Card,
  Dialog,
  EmptyState,
  Spinner,
} from '@/components/ui';
import { DocumentThumb } from '@/components/documents';
import { formatBytes, formatDateTime } from '@/lib/utils';

export function TrashPage() {
  const { t, language } = useI18n();
  const toast = useToast();
  const [documents, setDocuments] = useState<Doc[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [emptyOpen, setEmptyOpen] = useState(false);
  const [permanent, setPermanent] = useState<Doc | null>(null);
  usePageMeta({ title: `${t('page.trash')} — DocForge`, noindex: true });

  const load = () =>
    api<DocumentListResponse>('/documents?trash=true&limit=100')
      .then((response) => {
        setDocuments(response.documents);
        setError('');
      })
      .catch((reason) => setError(errorMessage(t, reason)))
      .finally(() => setLoading(false));

  useEffect(() => {
    void load();
  }, []);

  const restore = async (doc: Doc) => {
    try {
      await api(`/documents/${doc.id}/restore`, { method: 'POST' });
      toast.success(t('trash.restored'));
      void load();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  return (
    <div className="space-y-5">
      <div className="flex flex-wrap items-end justify-between gap-3">
        <div>
          <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
            {t('trash.title')}
          </h1>
          <p className="mt-1 text-sm text-muted">{t('trash.subtitle')}</p>
        </div>
        {documents.length > 0 && (
          <Button variant="danger" onClick={() => setEmptyOpen(true)}>
            <Trash2 className="size-4" /> {t('trash.emptyTrash')}
          </Button>
        )}
      </div>
      <Alert tone="info">{t('trash.retentionNote')}</Alert>
      {error && <Alert tone="danger">{error}</Alert>}

      {loading ? (
        <div className="flex justify-center py-20">
          <Spinner />
        </div>
      ) : documents.length === 0 ? (
        <EmptyState
          icon={<Trash2 className="size-6" />}
          title={t('trash.empty')}
          action={
            <ButtonLink to="/app/library" size="sm">
              {t('app.openLibrary')}
            </ButtonLink>
          }
        />
      ) : (
        <div className="grid gap-3 sm:grid-cols-2 xl:grid-cols-3">
          {documents.map((doc) => (
            <Card key={doc.id} className="flex gap-3 p-3">
              <Link to={`/app/documents/${doc.id}`} className="shrink-0">
                <DocumentThumb doc={doc} className="h-20 w-16 rounded border border-line" />
              </Link>
              <div className="min-w-0 flex-1">
                <p className="truncate text-sm font-medium" title={doc.name}>
                  {doc.name}
                </p>
                <p className="mt-0.5 text-[10px] text-muted">
                  {doc.page_count > 0 ? `${doc.page_count}p · ` : ''}
                  {formatBytes(doc.size_bytes, language)}
                </p>
                <p className="text-[10px] text-muted">
                  {t('common.date')}: {formatDateTime(doc.trashed_at, language)}
                </p>
                <div className="mt-2 flex flex-wrap gap-1">
                  <Button variant="outline" size="sm" onClick={() => void restore(doc)}>
                    <RotateCcw className="size-3.5" /> {t('trash.restore')}
                  </Button>
                  <Button variant="ghost" size="sm" onClick={() => setPermanent(doc)}>
                    <Trash2 className="size-3.5" /> {t('trash.deleteForever')}
                  </Button>
                </div>
              </div>
            </Card>
          ))}
        </div>
      )}

      <Dialog
        open={Boolean(permanent)}
        onClose={() => setPermanent(null)}
        title={t('trash.deleteForever')}
        description={t('library.deleteBody')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setPermanent(null)}>
              {t('common.cancel')}
            </Button>
            <Button
              variant="danger"
              onClick={() => {
                if (!permanent) return;
                void api(`/documents/${permanent.id}/permanent`, { method: 'DELETE' })
                  .then(() => {
                    toast.success(t('trash.deleted'));
                    setPermanent(null);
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
        <p className="text-sm text-muted">{permanent?.name}</p>
      </Dialog>

      <Dialog
        open={emptyOpen}
        onClose={() => setEmptyOpen(false)}
        title={t('trash.emptyTrash')}
        description={t('trash.emptyConfirm')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setEmptyOpen(false)}>
              {t('common.cancel')}
            </Button>
            <Button
              variant="danger"
              onClick={() => {
                void api('/documents/trash/empty', { method: 'POST' })
                  .then(() => {
                    toast.success(t('trash.deleted'));
                    setEmptyOpen(false);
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
        <span />
      </Dialog>
    </div>
  );
}
