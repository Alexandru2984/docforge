import { useI18n } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { Card } from '@/components/ui';
import { publicMetadata } from '@/lib/seo';

export function PrivacyPage() {
  const { t, language } = useI18n();
  usePageMeta(publicMetadata('/privacy', language));
  const sections = [
    { title: t('privacy.localTitle'), body: t('privacy.localBody') },
    { title: t('privacy.storageTitle'), body: t('privacy.storageBody') },
    { title: t('privacy.emailTitle'), body: t('privacy.emailBody') },
    { title: t('privacy.analyticsTitle'), body: t('privacy.analyticsBody') },
    { title: t('privacy.retentionTitle'), body: t('privacy.retentionBody') },
    { title: t('privacy.signaturesTitle'), body: t('privacy.signaturesBody') },
    { title: t('privacy.contactTitle'), body: t('privacy.contactBody') },
  ];
  return (
    <div className="mx-auto max-w-4xl px-4 py-12 sm:px-6 lg:py-16">
      <p className="text-xs font-semibold uppercase tracking-[0.18em] text-accent">
        DocForge
      </p>
      <h1 className="mt-2 font-serif text-4xl font-semibold tracking-tight">
        {t('privacy.title')}
      </h1>
      <p className="mt-3 max-w-2xl text-sm leading-relaxed text-muted">
        {t('privacy.subtitle')}
      </p>
      <div className="mt-10 space-y-4">
        {sections.map((section) => (
          <Card key={section.title} className="p-5">
            <h2 className="font-serif text-lg font-semibold">{section.title}</h2>
            <p className="mt-1.5 text-sm leading-relaxed text-muted">{section.body}</p>
          </Card>
        ))}
      </div>
    </div>
  );
}
