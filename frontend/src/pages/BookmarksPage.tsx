import { useEffect, useState } from 'react';
import { Link, useNavigate, useParams } from 'react-router-dom';
import {
  ArrowDown,
  ArrowLeft,
  ArrowUp,
  BookOpen,
  ChevronLeft,
  ChevronRight,
  Plus,
  Trash2,
} from 'lucide-react';
import { api } from '@/lib/api';
import { usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import type { Doc, Job } from '@/lib/types';
import {
  Alert,
  Button,
  ButtonLink,
  Card,
  EmptyState,
  Field,
  Input,
  Spinner,
} from '@/components/ui';

interface OutlineNode {
  title: string;
  page: number | null;
  children: OutlineNode[];
}

interface FlatNode {
  id: string;
  title: string;
  page: number;
  depth: number;
}

function flatten(nodes: OutlineNode[], depth = 0): FlatNode[] {
  return nodes.flatMap((node) => [
    {
      id: crypto.randomUUID(),
      title: node.title,
      page: node.page ?? 1,
      depth,
    },
    ...flatten(node.children ?? [], depth + 1),
  ]);
}

function toTree(nodes: FlatNode[]): OutlineNode[] {
  const roots: OutlineNode[] = [];
  const stack: OutlineNode[] = [];
  for (const node of nodes) {
    const depth = Math.max(0, Math.min(node.depth, stack.length));
    const entry: OutlineNode = {
      title: node.title.trim() || 'Untitled',
      page: node.page,
      children: [],
    };
    stack.length = depth;
    if (depth === 0) roots.push(entry);
    else stack[depth - 1].children.push(entry);
    stack.push(entry);
  }
  return roots;
}

export function BookmarksPage() {
  const { id = '' } = useParams();
  const { t } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [doc, setDoc] = useState<Doc | null>(null);
  const [nodes, setNodes] = useState<FlatNode[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);
  usePageMeta({ title: `${t('page.bookmarks')} — DocForge`, noindex: true });

  useEffect(() => {
    api<Doc>(`/documents/${id}`)
      .then((value) => {
        setDoc(value);
        setNodes(flatten(value.analysis.outline ?? []).map((node, index) => ({
          ...node,
          id: `${index}-${crypto.randomUUID()}`,
        })));
        setError('');
      })
      .catch((reason) => setError(errorMessage(t, reason)))
      .finally(() => setLoading(false));
  }, [id, t]);

  const add = () => {
    setNodes((current) => [
      ...current,
      {
        id: crypto.randomUUID(),
        title: t('bookmarks.newTitle'),
        page: 1,
        depth: 0,
      },
    ]);
  };

  const update = (index: number, patch: Partial<FlatNode>) => {
    setNodes((current) =>
      current.map((node, nodeIndex) =>
        nodeIndex === index ? { ...node, ...patch } : node,
      ),
    );
  };

  const move = (index: number, delta: number) => {
    const target = index + delta;
    if (target < 0 || target >= nodes.length) return;
    setNodes((current) => {
      const next = [...current];
      [next[index], next[target]] = [next[target], next[index]];
      return next;
    });
  };

  const indent = (index: number, delta: number) => {
    setNodes((current) =>
      current.map((node, nodeIndex) =>
        nodeIndex === index
          ? {
              ...node,
              depth: Math.max(
                0,
                Math.min(
                  node.depth + delta,
                  nodeIndex === 0 ? 0 : current[nodeIndex - 1].depth + 1,
                ),
              ),
            }
          : node,
      ),
    );
  };

  const [confirmSignatures, setConfirmSignatures] = useState(false);

  const save = async () => {
    if (!doc) return;
    if (nodes.length === 0) {
      toast.error(t('common.error'), t('bookmarks.empty'));
      return;
    }
    if ((doc.analysis.signatures?.length ?? 0) > 0 && !confirmSignatures) {
      toast.error(t('common.error'), t('bookmarks.signatureWarning'));
      return;
    }
    setBusy(true);
    try {
      const response = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: 'set_outline',
          document_ids: [doc.id],
          params: { outline: toTree(nodes) },
          confirm_signatures: confirmSignatures,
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
  if (!doc || error) return <Alert tone="danger">{error || t('error.notFound')}</Alert>;

  return (
    <div className="space-y-4">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <Link
            to={`/app/documents/${doc.id}`}
            className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('bookmarks.back')}
          </Link>
          <h1 className="mt-1 flex items-center gap-2 font-serif text-2xl font-semibold">
            <BookOpen className="size-5 text-accent" />
            {t('bookmarks.title')}
          </h1>
          <p className="mt-1 max-w-2xl text-sm text-muted">
            {t('bookmarks.subtitle', { name: doc.name })}
          </p>
        </div>
        <div className="flex gap-2">
          <ButtonLink to={`/app/documents/${doc.id}`} variant="outline">
            {t('common.cancel')}
          </ButtonLink>
          <Button
            onClick={() => void save()}
            disabled={busy || nodes.length === 0 || ((doc.analysis.signatures?.length ?? 0) > 0 && !confirmSignatures)}
          >
            {busy ? <Spinner className="size-4" /> : null}
            {t('common.save')}
          </Button>
        </div>
      </div>

      <Alert tone="info">{t('bookmarks.hint')}</Alert>
      {doc.analysis.signatures && doc.analysis.signatures.length > 0 && (
        <Alert tone="warning">
          <div className="space-y-2">
            <p>{t('bookmarks.signatureWarning')}</p>
            <label className="flex cursor-pointer items-center gap-2 text-xs font-medium">
              <input
                type="checkbox"
                checked={confirmSignatures}
                onChange={(event) => setConfirmSignatures(event.target.checked)}
                className="size-4 accent-accent"
              />
              {t('tool.confirmSignatures')}
            </label>
          </div>
        </Alert>
      )}

      <Card className="p-4">
        <div className="flex items-center justify-between gap-2">
          <h2 className="font-serif text-lg font-semibold">{t('bookmarks.tree')}</h2>
          <Button variant="outline" size="sm" onClick={add}>
            <Plus className="size-3.5" />
            {t('bookmarks.add')}
          </Button>
        </div>
        {nodes.length === 0 ? (
          <EmptyState
            icon={<BookOpen className="size-6" />}
            title={t('bookmarks.empty')}
            description={t('bookmarks.emptyBody')}
            action={<Button onClick={add}>{t('bookmarks.add')}</Button>}
          />
        ) : (
          <div className="mt-3 space-y-1">
            {nodes.map((node, index) => (
              <div
                key={node.id}
                className="flex flex-wrap items-center gap-1 rounded-lg border border-line bg-surface-2/30 p-2"
                style={{ marginLeft: `${Math.min(4, node.depth) * 10}px` }}
              >
                <Input
                  value={node.title}
                  onChange={(event) => update(index, { title: event.target.value })}
                  className="h-8 min-w-40 flex-1 text-sm"
                  aria-label={t('bookmarks.titleField')}
                />
                <Field label={t('bookmarks.page')}>
                  <Input
                    type="number"
                    min={1}
                    max={doc.page_count}
                    value={node.page}
                    onChange={(event) =>
                      update(index, { page: Number(event.target.value) || 1 })
                    }
                    className="h-8 w-20 text-sm"
                  />
                </Field>
                <div className="ml-auto flex items-center gap-0.5">
                  <Button
                    variant="ghost"
                    size="icon"
                    className="size-7"
                    aria-label={t('bookmarks.outdent')}
                    onClick={() => indent(index, -1)}
                  >
                    <ChevronLeft className="size-3.5" />
                  </Button>
                  <Button
                    variant="ghost"
                    size="icon"
                    className="size-7"
                    aria-label={t('bookmarks.indent')}
                    onClick={() => indent(index, 1)}
                  >
                    <ChevronRight className="size-3.5" />
                  </Button>
                  <Button
                    variant="ghost"
                    size="icon"
                    className="size-7"
                    aria-label={t('bookmarks.moveUp')}
                    disabled={index === 0}
                    onClick={() => move(index, -1)}
                  >
                    <ArrowUp className="size-3.5" />
                  </Button>
                  <Button
                    variant="ghost"
                    size="icon"
                    className="size-7"
                    aria-label={t('bookmarks.moveDown')}
                    disabled={index === nodes.length - 1}
                    onClick={() => move(index, 1)}
                  >
                    <ArrowDown className="size-3.5" />
                  </Button>
                  <Button
                    variant="ghost"
                    size="icon"
                    className="size-7 text-danger"
                    aria-label={t('common.delete')}
                    onClick={() =>
                      setNodes((current) =>
                        current.filter((_, nodeIndex) => nodeIndex !== index),
                      )
                    }
                  >
                    <Trash2 className="size-3.5" />
                  </Button>
                </div>
              </div>
            ))}
          </div>
        )}
      </Card>
    </div>
  );
}
