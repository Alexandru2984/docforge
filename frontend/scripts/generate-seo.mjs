#!/usr/bin/env node
/**
 * Post-build SEO generation.
 *
 * Vite produces a single index.html for the SPA. This script adds static
 * per-route HTML files with correct titles, canonical URLs, Open Graph tags,
 * JSON-LD and a no-script summary so public tool pages are indexable even by
 * crawlers that do not execute JavaScript. It also writes dist/sitemap.xml.
 */
import { execFileSync } from 'node:child_process';
import { mkdir, readdir, readFile, writeFile } from 'node:fs/promises';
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
const assetFiles = await readdir(path.join(dist, 'assets')).catch(() => []);
const roDictChunk = assetFiles.find((name) => /^i18n-ro-public-.*\.js$/.test(name));
const roSeoChunk = assetFiles.find((name) => /^tool-seo-ro-.*\.js$/.test(name));

const publicSeo = JSON.parse(
  await readFile(path.join(root, 'src/lib/public-seo.json'), 'utf8'),
);
const localizedPath = (route, lang) => lang === 'ro'
  ? (route === '/' ? '/ro' : `/ro${route}`)
  : route;
const alternates = (route) => [
  { lang: 'en', url: `${origin}${route}` },
  { lang: 'ro', url: `${origin}${localizedPath(route, 'ro')}` },
  { lang: 'x-default', url: `${origin}${route}` },
];
const staticRoutes = Object.entries(publicSeo).flatMap(([route, data]) =>
  ['en', 'ro'].map((lang) => {
    const path = localizedPath(route, lang);
    const { h1, description } = data[lang];
    return {
      path, lang, h1, description, intro: description, title: `${h1} — DocForge`,
      priority: data.priority, alternates: alternates(route),
      jsonLd: route === '/' ? siteJsonLd() : [webPageJsonLd(path, h1)],
      toolList: route === '/tools' ? Object.values(lang === 'ro' ? toolsRo : tools) : [],
    };
  }),
);

// Social networks do not render SVG previews; the PNGs come from
// scripts/render-images.mjs.
function ogImage(lang) {
  return `${origin}/${lang === 'ro' ? 'og-ro.png' : 'og.png'}`;
}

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
    ['property', 'og:image:width'],
    ['property', 'og:image:height'],
    ['property', 'og:image:alt'],
    ['property', 'og:site_name'],
    ['name', 'robots'],
    ['name', 'twitter:card'],
    ['name', 'twitter:title'],
    ['name', 'twitter:description'],
    ['name', 'twitter:image'],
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
  const roPreload = data.lang === 'ro'
    ? [roDictChunk, roSeoChunk]
        .filter(Boolean)
        .map((chunk) => `<link rel="modulepreload" crossorigin href="/assets/${chunk}">`)
        .join('\n    ')
    : '';
  const tags = [
    ...alternatives,
    roPreload,
    meta('property', 'og:title', data.title),
    meta('property', 'og:description', data.description),
    meta('property', 'og:url', canonical),
    meta('property', 'og:type', 'website'),
    meta('property', 'og:image', ogImage(data.lang)),
    meta('property', 'og:image:width', '1200'),
    meta('property', 'og:image:height', '630'),
    meta('property', 'og:image:alt', data.lang === 'ro' ? 'DocForge — documente, fără compromisuri' : 'DocForge — documents, without compromise'),
    meta('property', 'og:site_name', siteName),
    meta('property', 'og:locale', data.lang === 'ro' ? 'ro_RO' : 'en_US'),
    meta('name', 'twitter:card', 'summary_large_image'),
    meta('name', 'twitter:title', data.title),
    meta('name', 'twitter:description', data.description),
    meta('name', 'twitter:image', ogImage(data.lang)),
    meta('name', 'robots', data.noindex ? 'noindex, nofollow' : 'index, follow'),
    data.noindex ? '' : `<link rel="canonical" href="${escapeHtml(canonical)}">`,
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
  const links = (data.toolList ?? []).map((tool) =>
    `<li><a href="${localizedPath(`/tools/${tool.slug}`, data.lang)}">${escapeHtml(tool.title)}</a></li>`,
  ).join('');
  const nav = data.lang === 'ro'
    ? [['/', 'Acasă'], ['/tools', 'Instrumente'], ['/help', 'Ajutor'], ['/privacy', 'Confidențialitate']]
    : [['/', 'Home'], ['/tools', 'Tools'], ['/help', 'Help'], ['/privacy', 'Privacy']];
  const content = `
      <main>
        <h1>${escapeHtml(data.h1)}</h1>
        <p>${escapeHtml(data.intro)}</p>
        ${list ? `<ul>${list}</ul>` : ''}
        ${faq}
        ${links ? `<ul>${links}</ul>` : ''}
        <nav>${nav.map(([route, label]) => `<a href="${localizedPath(route, data.lang)}">${label}</a>`).join(' · ')}</nav>
        <p><a href="${escapeHtml(data.appPath ?? '/app')}">${data.lang === 'ro' ? 'Deschide spațiul de lucru' : 'Open DocForge workspace'}</a></p>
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
        { '@type': 'ListItem', position: 1, name: lang === 'ro' ? 'Acasă' : 'Home', item: `${origin}${localizedPath('/', lang)}` },
        { '@type': 'ListItem', position: 2, name: lang === 'ro' ? 'Instrumente' : 'Tools', item: `${origin}${localizedPath('/tools', lang)}` },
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
    alternates: alternates(`/tools/${entry.slug}`),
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
    alternates: alternates(`/tools/${entry.slug}`),
    appPath: `/app/tools/${entry.kind}`,
    priority: '0.8',
  });
}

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

const notFound = {
  path: '/404.html', noindex: true, title: 'Page not found — DocForge',
  h1: 'Page not found', intro: 'The requested address could not be found.',
  description: 'The requested DocForge address could not be found.',
};
await writeFile(path.join(dist, '404.html'), injectNoscript(injectHead(template, notFound), notFound));

let lastmod = new Date().toISOString().slice(0, 10);
try {
  const gitDate = execFileSync(
    'git',
    ['log', '-1', '--format=%cs', '--', 'src/lib/tool-seo.json', 'src/lib/tool-seo-ro.json', 'src/lib/public-seo.json'],
    { cwd: root, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] },
  ).trim();
  if (/^\d{4}-\d{2}-\d{2}$/.test(gitDate)) lastmod = gitDate;
} catch {
  // Fall back to today's UTC date when git metadata is unavailable.
}
const sitemap = `<?xml version="1.0" encoding="UTF-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" xmlns:xhtml="http://www.w3.org/1999/xhtml">
${urls
  .map((route) => {
    const romanian = route.path === '/ro' || route.path.startsWith('/ro/');
    const enPath = romanian ? route.path.slice(3) || '/' : route.path;
    const roPath = enPath === '/' ? '/ro' : `/ro${enPath}`;
    return [
      '  <url>',
      `    <loc>${origin}${route.path}</loc>`,
      `    <lastmod>${lastmod}</lastmod>`,
      `    <priority>${route.priority}</priority>`,
      `    <xhtml:link rel="alternate" hreflang="en" href="${origin}${enPath}" />`,
      `    <xhtml:link rel="alternate" hreflang="ro" href="${origin}${roPath}" />`,
      `    <xhtml:link rel="alternate" hreflang="x-default" href="${origin}${enPath}" />`,
      '  </url>',
    ].join('\n');
  })
  .join('\n')}
</urlset>
`;
await writeFile(path.join(dist, 'sitemap.xml'), sitemap);
await writeFile(path.join(root, 'public/sitemap.xml'), sitemap);

console.log(
  `Generated ${urls.length} SEO routes and sitemap.xml (${Object.keys(tools).length * 2} tool pages).`,
);
