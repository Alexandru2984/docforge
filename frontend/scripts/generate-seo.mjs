#!/usr/bin/env node
/**
 * Post-build SEO generation.
 *
 * Vite produces a single index.html for the SPA. This script adds static
 * per-route HTML files with correct titles, canonical URLs, Open Graph tags,
 * JSON-LD and a no-script summary so public tool pages are indexable even by
 * crawlers that do not execute JavaScript. It also writes dist/sitemap.xml.
 */
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import path from 'node:path';

const root = path.resolve(import.meta.dirname, '..');
const dist = path.join(root, 'dist');
const origin = 'https://docforge.micutu.com';
const siteName = 'DocForge';

const tools = JSON.parse(
  await readFile(path.join(root, 'src/lib/tool-seo.json'), 'utf8'),
);
const toolsRo = JSON.parse(
  await readFile(path.join(root, 'src/lib/tool-seo-ro.json'), 'utf8'),
);

const template = await readFile(path.join(dist, 'index.html'), 'utf8');

const staticRoutes = [
  {
    path: '/',
    title: 'DocForge — Private document workspace',
    description:
      'Merge, split, compress, OCR, edit, redact and inspect PDFs on a private server. No AI providers, no tracking.',
    h1: 'Private document workspace',
    intro:
      'A self-hosted workspace for PDFs, scans and office files. Processing happens on the operator’s own infrastructure.',
    priority: '1.0',
  },
  {
    path: '/tools',
    title: 'Document tools — DocForge',
    description:
      'Merge, split, compress, OCR, convert, redact, protect and compare PDFs and office documents on a private server.',
    h1: 'Document tools',
    intro:
      'Purpose-built operations for PDFs, scans and office documents, processed on a private server.',
    priority: '0.9',
    jsonLd: [webPageJsonLd('/tools', 'Document tools')],
  },
  {
    path: '/help',
    title: 'Help & documentation — DocForge',
    description:
      'Learn how DocForge handles PDFs, OCR, digital signatures, redaction, limits and the REST API.',
    h1: 'Help and documentation',
    intro:
      'Practical guidance for the viewer, editor, processing tools, security model and REST API.',
    priority: '0.6',
    jsonLd: [webPageJsonLd('/help', 'Help and documentation')],
  },
  {
    path: '/privacy',
    title: 'Privacy — DocForge',
    description:
      'What DocForge stores, what it never sends, retention, encryption and redaction behavior.',
    h1: 'Privacy',
    intro:
      'How DocForge handles uploaded documents, account data, retention and third-party services.',
    priority: '0.5',
    jsonLd: [webPageJsonLd('/privacy', 'Privacy')],
  },
  {
    path: '/ro/tools',
    lang: 'ro',
    title: 'Unelte pentru documente — DocForge',
    description:
      'Combină, separă, comprimă, OCR, convertește, redactează, protejează și compară PDF-uri pe un server privat.',
    h1: 'Unelte pentru documente',
    intro:
      'Operațiuni dedicate pentru PDF-uri, scanări și documente Office, procesate pe un server privat.',
    priority: '0.9',
    jsonLd: [webPageJsonLd('/ro/tools', 'Unelte pentru documente')],
  },
];

function webPageJsonLd(route, name) {
  return {
    '@context': 'https://schema.org',
    '@type': 'WebPage',
    name,
    url: `${origin}${route}`,
    isPartOf: { '@type': 'WebSite', name: siteName, url: origin },
  };
}

const escapeHtml = (value) =>
  String(value)
    .replaceAll('&', '&amp;')
    .replaceAll('<', '&lt;')
    .replaceAll('>', '&gt;')
    .replaceAll('"', '&quot;');

const escapeJsonForScript = (value) =>
  JSON.stringify(value).replaceAll('<', '\\u003c');

function replaceTag(html, pattern, replacement) {
  if (!pattern.test(html)) return html;
  return html.replace(pattern, replacement);
}

function meta(attribute, key, content) {
  return `<meta ${attribute}="${key}" content="${escapeHtml(content)}">`;
}

function injectHead(html, data) {
  const canonical = `${origin}${data.path}`;
  let out = html.replace(
    /<!--seo:head:start-->[\s\S]*?<!--seo:head:end-->/g,
    '',
  ).replace(/<html lang="[^"]*">/, `<html lang="${data.lang ?? 'en'}">`);
  out = replaceTag(out, /<title>[\s\S]*?<\/title>/i, `<title>${escapeHtml(data.title)}</title>`);
  out = replaceTag(
    out,
    /<meta\s+name="description"[^>]*>/i,
    meta('name', 'description', data.description),
  );
  out = out.replace(/<link\s+rel="canonical"[^>]*>/gi, '');
  for (const [attribute, key] of [
    ['property', 'og:title'],
    ['property', 'og:description'],
    ['property', 'og:url'],
    ['property', 'og:type'],
    ['property', 'og:image'],
    ['property', 'og:site_name'],
    ['name', 'robots'],
    ['name', 'twitter:card'],
    ['name', 'twitter:title'],
    ['name', 'twitter:description'],
  ]) {
    out = replaceTag(
      out,
      new RegExp(`<meta\\s+${attribute}="${key}"[^>]*>`, 'i'),
      '',
    );
  }
  const alternatives = (data.alternates ?? []).map(
    (item) =>
      `<link rel="alternate" hreflang="${item.lang}" href="${escapeHtml(item.url)}">`,
  );
  const tags = [
    ...alternatives,
    data.lang === 'ro'
      ? `<link rel="alternate" hreflang="x-default" href="${escapeHtml(data.xDefault ?? canonical)}">`
      : '',
    meta('property', 'og:title', data.title),
    meta('property', 'og:description', data.description),
    meta('property', 'og:url', canonical),
    meta('property', 'og:type', 'website'),
    meta('property', 'og:image', `${origin}/og.svg`),
    meta('property', 'og:site_name', siteName),
    meta('name', 'twitter:card', 'summary_large_image'),
    meta('name', 'twitter:title', data.title),
    meta('name', 'twitter:description', data.description),
    meta('name', 'robots', 'index, follow'),
    `<link rel="canonical" href="${escapeHtml(canonical)}">`,
  ];
  const jsonLd = data.jsonLd
    ? `<script type="application/ld+json" data-docforge="static">${escapeJsonForScript(data.jsonLd)}</script>`
    : '';
  return out.replace(
    '</head>',
    `    <!--seo:head:start-->\n    ${tags.join('\n    ')}\n    ${jsonLd}\n    <!--seo:head:end-->\n  </head>`,
  );
}

function injectNoscript(html, data) {
  html = html.replace(
    /<!--seo:noscript:start-->[\s\S]*?<!--seo:noscript:end-->/g,
    '',
  );
  const list = (data.benefits ?? []).map((item) => `<li>${escapeHtml(item)}</li>`).join('');
  const faq = (data.faq ?? [])
    .map(
      (item) =>
        `<h2>${escapeHtml(item.question)}</h2><p>${escapeHtml(item.answer)}</p>`,
    )
    .join('');
  const content = `
      <main>
        <h1>${escapeHtml(data.h1)}</h1>
        <p>${escapeHtml(data.intro)}</p>
        ${list ? `<ul>${list}</ul>` : ''}
        ${faq}
        <p><a href="${escapeHtml(data.appPath ?? '/app')}">Open DocForge workspace</a></p>
      </main>`;
  return html.replace(
    '<div id="root"></div>',
    `<div id="root"></div>\n    <!--seo:noscript:start-->\n    <div id="seo-fallback">${content}\n    </div>\n    <!--seo:noscript:end-->`,
  );
}

function toolJsonLd(entry, lang = 'en') {
  const url = `${origin}${lang === 'ro' ? '/ro/tools/' : '/tools/'}${entry.slug}`;
  return [
    {
      '@context': 'https://schema.org',
      '@type': 'SoftwareApplication',
      name: entry.title,
      description: entry.description,
      url,
      applicationCategory: 'BusinessApplication',
      operatingSystem: 'Web',
      isAccessibleForFree: true,
      offers: { '@type': 'Offer', price: '0', priceCurrency: 'EUR' },
      featureList: entry.benefits,
      inLanguage: lang,
      publisher: { '@type': 'Organization', name: siteName, url: origin },
    },
    {
      '@context': 'https://schema.org',
      '@type': 'FAQPage',
      mainEntity: entry.faq.map((item) => ({
        '@type': 'Question',
        name: item.question,
        acceptedAnswer: { '@type': 'Answer', text: item.answer },
      })),
    },
    {
      '@context': 'https://schema.org',
      '@type': 'BreadcrumbList',
      itemListElement: [
        { '@type': 'ListItem', position: 1, name: 'Home', item: `${origin}/` },
        { '@type': 'ListItem', position: 2, name: 'Tools', item: `${origin}/tools` },
        { '@type': 'ListItem', position: 3, name: entry.title, item: url },
      ],
    },
  ];
}

function siteJsonLd() {
  return [
    {
      '@context': 'https://schema.org',
      '@type': 'WebSite',
      name: siteName,
      url: origin,
      potentialAction: {
        '@type': 'SearchAction',
        target: `${origin}/tools?q={search_term_string}`,
        'query-input': 'required name=search_term_string',
      },
    },
    {
      '@context': 'https://schema.org',
      '@type': 'Organization',
      name: siteName,
      url: origin,
      logo: `${origin}/favicon.svg`,
    },
  ];
}

async function writeRoute(route) {
  const data = {
    ...route,
    jsonLd: route.path === '/' ? siteJsonLd() : route.jsonLd,
    appPath: route.appPath ?? '/app',
  };
  let html = injectHead(template, data);
  html = injectNoscript(html, data);
  const outPath =
    route.path === '/'
      ? path.join(dist, 'index.html')
      : path.join(dist, route.path.replace(/^\//, ''), 'index.html');
  await mkdir(path.dirname(outPath), { recursive: true });
  await writeFile(outPath, html);
  if (route.path !== '/') {
    // A flat sibling lets nginx serve /tools/<slug> without a trailing-slash
    // redirect, keeping the canonical URL stable.
    await writeFile(
      path.join(dist, `${route.path.replace(/^\//, '')}.html`),
      html,
    );
  }
}

for (const route of staticRoutes) await writeRoute(route);

for (const entry of Object.values(tools)) {
  const ro = toolsRo[entry.slug] ?? entry;
  await writeRoute({
    path: `/tools/${entry.slug}`,
    lang: 'en',
    title: `${entry.title} — DocForge`,
    description: entry.description,
    h1: entry.title,
    intro: entry.intro,
    benefits: entry.benefits,
    faq: entry.faq,
    jsonLd: toolJsonLd(entry, 'en'),
    alternates: [
      { lang: 'en', url: `${origin}/tools/${entry.slug}` },
      { lang: 'ro', url: `${origin}/ro/tools/${entry.slug}` },
    ],
    appPath: `/app/tools/${entry.kind}`,
    priority: '0.8',
  });
  await writeRoute({
    path: `/ro/tools/${entry.slug}`,
    lang: 'ro',
    title: `${ro.title} — DocForge`,
    description: ro.description,
    h1: ro.title,
    intro: ro.intro,
    benefits: ro.benefits,
    faq: ro.faq,
    jsonLd: toolJsonLd(ro, 'ro'),
    alternates: [
      { lang: 'en', url: `${origin}/tools/${entry.slug}` },
      { lang: 'ro', url: `${origin}/ro/tools/${entry.slug}` },
    ],
    xDefault: `${origin}/tools/${entry.slug}`,
    appPath: `/app/tools/${entry.kind}`,
    priority: '0.8',
  });
}

const toolList = Object.values(tools)
  .map(
    (entry) =>
      `    <li><a href="/tools/${entry.slug}">${escapeHtml(entry.title)}</a> — ${escapeHtml(entry.description)}</li>`,
  )
  .join('\n');

// Enrich the tools index no-script content with every public tool page.
const toolsIndexPath = path.join(dist, 'tools', 'index.html');
const toolsIndex = await readFile(toolsIndexPath, 'utf8');
await writeFile(
  toolsIndexPath,
  toolsIndex.replace(
    /(<!--seo:tools-list:start-->)?\s*<h2>Available tools<\/h2>[\s\S]*?<\/ul>\s*(<!--seo:tools-list:end-->)?/,
    '',
  ).replace(
    '</div>',
    `<!--seo:tools-list:start--><h2>Available tools</h2>\n  <ul>\n${toolList}\n  </ul><!--seo:tools-list:end-->\n    </div>`,
  ),
);

const urls = [
  ...staticRoutes.map((route) => ({ path: route.path, priority: route.priority })),
  ...Object.values(tools).map((entry) => ({
    path: `/tools/${entry.slug}`,
    priority: '0.8',
  })),
  ...Object.values(toolsRo).map((entry) => ({
    path: `/ro/tools/${entry.slug}`,
    priority: '0.8',
  })),
];

const roToolList = Object.values(toolsRo)
  .map(
    (entry) =>
      `    <li><a href="/ro/tools/${entry.slug}">${escapeHtml(entry.title)}</a> — ${escapeHtml(entry.description)}</li>`,
  )
  .join('\n');
const roToolsIndexPath = path.join(dist, 'ro', 'tools', 'index.html');
const roToolsIndex = await readFile(roToolsIndexPath, 'utf8');
await writeFile(
  roToolsIndexPath,
  roToolsIndex.replace(
    /(<!--seo:tools-list:start-->)?\s*<h2>[^<]*<\/h2>[\s\S]*?<\/ul>\s*(<!--seo:tools-list:end-->)?/,
    '',
  ).replace(
    '</div>',
    `<!--seo:tools-list:start--><h2>Unelte disponibile</h2>\n  <ul>\n${roToolList}\n  </ul><!--seo:tools-list:end-->\n    </div>`,
  ),
);

const sitemap = `<?xml version="1.0" encoding="UTF-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">
${urls
  .map(
    (route) =>
      `  <url><loc>${origin}${route.path}</loc><priority>${route.priority}</priority></url>`,
  )
  .join('\n')}
</urlset>
`;
await writeFile(path.join(dist, 'sitemap.xml'), sitemap);

console.log(
  `Generated ${urls.length} SEO routes and sitemap.xml (${Object.keys(tools).length * 2} tool pages).`,
);
