import { useMemo } from 'react';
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
import { useAsync, usePageMeta } from '@/lib/hooks';
import { absoluteUrl, publicTools, SITE_NAME, SITE_ORIGIN, toolPath, toolSeoBySlug } from '@/lib/seo';
import { toolByKind } from '@/lib/tools';
import type { Capabilities } from '@/lib/types';
import { Badge, ButtonLink, Card } from '@/components/ui';
import { NotFoundPage } from '@/pages/NotFoundPage';

const categoryLabels: Record<string, string> = {
  pdf: 'PDF pages',
  convert: 'Conversion',
  optimize: 'Optimize',
  security: 'Security & privacy',
  edit: 'Edit & annotate',
  analyze: 'Analyze',
};

export function ToolLandingPage() {
  const { slug = '' } = useParams();
  const { user } = useAuth();
  const seo = toolSeoBySlug.get(slug);
  const tool = seo ? toolByKind(seo.kind) : undefined;
  const { data: capabilities } = useAsync(
    () => api<Capabilities>('/capabilities'),
    [],
  );

  const jsonLd = useMemo(() => {
    if (!seo) return undefined;
    const url = absoluteUrl(toolPath(seo.slug));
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
            name: 'Home',
            item: absoluteUrl('/'),
          },
          {
            '@type': 'ListItem',
            position: 2,
            name: 'Tools',
            item: absoluteUrl('/tools'),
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
  }, [seo]);

  usePageMeta({
    title: seo ? `${seo.title} — DocForge` : 'Tool not found — DocForge',
    description: seo?.description,
    noindex: !seo,
    canonical: seo ? absoluteUrl(toolPath(seo.slug)) : undefined,
    jsonLd,
  });

  if (!seo || !tool) return <NotFoundPage />;

  const enabled =
    !capabilities ||
    (!(tool.feature && capabilities.features?.[tool.feature] === false) &&
      !(tool.kind === 'ocr' && !capabilities.tools?.tesseract) &&
      !(tool.kind === 'office_to_pdf' && !capabilities.tools?.libreoffice));
  const runPath = `/app/tools/${tool.kind}`;
  const primary = user ? runPath : `/login?next=${encodeURIComponent(runPath)}`;
  const related = publicTools()
    .filter((item) => item.tool.category === tool.category && item.tool.kind !== tool.kind)
    .slice(0, 4);

  return (
    <div className="mx-auto max-w-6xl px-4 py-10 sm:px-6 lg:py-16">
      <nav aria-label="Breadcrumb" className="flex flex-wrap items-center gap-1 text-xs text-muted">
        <Link to="/" className="hover:text-ink">Home</Link>
        <ChevronRight className="size-3" />
        <Link to="/tools" className="hover:text-ink">Tools</Link>
        <ChevronRight className="size-3" />
        <span className="text-ink">{seo.title}</span>
      </nav>

      <div className="mt-6 grid gap-10 lg:grid-cols-[1.15fr_0.85fr] lg:items-start">
        <div>
          <div className="flex flex-wrap items-center gap-2">
            <Badge>{categoryLabels[tool.category] ?? tool.category}</Badge>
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
              {user ? 'Open this tool' : 'Sign in to use this tool'}
              <ArrowRight className="size-4" />
            </ButtonLink>
            {!user && (
              <ButtonLink to="/register" size="lg" variant="outline">
                Create a free account
              </ButtonLink>
            )}
            <ButtonLink to="/tools" size="lg" variant="ghost" className="gap-1.5">
              <ArrowLeft className="size-4" />
              All tools
            </ButtonLink>
          </div>
          <p className="mt-4 inline-flex items-center gap-1.5 text-xs text-muted">
            <Lock className="size-3.5 text-accent" />
            Files are processed on this private server and are never sent to an AI provider.
          </p>

          <section className="mt-10">
            <h2 className="font-serif text-2xl font-semibold">What this tool does</h2>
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
            <h2 className="font-serif text-2xl font-semibold">How it works</h2>
            <ol className="mt-4 grid gap-3 sm:grid-cols-3">
              {[
                {
                  icon: Upload,
                  title: 'Upload',
                  body: 'Add the document from your private library or upload it for this job.',
                },
                {
                  icon: Sparkles,
                  title: 'Configure',
                  body: 'Set the pages and options, then start the operation on the local worker.',
                },
                {
                  icon: FileCheck2,
                  title: 'Download',
                  body: 'Inspect the result in the viewer and download the new file.',
                },
              ].map((step, index) => (
                <li key={step.title} className="rounded-xl border border-line bg-surface p-4">
                  <span className="flex size-9 items-center justify-center rounded-lg bg-accent/10 text-accent">
                    <step.icon className="size-4" />
                  </span>
                  <p className="mt-3 text-xs font-semibold uppercase tracking-wider text-muted">
                    Step {index + 1}
                  </p>
                  <p className="mt-1 text-sm font-semibold">{step.title}</p>
                  <p className="mt-1 text-xs leading-relaxed text-muted">{step.body}</p>
                </li>
              ))}
            </ol>
          </section>

          <section className="mt-10">
            <h2 className="font-serif text-2xl font-semibold">Frequently asked questions</h2>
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
            <h2 className="font-serif text-lg font-semibold">Tool summary</h2>
            <dl className="mt-3 space-y-2 text-sm">
              <div className="flex justify-between gap-3">
                <dt className="text-muted">Category</dt>
                <dd>{categoryLabels[tool.category] ?? tool.category}</dd>
              </div>
              <div className="flex justify-between gap-3">
                <dt className="text-muted">Input</dt>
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
                <dt className="text-muted">Inputs per job</dt>
                <dd>
                  {tool.minInputs === tool.maxInputs
                    ? tool.minInputs
                    : `${tool.minInputs}–${tool.maxInputs}`}
                </dd>
              </div>
              <div className="flex justify-between gap-3">
                <dt className="text-muted">Availability</dt>
                <dd>{enabled ? 'Available' : 'Disabled'}</dd>
              </div>
            </dl>
            <ButtonLink to={primary} className="mt-4 w-full justify-center">
              {user ? 'Open tool' : 'Sign in and continue'}
            </ButtonLink>
          </Card>

          {related.length > 0 && (
            <Card className="p-5">
              <h2 className="font-serif text-lg font-semibold">Related tools</h2>
              <ul className="mt-3 space-y-1.5">
                {related.map((item) => (
                  <li key={item.seo.slug}>
                    <Link
                      to={toolPath(item.seo.slug)}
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
            <h2 className="font-serif text-lg font-semibold">Privacy</h2>
            <p className="mt-2 text-xs leading-relaxed text-muted">
              DocForge is self-hosted on the operator's own infrastructure. Uploaded files
              stay in the private library, processing runs locally, and there are no
              third-party analytics or AI document services.
            </p>
            <Link to="/privacy" className="mt-3 inline-flex items-center gap-1 text-xs font-medium text-accent">
              Read the privacy policy
              <ArrowRight className="size-3" />
            </Link>
          </Card>
        </aside>
      </div>
    </div>
  );
}
