import { lazy, Suspense, useEffect, useMemo, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import {
  ArrowLeft,
  ArrowRight,
  Check,
  ChevronRight,
  FileCheck2,
  Lock,
  Sparkles,
  Upload,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useAuth } from '@/lib/auth';
import { useI18n } from '@/lib/i18n';
import { useAsync, usePageMeta } from '@/lib/hooks';
import {
  absoluteUrl,
  loadToolSeoRo,
  publicTools,
  SITE_NAME,
  SITE_ORIGIN,
  toolPath,
  toolSeoEntry,
} from '@/lib/seo';
import { toolByKind } from '@/lib/tools';
import type { Capabilities } from '@/lib/types';
import { Badge, ButtonLink, Card } from '@/components/ui';
import { NotFoundPage } from '@/pages/NotFoundPage';
import { localizedPublicPath } from '@/lib/publicRoutes';
import { isLocalToolKind } from '@/lib/local-pdf';

const LocalToolPanel = lazy(() => import('@/components/local-tool'));

const copy = {
  en: {
    home: 'Home',
    tools: 'Tools',
    what: 'What this tool does',
    how: 'How it works',
    faq: 'Frequently asked questions',
    summary: 'Tool summary',
    category: 'Category',
    input: 'Input',
    inputs: 'Inputs per job',
    availability: 'Availability',
    available: 'Available',
    disabled: 'Disabled',
    open: 'Open this tool',
    signin: 'Sign in to use this tool',
    create: 'Create a free account',
    all: 'All tools',
    private: 'Files are processed on this private server and are never sent to an AI provider.',
    upload: 'Upload',
    configure: 'Configure',
    download: 'Download',
    uploadBody: 'Add the document from your private library or upload it for this job.',
    configureBody: 'Set the pages and options, then start the operation on the local worker.',
    downloadBody: 'Inspect the result in the viewer and download the new file.',
    related: 'Related tools',
    privacy: 'Privacy',
    privacyBody: "DocForge is self-hosted on the operator's own infrastructure. Uploaded files stay in the private library, processing runs locally, and there are no third-party analytics or AI document services.",
    privacyLink: 'Read the privacy policy',
    step: 'Step',
    categoryLabels: { pdf: 'PDF pages', convert: 'Conversion', optimize: 'Optimize', security: 'Security & privacy', edit: 'Edit & annotate', analyze: 'Analyze' },
  },
  ro: {
    home: 'Acasă',
    tools: 'Unelte',
    what: 'Ce face această unealtă',
    how: 'Cum funcționează',
    faq: 'Întrebări frecvente',
    summary: 'Rezumatul uneltei',
    category: 'Categorie',
    input: 'Intrare',
    inputs: 'Intrări per job',
    availability: 'Disponibilitate',
    available: 'Disponibilă',
    disabled: 'Indisponibilă',
    open: 'Deschide unealta',
    signin: 'Conectează-te pentru a folosi unealta',
    create: 'Creează un cont gratuit',
    all: 'Toate uneltele',
    private: 'Fișierele sunt procesate pe acest server privat și nu sunt trimise către un furnizor AI.',
    upload: 'Încarcă',
    configure: 'Configurează',
    download: 'Descarcă',
    uploadBody: 'Adaugă documentul din biblioteca privată sau încarcă-l pentru acest job.',
    configureBody: 'Setează paginile și opțiunile, apoi pornește operațiunea pe workerul local.',
    downloadBody: 'Inspectează rezultatul în vizualizator și descarcă noul fișier.',
    related: 'Unelte similare',
    privacy: 'Confidențialitate',
    privacyBody: 'DocForge rulează pe infrastructura operatorului. Fișierele încărcate rămân în biblioteca privată, procesarea este locală, iar serviciile de analytics sau AI pentru documente nu sunt folosite.',
    privacyLink: 'Citește politica de confidențialitate',
    step: 'Pasul',
    categoryLabels: { pdf: 'Pagini PDF', convert: 'Conversie', optimize: 'Optimizare', security: 'Securitate și confidențialitate', edit: 'Editare și adnotare', analyze: 'Analiză' },
  },
} as const;

export function ToolLandingPage() {
  const { slug = '' } = useParams();
  const { user } = useAuth();
  const { language } = useI18n();
  const text = copy[language];
  const seo = toolSeoEntry(slug, language);
  const [roSeoReady, setRoSeoReady] = useState(language !== 'ro' || Boolean(seo));
  useEffect(() => {
    if (language !== 'ro' || seo) return;
    let active = true;
    void loadToolSeoRo().finally(() => {
      if (active) setRoSeoReady(true);
    });
    return () => {
      active = false;
    };
  }, [language, seo]);
  const tool = seo ? toolByKind(seo.kind) : undefined;
  const { data: capabilities } = useAsync(
    () => api<Capabilities>('/capabilities'),
    [],
  );

  const jsonLd = useMemo(() => {
    if (!seo) return undefined;
    const url = absoluteUrl(toolPath(seo.slug, language));
    return [
      {
        '@context': 'https://schema.org',
        '@type': 'SoftwareApplication',
        name: seo.title,
        description: seo.description,
        url,
        applicationCategory: 'BusinessApplication',
        operatingSystem: 'Web',
        isAccessibleForFree: true,
        offers: { '@type': 'Offer', price: '0', priceCurrency: 'EUR' },
        featureList: seo.benefits,
        inLanguage: language,
        publisher: { '@type': 'Organization', name: SITE_NAME, url: SITE_ORIGIN },
      },
      {
        '@context': 'https://schema.org',
        '@type': 'FAQPage',
        mainEntity: seo.faq.map((item) => ({
          '@type': 'Question',
          name: item.question,
          acceptedAnswer: { '@type': 'Answer', text: item.answer },
        })),
      },
      {
        '@context': 'https://schema.org',
        '@type': 'BreadcrumbList',
        itemListElement: [
          {
            '@type': 'ListItem',
            position: 1,
            name: text.home,
            item: absoluteUrl(localizedPublicPath('/', language)),
          },
          {
            '@type': 'ListItem',
            position: 2,
            name: text.tools,
            item: absoluteUrl(localizedPublicPath('/tools', language)),
          },
          {
            '@type': 'ListItem',
            position: 3,
            name: seo.title,
            item: url,
          },
        ],
      },
    ];
  }, [seo, language, text]);

  usePageMeta({
    title: seo ? `${seo.title} — DocForge` : 'Tool not found — DocForge',
    description: seo?.description,
    noindex: !seo,
    canonical: seo ? absoluteUrl(toolPath(seo.slug, language)) : undefined,
    jsonLd,
  });

  if (language === 'ro' && !seo && !roSeoReady) return null;
  if (!seo || !tool) return <NotFoundPage />;

  const category = text.categoryLabels[tool.category as keyof typeof text.categoryLabels] ?? tool.category;
  const enabled =
    !capabilities ||
    (!(tool.feature && capabilities.features?.[tool.feature] === false) &&
      !(tool.kind === 'ocr' && !capabilities.tools?.tesseract) &&
      !(tool.kind === 'office_to_pdf' && !capabilities.tools?.libreoffice));
  const runPath = `/app/tools/${tool.kind}`;
  const primary = user ? runPath : `/login?next=${encodeURIComponent(runPath)}`;
  const related = publicTools(language)
    .filter((item) => item.tool.category === tool.category && item.tool.kind !== tool.kind)
    .slice(0, 4);

  return (
    <div className="mx-auto max-w-6xl px-4 py-10 sm:px-6 lg:py-16">
      <nav aria-label="Breadcrumb" className="flex flex-wrap items-center gap-1 text-xs text-muted">
        <Link to={language === 'ro' ? '/ro' : '/'} className="hover:text-ink">{text.home}</Link>
        <ChevronRight className="size-3" />
        <Link to={language === 'ro' ? '/ro/tools' : '/tools'} className="hover:text-ink">{text.tools}</Link>
        <ChevronRight className="size-3" />
        <span className="text-ink">{seo.title}</span>
      </nav>

      <div className="mt-6 grid gap-10 lg:grid-cols-[1.15fr_0.85fr] lg:items-start">
        <div>
          <div className="flex flex-wrap items-center gap-2">
            <Badge>{category}</Badge>
            {tool.destructive && <Badge tone="warning">Irreversible output</Badge>}
            {!enabled && <Badge tone="warning">Disabled on this server</Badge>}
          </div>
          <h1 className="mt-4 max-w-2xl font-serif text-4xl font-semibold tracking-tight sm:text-5xl">
            {seo.title}
          </h1>
          <p className="mt-4 max-w-2xl text-base leading-relaxed text-muted">
            {seo.intro}
          </p>
          <div className="mt-7 flex flex-wrap gap-3">
            <ButtonLink to={primary} size="lg" className="gap-2">
              {user ? text.open : text.signin}
              <ArrowRight className="size-4" />
            </ButtonLink>
            {!user && (
              <ButtonLink to="/register" size="lg" variant="outline">
                {text.create}
              </ButtonLink>
            )}
            <ButtonLink to={localizedPublicPath('/tools', language)} size="lg" variant="ghost" className="gap-1.5">
              <ArrowLeft className="size-4" />
              {text.all}
            </ButtonLink>
          </div>
          <p className="mt-4 inline-flex items-center gap-1.5 text-xs text-muted">
            <Lock className="size-3.5 text-accent" />
            {text.private}
          </p>

          {isLocalToolKind(tool.kind) && (
            <div className="mt-8">
              <Suspense fallback={<div className="h-64 animate-pulse rounded-xl border border-line bg-surface-2/40" />}>
                <LocalToolPanel kind={tool.kind} />
              </Suspense>
            </div>
          )}

          <section className="mt-10">
            <h2 className="font-serif text-2xl font-semibold">{text.what}</h2>
            <ul className="mt-4 grid gap-3 sm:grid-cols-2">
              {seo.benefits.map((benefit) => (
                <li
                  key={benefit}
                  className="flex items-start gap-2 rounded-xl border border-line bg-surface p-4 text-sm"
                >
                  <Check className="mt-0.5 size-4 shrink-0 text-accent" />
                  <span>{benefit}</span>
                </li>
              ))}
            </ul>
          </section>

          <section className="mt-10">
            <h2 className="font-serif text-2xl font-semibold">{text.how}</h2>
            <ol className="mt-4 grid gap-3 sm:grid-cols-3">
              {[
                {
                  icon: Upload,
                  title: text.upload,
                  body: text.uploadBody,
                },
                {
                  icon: Sparkles,
                  title: text.configure,
                  body: text.configureBody,
                },
                {
                  icon: FileCheck2,
                  title: text.download,
                  body: text.downloadBody,
                },
              ].map((step, index) => (
                <li key={step.title} className="rounded-xl border border-line bg-surface p-4">
                  <span className="flex size-9 items-center justify-center rounded-lg bg-accent/10 text-accent">
                    <step.icon className="size-4" />
                  </span>
                  <p className="mt-3 text-xs font-semibold uppercase tracking-wider text-muted">
                    {text.step} {index + 1}
                  </p>
                  <p className="mt-1 text-sm font-semibold">{step.title}</p>
                  <p className="mt-1 text-xs leading-relaxed text-muted">{step.body}</p>
                </li>
              ))}
            </ol>
          </section>

          <section className="mt-10">
            <h2 className="font-serif text-2xl font-semibold">{text.faq}</h2>
            <div className="mt-4 divide-y divide-line rounded-xl border border-line bg-surface">
              {seo.faq.map((item) => (
                <details key={item.question} className="group px-4 py-3">
                  <summary className="flex cursor-pointer items-center justify-between gap-3 text-sm font-medium">
                    {item.question}
                    <ChevronRight className="size-4 shrink-0 text-muted transition-transform group-open:rotate-90" />
                  </summary>
                  <p className="mt-2 text-sm leading-relaxed text-muted">{item.answer}</p>
                </details>
              ))}
            </div>
          </section>
        </div>

        <aside className="space-y-4 lg:sticky lg:top-24">
          <Card className="p-5">
            <h2 className="font-serif text-lg font-semibold">{text.summary}</h2>
            <dl className="mt-3 space-y-2 text-sm">
              <div className="flex justify-between gap-3">
                <dt className="text-muted">{text.category}</dt>
                <dd>{category}</dd>
              </div>
              <div className="flex justify-between gap-3">
                <dt className="text-muted">{text.input}</dt>
                <dd className="text-right">
                  {tool.input === 'images'
                    ? 'Images'
                    : tool.input === 'office'
                      ? 'Office document'
                      : tool.input === 'any'
                        ? 'PDF, scan or image'
                        : 'PDF'}
                </dd>
              </div>
              <div className="flex justify-between gap-3">
                <dt className="text-muted">{text.inputs}</dt>
                <dd>
                  {tool.minInputs === tool.maxInputs
                    ? tool.minInputs
                    : `${tool.minInputs}–${tool.maxInputs}`}
                </dd>
              </div>
              <div className="flex justify-between gap-3">
                <dt className="text-muted">{text.availability}</dt>
                <dd>{enabled ? text.available : text.disabled}</dd>
              </div>
            </dl>
            <ButtonLink to={primary} className="mt-4 w-full justify-center">
              {user ? text.open : text.signin}
            </ButtonLink>
          </Card>

          {related.length > 0 && (
            <Card className="p-5">
              <h2 className="font-serif text-lg font-semibold">{text.related}</h2>
              <ul className="mt-3 space-y-1.5">
                {related.map((item) => (
                  <li key={item.seo.slug}>
                    <Link
                      to={toolPath(item.seo.slug, language)}
                      className="flex items-center justify-between gap-2 rounded-lg px-2 py-2 text-sm text-muted hover:bg-surface-2 hover:text-ink"
                    >
                      {item.seo.title}
                      <ChevronRight className="size-3.5" />
                    </Link>
                  </li>
                ))}
              </ul>
            </Card>
          )}

          <Card className="p-5">
            <h2 className="font-serif text-lg font-semibold">{text.privacy}</h2>
            <p className="mt-2 text-xs leading-relaxed text-muted">
              {text.privacyBody}
            </p>
            <Link to={localizedPublicPath('/privacy', language)} className="mt-3 inline-flex items-center gap-1 text-xs font-medium text-accent">
              {text.privacyLink}
              <ArrowRight className="size-3" />
            </Link>
          </Card>
        </aside>
      </div>
    </div>
  );
}
