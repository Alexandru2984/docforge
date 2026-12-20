import { useEffect, useState } from 'react';
import { Link } from 'react-router-dom';
import {
  Copy,
  KeyRound,
  Monitor,
  Moon,
  Plus,
  Sun,
  Trash2,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useAuth } from '@/lib/auth';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { useTheme } from '@/lib/theme';
import { useToast } from '@/lib/toast';
import type { ShareLink, User } from '@/lib/types';
import {
  Button,
  Card,
  Checkbox,
  Dialog,
  Field,
  Input,
  Progress,
  Select,
  Switch,
} from '@/components/ui';
import { formatBytes, formatDateTime, copyText, describeUserAgent, downloadBlobUrl } from '@/lib/utils';
import { TwoFactorCard } from '@/components/two-factor';
import { ShareList } from '@/components/share-dialog';
import { jobNotificationsEnabled, notificationsSupported, setJobNotifications } from '@/lib/job-watcher';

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
  const [revokeApiTokens, setRevokeApiTokens] = useState(false);
  const [savingPassword, setSavingPassword] = useState(false);
  const [tokens, setTokens] = useState<ApiToken[]>([]);
  const [tokenName, setTokenName] = useState('');
  const [createdToken, setCreatedToken] = useState('');
  const [tokenDialog, setTokenDialog] = useState(false);
  const [sessions, setSessions] = useState<Session[]>([]);
  const [deleteOpen, setDeleteOpen] = useState(false);
  const [deletePassword, setDeletePassword] = useState('');
  const [busy, setBusy] = useState(false);
  usePageMeta({ title: `${t('page.settings')} — DocForge`, noindex: true });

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
      toast.error(t('error.passwordMismatch'));
      return;
    }
    setSavingPassword(true);
    try {
      await api('/auth/change-password', {
        method: 'POST',
        json: {
          current_password: currentPassword,
          new_password: newPassword,
          revoke_api_tokens: revokeApiTokens,
        },
      });
      setCurrentPassword('');
      setNewPassword('');
      setConfirmPassword('');
      setRevokeApiTokens(false);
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
                    aria-pressed={theme === option.value}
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
            <Checkbox
              checked={revokeApiTokens}
              onChange={setRevokeApiTokens}
              label={t('settings.revokeApiTokens')}
            />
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
                  <p className="truncate text-[10px] text-muted" title={session.user_agent}>
                    {describeUserAgent(session.user_agent)}
                  </p>
                  <p className="text-[10px] text-muted">{formatDateTime(session.last_seen_at, language)}</p>
                </div>
                {!session.current && (
                  <Button
                    variant="ghost"
                    size="sm"
                    className="whitespace-nowrap"
                    onClick={() => {
                      void api(`/auth/sessions/${session.id}`, { method: 'DELETE' })
                        .then(() => {
                          toast.success(t('security.sessionRevoked'));
                          load();
                        })
                        .catch((reason) => toast.error(t('common.error'), errorMessage(t, reason)));
                    }}
                  >
                    {t('settings.revoke')}
                  </Button>
                )}
              </li>
            ))}
          </ul>
        </Card>

        <NotificationsCard />
        <DataExportCard />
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
                    void api(`/auth/api-tokens/${token.id}`, { method: 'DELETE' })
                      .then(() => {
                        toast.success(t('common.saved'));
                        load();
                      })
                      .catch((reason) => toast.error(t('common.error'), errorMessage(t, reason)));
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
        onClose={() => {
          setTokenDialog(false);
          setCreatedToken('');
        }}
        title={t('settings.tokenCreated')}
        description={t('settings.tokenOnce')}
        footer={
          <Button
            onClick={() => {
              setTokenDialog(false);
              setCreatedToken('');
            }}
          >
            {t('common.close')}
          </Button>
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
  const [sessions, setSessions] = useState<Session[]>([]);
  const [events, setEvents] = useState<Array<{ kind: string; ip: string; created_at: string }>>([]);
  const [showAllEvents, setShowAllEvents] = useState(false);
  usePageMeta({ title: `${t('page.security')} — DocForge`, noindex: true });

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
        <TwoFactorCard user={user} />

        <SharedLinksCard />

        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('security.sessions')}</h2>
          <ul className="mt-3 divide-y divide-line">
            {sessions.map((session) => (
              <li key={session.id} className="flex items-center justify-between gap-2 py-2">
                <div className="min-w-0">
                  <p className="truncate text-sm">
                    {session.current ? t('settings.currentSession') : session.ip}
                  </p>
                  <p className="truncate text-[10px] text-muted" title={session.user_agent}>
                    {describeUserAgent(session.user_agent)}
                  </p>
                  <p className="text-[10px] text-muted">{formatDateTime(session.last_seen_at, language)}</p>
                </div>
                {!session.current && (
                  <Button
                    variant="ghost"
                    size="sm"
                    onClick={() =>
                      void api(`/auth/sessions/${session.id}`, { method: 'DELETE' })
                        .then(() => {
                          toast.success(t('security.sessionRevoked'));
                          load();
                        })
                        .catch((reason) => toast.error(t('common.error'), errorMessage(t, reason)))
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
          <>
            <ul className="mt-3 divide-y divide-line text-sm">
              {events.slice(0, showAllEvents ? events.length : 10).map((event, index) => {
                const key = `event.${event.kind}`;
                const label = t(key);
                const failed = /failed|locked/.test(event.kind);
                return (
                  <li
                    key={`${event.created_at}-${index}`}
                    className="flex flex-wrap items-center justify-between gap-x-3 gap-y-0.5 py-2"
                  >
                    <span className={failed ? 'text-danger' : undefined}>
                      {label === key ? event.kind.replaceAll('_', ' ') : label}
                    </span>
                    <span className="text-xs text-muted">
                      {event.ip} · {formatDateTime(event.created_at, language)}
                    </span>
                  </li>
                );
              })}
            </ul>
            {events.length > 10 && (
              <Button variant="ghost" size="sm" className="mt-2" onClick={() => setShowAllEvents((value) => !value)}>
                {showAllEvents ? t('common.showLess') : t('common.showMore')}
              </Button>
            )}
          </>
        )}
      </Card>
    </div>
  );
}

function SharedLinksCard() {
  const { t } = useI18n();
  const [shares, setShares] = useState<ShareLink[] | null>(null);
  const load = () => {
    api<{ shares: ShareLink[] }>('/shares')
      .then((result) => setShares(result.shares))
      .catch(() => setShares([]));
  };
  useEffect(load, []);
  return (
    <Card className="p-4">
      <h2 className="font-serif text-lg font-semibold">{t('share.manageTitle')}</h2>
      <p className="mt-1 text-xs text-muted">{t('share.manageBody')}</p>
      <div className="mt-3">
        {shares === null ? null : <ShareList shares={shares} onRevoked={load} showDocument />}
      </div>
    </Card>
  );
}

function NotificationsCard() {
  const { t } = useI18n();
  const supported = notificationsSupported();
  const [enabled, setEnabled] = useState(() => jobNotificationsEnabled());
  const [blocked, setBlocked] = useState(() => supported && Notification.permission === 'denied');

  const toggle = async (value: boolean) => {
    if (!value) {
      setJobNotifications(false);
      setEnabled(false);
      return;
    }
    const permission = await Notification.requestPermission();
    setBlocked(permission === 'denied');
    const granted = permission === 'granted';
    setJobNotifications(granted);
    setEnabled(granted);
  };

  return (
    <Card className="p-4">
      <h2 className="font-serif text-lg font-semibold">{t('notify.title')}</h2>
      <p className="mt-1 text-xs text-muted">{t('notify.body')}</p>
      <div className="mt-3">
        {supported ? (
          <Switch checked={enabled} onChange={(value) => void toggle(value)} label={t('notify.toggle')} />
        ) : (
          <p className="text-sm text-muted">{t('notify.unsupported')}</p>
        )}
        {blocked && <p className="mt-2 text-xs text-warn">{t('notify.blocked')}</p>}
      </div>
    </Card>
  );
}

function DataExportCard() {
  const { t } = useI18n();
  const toast = useToast();
  const [password, setPassword] = useState('');
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState('');

  const exportData = async () => {
    setBusy(true);
    setError('');
    try {
      const data = await api<unknown>('/auth/export', { method: 'POST', json: { password } });
      const blob = new Blob([JSON.stringify(data, null, 2)], { type: 'application/json' });
      downloadBlobUrl(blob, `docforge-account-export-${new Date().toISOString().slice(0, 10)}.json`);
      setPassword('');
      toast.success(t('export.done'));
    } catch (reason) {
      setError(errorMessage(t, reason));
    } finally {
      setBusy(false);
    }
  };

  return (
    <Card className="p-4">
      <h2 className="font-serif text-lg font-semibold">{t('export.title')}</h2>
      <p className="mt-1 text-xs text-muted">{t('export.body')}</p>
      <form
        className="mt-3 flex flex-wrap items-end gap-2"
        onSubmit={(event) => {
          event.preventDefault();
          void exportData();
        }}
      >
        <div className="min-w-48 flex-1">
          <Field label={t('settings.currentPassword')}>
            <Input
              type="password"
              autoComplete="current-password"
              value={password}
              onChange={(event) => setPassword(event.target.value)}
            />
          </Field>
        </div>
        <Button type="submit" variant="outline" disabled={busy || !password} loading={busy}>
          {t('export.button')}
        </Button>
      </form>
      {error && (
        <p role="alert" className="mt-2 text-xs text-danger">
          {error}
        </p>
      )}
    </Card>
  );
}
