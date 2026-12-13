import { useEffect, useState } from 'react';
import { Link, useNavigate, useParams } from 'react-router-dom';
import {
  ArrowLeft,
  Download,
  Fingerprint,
  FolderOpen,
  Highlighter,
  FileSearch,
  BookOpen,
  LayoutGrid,
  Link2,
  Lock,
  MoreHorizontal,
  Pencil,
  Trash2,
  Wrench,
} from 'lucide-react';
import { api, downloadDocument } from '@/lib/api';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { ShareDialog } from '@/components/share-dialog';
import { useToast } from '@/lib/toast';
import type { Doc, DocVersion, VersionListResponse } from '@/lib/types';
import {
  Alert,
  Badge,
  Button,
  ButtonLink,
  Dialog,
  Field,
  Input,
  Menu,
  MenuItem,
  Spinner,
  Textarea,
} from '@/components/ui';
import { PdfViewer } from '@/components/pdf-viewer';
import { DocumentStatus } from '@/components/documents';
import { formatBytes, formatDate } from '@/lib/utils';

export function ViewerPage() {
  const { id = '' } = useParams();
  const { t, language } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [doc, setDoc] = useState<Doc | null>(null);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [deleteOpen, setDeleteOpen] = useState(false);
  const [shareOpen, setShareOpen] = useState(false);
  const [busy, setBusy] = useState(false);
  const [versions, setVersions] = useState<DocVersion[]>([]);
  const [versionEdit, setVersionEdit] = useState<DocVersion | null>(null);
  const [versionName, setVersionName] = useState('');
  const [versionNote, setVersionNote] = useState('');
  const [restoreTarget, setRestoreTarget] = useState<DocVersion | null>(null);
  const [versionBusy, setVersionBusy] = useState('');
  usePageMeta({ title: `${doc?.name ?? 'Document'} — DocForge`, noindex: true });

  const load = () => {
    api<Doc>(`/documents/${id}`)
      .then((value) => {
        setDoc(value);
        setError('');
      })
      .catch((reason) => setError(errorMessage(t, reason)))
      .finally(() => setLoading(false));
  };

  useEffect(() => {
    void load();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [id]);

  const loadVersions = () => {
    if (!doc || doc.status !== 'ready') {
      setVersions([]);
      return;
    }
    api<VersionListResponse>(`/documents/${doc.id}/versions`)
      .then((response) => setVersions(response.versions))
      .catch(() => setVersions([]));
  };

  useEffect(() => {
    loadVersions();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [doc?.id, doc?.status, doc?.updated_at]);

  const saveVersionLabel = async () => {
    if (!versionEdit) return;
    setVersionBusy(versionEdit.id);
    try {
      await api(`/documents/${versionEdit.id}`, {
        method: 'PATCH',
        json: { version_name: versionName, version_note: versionNote },
      });
      toast.success(t('viewer.versionSaved'));
      setVersionEdit(null);
      loadVersions();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setVersionBusy('');
    }
  };

  const restoreVersion = async () => {
    if (!doc || !restoreTarget) return;
    setVersionBusy(restoreTarget.id);
    try {
      const restored = await api<Doc>(
        `/documents/${doc.id}/versions/${restoreTarget.id}/restore`,
        { method: 'POST' },
      );
      setRestoreTarget(null);
      toast.success(t('viewer.versionRestored'));
      navigate(`/app/documents/${restored.id}`);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setVersionBusy('');
    }
  };

  const duplicateVersion = async (version: DocVersion) => {
    if (!doc) return;
    setVersionBusy(version.id);
    try {
      const copy = await api<Doc>(
        `/documents/${doc.id}/versions/${version.id}/duplicate`,
        { method: 'POST' },
      );
      toast.success(t('common.duplicated'));
      navigate(`/app/documents/${copy.id}`);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setVersionBusy('');
    }
  };

  useEffect(() => {
    if (!doc || doc.status !== 'processing') return;
    const timer = window.setInterval(load, 2000);
    return () => window.clearInterval(timer);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [doc]);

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
        <Button variant="ghost" size="sm" onClick={() => navigate('/app/library')} className="ml-2">
          {t('viewer.backToLibrary')}
        </Button>
      </Alert>
    );
  }

  const signatures = doc.analysis.signatures ?? [];
  const forms = doc.analysis.form_fields ?? [];
  const metadata = doc.analysis.metadata ?? {};
  const verification = doc.analysis.signature_verification;
  const tools = ['compress', 'ocr', 'redact', 'metadata_edit', 'encrypt', 'page_numbers'];
  const toolHref = (kind: string) => `/app/tools/${kind}?doc=${doc.id}`;

  return (
    <div className="space-y-4">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div className="min-w-0">
          <Link
            to="/app/library"
            className="inline-flex items-center gap-1.5 text-xs font-medium text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('viewer.backToLibrary')}
          </Link>
          <h1 className="mt-1 max-w-3xl truncate font-serif text-2xl font-semibold tracking-tight" title={doc.name}>
            {doc.name}
          </h1>
          <div className="mt-1.5 flex flex-wrap items-center gap-2 text-xs text-muted">
            <DocumentStatus doc={doc} />
            <span>{formatBytes(doc.size_bytes, language)}</span>
            <span>·</span>
            <span>
              {doc.page_count} {t('common.pages')}
            </span>
            <span>·</span>
            <span>{formatDate(doc.created_at, language)}</span>
            {signatures.length > 0 && (
              <Badge tone="warning">
                <Fingerprint className="size-3" />
                {signatures.length} {t('viewer.signatures').toLowerCase()}
              </Badge>
            )}
          </div>
        </div>
        <div className="flex flex-wrap items-center gap-2">
          {doc.mime === 'application/pdf' && doc.status === 'ready' && !doc.analysis.encrypted && (
            <>
              <ButtonLink to={`/app/documents/${doc.id}/edit`} variant="outline">
                <Pencil className="size-4" />
                {t('common.edit')}
              </ButtonLink>
              <ButtonLink to={`/app/organize/${doc.id}`} variant="outline">
                <LayoutGrid className="size-4" />
                {t('organize.open')}
              </ButtonLink>
            </>
          )}
          <Button
            variant="outline"
            onClick={() => {
              void downloadDocument(doc.id, doc.name).catch((reason) =>
                toast.error(t('common.error'), errorMessage(t, reason)),
              );
            }}
          >
            <Download className="size-4" />
            {t('common.download')}
          </Button>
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
                  icon={<FolderOpen className="size-4" />}
                  onClick={() => {
                    close();
                    navigate('/app/library');
                  }}
                >
                  {t('viewer.backToLibrary')}
                </MenuItem>
                {doc.mime === 'application/pdf' && (
                  <MenuItem
                    icon={<FileSearch className="size-4" />}
                    onClick={() => {
                      close();
                      navigate(`/app/documents/${doc.id}/inspect`);
                    }}
                  >
                    {t('inspect.title')}
                  </MenuItem>
                )}
                {doc.mime === 'application/pdf' && !doc.analysis.encrypted && (
                  <MenuItem
                    icon={<BookOpen className="size-4" />}
                    onClick={() => {
                      close();
                      navigate(`/app/documents/${doc.id}/bookmarks`);
                    }}
                  >
                    {t('bookmarks.title')}
                  </MenuItem>
                )}
                {doc.mime === 'application/pdf' && !doc.analysis.encrypted && (
                  <MenuItem
                    icon={<Highlighter className="size-4" />}
                    onClick={() => {
                      close();
                      navigate(`/app/documents/${doc.id}/annotations`);
                    }}
                  >
                    {t('annotations.title')}
                  </MenuItem>
                )}
                {doc.mime === 'application/pdf' && !doc.analysis.encrypted && (
                  <MenuItem
                    icon={<LayoutGrid className="size-4" />}
                    onClick={() => {
                      close();
                      navigate(`/app/organize/${doc.id}`);
                    }}
                  >
                    {t('organize.open')}
                  </MenuItem>
                )}
                <MenuItem
                  icon={<Wrench className="size-4" />}
                  onClick={() => {
                    close();
                    navigate(`/app/tools?doc=${doc.id}`);
                  }}
                >
                  {t('nav.tools')}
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
      </div>

      {signatures.length > 0 && (
        <Alert
          tone="warning"
          title={t('viewer.signatures')}
          action={
            <div className="flex flex-wrap gap-2">
              {tools.map((kind) => (
                <ButtonLink key={kind} to={toolHref(kind)} variant="outline" size="sm">
                  {t(`tool.${kind}`)}
                </ButtonLink>
              ))}
            </div>
          }
        >
          <p>{t('viewer.signatureWarning')}</p>
          <div className="mt-2 space-y-1">
            {signatures.map((signature) => (
              <p key={signature.field} className="text-xs">
                <span className="font-medium text-ink">{signature.field}</span>
                {signature.signing_time ? ` · ${signature.signing_time}` : ''}
                {signature.reason ? ` · ${signature.reason}` : ''}
              </p>
            ))}
            {Array.isArray(verification) &&
              verification.map((item) => (
                <p key={item.text} className="text-xs">
                  {item.text}
                </p>
              ))}
            {typeof verification === 'string' && (
              <p className="text-xs">{verification}</p>
            )}
          </div>
        </Alert>
      )}

      {doc.analysis.encrypted && (
        <Alert
          tone="warning"
          title={t('viewer.encrypted')}
          action={
            <ButtonLink to={toolHref('decrypt')} size="sm">
              <Lock className="size-3.5" /> {t('viewer.unlock')}
            </ButtonLink>
          }
        >
          {t('viewer.passwordBody')}
        </Alert>
      )}

      {doc.status === 'processing' ? (
        <div className="flex min-h-96 flex-col items-center justify-center gap-3 rounded-xl border border-line bg-surface">
          <Spinner className="size-6" />
          <p className="text-sm text-muted">{t('library.processingNote')}</p>
        </div>
      ) : doc.status === 'error' ? (
        <Alert tone="danger" title={t('library.errorNote')}>
          {doc.error || t('error.documentError')}
        </Alert>
      ) : doc.mime === 'application/pdf' ? (
        <PdfViewer
          url={doc.download_url}
          name={doc.name}
          onDownload={() => {
            void downloadDocument(doc.id, doc.name).catch((reason) =>
              toast.error(t('common.error'), errorMessage(t, reason)),
            );
          }}
          onEdit={() => navigate(`/app/documents/${doc.id}/edit`)}
        />
      ) : doc.mime.startsWith('image/') ? (
        <div className="flex min-h-96 items-center justify-center rounded-xl border border-line bg-surface-2/50 p-6">
          <img
            src={doc.download_url}
            alt={doc.name}
            className="max-h-[70vh] max-w-full rounded-lg object-contain shadow-lg"
          />
        </div>
      ) : doc.mime === 'text/plain' ? (
        <TextPreview documentId={doc.id} />
      ) : (
        <Alert tone="info" title={doc.name}>
          {t('viewer.unavailable')}
        </Alert>
      )}

      <div className="grid gap-4 lg:grid-cols-3">
        <div className="rounded-xl border border-line bg-surface p-4 lg:col-span-2">
          <h2 className="font-serif text-lg font-semibold">{t('viewer.metadata')}</h2>
          {Object.keys(metadata).length === 0 ? (
            <p className="mt-2 text-sm text-muted">{t('common.none')}</p>
          ) : (
            <dl className="mt-3 grid gap-2 text-xs sm:grid-cols-2">
              {Object.entries(metadata)
                .filter(([, value]) => value)
                .map(([key, value]) => (
                  <div key={key} className="rounded-lg border border-line bg-surface-2/40 px-3 py-2">
                    <dt className="font-mono text-[10px] uppercase tracking-wide text-muted">{key}</dt>
                    <dd className="mt-0.5 break-words text-sm">{value}</dd>
                  </div>
                ))}
            </dl>
          )}
        </div>
        <div className="space-y-3">
          <div className="rounded-xl border border-line bg-surface p-4">
            <div className="flex items-center justify-between gap-2">
              <h2 className="font-serif text-lg font-semibold">{t('viewer.versions')}</h2>
              <Badge>
                {versions.length === 1
                  ? t('viewer.versionOne')
                  : t('viewer.versionCount', { count: versions.length })}
              </Badge>
            </div>
            {versions.length <= 1 ? (
              <p className="mt-2 text-sm text-muted">{t('viewer.versionOnly')}</p>
            ) : (
              <ul className="mt-2 space-y-2 text-xs">
                {versions.map((version) => (
                  <li
                    key={version.id}
                    className="rounded-lg border border-line p-2"
                  >
                    <div className="flex items-start justify-between gap-2">
                      <div className="min-w-0">
                        <p className="truncate font-medium" title={version.name}>
                          <span className="mr-1 font-mono text-[10px] text-accent">
                            v{version.version_number ?? 1}
                          </span>
                          {version.version_name || version.name}
                        </p>
                        <p className="mt-0.5 text-muted">
                          {formatDate(version.created_at, language)} ·{' '}
                          {formatBytes(version.size_bytes, language)}
                          {version.version_operation
                            ? ` · ${version.version_operation}`
                            : ''}
                        </p>
                        {version.version_note && (
                          <p className="mt-1 line-clamp-2 text-muted">
                            {version.version_note}
                          </p>
                        )}
                      </div>
                      <div className="flex shrink-0 flex-col items-end gap-1">
                        {version.is_current && (
                          <Badge tone="info">{t('viewer.versionCurrent')}</Badge>
                        )}
                        {version.is_root && !version.is_current && (
                          <Badge>{t('viewer.versionSource')}</Badge>
                        )}
                        {version.is_trashed && (
                          <Badge tone="warning">{t('viewer.versionTrashed')}</Badge>
                        )}
                      </div>
                    </div>
                    <div className="mt-2 flex flex-wrap gap-1">
                      <ButtonLink
                        to={`/app/documents/${version.id}`}
                        variant="ghost"
                        size="sm"
                      >
                        {t('common.open')}
                      </ButtonLink>
                      {!version.is_current &&
                        version.mime === 'application/pdf' &&
                        version.status === 'ready' && (
                          <ButtonLink
                            to={`/app/compare/${doc.id}/${version.id}`}
                            variant="ghost"
                            size="sm"
                          >
                            {t('viewer.versionCompare')}
                          </ButtonLink>
                        )}
                      <Button
                        variant="ghost"
                        size="sm"
                        onClick={() => {
                          setVersionEdit(version);
                          setVersionName(version.version_name ?? '');
                          setVersionNote(version.version_note ?? '');
                        }}
                      >
                        {t('viewer.versionEdit')}
                      </Button>
                      {!version.is_current && !version.is_trashed && (
                        <>
                          <Button
                            variant="ghost"
                            size="sm"
                            disabled={Boolean(versionBusy)}
                            onClick={() => setRestoreTarget(version)}
                          >
                            {t('viewer.versionRestore')}
                          </Button>
                          <Button
                            variant="ghost"
                            size="sm"
                            disabled={Boolean(versionBusy)}
                            onClick={() => void duplicateVersion(version)}
                          >
                            {t('viewer.versionDuplicate')}
                          </Button>
                        </>
                      )}
                    </div>
                  </li>
                ))}
              </ul>
            )}
          </div>
          <div className="rounded-xl border border-line bg-surface p-4">
            <h2 className="font-serif text-lg font-semibold">{t('viewer.signatures')}</h2>
            {signatures.length === 0 ? (
              <p className="mt-2 text-sm text-muted">{t('viewer.noSignatures')}</p>
            ) : (
              <ul className="mt-2 space-y-2 text-xs">
                {signatures.map((signature) => (
                  <li key={signature.field} className="rounded-lg border border-line p-2">
                    <p className="flex items-center gap-1.5 font-medium">
                      <Fingerprint className="size-3.5 text-accent" />
                      {signature.field}
                    </p>
                    <p className="mt-1 text-muted">{signature.subfilter}</p>
                  </li>
                ))}
              </ul>
            )}
          </div>
          {forms.length > 0 && (
            <div className="rounded-xl border border-line bg-surface p-4">
              <h2 className="font-serif text-lg font-semibold">{t('viewer.forms')}</h2>
              <p className="mt-1 text-sm text-muted">
                {forms.length} {t('viewer.forms').toLowerCase()}
              </p>
              <ButtonLink to={toolHref('fill_forms')} size="sm" variant="outline" className="mt-3">
                {t('tool.fill_forms')}
              </ButtonLink>
            </div>
          )}
        </div>
      </div>

      <div className="flex flex-wrap gap-2 rounded-xl border border-line bg-surface p-3">
        <span className="mr-2 self-center text-xs font-medium text-muted">{t('viewer.pageTools')}</span>
        {tools.map((kind) => (
          <ButtonLink key={kind} to={toolHref(kind)} variant="ghost" size="sm">
            {t(`tool.${kind}`)}
          </ButtonLink>
        ))}
        <ButtonLink to="/app/tools" variant="ghost" size="sm">
          <Wrench className="size-3.5" /> {t('nav.tools')}
        </ButtonLink>
      </div>

      <ShareDialog documentId={doc.id} documentName={doc.name} open={shareOpen} onClose={() => setShareOpen(false)} />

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
            <Button
              variant="danger"
              loading={busy}
              onClick={async () => {
                setBusy(true);
                try {
                  await api(`/documents/${doc.id}`, { method: 'DELETE' });
                  navigate('/app/library');
                } catch (reason) {
                  toast.error(t('common.error'), errorMessage(t, reason));
                } finally {
                  setBusy(false);
                }
              }}
            >
              {t('common.delete')}
            </Button>
          </>
        }
      >
        <p className="text-sm text-muted">{doc.name}</p>
      </Dialog>

      <Dialog
        open={Boolean(versionEdit)}
        onClose={() => setVersionEdit(null)}
        title={t('viewer.versionEdit')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setVersionEdit(null)}>
              {t('common.cancel')}
            </Button>
            <Button
              onClick={() => void saveVersionLabel()}
              disabled={Boolean(versionBusy)}
            >
              {t('common.save')}
            </Button>
          </>
        }
      >
        <div className="space-y-3">
          <Field label={t('viewer.versionName')}>
            <Input
              value={versionName}
              maxLength={200}
              onChange={(event) => setVersionName(event.target.value)}
            />
          </Field>
          <Field label={t('viewer.versionNote')}>
            <Textarea
              rows={3}
              value={versionNote}
              maxLength={2000}
              onChange={(event) => setVersionNote(event.target.value)}
            />
          </Field>
        </div>
      </Dialog>

      <Dialog
        open={Boolean(restoreTarget)}
        onClose={() => setRestoreTarget(null)}
        title={t('viewer.versionRestoreTitle')}
        description={t('viewer.versionRestoreBody')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setRestoreTarget(null)}>
              {t('common.cancel')}
            </Button>
            <Button
              onClick={() => void restoreVersion()}
              disabled={Boolean(versionBusy)}
            >
              {t('viewer.versionRestore')}
            </Button>
          </>
        }
      >
        <p className="text-sm text-muted">
          v{restoreTarget?.version_number} · {restoreTarget?.name}
        </p>
      </Dialog>
    </div>
  );
}

function TextPreview({ documentId }: { documentId: string }) {
  const { t } = useI18n();
  const [text, setText] = useState('');
  const [error, setError] = useState('');
  useEffect(() => {
    api<{ text: string }>(`/documents/${documentId}/text`)
      .then((response) => setText(response.text))
      .catch((reason) => setError(errorMessage(t, reason)));
  }, [documentId, t]);
  if (error) return <Alert tone="danger">{error}</Alert>;
  return (
    <pre className="max-h-[70vh] overflow-auto whitespace-pre-wrap rounded-xl border border-line bg-surface p-5 text-xs leading-relaxed">
      {text || t('common.loading')}
    </pre>
  );
}
