import { useEffect, useState, type FormEvent } from 'react';
import { Link } from 'react-router-dom';
import { Download, FileText, Link2Off, Lock, ShieldCheck } from 'lucide-react';
import { api, ApiError } from '@/lib/api';
import { errorMessage, useI18n } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import type { PublicShare } from '@/lib/types';
import { downloadBlobUrl, formatBytes, formatDateTime } from '@/lib/utils';
import { Alert, Button, ButtonLink, Card, Field, Input, Spinner } from '@/components/ui';

type State =
  | { kind: 'loading' }
  | { kind: 'password'; error?: string }
  | { kind: 'ready'; share: PublicShare }
  | { kind: 'unavailable'; code: string };

/**
 * Recipient view for a share link. The token lives in the URL fragment so it
 * is never sent to the server in a URL, logged or leaked through Referer.
 */
export function SharePage() {
  const { t, language } = useI18n();
  const [token] = useState(() => window.location.hash.replace(/^#/, ''));
  const [state, setState] = useState<State>({ kind: 'loading' });
  const [password, setPassword] = useState('');
  const [busy, setBusy] = useState(false);
  const [started, setStarted] = useState(false);
  const [downloadError, setDownloadError] = useState('');
  usePageMeta({ title: `${t('sharePage.title')} — DocForge`, noindex: true });

  const lookup = async (withPassword?: string) => {
    try {
      const share = await api<PublicShare>('/public/shares/lookup', {
        method: 'POST',
        json: { token, password: withPassword || undefined },
      });
      setState({ kind: 'ready', share });
    } catch (reason) {
      const code = reason instanceof ApiError ? reason.code : 'network_error';
      if (code === 'share_password_required') setState({ kind: 'password' });
      else if (code === 'invalid_password' || code === 'rate_limited')
        setState({ kind: 'password', error: errorMessage(t, reason) });
      else setState({ kind: 'unavailable', code });
    }
  };

  useEffect(() => {
    if (!/^[A-Za-z0-9_-]{43}$/.test(token)) {
      setState({ kind: 'unavailable', code: 'share_not_found' });
      return;
    }
    void lookup();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [token]);

  const unlock = async (event: FormEvent) => {
    event.preventDefault();
    setBusy(true);
    await lookup(password);
    setBusy(false);
  };

  // Stream download via fetch so errors surface inline instead of replacing the
  // page with a raw JSON error payload.
  const download = async () => {
    if (state.kind !== 'ready') return;
    setBusy(true);
    setDownloadError('');
    try {
      const body = new URLSearchParams();
      body.set('token', token);
      if (password) body.set('password', password);
      const response = await fetch('/api/v1/public/shares/download', {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body,
      });
      if (!response.ok) {
        const payload = await response.json().catch(() => null) as { error?: { code?: string; message?: string } } | null;
        throw new ApiError(
          response.status,
          payload?.error?.code ?? 'network_error',
          payload?.error?.message ?? 'Download failed',
        );
      }
      const blob = await response.blob();
      downloadBlobUrl(blob, state.share.name);
      setStarted(true);
    } catch (reason) {
      setDownloadError(errorMessage(t, reason));
    } finally {
      setBusy(false);
    }
  };

  const unavailableText =
    state.kind === 'unavailable'
      ? state.code === 'share_expired'
        ? t('sharePage.expired')
        : state.code === 'share_exhausted'
          ? t('sharePage.exhausted')
          : state.code === 'share_not_found'
            ? t('sharePage.notFound')
            : errorMessage(t, { code: state.code })
      : '';

  return (
    <div className="mx-auto flex min-h-[70vh] max-w-lg flex-col justify-center px-4 py-12">
      <Card className="p-6 sm:p-8">
        {state.kind === 'loading' && (
          <div className="flex items-center gap-3 text-sm text-muted">
            <Spinner />
            {t('common.loading')}
          </div>
        )}

        {state.kind === 'unavailable' && (
          <div className="text-center">
            <span className="mx-auto flex size-12 items-center justify-center rounded-2xl bg-danger/10 text-danger">
              <Link2Off className="size-6" />
            </span>
            <h1 className="mt-4 font-serif text-2xl font-semibold">{t('sharePage.unavailable')}</h1>
            <p className="mt-2 text-sm text-muted">{unavailableText}</p>
          </div>
        )}

        {state.kind === 'password' && (
          <form onSubmit={(event) => void unlock(event)} className="space-y-4">
            <span className="flex size-12 items-center justify-center rounded-2xl bg-accent/10 text-accent">
              <Lock className="size-6" />
            </span>
            <div>
              <h1 className="font-serif text-2xl font-semibold">{t('sharePage.protected')}</h1>
              <p className="mt-1 text-sm text-muted">{t('sharePage.protectedBody')}</p>
            </div>
            <Field label={t('auth.password')}>
              <Input
                type="password"
                autoComplete="off"
                autoFocus
                value={password}
                onChange={(event) => setPassword(event.target.value)}
                maxLength={200}
                required
              />
            </Field>
            {state.error && (
              <Alert tone="danger">
                <span role="alert">{state.error}</span>
              </Alert>
            )}
            <Button type="submit" disabled={busy || !password} className="w-full justify-center gap-2">
              {busy && <Spinner className="text-current" />}
              {t('sharePage.unlock')}
            </Button>
          </form>
        )}

        {state.kind === 'ready' && (
          <div>
            <div className="flex items-start gap-4">
              <span className="flex size-12 shrink-0 items-center justify-center rounded-2xl bg-accent/10 text-accent">
                <FileText className="size-6" />
              </span>
              <div className="min-w-0">
                <p className="text-xs font-semibold uppercase tracking-wider text-accent">{t('sharePage.title')}</p>
                <h1 className="mt-1 break-words font-serif text-xl font-semibold">{state.share.name}</h1>
                <p className="mt-1 text-xs text-muted">
                  {formatBytes(state.share.size_bytes, language)}
                  {state.share.page_count > 0 && ` · ${state.share.page_count} ${t('common.pages')}`}
                </p>
              </div>
            </div>
            <dl className="mt-5 space-y-1.5 rounded-lg bg-surface-2/60 p-3 text-xs">
              <div className="flex justify-between gap-3">
                <dt className="text-muted">{t('sharePage.expiresAt')}</dt>
                <dd>{formatDateTime(state.share.expires_at, language)}</dd>
              </div>
              {state.share.downloads_remaining !== null && (
                <div className="flex justify-between gap-3">
                  <dt className="text-muted">{t('sharePage.remaining')}</dt>
                  <dd>{state.share.downloads_remaining}</dd>
                </div>
              )}
            </dl>
            {downloadError && (
              <Alert tone="danger" className="mt-4">
                <span role="alert">{downloadError}</span>
              </Alert>
            )}
            <Button size="lg" onClick={() => void download()} loading={busy} className="mt-5 w-full justify-center gap-2">
              <Download className="size-4" />
              {t('common.download')}
            </Button>
            {started && <p className="mt-2 text-center text-xs text-muted" aria-live="polite">{t('sharePage.started')}</p>}
          </div>
        )}
      </Card>

      <div className="mt-6 flex flex-col items-center gap-3 text-center">
        <p className="inline-flex items-center gap-1.5 text-xs text-muted">
          <ShieldCheck className="size-3.5 text-accent" />
          {t('sharePage.privacy')}
        </p>
        <div className="flex flex-wrap justify-center gap-2">
          <ButtonLink to={language === 'ro' ? '/ro/tools' : '/tools'} variant="outline" size="sm">
            {t('sharePage.tryTools')}
          </ButtonLink>
          <Link to="/register" className="inline-flex items-center px-2 text-sm font-medium text-accent hover:underline">
            {t('sharePage.signup')}
          </Link>
        </div>
      </div>
    </div>
  );
}
