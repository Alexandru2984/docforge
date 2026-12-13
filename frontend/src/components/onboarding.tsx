import { useEffect, useState } from 'react';
import { Link } from 'react-router-dom';
import { Check, ChevronRight, X } from 'lucide-react';
import { api } from '@/lib/api';
import { useI18n } from '@/lib/i18n';
import type { ShareLink } from '@/lib/types';
import { cn } from '@/lib/utils';
import { Button, Card, Progress } from '@/components/ui';

interface Step {
  id: string;
  title: string;
  body: string;
  href: string;
  done: boolean;
}

/**
 * First-run checklist built from real account state. Completed steps are
 * remembered per user so they do not regress (for example when a share link
 * expires), and the card disappears once everything is done or dismissed.
 */
export function OnboardingChecklist({
  userId,
  documents,
  jobs,
  twoFactor,
}: {
  userId: string;
  documents: number;
  jobs: number;
  twoFactor: boolean;
}) {
  const { t } = useI18n();
  const storageKey = `docforge.onboarding.${userId}`;
  const [saved, setSaved] = useState<Record<string, boolean>>(() => {
    try {
      return JSON.parse(localStorage.getItem(storageKey) ?? '{}') as Record<string, boolean>;
    } catch {
      return {};
    }
  });
  const [shared, setShared] = useState(false);

  useEffect(() => {
    if (saved.dismissed || saved.share) return;
    api<{ shares: ShareLink[] }>('/shares')
      .then((result) => setShared(result.shares.length > 0))
      .catch(() => undefined);
  }, [saved.dismissed, saved.share]);

  const steps: Step[] = [
    { id: 'upload', title: t('onboarding.upload'), body: t('onboarding.uploadBody'), href: '/app/library?upload=1', done: documents > 0 },
    { id: 'tool', title: t('onboarding.tool'), body: t('onboarding.toolBody'), href: '/app/tools', done: jobs > 0 },
    { id: 'twoFactor', title: t('onboarding.twoFactor'), body: t('onboarding.twoFactorBody'), href: '/app/security', done: twoFactor },
    { id: 'share', title: t('onboarding.share'), body: t('onboarding.shareBody'), href: '/app/library', done: shared },
  ].map((step) => ({ ...step, done: step.done || Boolean(saved[step.id]) }));

  const newlyDone = steps.filter((step) => step.done && !saved[step.id]).map((step) => step.id).join();
  useEffect(() => {
    if (!newlyDone) return;
    const next = { ...saved };
    for (const id of newlyDone.split(',')) next[id] = true;
    localStorage.setItem(storageKey, JSON.stringify(next));
    setSaved(next);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [newlyDone]);

  const completed = steps.filter((step) => step.done).length;
  if (saved.dismissed || completed === steps.length) return null;

  const dismiss = () => {
    const next = { ...saved, dismissed: true };
    localStorage.setItem(storageKey, JSON.stringify(next));
    setSaved(next);
  };

  return (
    <Card as="section" className="p-4 sm:p-5">
      <div className="flex items-start justify-between gap-3">
        <div>
          <h2 className="font-serif text-lg font-semibold">{t('onboarding.title')}</h2>
          <p className="mt-0.5 text-xs text-muted">
            {t('onboarding.progress', { done: completed, total: steps.length })}
          </p>
        </div>
        <Button variant="ghost" size="icon" onClick={dismiss} aria-label={t('common.dismiss')}>
          <X className="size-4" />
        </Button>
      </div>
      <Progress value={(completed / steps.length) * 100} className="mt-3 h-1.5" />
      <ol className="mt-4 grid gap-2 sm:grid-cols-2">
        {steps.map((step) => (
          <li key={step.id}>
            <Link
              to={step.href}
              className={cn(
                'flex h-full items-start gap-3 rounded-lg border border-line p-3 transition-colors hover:border-accent/40 hover:bg-surface-2/50',
                step.done && 'opacity-70',
              )}
            >
              <span
                className={cn(
                  'mt-0.5 flex size-5 shrink-0 items-center justify-center rounded-full border',
                  step.done ? 'border-accent bg-accent text-accent-contrast' : 'border-line',
                )}
                aria-hidden="true"
              >
                {step.done && <Check className="size-3" />}
              </span>
              <span className="min-w-0 flex-1">
                <span className={cn('block text-sm font-medium', step.done && 'line-through')}>
                  {step.title}
                  <span className="sr-only"> — {step.done ? t('onboarding.done') : t('onboarding.todo')}</span>
                </span>
                <span className="mt-0.5 block text-xs text-muted">{step.body}</span>
              </span>
              {!step.done && <ChevronRight className="mt-0.5 size-4 shrink-0 text-muted" />}
            </Link>
          </li>
        ))}
      </ol>
    </Card>
  );
}
