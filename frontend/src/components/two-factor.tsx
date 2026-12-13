import { useEffect, useState, type FormEvent } from 'react';
import { Check, Copy, Download, KeyRound, RefreshCw, Shield } from 'lucide-react';
import { api } from '@/lib/api';
import { useI18n, errorMessage } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import type { User } from '@/lib/types';
import { Badge, Button, Card, Dialog, Field, Input } from '@/components/ui';
import { QrCode } from '@/components/qr-code';
import { copyText, downloadBlobUrl } from '@/lib/utils';

function RecoveryCodesDialog({
  codes,
  onDone,
}: {
  codes: string[];
  onDone: () => void;
}) {
  const { t } = useI18n();
  const toast = useToast();
  const [saved, setSaved] = useState(false);
  const text = `${t('security.recoveryFileHeader')}\n\n${codes.join('\n')}\n`;
  return (
    <Dialog
      open={codes.length > 0}
      onClose={() => (saved ? onDone() : undefined)}
      title={t('security.recoveryTitle')}
      description={t('security.recoveryDescription')}
      footer={
        <Button disabled={!saved} onClick={onDone}>
          <Check className="size-4" /> {t('security.recoverySavedContinue')}
        </Button>
      }
    >
      <ol
        className="grid grid-cols-2 gap-2 rounded-lg border border-line bg-surface-2 p-3 font-mono text-sm"
        aria-label={t('security.recoveryTitle')}
      >
        {codes.map((code) => (
          <li key={code} className="select-all text-center tracking-wider">
            {code}
          </li>
        ))}
      </ol>
      <div className="mt-3 flex flex-wrap gap-2">
        <Button
          variant="outline"
          size="sm"
          onClick={() => void copyText(codes.join('\n')).then(() => toast.success(t('common.copied')))}
        >
          <Copy className="size-4" /> {t('common.copy')}
        </Button>
        <Button
          variant="outline"
          size="sm"
          onClick={() =>
            downloadBlobUrl(new Blob([text], { type: 'text/plain' }), 'docforge-recovery-codes.txt')
          }
        >
          <Download className="size-4" /> {t('security.recoveryDownload')}
        </Button>
      </div>
      <label className="mt-4 flex items-start gap-2 text-sm">
        <input
          type="checkbox"
          className="mt-0.5 size-4 accent-[var(--color-accent)]"
          checked={saved}
          onChange={(event) => setSaved(event.target.checked)}
        />
        <span>{t('security.recoveryConfirm')}</span>
      </label>
    </Dialog>
  );
}

export function TwoFactorCard({ user }: { user: User }) {
  const { t } = useI18n();
  const toast = useToast();
  const [secret, setSecret] = useState('');
  const [uri, setUri] = useState('');
  const [code, setCode] = useState('');
  const [password, setPassword] = useState('');
  const [busy, setBusy] = useState(false);
  const [codes, setCodes] = useState<string[]>([]);
  const [remaining, setRemaining] = useState<number | null>(null);
  const [mode, setMode] = useState<'idle' | 'regenerate' | 'disable'>('idle');

  useEffect(() => {
    if (!user.totp_enabled) return;
    api<{ remaining: number }>('/auth/totp/recovery-codes')
      .then((response) => setRemaining(response.remaining))
      .catch(() => setRemaining(null));
  }, [user.totp_enabled]);

  const run = async (action: () => Promise<void>) => {
    setBusy(true);
    try {
      await action();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBusy(false);
    }
  };

  const startSetup = (event: FormEvent) => {
    event.preventDefault();
    void run(async () => {
      const response = await api<{ secret: string; otpauth_uri: string }>('/auth/totp/setup', {
        method: 'POST',
        json: { password },
      });
      setPassword('');
      setSecret(response.secret);
      setUri(response.otpauth_uri);
    });
  };

  const enable = (event: FormEvent) => {
    event.preventDefault();
    void run(async () => {
      const response = await api<{ recovery_codes: string[] }>('/auth/totp/enable', {
        method: 'POST',
        json: { code },
      });
      toast.success(t('security.totpEnabledToast'));
      setCode('');
      setCodes(response.recovery_codes);
    });
  };

  const submitConfirmed = (event: FormEvent) => {
    event.preventDefault();
    void run(async () => {
      if (mode === 'regenerate') {
        const response = await api<{ recovery_codes: string[] }>('/auth/totp/recovery-codes', {
          method: 'POST',
          json: { password, code },
        });
        setCodes(response.recovery_codes);
        setRemaining(response.recovery_codes.length);
      } else {
        await api('/auth/totp/disable', { method: 'POST', json: { password, code } });
        toast.success(t('security.totpDisabledToast'));
        window.location.reload();
      }
      setPassword('');
      setCode('');
      setMode('idle');
    });
  };

  const finishCodes = () => {
    setCodes([]);
    // Enabling changes the account state; reload so every view sees it.
    if (!user.totp_enabled) window.location.reload();
  };

  return (
    <Card className="p-4">
      <div className="flex items-start justify-between gap-3">
        <div>
          <h2 className="font-serif text-lg font-semibold">{t('security.totp')}</h2>
          <p className="mt-1 text-xs text-muted">
            {user.totp_enabled ? t('security.totpEnabled') : t('security.totpDisabled')}
          </p>
        </div>
        <Badge tone={user.totp_enabled ? 'success' : 'neutral'}>
          {user.totp_enabled ? t('common.enabled') : t('common.disabled')}
        </Badge>
      </div>

      {!user.totp_enabled && !secret && (
        <form className="mt-4 space-y-3" onSubmit={startSetup}>
          <Field label={t('security.setupTotpPassword')}>
            <Input
              type="password"
              value={password}
              onChange={(event) => setPassword(event.target.value)}
              autoComplete="current-password"
            />
          </Field>
          <Button type="submit" variant="outline" disabled={!password} loading={busy}>
            <Shield className="size-4" /> {t('security.setupTotp')}
          </Button>
        </form>
      )}

      {!user.totp_enabled && secret && (
        <form className="mt-4 space-y-3" onSubmit={enable}>
          <p className="text-xs text-muted">{t('security.totpHint')}</p>
          <div className="flex flex-col items-center gap-3 rounded-lg border border-line bg-surface-2 p-3 sm:flex-row sm:items-start">
            <QrCode value={uri} label={t('security.totpQr')} />
            <div className="min-w-0 flex-1">
              <p className="text-[10px] font-medium uppercase tracking-wide text-muted">
                {t('security.totpSecret')}
              </p>
              <code className="mt-1 block break-all font-mono text-xs">{secret}</code>
              <Button
                type="button"
                variant="ghost"
                size="sm"
                className="mt-2"
                onClick={() => void copyText(secret).then(() => toast.success(t('common.copied')))}
              >
                <Copy className="size-4" /> {t('common.copy')}
              </Button>
            </div>
          </div>
          <Field label={t('security.totpVerify')}>
            <Input
              value={code}
              onChange={(event) => setCode(event.target.value.replace(/\D/g, '').slice(0, 6))}
              inputMode="numeric"
              autoComplete="one-time-code"
              className="text-center font-mono tracking-[0.3em]"
            />
          </Field>
          <Button type="submit" loading={busy} disabled={code.length !== 6}>
            <Check className="size-4" /> {t('security.enableTotp')}
          </Button>
        </form>
      )}

      {user.totp_enabled && (
        <div className="mt-4 space-y-3">
          <div className="flex flex-wrap items-center justify-between gap-2 rounded-lg border border-line bg-surface-2 p-3">
            <div className="flex items-center gap-2 text-sm">
              <KeyRound className="size-4 text-accent" />
              <span>
                {remaining === null
                  ? t('security.recoveryUnknown')
                  : t('security.recoveryRemaining', { count: remaining })}
              </span>
            </div>
            {remaining !== null && remaining <= 2 && (
              <Badge tone="warning">{t('security.recoveryLow')}</Badge>
            )}
          </div>
          {mode === 'idle' ? (
            <div className="flex flex-wrap gap-2">
              <Button variant="outline" onClick={() => setMode('regenerate')}>
                <RefreshCw className="size-4" /> {t('security.recoveryRegenerate')}
              </Button>
              <Button variant="danger" onClick={() => setMode('disable')}>
                {t('security.disableTotp')}
              </Button>
            </div>
          ) : (
            <form className="space-y-3" onSubmit={submitConfirmed}>
              <p className="text-xs text-muted">
                {mode === 'regenerate' ? t('security.recoveryRegenerateHint') : t('security.disableTotpHint')}
              </p>
              <Field label={t('settings.currentPassword')}>
                <Input
                  type="password"
                  value={password}
                  onChange={(event) => setPassword(event.target.value)}
                  autoComplete="current-password"
                />
              </Field>
              <Field label={t('security.disableTotpCode')}>
                <Input
                  value={code}
                  onChange={(event) => setCode(event.target.value.replace(/[^0-9a-zA-Z-]/g, '').slice(0, 11))}
                  autoComplete="one-time-code"
                  className="font-mono tracking-[0.2em]"
                />
              </Field>
              <div className="flex flex-wrap gap-2">
                <Button
                  type="submit"
                  variant={mode === 'disable' ? 'danger' : 'primary'}
                  disabled={!password || code.length < 6}
                  loading={busy}
                >
                  {mode === 'regenerate' ? t('security.recoveryRegenerate') : t('security.disableTotp')}
                </Button>
                <Button
                  type="button"
                  variant="ghost"
                  onClick={() => {
                    setMode('idle');
                    setPassword('');
                    setCode('');
                  }}
                >
                  {t('common.cancel')}
                </Button>
              </div>
            </form>
          )}
        </div>
      )}

      <RecoveryCodesDialog codes={codes} onDone={finishCodes} />
    </Card>
  );
}
