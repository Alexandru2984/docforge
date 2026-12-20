import { Link } from 'react-router-dom';
import { FileQuestion } from 'lucide-react';
import { useI18n } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { localizedPublicPath } from '@/lib/publicRoutes';
import { ButtonLink } from '@/components/ui';

export function NotFoundPage() {
  const { t, language } = useI18n();
  usePageMeta({ title: `${t('page.notFound')} — DocForge`, noindex: true });
  return (
    <div className="mx-auto flex max-w-xl flex-col items-center px-4 py-24 text-center">
      <div className="flex size-14 items-center justify-center rounded-2xl border border-line bg-surface text-muted">
        <FileQuestion className="size-6" />
      </div>
      <h1 className="mt-5 font-serif text-3xl font-semibold">{t('notfound.title')}</h1>
      <p className="mt-2 text-sm text-muted">{t('notfound.body')}</p>
      <div className="mt-6 flex gap-2">
        <ButtonLink to={localizedPublicPath('/', language)}>{t('notfound.home')}</ButtonLink>
        <ButtonLink to="/app/library" variant="outline">
          {t('nav.library')}
        </ButtonLink>
      </div>
      <Link to={localizedPublicPath('/help', language)} className="mt-6 text-xs text-muted underline-offset-4 hover:underline">
        {t('nav.help')}
      </Link>
    </div>
  );
}
