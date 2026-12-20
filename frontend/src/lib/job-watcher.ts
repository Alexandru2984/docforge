import { useEffect, useRef } from 'react';
import { useLocation, useNavigate } from 'react-router-dom';
import { api } from '@/lib/api';
import { useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import { toolByKind } from '@/lib/tools';
import type { Job, JobListResponse } from '@/lib/types';
import { safeStorageGet, safeStorageRemove, safeStorageSet } from '@/lib/utils';

const NOTIFY_KEY = 'docforge.notifyJobs';
const ACTIVE = new Set<Job['status']>(['queued', 'running']);

export function notificationsSupported(): boolean {
  return typeof window !== 'undefined' && 'Notification' in window;
}

export function jobNotificationsEnabled(): boolean {
  return (
    notificationsSupported() &&
    safeStorageGet('local', NOTIFY_KEY) === '1' &&
    Notification.permission === 'granted'
  );
}

export function setJobNotifications(enabled: boolean): void {
  if (enabled) safeStorageSet('local', NOTIFY_KEY, '1');
  else safeStorageRemove('local', NOTIFY_KEY);
}

const BADGE = /^\(\d+\) /;

/**
 * Watches the account's jobs while any are active and announces the ones that
 * finish: an in-app toast when the tab is visible, otherwise a title badge
 * and, if enabled, a system notification. Polling only runs while jobs are
 * queued or running; navigation triggers a fresh check.
 */
export function useJobWatcher(): void {
  const { t } = useI18n();
  const toast = useToast();
  const navigate = useNavigate();
  const location = useLocation();
  const known = useRef(new Map<string, Job['status']>());
  const unseen = useRef(0);
  const pathname = useRef(location.pathname);
  pathname.current = location.pathname;

  useEffect(() => {
    const onVisible = () => {
      if (document.hidden || !unseen.current) return;
      unseen.current = 0;
      document.title = document.title.replace(BADGE, '');
    };
    document.addEventListener('visibilitychange', onVisible);
    return () => document.removeEventListener('visibilitychange', onVisible);
  }, []);

  useEffect(() => {
    let cancelled = false;
    let timer = 0;

    const announce = (job: Job) => {
      const tool = toolByKind(job.kind);
      const name = tool ? t(tool.titleKey) : job.kind;
      const key =
        job.status === 'succeeded' ? 'notify.jobDone' : job.status === 'failed' ? 'notify.jobFailed' : 'notify.jobCanceled';
      const title = t(key, { tool: name });
      if (document.hidden) {
        unseen.current += 1;
        document.title = `(${unseen.current}) ${document.title.replace(BADGE, '')}`;
        if (jobNotificationsEnabled()) {
          try {
            const notification = new Notification(title, { body: t('notify.open'), tag: job.id });
            notification.onclick = () => {
              window.focus();
              navigate(`/app/jobs/${job.id}`);
              notification.close();
            };
          } catch {
            // Notification constructor can fail on platforms requiring ServiceWorker.
          }
        }
      } else if (pathname.current !== `/app/jobs/${job.id}`) {
        if (job.status === 'succeeded') toast.success(title, t('notify.open'));
        else toast.error(title, job.error || undefined);
      }
    };

    const poll = async () => {
      let jobs: Job[];
      try {
        jobs = (await api<JobListResponse>('/jobs?limit=20')).jobs;
      } catch {
        return;
      }
      if (cancelled) return;
      let active = false;
      for (const job of jobs) {
        const previous = known.current.get(job.id);
        known.current.set(job.id, job.status);
        if (ACTIVE.has(job.status)) active = true;
        else if (previous && ACTIVE.has(previous)) announce(job);
      }
      if (known.current.size > 200) {
        const current = new Set(jobs.map((job) => job.id));
        for (const id of known.current.keys()) if (!current.has(id)) known.current.delete(id);
      }
      if (active) timer = window.setTimeout(poll, document.hidden ? 8000 : 3000);
    };

    void poll();
    return () => {
      cancelled = true;
      window.clearTimeout(timer);
    };
  }, [location.pathname, navigate, t, toast]);
}
