import { useEffect, useMemo, useState } from 'react';
import { Link, useNavigate, useParams } from 'react-router-dom';
import { ArrowLeft, Highlighter, Trash2 } from 'lucide-react';
import { api } from '@/lib/api';
import { usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import type { Doc, Job } from '@/lib/types';
import {
  Alert,
  Badge,
  Button,
  ButtonLink,
  Card,
  Checkbox,
  EmptyState,
  Spinner,
} from '@/components/ui';

export function AnnotationsPage() {
  const { id = '' } = useParams();
  const { t } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [doc, setDoc] = useState<Doc | null>(null);
  const [selected, setSelected] = useState<Set<string>>(new Set());
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);
  usePageMeta({ title: 'Annotations — DocForge', noindex: true });

  useEffect(() => {
    api<Doc>(`/documents/${id}`)
      .then((value) => {
        setDoc(value);
        setError('');
      })
      .catch((reason) => setError(errorMessage(t, reason)))
      .finally(() => setLoading(false));
  }, [id, t]);

  const annotations = doc?.analysis.annotations ?? [];
  const editable = useMemo(
    () => annotations.filter((item) => !item.widget),
    [annotations],
  );
  const widgets = annotations.length - editable.length;
  const key = (item: { page: number; index: number }) => `${item.page}:${item.index}`;

  const remove = async () => {
    if (!doc || selected.size === 0) return;
    setBusy(true);
    try {
      const items = editable
        .filter((item) => selected.has(key(item)))
        .map((item) => ({ page: item.page, index: item.index }));
      const response = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: 'delete_annotations',
          document_ids: [doc.id],
          params: { items },
          confirm_signatures: true,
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
    return <Alert tone="danger">{error || t('error.notFound')}</Alert>;
  }

  return (
    <div className="space-y-4">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <Link
            to={`/app/documents/${doc.id}`}
            className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('annotations.back')}
          </Link>
          <h1 className="mt-1 flex items-center gap-2 font-serif text-2xl font-semibold">
            <Highlighter className="size-5 text-accent" />
            {t('annotations.title')}
          </h1>
          <p className="mt-1 max-w-2xl text-sm text-muted">
            {t('annotations.subtitle', { name: doc.name })}
          </p>
        </div>
        <div className="flex gap-2">
          <ButtonLink to={`/app/documents/${doc.id}`} variant="outline">
            {t('common.cancel')}
          </ButtonLink>
          <Button
            variant="danger"
            onClick={() => void remove()}
            disabled={busy || selected.size === 0}
          >
            <Trash2 className="size-4" />
            {t('annotations.delete')}
          </Button>
        </div>
      </div>

      <Alert tone="info">{t('annotations.distinction')}</Alert>
      {widgets > 0 && (
        <Alert tone="warning" title={t('annotations.widgets')}>
          {t('annotations.widgetsBody')}
          <ButtonLink to={`/app/tools/flatten_forms?doc=${doc.id}`} size="sm" className="mt-2">
            {t('tool.flatten_forms')}
          </ButtonLink>
        </Alert>
      )}

      {editable.length === 0 ? (
        <EmptyState
          icon={<Highlighter className="size-6" />}
          title={t('annotations.empty')}
          description={t('annotations.emptyBody')}
        />
      ) : (
        <Card className="p-4">
          <div className="flex flex-wrap items-center justify-between gap-2">
            <h2 className="font-serif text-lg font-semibold">
              {editable.length} {t('annotations.count')}
            </h2>
            <div className="flex gap-1">
              <Button
                variant="ghost"
                size="sm"
                onClick={() => setSelected(new Set(editable.map(key)))}
              >
                {t('common.all')}
              </Button>
              <Button variant="ghost" size="sm" onClick={() => setSelected(new Set())}>
                {t('common.none')}
              </Button>
            </div>
          </div>
          <div className="mt-3 space-y-1">
            {editable.map((item) => (
              <Checkbox
                key={key(item)}
                checked={selected.has(key(item))}
                onChange={(checked) =>
                  setSelected((current) => {
                    const next = new Set(current);
                    if (checked) next.add(key(item));
                    else next.delete(key(item));
                    return next;
                  })
                }
                label={
                  <span className="flex flex-wrap items-center gap-2">
                    <Badge>{item.subtype || 'annotation'}</Badge>
                    <span>{t('annotations.page', { page: item.page })}</span>
                    {(item.title || item.name) && (
                      <span className="text-muted">{item.title || item.name}</span>
                    )}
                  </span>
                }
                description={item.contents || undefined}
              />
            ))}
          </div>
        </Card>
      )}
    </div>
  );
}
