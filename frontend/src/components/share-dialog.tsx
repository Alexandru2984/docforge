import { useCallback, useEffect, useState } from 'react';
import { Check, Copy, Link2, Lock, Share2, Trash2 } from 'lucide-react';
import { api } from '@/lib/api';
import { errorMessage, useI18n } from '@/lib/i18n';
import type { ShareLink } from '@/lib/types';
import { copyText, formatDateTime } from '@/lib/utils';
import { QrCode } from '@/components/qr-code';
import { Alert, Badge, Button, Dialog, Field, Input, Select, Spinner } from '@/components/ui';
import { useToast } from '@/lib/toast';

const EXPIRY_OPTIONS = [
  { hours: 24, key: 'share.expiry1d' },
  { hours: 168, key: 'share.expiry7d' },
  { hours: 720, key: 'share.expiry30d' },
];

/** Active links of one document (or all documents), with revocation. */
export function ShareList({
  shares,
  onRevoked,
  showDocument = false,
}: {
  shares: ShareLink[];
  onRevoked: () => void;
  showDocument?: boolean;
}) {
  const { t, language } = useI18n();
  const toast = useToast();
  const [busy, setBusy] = useState('');

  const revoke = async (id: string) => {
    setBusy(id);
    try {
      await api(`/shares/${id}`, { method: 'DELETE' });
      toast.success(t('share.revoked'));
      onRevoked();
    } catch (error) {
      toast.error(t('common.error'), errorMessage(t, error));
    } finally {
      setBusy('');
    }
  };

  if (!shares.length) return <p className="text-sm text-muted">{t('share.none')}</p>;
  return (
    <ul className="divide-y divide-line rounded-lg border border-line">
      {shares.map((share) => (
        <li key={share.id} className="flex flex-wrap items-center gap-x-3 gap-y-1 px-3 py-2 text-sm">
          <div className="min-w-0 flex-1">
            {showDocument && (
              <p className="truncate font-medium" title={share.document_name}>
                {share.document_name}
              </p>
            )}
            <p className="text-xs text-muted">
              {t('share.expires', { date: formatDateTime(share.expires_at, language) })}
              {' · '}
              {share.max_downloads
                ? t('share.downloadsOf', { count: share.download_count, max: share.max_downloads })
                : t('share.downloads', { count: share.download_count })}
            </p>
          </div>
          <div className="flex items-center gap-1.5">
            {share.password_protected && (
              <Badge className="gap-1">
                <Lock className="size-3" />
                {t('share.password')}
              </Badge>
            )}
            {share.exhausted && <Badge tone="warning">{t('share.exhausted')}</Badge>}
            <Button
              variant="ghost"
              size="sm"
              className="gap-1.5 text-danger"
              disabled={busy === share.id}
              onClick={() => void revoke(share.id)}
            >
              {busy === share.id ? <Spinner /> : <Trash2 className="size-3.5" />}
              {t('share.revoke')}
            </Button>
          </div>
        </li>
      ))}
    </ul>
  );
}

export function ShareDialog({
  documentId,
  documentName,
  open,
  onClose,
}: {
  documentId: string;
  documentName: string;
  open: boolean;
  onClose: () => void;
}) {
  const { t } = useI18n();
  const [shares, setShares] = useState<ShareLink[]>([]);
  const [enabled, setEnabled] = useState(true);
  const [loading, setLoading] = useState(false);
  const [hours, setHours] = useState(168);
  const [password, setPassword] = useState('');
  const [limit, setLimit] = useState('');
  const [creating, setCreating] = useState(false);
  const [error, setError] = useState('');
  const [created, setCreated] = useState('');
  const [copied, setCopied] = useState(false);

  const load = useCallback(async () => {
    setLoading(true);
    try {
      const result = await api<{ shares: ShareLink[]; enabled: boolean }>(
        `/shares?document_id=${encodeURIComponent(documentId)}`,
      );
      setShares(result.shares);
      setEnabled(result.enabled);
    } catch (reason) {
      setError(errorMessage(t, reason));
    } finally {
      setLoading(false);
    }
  }, [documentId, t]);

  useEffect(() => {
    if (!open) return;
    setCreated('');
    setError('');
    setPassword('');
    setLimit('');
    setCopied(false);
    void load();
  }, [open, load]);

  const create = async () => {
    setError('');
    const max = limit.trim() ? Number(limit) : 0;
    if (!Number.isInteger(max) || max < 0 || max > 10000) {
      setError(t('share.invalidLimit'));
      return;
    }
    setCreating(true);
    try {
      const result = await api<{ url: string; share: ShareLink }>(`/documents/${documentId}/shares`, {
        method: 'POST',
        json: { expires_in_hours: hours, password: password || undefined, max_downloads: max || undefined },
      });
      setCreated(result.url);
      setPassword('');
      setCopied(false);
      await load();
    } catch (reason) {
      setError(errorMessage(t, reason));
    } finally {
      setCreating(false);
    }
  };

  const copy = async () => {
    await copyText(created);
    setCopied(true);
  };

  const canNativeShare = typeof navigator !== 'undefined' && typeof navigator.share === 'function';

  return (
    <Dialog
      open={open}
      onClose={onClose}
      title={t('share.title')}
      description={documentName}
      size="md"
      footer={
        <Button variant="ghost" onClick={onClose}>
          {t('common.close')}
        </Button>
      }
    >
      <div className="space-y-5">
        {!enabled ? (
          <Alert tone="warning">{t('share.disabled')}</Alert>
        ) : created ? (
          <div className="space-y-3">
            <Alert tone="success" title={t('share.created')}>
              {t('share.onlyOnce')}
            </Alert>
            <div className="flex gap-2">
              <Input readOnly value={created} aria-label={t('share.link')} onFocus={(event) => event.target.select()} />
              <Button onClick={() => void copy()} className="shrink-0 gap-1.5">
                {copied ? <Check className="size-4" /> : <Copy className="size-4" />}
                {copied ? t('common.copied') : t('common.copy')}
              </Button>
            </div>
            <div className="flex flex-wrap items-center gap-4">
              <QrCode value={created} size={144} label={t('share.qr')} />
              <div className="space-y-2 text-xs text-muted">
                <p>{t('share.qrHint')}</p>
                {canNativeShare && (
                  <Button
                    variant="outline"
                    size="sm"
                    className="gap-1.5"
                    onClick={() => void navigator.share({ title: documentName, url: created }).catch(() => undefined)}
                  >
                    <Share2 className="size-3.5" />
                    {t('share.nativeShare')}
                  </Button>
                )}
              </div>
            </div>
            <Button variant="outline" size="sm" onClick={() => setCreated('')}>
              {t('share.another')}
            </Button>
          </div>
        ) : (
          <div className="space-y-3">
            <div className="grid gap-3 sm:grid-cols-2">
              <Field label={t('share.expiry')}>
                <Select value={hours} onChange={(event) => setHours(Number(event.target.value))}>
                  {EXPIRY_OPTIONS.map((option) => (
                    <option key={option.hours} value={option.hours}>
                      {t(option.key)}
                    </option>
                  ))}
                </Select>
              </Field>
              <Field label={t('share.limit')} hint={t('share.limitHint')}>
                <Input
                  type="number"
                  min={1}
                  max={10000}
                  inputMode="numeric"
                  value={limit}
                  onChange={(event) => setLimit(event.target.value)}
                  placeholder="∞"
                />
              </Field>
            </div>
            <Field label={t('share.passwordOptional')} hint={t('share.passwordHint')}>
              <Input
                type="password"
                autoComplete="new-password"
                value={password}
                minLength={6}
                maxLength={200}
                onChange={(event) => setPassword(event.target.value)}
              />
            </Field>
            <Button onClick={() => void create()} disabled={creating || (password.length > 0 && password.length < 6)} className="gap-2">
              {creating ? <Spinner className="text-current" /> : <Link2 className="size-4" />}
              {t('share.create')}
            </Button>
          </div>
        )}

        {error && (
          <Alert tone="danger">
            <span role="alert">{error}</span>
          </Alert>
        )}

        <section>
          <h3 className="mb-2 text-sm font-semibold">{t('share.active')}</h3>
          {loading && !shares.length ? <Spinner /> : <ShareList shares={shares} onRevoked={() => void load()} />}
        </section>
      </div>
    </Dialog>
  );
}
