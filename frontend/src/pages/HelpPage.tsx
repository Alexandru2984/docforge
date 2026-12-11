import { Link } from 'react-router-dom';
import { ArrowRight, FileText, Fingerprint, Lock, ScanText, ShieldCheck } from 'lucide-react';
import { useI18n } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { Card } from '@/components/ui';
import { absoluteUrl } from '@/lib/seo';

export function HelpPage() {
  const { t } = useI18n();
  usePageMeta({
    title: 'Help & documentation — DocForge',
    description:
      'Learn how DocForge handles PDFs, OCR, digital signatures, redaction, limits and the REST API.',
    canonical: absoluteUrl('/help'),
  });
  const sections = [
    { title: t('help.startTitle'), body: t('help.startBody'), icon: FileText },
    { title: t('help.viewerTitle'), body: t('help.viewerBody'), icon: ShieldCheck },
    { title: t('help.signaturesTitle'), body: t('help.signaturesBody'), icon: Fingerprint },
    { title: t('help.redactionTitle'), body: t('help.redactionBody'), icon: Lock },
    { title: t('help.ocrTitle'), body: t('help.ocrBody'), icon: ScanText },
  ];
  return (
    <div className="mx-auto max-w-4xl px-4 py-12 sm:px-6 lg:py-16">
      <p className="text-xs font-semibold uppercase tracking-[0.18em] text-accent">
        DocForge
      </p>
      <h1 className="mt-2 font-serif text-4xl font-semibold tracking-tight">
        {t('help.title')}
      </h1>
      <p className="mt-3 max-w-2xl text-sm leading-relaxed text-muted">
        {t('help.subtitle')}
      </p>

      <div className="mt-10 grid gap-4 sm:grid-cols-2">
        {sections.map((section) => (
          <Card key={section.title} className="p-5">
            <span className="flex size-9 items-center justify-center rounded-lg bg-accent/10 text-accent">
              <section.icon className="size-4" />
            </span>
            <h2 className="mt-3 font-serif text-lg font-semibold">{section.title}</h2>
            <p className="mt-1.5 text-sm leading-relaxed text-muted">{section.body}</p>
          </Card>
        ))}
      </div>

      <div id="limits" className="doc-prose mt-10">
        <h2>{t('help.limitsTitle')}</h2>
        <p>{t('help.limitsBody')}</p>
        <h2>{t('help.apiTitle')}</h2>
        <p>{t('help.apiBody')}</p>
        <p>
          <a href="/api/v1/openapi.yaml" className="inline-flex items-center gap-1">
            {t('help.apiLink')} <ArrowRight className="size-3.5" />
          </a>
        </p>
        <h2>{t('help.troubleshootingTitle')}</h2>
        <p>{t('help.troubleshootingBody')}</p>
        <h2>{t('help.contactTitle')}</h2>
        <p>{t('help.contactBody')}</p>
      </div>

      <div className="mt-10 rounded-xl border border-line bg-surface p-5 text-sm">
        <p className="font-medium">{t('help.contactTitle')}</p>
        <p className="mt-1 text-muted">{t('help.contactBody')}</p>
        <Link to="/privacy" className="mt-3 inline-flex items-center gap-1 text-accent">
          {t('privacy.title')} <ArrowRight className="size-3.5" />
        </Link>
      </div>
    </div>
  );
}
