import { lazy, Suspense } from 'react';
import { Link } from 'react-router-dom';
import {
  ArrowRight,
  Check,
  FileSearch,
  Fingerprint,
  Lock,
  ScanText,
  ShieldCheck,
  Sparkles,
  Upload,
  Wand2,
} from 'lucide-react';
import { useAuth } from '@/lib/auth';
import { useI18n } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { popularTools, toolByKind } from '@/lib/tools';
import { publicMetadata, SITE_ORIGIN, toolPath, toolSeoByKind } from '@/lib/seo';
import { localizedPublicPath } from '@/lib/publicRoutes';
import { ButtonLink } from '@/components/ui';

const HeroInspector = lazy(() => import('@/components/hero-inspector'));

export function LandingPage() {
  const { t, language } = useI18n();
  const { user } = useAuth();
  usePageMeta({
    ...publicMetadata('/', language),
    jsonLd: [
      {
        '@context': 'https://schema.org',
        '@type': 'WebSite',
        name: 'DocForge',
        url: SITE_ORIGIN,
      },
      {
        '@context': 'https://schema.org',
        '@type': 'Organization',
        name: 'DocForge',
        url: SITE_ORIGIN,
        logo: `${SITE_ORIGIN}/favicon.svg`,
      },
      {
        '@context': 'https://schema.org',
        '@type': 'SoftwareApplication',
        name: 'DocForge',
        url: SITE_ORIGIN,
        applicationCategory: 'BusinessApplication',
        operatingSystem: 'Web',
        inLanguage: language,
        isAccessibleForFree: true,
        offers: { '@type': 'Offer', price: '0', priceCurrency: 'EUR' },
      },
    ],
  });

  const primary = user ? '/app' : '/register';
  const secondary = user ? '/app/tools' : localizedPublicPath('/tools', language);

  return (
    <div>
      <section className="relative overflow-hidden">
        <div
          className="pointer-events-none absolute inset-0 opacity-[0.55]"
          aria-hidden="true"
          style={{
            backgroundImage:
              'radial-gradient(circle at 18% 20%, color-mix(in srgb, var(--accent) 10%, transparent), transparent 42%), radial-gradient(circle at 82% 0%, color-mix(in srgb, #b45309 9%, transparent), transparent 38%)',
          }}
        />
        <div className="relative mx-auto grid max-w-6xl items-center gap-12 px-4 pb-20 pt-16 sm:px-6 lg:grid-cols-[1.05fr_0.95fr] lg:pb-28 lg:pt-24">
          <div className="animate-rise">
            <p className="inline-flex items-center gap-2 rounded-full border border-accent/25 bg-accent/5 px-3 py-1 text-xs font-medium text-accent">
              <ShieldCheck className="size-3.5" />
              {t('landing.badge')}
            </p>
            <h1 className="mt-5 max-w-2xl font-serif text-4xl font-semibold leading-[1.05] tracking-[-0.035em] text-balance sm:text-5xl lg:text-6xl">
              {t('landing.title')}
            </h1>
            <p className="mt-5 max-w-xl text-base leading-relaxed text-muted sm:text-lg">
              {t('landing.subtitle')}
            </p>
            <div className="mt-8 flex flex-wrap items-center gap-3">
              <ButtonLink to={primary} size="lg" className="gap-2">
                {t('landing.ctaPrimary')}
                <ArrowRight className="size-4" />
              </ButtonLink>
              <ButtonLink to={secondary} size="lg" variant="outline">
                {t('landing.ctaSecondary')}
              </ButtonLink>
            </div>
            <ul className="mt-8 flex flex-wrap gap-x-5 gap-y-2 text-xs text-muted">
              {[t('landing.trust1'), t('landing.trust2'), t('landing.trust3')].map(
                (item) => (
                  <li key={item} className="inline-flex items-center gap-1.5">
                    <Check className="size-3.5 text-accent" />
                    {item}
                  </li>
                ),
              )}
            </ul>
            <div className="mt-6 max-w-xl">
              <Suspense fallback={null}>
                <HeroInspector />
              </Suspense>
            </div>
          </div>

          <div className="relative mx-auto w-full max-w-md animate-rise lg:max-w-none">
            <div className="absolute -inset-4 rounded-[2rem] bg-gradient-to-br from-accent/10 via-transparent to-warn/10 blur-2xl" />
            <div className="relative rotate-[-1.2deg] rounded-2xl border border-line bg-surface p-3 shadow-2xl">
              <div className="flex items-center gap-3 border-b border-line px-2 pb-3">
                <div className="flex items-center gap-1.5">
                  <span className="size-2.5 rounded-full bg-danger/50" />
                  <span className="size-2.5 rounded-full bg-warn/50" />
                  <span className="size-2.5 rounded-full bg-accent/50" />
                </div>
                <span className="text-[10px] font-medium uppercase tracking-wider text-muted">
                  DocForge · viewer
                </span>
              </div>
              <div className="mt-3 grid grid-cols-[64px_1fr] gap-3">
                <div className="space-y-2">
                  {[0, 1, 2, 3].map((index) => (
                    <div
                      key={index}
                      className={
                        index === 0
                          ? 'aspect-[3/4] rounded border-2 border-accent bg-accent/5'
                          : 'aspect-[3/4] rounded border border-line bg-surface-2/50'
                      }
                    >
                      <div className="m-1.5 space-y-1">
                        <div className="h-1 rounded bg-line" />
                        <div className="h-1 w-2/3 rounded bg-line" />
                      </div>
                    </div>
                  ))}
                </div>
                <div className="rounded-lg border border-line bg-white p-4 shadow-inner dark:bg-[#211d1a]">
                  <p className="font-serif text-sm font-semibold text-stone-900 dark:text-stone-100">
                    {t('landing.mockDocument')}
                  </p>
                  <p className="mt-1 text-[10px] text-stone-500">
                    {t('landing.mockMeta')}
                  </p>
                  <div className="mt-3 space-y-1.5">
                    <div className="h-1.5 w-full rounded bg-stone-200 dark:bg-stone-700" />
                    <div className="h-1.5 w-11/12 rounded bg-stone-200 dark:bg-stone-700" />
                    <div className="h-1.5 w-4/5 rounded bg-stone-200 dark:bg-stone-700" />
                    <div className="mt-3 h-1.5 w-2/3 rounded bg-stone-200 dark:bg-stone-700" />
                    <div className="h-1.5 w-3/4 rounded bg-stone-200 dark:bg-stone-700" />
                  </div>
                  <div className="mt-4 flex items-center gap-2 rounded-md border border-amber-300/60 bg-amber-50 px-2 py-1.5 text-[10px] text-amber-900 dark:border-amber-500/30 dark:bg-amber-500/10 dark:text-amber-200">
                    <Fingerprint className="size-3" />
                    {t('landing.mockSignature')}
                  </div>
                </div>
              </div>
              <div className="mt-3 grid grid-cols-3 gap-2">
                {[
                  { icon: ScanText, label: 'OCR ron+eng' },
                  { icon: Lock, label: 'AES-256' },
                  { icon: FileSearch, label: t('landing.mockRedaction') },
                ].map((item) => (
                  <div
                    key={item.label}
                    className="flex items-center gap-1.5 rounded-lg border border-line bg-surface-2/50 px-2 py-2 text-[10px] font-medium text-muted"
                  >
                    <item.icon className="size-3.5 text-accent" />
                    {item.label}
                  </div>
                ))}
              </div>
            </div>
            <div className="absolute -right-3 -top-3 rotate-3 rounded-xl border border-line bg-surface px-3 py-2 text-[10px] font-medium shadow-lg sm:-right-6">
              <span className="inline-flex items-center gap-1.5">
                <Sparkles className="size-3.5 text-accent" />
                {t('landing.mockPrivate')}
              </span>
            </div>
          </div>
        </div>
      </section>

      <section id="features" className="border-t border-line bg-surface/50">
        <div className="mx-auto max-w-6xl px-4 py-16 sm:px-6 lg:py-20">
          <div className="flex flex-wrap items-end justify-between gap-4">
            <div>
              <h2 className="font-serif text-3xl font-semibold tracking-tight">
                {t('landing.toolsTitle')}
              </h2>
              <p className="mt-2 max-w-2xl text-sm leading-relaxed text-muted">
                {t('landing.toolsSubtitle')}
              </p>
            </div>
            <ButtonLink to={secondary} variant="outline" size="sm">
              {t('landing.viewAll')}
              <ArrowRight className="size-3.5" />
            </ButtonLink>
          </div>
          <div className="mt-8 grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
            {popularTools.map((kind) => {
              const tool = toolByKind(kind);
              if (!tool) return null;
              const seo = toolSeoByKind.get(tool.kind);
              const target = user ? `/app/tools/${tool.kind}`
                : seo ? toolPath(seo.slug, language) : secondary;
              return (
                <Link
                  key={kind}
                  to={target}
                  className="group rounded-xl border border-line bg-surface p-4 transition-all hover:-translate-y-0.5 hover:border-accent/40 hover:shadow-lg"
                >
                  <span className="flex size-9 items-center justify-center rounded-lg bg-accent/10 text-accent">
                    <tool.icon className="size-[18px]" />
                  </span>
                  <h3 className="mt-3 text-sm font-semibold">{t(tool.titleKey)}</h3>
                  <p className="mt-1 line-clamp-2 text-xs leading-relaxed text-muted">
                    {t(tool.descriptionKey)}
                  </p>
                  <span className="mt-3 inline-flex items-center gap-1 text-[11px] font-medium text-accent opacity-0 transition-opacity group-hover:opacity-100">
                    {t('common.open')} <ArrowRight className="size-3" />
                  </span>
                </Link>
              );
            })}
          </div>
        </div>
      </section>

      <section className="mx-auto max-w-6xl px-4 py-16 sm:px-6 lg:py-20">
        <div className="grid gap-12 lg:grid-cols-[0.9fr_1.1fr] lg:items-center">
          <div>
            <h2 className="font-serif text-3xl font-semibold tracking-tight">
              {t('landing.formatsTitle')}
            </h2>
            <p className="mt-2 text-sm leading-relaxed text-muted">
              {t('landing.formatsSubtitle')}
            </p>
            <div className="mt-6 flex flex-wrap gap-2">
              {[
                'PDF',
                'DOCX',
                'DOC',
                'XLSX',
                'PPTX',
                'ODT',
                'ODS',
                'ODP',
                'TXT',
                'RTF',
                'PNG',
                'JPEG',
                'TIFF',
                'WebP',
              ].map((format) => (
                <span
                  key={format}
                  className="rounded-md border border-line bg-surface px-2.5 py-1 font-mono text-[11px] font-medium text-muted"
                >
                  {format}
                </span>
              ))}
            </div>
            <p className="mt-4 text-xs leading-relaxed text-muted">
              {t('landing.privacyBody')}
            </p>
          </div>
          <div className="grid gap-3 sm:grid-cols-2">
            {[
              { icon: Upload, title: t('landing.step1Title'), body: t('landing.step1Body') },
              { icon: Wand2, title: t('landing.step2Title'), body: t('landing.step2Body') },
              { icon: ArrowRight, title: t('landing.step3Title'), body: t('landing.step3Body') },
            ].map((step, index) => (
              <div
                key={step.title}
                className={
                  index === 2
                    ? 'rounded-xl border border-accent/25 bg-accent/5 p-5 sm:col-span-2'
                    : 'rounded-xl border border-line bg-surface p-5'
                }
              >
                <div className="flex items-center gap-2">
                  <span className="flex size-7 items-center justify-center rounded-lg bg-surface-2 text-xs font-semibold text-accent">
                    0{index + 1}
                  </span>
                  <step.icon className="size-4 text-accent" />
                </div>
                <h3 className="mt-3 text-sm font-semibold">{step.title}</h3>
                <p className="mt-1 text-xs leading-relaxed text-muted">{step.body}</p>
              </div>
            ))}
          </div>
        </div>
      </section>

      <section className="border-y border-line bg-[#12211f] text-[#e7f5f1]">
        <div className="mx-auto grid max-w-6xl gap-10 px-4 py-16 sm:px-6 lg:grid-cols-[0.85fr_1.15fr] lg:items-center lg:py-20">
          <div>
            <p className="inline-flex items-center gap-2 rounded-full border border-[#2dd4bf]/30 bg-[#2dd4bf]/10 px-3 py-1 text-xs font-medium text-[#5eead4]">
              <ShieldCheck className="size-3.5" />
              Privacy model
            </p>
            <h2 className="mt-4 font-serif text-3xl font-semibold tracking-tight">
              {t('landing.privacyTitle')}
            </h2>
            <p className="mt-3 max-w-lg text-sm leading-relaxed text-[#a7c4be]">
              {t('landing.privacyBody')}
            </p>
            <ButtonLink
              to={localizedPublicPath('/privacy', language)}
              variant="outline"
              size="sm"
              className="mt-6 border-[#2dd4bf]/40 !text-[#d1fae5] hover:bg-[#2dd4bf]/10 hover:!text-white"
            >
              {t('nav.privacy')}
            </ButtonLink>
          </div>
          <ul className="grid gap-3 sm:grid-cols-2">
            {[
              t('landing.privacyPoint1'),
              t('landing.privacyPoint2'),
              t('landing.privacyPoint3'),
              t('landing.privacyPoint4'),
            ].map((point) => (
              <li
                key={point}
                className="flex items-start gap-2.5 rounded-xl border border-white/10 bg-white/[0.04] p-4 text-sm leading-relaxed text-[#d8ece7]"
              >
                <Check className="mt-0.5 size-4 shrink-0 text-[#5eead4]" />
                {point}
              </li>
            ))}
          </ul>
        </div>
      </section>

      <section className="mx-auto max-w-4xl px-4 py-16 text-center sm:px-6 lg:py-20">
        <h2 className="font-serif text-3xl font-semibold tracking-tight">
          {language === 'ro' ? 'Pregătit să lucrezi în siguranță cu documentele tale?' : 'Ready to take back control of your documents?'}
        </h2>
        <p className="mx-auto mt-3 max-w-xl text-sm leading-relaxed text-muted">
          {t('landing.toolsSubtitle')}
        </p>
        <div className="mt-7 flex flex-wrap justify-center gap-3">
          <ButtonLink to={primary} size="lg">
            {t('landing.ctaPrimary')}
            <ArrowRight className="size-4" />
          </ButtonLink>
          <ButtonLink to={secondary} size="lg" variant="outline">
            {t('landing.ctaSecondary')}
          </ButtonLink>
        </div>
      </section>
    </div>
  );
}
