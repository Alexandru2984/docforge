import { useEffect, useState } from 'react';
import { Link } from 'react-router-dom';
import {
  Check,
  Copy,
  KeyRound,
  Monitor,
  Moon,
  Plus,
  Shield,
  Sun,
  Trash2,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useAuth } from '@/lib/auth';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { useTheme } from '@/lib/theme';
import { useToast } from '@/lib/toast';
import type { User } from '@/lib/types';
import {
  Badge,
  Button,
  Card,
  Dialog,
  Field,
  Input,
  Progress,
  Select,
} from '@/components/ui';
import { formatBytes, formatDateTime, copyText } from '@/lib/utils';

interface ApiToken {
  id: string;
  name: string;
  prefix: string;
  scopes: string[];
  created_at: string;
  last_used_at: string;
}

interface Session {
  id: string;
  ip: string;
  user_agent: string;
  created_at: string;
  last_seen_at: string;
  current: boolean;
}

export function SettingsPage() {
  const { t, language, setLanguage } = useI18n();
  const { user, setUser, storageUsed, logout } = useAuth();
  const { theme, setTheme } = useTheme();
  const toast = useToast();
  const [displayName, setDisplayName] = useState(user?.display_name ?? '');
  const [savingProfile, setSavingProfile] = useState(false);
  const [currentPassword, setCurrentPassword] = useState('');
  const [newPassword, setNewPassword] = useState('');
  const [confirmPassword, setConfirmPassword] = useState('');
  const [savingPassword, setSavingPassword] = useState(false);
  const [tokens, setTokens] = useState<ApiToken[]>([]);
  const [tokenName, setTokenName] = useState('');
  const [createdToken, setCreatedToken] = useState('');
  const [tokenDialog, setTokenDialog] = useState(false);
  const [sessions, setSessions] = useState<Session[]>([]);
  const [deleteOpen, setDeleteOpen] = useState(false);
  const [deletePassword, setDeletePassword] = useState('');
  const [busy, setBusy] = useState(false);
  usePageMeta({ title: 'Settings — DocForge', noindex: true });

  const load = () => {
    api<{ tokens: ApiToken[] }>('/auth/api-tokens')
      .then((response) => setTokens(response.tokens))
      .catch(() => undefined);
    api<{ sessions: Session[] }>('/auth/sessions')
      .then((response) => setSessions(response.sessions))
      .catch(() => undefined);
  };

  useEffect(() => {
    load();
  }, []);

  useEffect(() => {
    setDisplayName(user?.display_name ?? '');
  }, [user]);

  const saveProfile = async () => {
    setSavingProfile(true);
    try {
      const response = await api<{ user: User }>('/auth/profile', {
        method: 'PATCH',
        json: { display_name: displayName },
      });
      setUser(response.user);
      toast.success(t('settings.profileSaved'));
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setSavingProfile(false);
    }
  };

  const changePassword = async () => {
    if (newPassword !== confirmPassword) {
      toast.error('Passwords do not match.');
      return;
    }
    setSavingPassword(true);
    try {
      await api('/auth/change-password', {
        method: 'POST',
        json: { current_password: currentPassword, new_password: newPassword },
      });
      setCurrentPassword('');
      setNewPassword('');
      setConfirmPassword('');
      toast.success(t('settings.passwordChanged'));
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setSavingPassword(false);
    }
  };

  const createToken = async () => {
    if (!tokenName.trim()) return;
    try {
      const response = await api<{ token: string; prefix: string }>('/auth/api-tokens', {
        method: 'POST',
        json: { name: tokenName.trim() },
      });
      setCreatedToken(response.token);
      setTokenDialog(true);
      setTokenName('');
      load();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  const deleteAccount = async () => {
    setBusy(true);
    try {
      await api('/auth/account', {
        method: 'DELETE',
        json: { password: deletePassword },
      });
      await logout();
      window.location.assign('/');
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBusy(false);
    }
  };

  if (!user) return null;
  const quota = user.storage_quota_bytes || 1;
  const usedPercent = Math.min(100, (storageUsed / quota) * 100);

  return (
    <div className="space-y-5">
      <div>
        <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
          {t('settings.title')}
        </h1>
        <p className="mt-1 text-sm text-muted">{t('settings.subtitle')}</p>
      </div>

      <div className="grid gap-5 lg:grid-cols-2">
        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('settings.profile')}</h2>
          <div className="mt-3 space-y-3">
            <Field label={t('settings.email')} hint={t('settings.emailReadonly')}>
              <Input value={user.email} readOnly disabled />
            </Field>
            <Field label={t('settings.displayName')}>
              <Input
                value={displayName}
                onChange={(event) => setDisplayName(event.target.value)}
                maxLength={80}
              />
            </Field>
            <Button onClick={() => void saveProfile()} loading={savingProfile}>
              {t('settings.saveProfile')}
            </Button>
          </div>
        </Card>

        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('settings.appearance')}</h2>
          <div className="mt-3 space-y-3">
            <Field label={t('settings.theme')}>
              <div className="grid grid-cols-3 gap-2">
                {[
                  { value: 'light' as const, icon: Sun, label: t('settings.themeLight') },
                  { value: 'dark' as const, icon: Moon, label: t('settings.themeDark') },
                  { value: 'system' as const, icon: Monitor, label: t('settings.themeSystem') },
                ].map((option) => (
                  <button
                    key={option.value}
                    type="button"
                    onClick={() => setTheme(option.value)}
                    className={
                      theme === option.value
                        ? 'flex items-center justify-center gap-1.5 rounded-lg border border-accent bg-accent/10 px-2 py-2 text-xs text-accent'
                        : 'flex items-center justify-center gap-1.5 rounded-lg border border-line px-2 py-2 text-xs text-muted hover:border-accent/40'
                    }
                  >
                    <option.icon className="size-3.5" /> {option.label}
                  </button>
                ))}
              </div>
            </Field>
            <Field label={t('settings.language')}>
              <Select value={language} onChange={(event) => setLanguage(event.target.value as 'en' | 'ro')}>
                <option value="ro">Română</option>
                <option value="en">English</option>
              </Select>
            </Field>
            <div>
              <p className="text-xs font-medium">{t('settings.storage')}</p>
              <Progress value={usedPercent} className="mt-2" />
              <p className="mt-1 text-[11px] text-muted">
                {t('settings.usedOf', {
                  used: formatBytes(storageUsed, language),
                  quota: formatBytes(quota, language),
                })}
              </p>
            </div>
          </div>
        </Card>

        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('settings.password')}</h2>
          <div className="mt-3 space-y-3">
            <Field label={t('settings.currentPassword')}>
              <Input
                type="password"
                value={currentPassword}
                onChange={(event) => setCurrentPassword(event.target.value)}
                autoComplete="current-password"
              />
            </Field>
            <div className="grid gap-3 sm:grid-cols-2">
              <Field label={t('settings.newPassword')}>
                <Input
                  type="password"
                  value={newPassword}
                  onChange={(event) => setNewPassword(event.target.value)}
                  autoComplete="new-password"
                />
              </Field>
              <Field label={t('settings.confirmNewPassword')}>
                <Input
                  type="password"
                  value={confirmPassword}
                  onChange={(event) => setConfirmPassword(event.target.value)}
                  autoComplete="new-password"
                />
              </Field>
            </div>
            <Button
              variant="outline"
              onClick={() => void changePassword()}
              loading={savingPassword}
              disabled={!currentPassword || newPassword.length < 12}
            >
              <KeyRound className="size-4" /> {t('settings.changePassword')}
            </Button>
          </div>
        </Card>

        <Card className="p-4">
          <div className="flex items-center justify-between gap-2">
            <h2 className="font-serif text-lg font-semibold">{t('settings.sessions')}</h2>
            <Link to="/app/security" className="whitespace-nowrap text-xs text-accent hover:underline">
              {t('security.title')}
            </Link>
          </div>
          <ul className="mt-3 divide-y divide-line">
            {sessions.map((session) => (
              <li key={session.id} className="flex items-center justify-between gap-2 py-2">
                <div className="min-w-0">
                  <p className="truncate text-sm">
                    {session.current ? t('settings.currentSession') : session.ip || t('common.unknown')}
                  </p>
                  <p className="truncate text-[10px] text-muted">{session.user_agent}</p>
                  <p className="text-[10px] text-muted">{formatDateTime(session.last_seen_at, language)}</p>
                </div>
                {!session.current && (
                  <Button
                    variant="ghost"
                    size="sm"
                    className="whitespace-nowrap"
                    onClick={() => {
                      void api(`/auth/sessions/${session.id}`, { method: 'DELETE' }).then(() => {
                        toast.success(t('security.sessionRevoked'));
                        load();
                      });
                    }}
                  >
                    {t('settings.revoke')}
                  </Button>
                )}
              </li>
            ))}
          </ul>
        </Card>
      </div>

      <Card className="p-4">
        <div className="flex flex-wrap items-center justify-between gap-2">
          <div>
            <h2 className="font-serif text-lg font-semibold">{t('settings.apiTokens')}</h2>
            <p className="mt-1 max-w-2xl text-xs text-muted">{t('settings.apiTokensHint')}</p>
          </div>
          <div className="flex gap-2">
            <Input
              value={tokenName}
              onChange={(event) => setTokenName(event.target.value)}
              placeholder={t('settings.tokenName')}
              className="w-40"
            />
            <Button onClick={() => void createToken()} disabled={!tokenName.trim()}>
              <Plus className="size-4" /> {t('settings.createToken')}
            </Button>
          </div>
        </div>
        {tokens.length === 0 ? (
          <p className="mt-4 text-sm text-muted">{t('settings.noTokens')}</p>
        ) : (
          <div className="mt-4 overflow-hidden rounded-lg border border-line">
            {tokens.map((token) => (
              <div key={token.id} className="flex flex-wrap items-center gap-2 border-b border-line px-3 py-2 last:border-0">
                <div className="min-w-0 flex-1">
                  <p className="truncate text-sm">{token.name}</p>
                  <p className="font-mono text-[10px] text-muted">{token.prefix}…</p>
                </div>
                <span className="text-[10px] text-muted">
                  {t('settings.lastUsed')}: {token.last_used_at ? formatDateTime(token.last_used_at, language) : t('settings.neverUsed')}
                </span>
                <Button
                  variant="ghost"
                  size="sm"
                  onClick={() => {
                    void api(`/auth/api-tokens/${token.id}`, { method: 'DELETE' }).then(() => {
                      toast.success(t('common.saved'));
                      load();
                    });
                  }}
                >
                  <Trash2 className="size-3.5" /> {t('settings.tokenRevoke')}
                </Button>
              </div>
            ))}
          </div>
        )}
      </Card>

      <Card className="border-danger/30 p-4">
        <h2 className="font-serif text-lg font-semibold text-danger">{t('settings.account')}</h2>
        <p className="mt-1 max-w-2xl text-xs leading-relaxed text-muted">
          {t('settings.deleteWarning')}
        </p>
        <Button variant="danger" className="mt-3" onClick={() => setDeleteOpen(true)}>
          <Trash2 className="size-4" /> {t('settings.deleteAccount')}
        </Button>
      </Card>

      <Dialog
        open={tokenDialog}
        onClose={() => setTokenDialog(false)}
        title={t('settings.tokenCreated')}
        description={t('settings.tokenOnce')}
        footer={
          <Button onClick={() => setTokenDialog(false)}>{t('common.close')}</Button>
        }
      >
        <div className="flex items-center gap-2">
          <code className="min-w-0 flex-1 break-all rounded-lg border border-line bg-surface-2 p-2 text-xs">
            {createdToken}
          </code>
          <Button
            variant="outline"
            size="icon"
            onClick={() => {
              void copyText(createdToken).then(() => toast.success(t('common.copied')));
            }}
            aria-label={t('common.copy')}
          >
            <Copy className="size-4" />
          </Button>
        </div>
      </Dialog>

      <Dialog
        open={deleteOpen}
        onClose={() => setDeleteOpen(false)}
        title={t('settings.deleteAccount')}
        description={t('settings.deleteWarning')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setDeleteOpen(false)}>
              {t('common.cancel')}
            </Button>
            <Button
              variant="danger"
              loading={busy}
              disabled={!deletePassword}
              onClick={() => void deleteAccount()}
            >
              {t('settings.deleteForever')}
            </Button>
          </>
        }
      >
        <Field label={t('settings.deleteConfirmPassword')}>
          <Input
            type="password"
            value={deletePassword}
            onChange={(event) => setDeletePassword(event.target.value)}
            autoComplete="current-password"
          />
        </Field>
      </Dialog>
    </div>
  );
}

export function SecurityPage() {
  const { t, language } = useI18n();
  const { user } = useAuth();
  const toast = useToast();
  const [secret, setSecret] = useState('');
  const [uri, setUri] = useState('');
  const [code, setCode] = useState('');
  const [password, setPassword] = useState('');
  const [sessions, setSessions] = useState<Session[]>([]);
  const [events, setEvents] = useState<Array<{ kind: string; ip: string; created_at: string }>>([]);
  const [busy, setBusy] = useState(false);
  usePageMeta({ title: 'Security — DocForge', noindex: true });

  const load = () => {
    api<{ sessions: Session[] }>('/auth/sessions')
      .then((response) => setSessions(response.sessions))
      .catch(() => undefined);
    api<{ events: Array<{ kind: string; ip: string; created_at: string }> }>('/auth/events')
      .then((response) => setEvents(response.events))
      .catch(() => undefined);
  };

  useEffect(() => {
    load();
  }, []);

  if (!user) return null;

  return (
    <div className="space-y-5">
      <div>
        <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
          {t('security.title')}
        </h1>
        <p className="mt-1 text-sm text-muted">{t('security.subtitle')}</p>
      </div>

      <div className="grid gap-5 lg:grid-cols-2">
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

          {!user.totp_enabled ? (
            <div className="mt-4 space-y-3">
              {!secret ? (
                <form
                  className="space-y-3"
                  onSubmit={async (event) => {
                    event.preventDefault();
                    setBusy(true);
                    try {
                      const response = await api<{ secret: string; otpauth_uri: string }>(
                        '/auth/totp/setup',
                        { method: 'POST', json: { password } },
                      );
                      setPassword('');
                      setSecret(response.secret);
                      setUri(response.otpauth_uri);
                    } catch (reason) {
                      toast.error(t('common.error'), errorMessage(t, reason));
                    } finally {
                      setBusy(false);
                    }
                  }}
                >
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
              ) : (
                <>
                  <p className="text-xs text-muted">{t('security.totpHint')}</p>
                  <div className="rounded-lg border border-line bg-surface-2 p-3">
                    <p className="text-[10px] font-medium uppercase tracking-wide text-muted">
                      {t('security.totpSecret')}
                    </p>
                    <code className="mt-1 block break-all font-mono text-xs">{secret}</code>
                    <p className="mt-2 text-[10px] text-muted">{uri}</p>
                  </div>
                  <Field label={t('security.totpVerify')}>
                    <Input
                      value={code}
                      onChange={(event) => setCode(event.target.value.replace(/\D/g, '').slice(0, 6))}
                      inputMode="numeric"
                      className="text-center font-mono tracking-[0.3em]"
                    />
                  </Field>
                  <Button
                    onClick={async () => {
                      setBusy(true);
                      try {
                        await api('/auth/totp/enable', { method: 'POST', json: { code } });
                        toast.success(t('security.totpEnabledToast'));
                        window.location.reload();
                      } catch (reason) {
                        toast.error(t('common.error'), errorMessage(t, reason));
                      } finally {
                        setBusy(false);
                      }
                    }}
                    loading={busy}
                  >
                    <Check className="size-4" /> {t('security.enableTotp')}
                  </Button>
                </>
              )}
            </div>
          ) : (
            <div className="mt-4 space-y-3">
              <p className="text-xs text-muted">{t('security.disableTotpHint')}</p>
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
                  onChange={(event) => setCode(event.target.value.replace(/\s/g, '').slice(0, 20))}
                  autoComplete="one-time-code"
                  inputMode="text"
                  className="font-mono tracking-[0.2em]"
                />
              </Field>
              <Button
                variant="danger"
                disabled={!password || code.length < 6}
                onClick={async () => {
                  setBusy(true);
                  try {
                    await api('/auth/totp/disable', {
                      method: 'POST',
                      json: { password, code },
                    });
                    toast.success(t('security.totpDisabledToast'));
                    window.location.reload();
                  } catch (reason) {
                    toast.error(t('common.error'), errorMessage(t, reason));
                  } finally {
                    setBusy(false);
                  }
                }}
                loading={busy}
              >
                {t('security.disableTotp')}
              </Button>
            </div>
          )}
        </Card>

        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('security.sessions')}</h2>
          <ul className="mt-3 divide-y divide-line">
            {sessions.map((session) => (
              <li key={session.id} className="flex items-center justify-between gap-2 py-2">
                <div className="min-w-0">
                  <p className="truncate text-sm">
                    {session.current ? t('settings.currentSession') : session.ip}
                  </p>
                  <p className="truncate text-[10px] text-muted">{session.user_agent}</p>
                  <p className="text-[10px] text-muted">{formatDateTime(session.last_seen_at, language)}</p>
                </div>
                {!session.current && (
                  <Button
                    variant="ghost"
                    size="sm"
                    onClick={() =>
                      void api(`/auth/sessions/${session.id}`, { method: 'DELETE' }).then(() => {
                        toast.success(t('security.sessionRevoked'));
                        load();
                      })
                    }
                  >
                    {t('settings.revoke')}
                  </Button>
                )}
              </li>
            ))}
          </ul>
        </Card>
      </div>

      <Card className="p-4">
        <h2 className="font-serif text-lg font-semibold">{t('security.events')}</h2>
        {events.length === 0 ? (
          <p className="mt-2 text-sm text-muted">{t('security.noEvents')}</p>
        ) : (
          <ul className="mt-3 divide-y divide-line text-sm">
            {events.map((event, index) => (
              <li key={`${event.created_at}-${index}`} className="flex items-center justify-between gap-2 py-2">
                <span>{event.kind.replaceAll('_', ' ')}</span>
                <span className="text-xs text-muted">
                  {event.ip} · {formatDateTime(event.created_at, language)}
                </span>
              </li>
            ))}
          </ul>
        )}
      </Card>
    </div>
  );
}
