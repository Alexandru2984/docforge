import { useEffect, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { AlertTriangle, ArrowLeft, ExternalLink, FileSearch, ShieldCheck } from 'lucide-react';
import { api } from '@/lib/api';
import { usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import type { Doc } from '@/lib/types';
import { Alert, Badge, Button, ButtonLink, Card, Spinner } from '@/components/ui';
import { formatBytes } from '@/lib/utils';

function Fact({ label, value }: { label: string; value: string }) {
  return (
    <div className="rounded-lg border border-line bg-surface-2/40 px-3 py-2">
      <p className="text-[10px] uppercase tracking-wide text-muted">{label}</p>
      <p className="mt-1 break-words text-sm">{value}</p>
    </div>
  );
}

export function InspectPage() {
  const { id = '' } = useParams();
  const { t, language } = useI18n();
  const [doc, setDoc] = useState<Doc | null>(null);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  usePageMeta({ title: `${t('page.inspect')} — DocForge`, noindex: true });

  useEffect(() => {
    api<Doc>(`/documents/${id}`)
      .then((value) => {
        setDoc(value);
        setError('');
      })
      .catch((reason) => setError(errorMessage(t, reason)))
      .finally(() => setLoading(false));
  }, [id, t]);

  if (loading) {
    return (
      <div className="flex min-h-96 items-center justify-center">
        <Spinner className="size-6" />
      </div>
    );
  }
  if (!doc || error) return <Alert tone="danger">{error || t('error.notFound')}</Alert>;
  const analysis = doc.analysis;
  const pages = analysis.pages ?? [];
  const fonts = analysis.fonts ?? [];
  const links = analysis.links ?? [];
  const signatures = analysis.signatures ?? [];
  const breakdown = analysis.space_breakdown ?? {};
  const breakdownEntries = Object.entries(breakdown).filter(([, value]) => value > 0);
  const breakdownTotal = Math.max(1, breakdownEntries.reduce((sum, [, value]) => sum + value, 0));
  const download = () => {
    const blob = new Blob([JSON.stringify(analysis, null, 2)], {
      type: 'application/json',
    });
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.href = url;
    link.download = `${doc.name.replace(/\.pdf$/i, '')}-inspection.json`;
    link.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 30_000);
  };

  return (
    <div className="space-y-4">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <Link
            to={`/app/documents/${doc.id}`}
            className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('inspect.back')}
          </Link>
          <h1 className="mt-1 flex items-center gap-2 font-serif text-2xl font-semibold">
            <FileSearch className="size-5 text-accent" />
            {t('inspect.title')}
          </h1>
          <p className="mt-1 max-w-2xl text-sm text-muted">
            {t('inspect.subtitle', { name: doc.name })}
          </p>
        </div>
        <div className="flex gap-2">
          <Button variant="outline" onClick={download}>
            {t('inspect.downloadJson')}
          </Button>
          <ButtonLink to={`/app/documents/${doc.id}`} variant="outline">
            {t('common.back')}
          </ButtonLink>
        </div>
      </div>

      <Alert tone="info">{t('inspect.metadataWarning')}</Alert>

      <Card className="p-4">
        <h2 className="font-serif text-lg font-semibold">{t('inspect.summary')}</h2>
        <div className="mt-3 grid gap-2 sm:grid-cols-2 lg:grid-cols-4">
          <Fact label={t('inspect.version')} value={analysis.pdf_version || t('common.unknown')} />
          <Fact label={t('inspect.pages')} value={String(doc.page_count)} />
          <Fact label={t('inspect.fonts')} value={String(fonts.length)} />
          <Fact label={t('inspect.images')} value={String(analysis.images ?? 0)} />
          <Fact label={t('inspect.annotations')} value={String(analysis.annotation_count ?? 0)} />
          <Fact
            label={t('inspect.signatures')}
            value={String(analysis.signatures?.length ?? 0)}
          />
          <Fact label={t('inspect.colorSpaces')} value={(analysis.color_spaces ?? []).join(', ') || '—'} />
          <Fact label={t('inspect.layers')} value={(analysis.layers ?? []).join(', ') || '—'} />
        </div>
        <div className="mt-3 flex flex-wrap gap-2">
          <Badge tone={analysis.encrypted ? 'warning' : 'success'}>
            {analysis.encrypted ? t('inspect.encrypted') : t('inspect.notEncrypted')}
          </Badge>
          <Badge tone={analysis.transparency ? 'warning' : 'neutral'}>
            {analysis.transparency ? t('inspect.transparency') : t('inspect.noTransparency')}
          </Badge>
          {analysis.linearized && <Badge tone="success">Fast Web View</Badge>}
          {analysis.has_javascript && <Badge tone="danger">JavaScript</Badge>}
          {analysis.has_open_action && <Badge tone="warning">OpenAction</Badge>}
          {analysis.has_additional_actions && <Badge tone="warning">Additional Actions</Badge>}
          {analysis.has_xfa && <Badge tone="warning">XFA Forms</Badge>}
          {analysis.declared_pdfa?.map((value) => (
            <Badge key={value} tone="info">{value} · declared</Badge>
          ))}
          {analysis.declared_pdfx?.map((value) => (
            <Badge key={value} tone="info">{value}</Badge>
          ))}
        </div>
      </Card>

      {breakdownEntries.length > 0 && (
        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">
            {language === 'ro' ? 'Distribuția spațiului' : 'Space breakdown'}
          </h2>
          <div className="mt-3 flex h-3 overflow-hidden rounded-full bg-surface-2">
            {breakdownEntries.map(([key, bytes]) => {
              const palette: Record<string, string> = {
                images: 'var(--accent)',
                fonts: '#6366f1',
                attachments: '#b45309',
                metadata: '#0891b2',
                streams: '#64748b',
              };
              return (
                <span
                  key={key}
                  style={{ width: `${(bytes / breakdownTotal) * 100}%`, background: palette[key] ?? '#94a3b8' }}
                  title={`${key}: ${formatBytes(bytes, language)}`}
                />
              );
            })}
          </div>
          <div className="mt-3 flex flex-wrap gap-3 text-xs text-muted">
            {breakdownEntries.map(([key, bytes]) => (
              <span key={key} className="inline-flex items-center gap-1.5">
                <strong className="capitalize text-ink">{key}:</strong> {formatBytes(bytes, language)} ({Math.round((bytes / breakdownTotal) * 100)}%)
              </span>
            ))}
          </div>
        </Card>
      )}

      {signatures.length > 0 && (
        <Card className="p-4">
          <h2 className="flex items-center gap-2 font-serif text-lg font-semibold">
            <ShieldCheck className="size-4 text-accent" />
            {t('inspect.signatures')}
          </h2>
          <ul className="mt-3 space-y-2 text-xs">
            {signatures.map((sig, index) => (
              <li key={`${sig.field}-${index}`} className="rounded-lg border border-line bg-surface-2/30 p-3 space-y-1.5">
                <div className="flex flex-wrap items-center gap-2">
                  <span className="font-medium text-ink">{sig.field || `Signature #${index + 1}`}</span>
                  <Badge tone={sig.covers_whole_file ? 'success' : 'warning'}>
                    {sig.covers_whole_file
                      ? (language === 'ro' ? 'Acoperă tot fișierul' : 'Covers whole file')
                      : (language === 'ro' ? 'Modificat / parțial' : 'Incremental / trailing bytes')}
                  </Badge>
                  {sig.self_signed && <Badge tone="warning">Self-signed</Badge>}
                  {sig.cert_expired && <Badge tone="danger">Expired cert</Badge>}
                </div>
                {sig.signer_subject && <p className="break-all text-muted"><strong>Signer:</strong> {sig.signer_subject}</p>}
                {sig.signer_issuer && <p className="break-all text-muted"><strong>Issuer:</strong> {sig.signer_issuer}</p>}
                {sig.valid_until && (
                  <p className="text-muted">
                    <strong>{language === 'ro' ? 'Valid până la' : 'Valid until'}:</strong> {sig.valid_until.slice(0, 10)}
                    {sig.signing_time ? ` · Signed: ${sig.signing_time}` : ''}
                  </p>
                )}
              </li>
            ))}
          </ul>
        </Card>
      )}

      {links.length > 0 && (
        <Card className="p-4">
          <h2 className="flex items-center gap-2 font-serif text-lg font-semibold">
            <ExternalLink className="size-4 text-accent" />
            {language === 'ro' ? 'Linkuri și acțiuni' : 'Links & actions'} ({links.length})
          </h2>
          <div className="mt-3 max-h-72 overflow-auto">
            <table className="w-full text-left text-xs">
              <thead>
                <tr className="border-b border-line text-muted">
                  <th className="px-2 py-1.5">{t('common.page')}</th>
                  <th className="px-2 py-1.5">Type</th>
                  <th className="px-2 py-1.5">Target</th>
                </tr>
              </thead>
              <tbody>
                {links.map((link, index) => (
                  <tr key={index} className="border-b border-line/60">
                    <td className="px-2 py-1.5">{link.page}</td>
                    <td className="px-2 py-1.5">
                      {link.suspicious ? (
                        <Badge tone="danger">
                          <AlertTriangle className="size-3" />
                          {link.kind}
                        </Badge>
                      ) : (
                        <Badge>{link.kind}</Badge>
                      )}
                    </td>
                    <td className="max-w-md break-all px-2 py-1.5 font-mono text-[10px] text-muted">
                      {link.target}
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </Card>
      )}

      <Card className="p-4">
        <h2 className="font-serif text-lg font-semibold">{t('inspect.pageGeometry')}</h2>
        <div className="mt-3 overflow-x-auto">
          <table className="w-full text-left text-xs">
            <thead>
              <tr className="border-b border-line text-muted">
                <th className="px-2 py-2">#</th>
                <th className="px-2 py-2">{t('inspect.size')}</th>
                <th className="px-2 py-2">{t('inspect.rotation')}</th>
                <th className="px-2 py-2">{t('inspect.boxes')}</th>
              </tr>
            </thead>
            <tbody>
              {pages.map((page, index) => (
                <tr key={index} className="border-b border-line/60">
                  <td className="px-2 py-2">{index + 1}</td>
                  <td className="px-2 py-2">
                    {Math.round(page.width)} × {Math.round(page.height)}
                  </td>
                  <td className="px-2 py-2">{page.rotation}°</td>
                  <td className="px-2 py-2 font-mono text-[10px]">
                    {Object.entries(page.boxes ?? {})
                      .map(([name, box]) => `${name}: ${box.map((value) => Math.round(value)).join(',')}`)
                      .join(' · ') || '—'}
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </Card>

      <Card className="p-4">
        <h2 className="font-serif text-lg font-semibold">{t('inspect.fonts')}</h2>
        {fonts.length === 0 ? (
          <p className="mt-2 text-sm text-muted">{t('common.none')}</p>
        ) : (
          <ul className="mt-2 grid gap-2 sm:grid-cols-2 lg:grid-cols-3">
            {fonts.map((font, index) => (
              <li key={`${font.base_font}-${font.subtype}-${index}`} className="rounded-lg border border-line p-2 text-xs">
                <p className="break-words font-medium">{font.base_font}</p>
                <p className="mt-0.5 text-muted">
                  {font.subtype} · {font.embedded ? t('inspect.embedded') : t('inspect.notEmbedded')}
                </p>
              </li>
            ))}
          </ul>
        )}
      </Card>

      <Card className="p-4">
        <h2 className="flex items-center gap-2 font-serif text-lg font-semibold">
          <ShieldCheck className="size-4 text-accent" />
          {t('inspect.standards')}
        </h2>
        <p className="mt-2 text-xs leading-relaxed text-muted">{t('inspect.standardsBody')}</p>
        <div className="mt-3 flex flex-wrap gap-2">
          <ButtonLink to={`/app/tools/pdfa?doc=${doc.id}`} size="sm" variant="outline">
            {t('tool.pdfa')}
          </ButtonLink>
          <ButtonLink to={`/app/documents/${doc.id}/annotations`} size="sm" variant="outline">
            {t('annotations.title')}
          </ButtonLink>
          <ButtonLink to={`/app/documents/${doc.id}/bookmarks`} size="sm" variant="outline">
            {t('bookmarks.title')}
          </ButtonLink>
        </div>
      </Card>
    </div>
  );
}
