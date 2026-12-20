import { useEffect, useState } from 'react';
import {
  Check,
  Copy,
  Mail,
  RefreshCw,
  Shield,
  UserPlus,
  X,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { useToast } from '@/lib/toast';
import type { AdminStats, AdminUser } from '@/lib/types';
import {
  Badge,
  Button,
  Card,
  Checkbox,
  Dialog,
  Field,
  Input,
  Select,
  Spinner,
  Tabs,
} from '@/components/ui';
import { cn, copyText, formatBytes, formatDateTime } from '@/lib/utils';

interface Invitation {
  id: string;
  email: string;
  created_at: string;
  expires_at: string;
  used: boolean;
}

interface AdminJob {
  id: string;
  owner_id: string;
  email: string;
  kind: string;
  status: string;
  progress: number;
  internal: boolean;
  error_code: string;
  created_at: string;
  started_at: string;
  finished_at: string;
}

interface AuditEntry {
  id: string;
  action: string;
  target_type: string;
  target_id: string;
  actor: string;
  ip?: string;
  detail?: Record<string, unknown> | string;
  created_at: string;
}

interface SecurityEntry {
  kind: string;
  email: string;
  ip: string;
  created_at: string;
}

export function AdminPage() {
  const { t, language } = useI18n();
  const toast = useToast();
  const [tab, setTab] = useState('overview');
  const [stats, setStats] = useState<AdminStats | null>(null);
  const [users, setUsers] = useState<AdminUser[]>([]);
  const [invitations, setInvitations] = useState<Invitation[]>([]);
  const [jobs, setJobs] = useState<AdminJob[]>([]);
  const [audit, setAudit] = useState<AuditEntry[]>([]);
  const [security, setSecurity] = useState<SecurityEntry[]>([]);
  const [settings, setSettings] = useState<Record<string, unknown>>({});
  const [loading, setLoading] = useState(true);
  const [inviteEmail, setInviteEmail] = useState('');
  const [createdLink, setCreatedLink] = useState('');
  const [linkDialog, setLinkDialog] = useState(false);
  const [includeInternal, setIncludeInternal] = useState(true);
  const [userQuery, setUserQuery] = useState('');
  const [quotaUser, setQuotaUser] = useState<AdminUser | null>(null);
  const [quotaMb, setQuotaMb] = useState(2048);
  const [confirmAction, setConfirmAction] = useState<{
    title: string;
    body: string;
    run: () => Promise<void>;
  } | null>(null);
  const [confirmBusy, setConfirmBusy] = useState(false);
  usePageMeta({ title: `${t('page.admin')} — DocForge`, noindex: true });

  const loadStats = () =>
    api<AdminStats>('/admin/stats')
      .then((response) => {
        setStats(response);
        setSettings(response.settings ?? {});
      })
      .catch((reason) => toast.error(t('common.error'), errorMessage(t, reason)));
  const loadUsers = () =>
    api<{ users: AdminUser[] }>(`/admin/users?limit=100&q=${encodeURIComponent(userQuery)}`)
      .then((response) => setUsers(response.users))
      .catch(() => undefined);
  const loadInvitations = () =>
    api<{ invitations: Invitation[] }>('/admin/invitations')
      .then((response) => setInvitations(response.invitations))
      .catch(() => undefined);
  const loadJobs = () =>
    api<{ jobs: AdminJob[] }>(`/admin/jobs?limit=100&internal=${includeInternal}`)
      .then((response) => setJobs(response.jobs))
      .catch(() => undefined);
  const loadAudit = () =>
    api<{ entries: AuditEntry[] }>('/admin/audit?limit=100')
      .then((response) => setAudit(response.entries))
      .catch(() => undefined);
  const loadSecurity = () =>
    api<{ events: SecurityEntry[] }>('/admin/security')
      .then((response) => setSecurity(response.events))
      .catch(() => undefined);

  useEffect(() => {
    Promise.all([
      loadStats(),
      loadUsers(),
      loadInvitations(),
      loadJobs(),
      loadAudit(),
      loadSecurity(),
    ]).finally(() => setLoading(false));
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  useEffect(() => {
    void loadUsers();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [userQuery]);

  useEffect(() => {
    void loadJobs();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [includeInternal]);

  const updateUser = async (user: AdminUser, payload: Record<string, unknown>) => {
    try {
      await api(`/admin/users/${user.id}`, { method: 'PATCH', json: payload });
      toast.success(t('admin.userUpdated'));
      void loadUsers();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  const createInvitation = async () => {
    if (!inviteEmail.trim()) return;
    try {
      const response = await api<{ url: string }>('/admin/invitations', {
        method: 'POST',
        json: { email: inviteEmail.trim() },
      });
      setCreatedLink(response.url);
      setLinkDialog(true);
      setInviteEmail('');
      void loadInvitations();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  const saveQuota = async () => {
    if (!quotaUser) return;
    await updateUser(quotaUser, { storage_quota_bytes: Math.round(quotaMb * 1024 * 1024) });
    setQuotaUser(null);
  };

  const resetLink = async (user: AdminUser) => {
    try {
      const response = await api<{ url: string }>(`/admin/users/${user.id}/reset-link`, {
        method: 'POST',
      });
      setCreatedLink(response.url);
      setLinkDialog(true);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  const saveSettings = async () => {
    const payload: Record<string, unknown> = {};
    const registration = String(settings.registration_mode ?? 'invite');
    payload.registration_mode = registration;
    payload.require_email_verification = Boolean(settings.require_email_verification);
    // Inputs already store bytes in `settings` state; do not multiply by MiB twice.
    for (const key of ['max_upload_bytes', 'user_quota_bytes']) {
      const raw = Number(settings[key] ?? 0);
      if (Number.isFinite(raw) && raw > 0) payload[key] = Math.round(raw);
    }
    for (const key of [
      'job_timeout_seconds',
      'max_pages',
      'max_image_pixels',
      'max_active_jobs_per_user',
      'temporary_upload_ttl_hours',
      'temporary_output_ttl_hours',
      'version_retention_count',
      'trash_retention_days',
      'max_editor_drafts',
      'max_workflows',
      'max_draft_bytes',
    ]) {
      if (settings[key] !== undefined && Number.isFinite(Number(settings[key])))
        payload[key] = Number(settings[key]);
    }
    payload.features = settings.features ?? {};
    try {
      const response = await api<Record<string, unknown>>('/admin/settings', {
        method: 'PATCH',
        json: payload,
      });
      setSettings(response);
      toast.success(t('admin.settingsSaved'));
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  if (loading) {
    return (
      <div className="flex justify-center py-20">
        <Spinner />
      </div>
    );
  }

  return (
    <div className="space-y-5">
      <div className="flex flex-wrap items-end justify-between gap-3">
        <div>
          <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
            {t('admin.title')}
          </h1>
          <p className="mt-1 text-sm text-muted">{t('admin.subtitle')}</p>
        </div>
        <Button variant="outline" onClick={() => { void loadStats(); void loadUsers(); void loadJobs(); }}>
          <RefreshCw className="size-4" /> {t('common.refresh')}
        </Button>
      </div>

      <Tabs
        value={tab}
        onChange={setTab}
        tabs={[
          { value: 'overview', label: t('admin.overview') },
          { value: 'users', label: t('admin.users'), count: stats?.users.total },
          { value: 'invitations', label: t('admin.invitations') },
          { value: 'jobs', label: t('admin.jobs') },
          { value: 'settings', label: t('admin.settingsTab') },
          { value: 'audit', label: t('admin.audit') },
          { value: 'security', label: t('admin.security') },
        ]}
      />

      {tab === 'overview' && stats && (
        <div className="space-y-4">
          <div className="grid grid-cols-2 gap-3 lg:grid-cols-4">
            <AdminStat label={t('admin.userCount')} value={String(stats.users.total)} hint={`${stats.users.active} ${t('common.active')}`} />
            <AdminStat label={t('admin.documentCount')} value={String(stats.documents.count)} hint={formatBytes(stats.documents.bytes, language)} />
            <AdminStat label={t('admin.jobsRunning')} value={String(stats.queue.running ?? 0)} hint={`${stats.queue.queued ?? 0} ${t('admin.jobsQueued')}`} />
            <AdminStat label={t('admin.emailStatus')} value={stats.email.configured ? t('admin.emailConfigured') : t('admin.emailNotConfigured')} hint={`${stats.email.pending ?? 0} ${t('admin.emailPending')}`} />
            <AdminStat
              label={t('admin.backupStatus')}
              value={
                !stats.backup?.available
                  ? t('admin.backupUnavailable')
                  : stats.backup.status === 'success'
                    ? t('admin.backupSuccess')
                    : stats.backup.status === 'local_only'
                      ? t('admin.backupLocalOnly')
                      : t('admin.backupFailed')
              }
              hint={
                stats.backup?.finished_at
                  ? `${stats.backup.offsite === 'uploaded' ? t('admin.backupOffsite') : t('admin.backupLocal')} · ${formatDateTime(stats.backup.finished_at, language)}`
                  : stats.backup?.message
              }
            />
          </div>
          <div className="grid gap-4 lg:grid-cols-2">
            <Card className="p-4">
              <h2 className="font-serif text-lg font-semibold">{t('admin.features')}</h2>
              <ul className="mt-3 grid grid-cols-2 gap-2 text-sm">
                {Object.entries(stats.features ?? {}).map(([name, enabled]) => (
                  <li key={name} className="flex items-center gap-2">
                    <span className={cn('size-2 rounded-full', enabled ? 'bg-accent' : 'bg-line')} />
                    {name}
                    <Badge tone={enabled ? 'success' : 'neutral'}>{enabled ? t('common.enabled') : t('common.disabled')}</Badge>
                  </li>
                ))}
              </ul>
            </Card>
            <Card className="p-4">
              <h2 className="font-serif text-lg font-semibold">{t('admin.emailStatus')}</h2>
              <p className="mt-2 text-sm text-muted">{t('admin.emailConfiguredHint')}</p>
              <div className="mt-3 grid grid-cols-3 gap-2 text-center text-xs">
                <div className="rounded-lg border border-line p-2">
                  <p className="font-serif text-xl">{String(stats.email.pending ?? 0)}</p>
                  <p className="text-muted">{t('admin.emailPending')}</p>
                </div>
                <div className="rounded-lg border border-line p-2">
                  <p className="font-serif text-xl">{String(stats.email.sent_24h ?? 0)}</p>
                  <p className="text-muted">24h</p>
                </div>
                <div className="rounded-lg border border-line p-2">
                  <p className="font-serif text-xl">{String(stats.email.failed ?? 0)}</p>
                  <p className="text-muted">{t('common.failed')}</p>
                </div>
              </div>
              <p className="mt-3 text-[11px] text-muted">DocForge {stats.version}</p>
            </Card>
          </div>
        </div>
      )}

      {tab === 'users' && (
        <Card className="overflow-hidden">
          <div className="flex flex-wrap items-center gap-2 border-b border-line p-3">
            <Input
              value={userQuery}
              onChange={(event) => setUserQuery(event.target.value)}
              placeholder={t('common.search')}
              className="max-w-xs"
            />
            <span className="text-xs text-muted">{users.length}</span>
          </div>
          <div className="overflow-x-auto">
            <table className="w-full min-w-[760px] text-left text-sm">
              <thead className="border-b border-line bg-surface-2/50 text-[10px] uppercase tracking-wide text-muted">
                <tr>
                  <th className="px-3 py-2">{t('admin.colEmail')}</th>
                  <th className="px-3 py-2">{t('admin.colRole')}</th>
                  <th className="px-3 py-2">{t('admin.colStatus')}</th>
                  <th className="px-3 py-2">{t('admin.colQuota')}</th>
                  <th className="px-3 py-2">{t('admin.colDocuments')}</th>
                  <th className="px-3 py-2">{t('admin.colLastLogin')}</th>
                  <th className="px-3 py-2 text-right">{t('common.actions')}</th>
                </tr>
              </thead>
              <tbody>
                {users.map((user) => (
                  <tr key={user.id} className="border-b border-line last:border-0">
                    <td className="px-3 py-2">
                      <p className="font-medium">{user.display_name || user.email}</p>
                      <p className="text-[10px] text-muted">{user.email}</p>
                      {user.totp_enabled && <Badge tone="success">2FA</Badge>}
                    </td>
                    <td className="px-3 py-2">
                      <Badge tone={user.role === 'admin' ? 'info' : 'neutral'}>
                        {user.role === 'admin' ? t('admin.roleAdmin') : t('admin.roleUser')}
                      </Badge>
                    </td>
                    <td className="px-3 py-2">
                      <Badge tone={user.status === 'active' ? 'success' : 'danger'}>
                        {user.status}
                      </Badge>
                      {!user.email_verified && <Badge tone="warning">unverified</Badge>}
                    </td>
                    <td className="px-3 py-2 text-xs">
                      <button
                        type="button"
                        className="rounded px-1 py-0.5 text-left hover:bg-surface-2"
                        onClick={() => {
                          setQuotaUser(user);
                          setQuotaMb(Math.round(user.storage_quota_bytes / (1024 * 1024)));
                        }}
                        title={t('admin.colQuota')}
                      >
                        {formatBytes(user.storage_used, language)} / {formatBytes(user.storage_quota_bytes, language)}
                      </button>
                    </td>
                    <td className="px-3 py-2 text-xs">{user.document_count}</td>
                    <td className="px-3 py-2 text-xs text-muted">
                      {user.last_login_at ? formatDateTime(user.last_login_at, language) : '—'}
                    </td>
                    <td className="px-3 py-2">
                      <div className="flex flex-wrap justify-end gap-1">
                        {!user.email_verified && (
                          <Button
                            variant="ghost"
                            size="sm"
                            aria-label={t('admin.verifyEmail')}
                            title={t('admin.verifyEmail')}
                            onClick={async () => {
                              try {
                                await api(`/admin/users/${user.id}/verify-email`, { method: 'POST' });
                                toast.success(t('admin.userUpdated'));
                                void loadUsers();
                              } catch (reason) {
                                toast.error(t('common.error'), errorMessage(t, reason));
                              }
                            }}
                          >
                            <Check className="size-3.5" />
                          </Button>
                        )}
                        <Button
                          variant="ghost"
                          size="sm"
                          onClick={() => void resetLink(user)}
                          aria-label={t('admin.resetLink')}
                          title={t('admin.resetLink')}
                        >
                          <Mail className="size-3.5" />
                        </Button>
                        <Button
                          variant="ghost"
                          size="sm"
                          aria-label={t('admin.colRole')}
                          title={t('admin.colRole')}
                          onClick={() => {
                            const nextRole = user.role === 'admin' ? 'user' : 'admin';
                            setConfirmAction({
                              title: t('admin.colRole'),
                              body: `${user.email} → ${nextRole === 'admin' ? t('admin.roleAdmin') : t('admin.roleUser')}`,
                              run: () => updateUser(user, { role: nextRole }),
                            });
                          }}
                        >
                          <Shield className="size-3.5" />
                        </Button>
                        <Button
                          variant="ghost"
                          size="sm"
                          aria-label={user.status === 'active' ? t('admin.disableUser') : t('admin.enableUser')}
                          title={user.status === 'active' ? t('admin.disableUser') : t('admin.enableUser')}
                          onClick={() => {
                            const nextStatus = user.status === 'active' ? 'disabled' : 'active';
                            setConfirmAction({
                              title: user.status === 'active' ? t('admin.disableUser') : t('admin.enableUser'),
                              body: user.email,
                              run: () => updateUser(user, { status: nextStatus }),
                            });
                          }}
                        >
                          {user.status === 'active' ? <X className="size-3.5" /> : <Check className="size-3.5" />}
                        </Button>
                      </div>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
          {users.length === 0 && <p className="p-6 text-center text-sm text-muted">{t('admin.noUsers')}</p>}
        </Card>
      )}

      {tab === 'invitations' && (
        <div className="space-y-4">
          <Card className="p-4">
            <h2 className="font-serif text-lg font-semibold">{t('admin.createInvite')}</h2>
            <div className="mt-3 flex flex-wrap gap-2">
              <Input
                type="email"
                value={inviteEmail}
                onChange={(event) => setInviteEmail(event.target.value)}
                placeholder={t('admin.inviteEmail')}
                className="max-w-sm"
              />
              <Button onClick={() => void createInvitation()} disabled={!inviteEmail.trim()}>
                <UserPlus className="size-4" /> {t('admin.createInvite')}
              </Button>
            </div>
            <p className="mt-2 text-[11px] text-muted">{t('admin.emailConfiguredHint')}</p>
          </Card>
          <Card className="overflow-hidden">
            {invitations.length === 0 ? (
              <p className="p-6 text-center text-sm text-muted">{t('admin.noInvitations')}</p>
            ) : (
              invitations.map((invitation) => (
                <div key={invitation.id} className="flex flex-wrap items-center gap-2 border-b border-line px-3 py-2 last:border-0">
                  <span className="min-w-0 flex-1 truncate text-sm">{invitation.email}</span>
                  <Badge tone={invitation.used ? 'success' : 'warning'}>
                    {invitation.used ? t('admin.inviteUsed') : t('admin.invitePending')}
                  </Badge>
                  <span className="text-[10px] text-muted">
                    {t('admin.inviteExpires')}: {formatDateTime(invitation.expires_at, language)}
                  </span>
                  {!invitation.used && (
                    <Button
                      variant="ghost"
                      size="sm"
                      onClick={() => {
                        void api(`/admin/invitations/${invitation.id}`, { method: 'DELETE' })
                          .then(() => {
                            toast.success(t('common.saved'));
                            void loadInvitations();
                          })
                          .catch((reason) => toast.error(t('common.error'), errorMessage(t, reason)));
                      }}
                    >
                      <X className="size-3.5" />
                    </Button>
                  )}
                </div>
              ))
            )}
          </Card>
        </div>
      )}

      {tab === 'jobs' && (
        <Card className="overflow-hidden">
          <div className="flex items-center justify-between border-b border-line p-3">
            <h2 className="font-serif text-lg font-semibold">{t('admin.jobsTitle')}</h2>
            <label className="flex items-center gap-2 text-xs text-muted">
              <input
                type="checkbox"
                checked={includeInternal}
                onChange={(event) => setIncludeInternal(event.target.checked)}
                className="size-4 accent-[var(--accent)]"
              />
              {t('admin.internalJobs')}
            </label>
          </div>
          <div className="overflow-x-auto">
            <table className="w-full min-w-[700px] text-left text-sm">
              <thead className="border-b border-line bg-surface-2/50 text-[10px] uppercase tracking-wide text-muted">
                <tr>
                  <th className="px-3 py-2">{t('common.name')}</th>
                  <th className="px-3 py-2">{t('common.status')}</th>
                  <th className="px-3 py-2">{t('common.date')}</th>
                  <th className="px-3 py-2">Progress</th>
                  <th className="px-3 py-2" />
                </tr>
              </thead>
              <tbody>
                {jobs.map((job) => (
                  <tr key={job.id} className="border-b border-line last:border-0">
                    <td className="px-3 py-2">
                      <p className="font-medium">{job.kind}</p>
                      <p className="text-[10px] text-muted">{job.email}</p>
                    </td>
                    <td className="px-3 py-2">
                      <Badge tone={job.status === 'failed' ? 'danger' : job.status === 'running' ? 'info' : 'neutral'}>
                        {job.status}
                      </Badge>
                    </td>
                    <td className="px-3 py-2 text-xs text-muted">{formatDateTime(job.created_at, language)}</td>
                    <td className="px-3 py-2 text-xs">{job.progress}%</td>
                    <td className="px-3 py-2 text-right">
                      {['queued', 'running'].includes(job.status) && (
                        <Button
                          variant="ghost"
                          size="sm"
                          onClick={() => {
                            void api(`/admin/jobs/${job.id}/cancel`, { method: 'POST' })
                              .then(() => {
                                toast.success(t('admin.jobCanceled'));
                                void loadJobs();
                              })
                              .catch((reason) => toast.error(t('common.error'), errorMessage(t, reason)));
                          }}
                        >
                          {t('admin.cancelJob')}
                        </Button>
                      )}
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </Card>
      )}

      {tab === 'settings' && (
        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('admin.settingsTitle')}</h2>
          <p className="mt-1 text-xs text-muted">{t('admin.settingsHint')}</p>
          <div className="mt-4 grid gap-4 sm:grid-cols-2">
            <Field label={t('admin.registrationMode')}>
              <Select
                value={String(settings.registration_mode ?? 'invite')}
                onChange={(event) => setSettings({ ...settings, registration_mode: event.target.value })}
              >
                <option value="open">{t('admin.regOpen')}</option>
                <option value="invite">{t('admin.regInvite')}</option>
                <option value="closed">{t('admin.regClosed')}</option>
              </Select>
            </Field>
            <div className="pt-6">
              <Checkbox
                checked={Boolean(settings.require_email_verification)}
                onChange={(checked) => setSettings({ ...settings, require_email_verification: checked })}
                label={t('admin.requireVerification')}
              />
            </div>
            <Field label={t('admin.maxUpload')}>
              <Input
                type="number"
                value={Math.round(Number(settings.max_upload_bytes ?? 0) / (1024 * 1024))}
                onChange={(event) =>
                  setSettings({ ...settings, max_upload_bytes: Number(event.target.value) * 1024 * 1024 })
                }
              />
            </Field>
            <Field label={t('admin.userQuota')}>
              <Input
                type="number"
                value={Math.round(Number(settings.user_quota_bytes ?? 0) / (1024 * 1024))}
                onChange={(event) =>
                  setSettings({ ...settings, user_quota_bytes: Number(event.target.value) * 1024 * 1024 })
                }
              />
            </Field>
            <Field label={t('admin.jobTimeout')}>
              <Input
                type="number"
                value={Number(settings.job_timeout_seconds ?? 300)}
                onChange={(event) => setSettings({ ...settings, job_timeout_seconds: Number(event.target.value) })}
              />
            </Field>
            <Field label={t('admin.maxPages')}>
              <Input
                type="number"
                value={Number(settings.max_pages ?? 2000)}
                onChange={(event) => setSettings({ ...settings, max_pages: Number(event.target.value) })}
              />
            </Field>
            <Field label={t('admin.maxImagePixels')}>
              <Input
                type="number"
                value={Number(settings.max_image_pixels ?? 50000000)}
                onChange={(event) => setSettings({ ...settings, max_image_pixels: Number(event.target.value) })}
              />
            </Field>
            <Field label={t('admin.activeJobs')}>
              <Input
                type="number"
                value={Number(settings.max_active_jobs_per_user ?? 3)}
                onChange={(event) =>
                  setSettings({ ...settings, max_active_jobs_per_user: Number(event.target.value) })
                }
              />
            </Field>
            <Field label={t('admin.versionRetention')}>
              <Input
                type="number"
                value={Number(settings.version_retention_count ?? 50)}
                onChange={(event) =>
                  setSettings({ ...settings, version_retention_count: Number(event.target.value) })
                }
              />
            </Field>
            <Field label={t('admin.uploadTtl')}>
              <Input
                type="number"
                value={Number(settings.temporary_upload_ttl_hours ?? 24)}
                onChange={(event) =>
                  setSettings({ ...settings, temporary_upload_ttl_hours: Number(event.target.value) })
                }
              />
            </Field>
            <Field label={t('admin.outputTtl')}>
              <Input
                type="number"
                value={Number(settings.temporary_output_ttl_hours ?? 168)}
                onChange={(event) =>
                  setSettings({ ...settings, temporary_output_ttl_hours: Number(event.target.value) })
                }
              />
            </Field>
            <Field label={t('admin.trashRetention')}>
              <Input
                type="number"
                min={1}
                max={365}
                value={Number(settings.trash_retention_days ?? 30)}
                onChange={(event) =>
                  setSettings({ ...settings, trash_retention_days: Number(event.target.value) })
                }
              />
            </Field>
            <Field label={t('admin.maxDrafts')}>
              <Input
                type="number"
                min={1}
                max={1000}
                value={Number(settings.max_editor_drafts ?? 50)}
                onChange={(event) =>
                  setSettings({ ...settings, max_editor_drafts: Number(event.target.value) })
                }
              />
            </Field>
            <Field label={t('admin.maxWorkflows')}>
              <Input
                type="number"
                min={1}
                max={500}
                value={Number(settings.max_workflows ?? 50)}
                onChange={(event) =>
                  setSettings({ ...settings, max_workflows: Number(event.target.value) })
                }
              />
            </Field>
            <Field label={t('admin.maxDraftMb')}>
              <Input
                type="number"
                min={1}
                max={50}
                value={Math.max(1, Math.round(Number(settings.max_draft_bytes ?? 5 * 1024 * 1024) / (1024 * 1024)))}
                onChange={(event) =>
                  setSettings({ ...settings, max_draft_bytes: Number(event.target.value) * 1024 * 1024 })
                }
              />
            </Field>
          </div>
          <div className="mt-4">
            <p className="text-sm font-medium">{t('admin.features')}</p>
            <div className="mt-2 grid gap-2 sm:grid-cols-2">
              {['ocr', 'office_convert', 'redaction', 'encryption', 'editor', 'comparison', 'signatures', 'sharing'].map((feature) => (
                <Checkbox
                  key={feature}
                  checked={Boolean((settings.features as Record<string, boolean> | undefined)?.[feature] ?? true)}
                  onChange={(checked) =>
                    setSettings({
                      ...settings,
                      features: {
                        ...((settings.features as Record<string, boolean>) ?? {}),
                        [feature]: checked,
                      },
                    })
                  }
                  label={feature.replaceAll('_', ' ')}
                />
              ))}
            </div>
          </div>
          <Button className="mt-4" onClick={() => void saveSettings()}>
            {t('admin.saveSettings')}
          </Button>
        </Card>
      )}

      {tab === 'audit' && (
        <Card className="overflow-hidden">
          {audit.length === 0 ? (
            <p className="p-6 text-center text-sm text-muted">{t('admin.auditEmpty')}</p>
          ) : (
            audit.map((entry) => {
              const detailText =
                entry.detail && typeof entry.detail === 'object'
                  ? Object.entries(entry.detail)
                      .map(([k, v]) => `${k}=${String(v)}`)
                      .join(' · ')
                  : entry.detail
                    ? String(entry.detail)
                    : '';
              return (
                <div key={entry.id} className="flex flex-wrap items-center gap-2 border-b border-line px-3 py-2 text-xs last:border-0">
                  <span className="font-medium">{entry.action}</span>
                  <span className="text-muted">{entry.actor}</span>
                  <span className="text-muted">
                    {entry.target_type} {entry.target_id}
                  </span>
                  {entry.ip && <span className="font-mono text-[10px] text-muted">{entry.ip}</span>}
                  {detailText && (
                    <span className="max-w-md truncate font-mono text-[10px] text-muted" title={detailText}>
                      {detailText}
                    </span>
                  )}
                  <span className="ml-auto text-muted">{formatDateTime(entry.created_at, language)}</span>
                </div>
              );
            })
          )}
        </Card>
      )}

      {tab === 'security' && (
        <Card className="overflow-hidden">
          {security.length === 0 ? (
            <p className="p-6 text-center text-sm text-muted">{t('admin.securityEmpty')}</p>
          ) : (
            security.map((entry, index) => (
              <div key={`${entry.created_at}-${index}`} className="flex flex-wrap items-center gap-2 border-b border-line px-3 py-2 text-xs last:border-0">
                <span className="font-medium">{entry.kind.replaceAll('_', ' ')}</span>
                <span className="text-muted">{entry.email}</span>
                <span className="text-muted">{entry.ip}</span>
                <span className="ml-auto text-muted">{formatDateTime(entry.created_at, language)}</span>
              </div>
            ))
          )}
        </Card>
      )}

      <Dialog
        open={Boolean(quotaUser)}
        onClose={() => setQuotaUser(null)}
        title={t('admin.colQuota')}
        description={quotaUser?.email}
        footer={
          <>
            <Button variant="ghost" onClick={() => setQuotaUser(null)}>
              {t('common.cancel')}
            </Button>
            <Button onClick={() => void saveQuota()}>{t('common.save')}</Button>
          </>
        }
      >
        <Field label={`${t('admin.userQuota')} (MB)`}>
          <Input
            type="number"
            min={10}
            max={102400}
            value={quotaMb}
            onChange={(event) => setQuotaMb(Number(event.target.value))}
            autoFocus
          />
        </Field>
      </Dialog>

      <Dialog
        open={Boolean(confirmAction)}
        onClose={() => !confirmBusy && setConfirmAction(null)}
        title={confirmAction?.title ?? ''}
        description={confirmAction?.body}
        size="sm"
        footer={
          <>
            <Button variant="ghost" onClick={() => setConfirmAction(null)} disabled={confirmBusy}>
              {t('common.cancel')}
            </Button>
            <Button
              variant="danger"
              loading={confirmBusy}
              onClick={async () => {
                if (!confirmAction) return;
                setConfirmBusy(true);
                try {
                  await confirmAction.run();
                } finally {
                  setConfirmBusy(false);
                  setConfirmAction(null);
                }
              }}
            >
              {t('common.confirm')}
            </Button>
          </>
        }
      >
        <p className="text-sm text-muted">{confirmAction?.body}</p>
      </Dialog>

      <Dialog
        open={linkDialog}
        onClose={() => { setLinkDialog(false); setCreatedLink(''); }}
        title={t('admin.resetLinkCreated')}
        description={t('admin.resetLinkOnce')}
        footer={<Button onClick={() => { setLinkDialog(false); setCreatedLink(''); }}>{t('common.close')}</Button>}
      >
        <div className="flex items-center gap-2">
          <code className="min-w-0 flex-1 break-all rounded-lg border border-line bg-surface-2 p-2 text-xs">
            {createdLink}
          </code>
          <Button
            variant="outline"
            size="icon"
            onClick={() => void copyText(createdLink).then(() => toast.success(t('common.copied')))}
            aria-label={t('common.copy')}
          >
            <Copy className="size-4" />
          </Button>
        </div>
      </Dialog>
    </div>
  );
}

function AdminStat({ label, value, hint }: { label: string; value: string; hint?: string }) {
  return (
    <Card className="p-3 sm:p-4">
      <p className="truncate text-xs font-medium text-muted">{label}</p>
      <p className="mt-1 break-words font-serif text-lg font-semibold leading-tight tracking-tight sm:text-2xl">{value}</p>
      {hint && <p className="mt-1 line-clamp-2 text-[11px] text-muted">{hint}</p>}
    </Card>
  );
}
