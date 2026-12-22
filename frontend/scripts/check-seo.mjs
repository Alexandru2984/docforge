#!/usr/bin/env node
/**
 * Validates the generated public SEO surface. Run after `npm run build`.
 */
import { readFile } from 'node:fs/promises';
import path from 'node:path';

const root = path.resolve(import.meta.dirname, '..');
const dist = path.join(root, 'dist');
const origin = 'https://docforge.micutu.com';
const tools = JSON.parse(
  await readFile(path.join(root, 'src/lib/tool-seo.json'), 'utf8'),
);
const toolsRo = JSON.parse(
  await readFile(path.join(root, 'src/lib/tool-seo-ro.json'), 'utf8'),
);

const failures = [];
const fail = (message) => failures.push(message);
const read = (file) => readFile(file, 'utf8');

const sitemap = await read(path.join(dist, 'sitemap.xml'));
if (!sitemap.includes('xmlns:xhtml="http://www.w3.org/1999/xhtml"')) {
  fail('sitemap is missing xhtml namespace for hreflang alternates');
}
if (!sitemap.includes('<xhtml:link rel="alternate" hreflang="ro"')) {
  fail('sitemap is missing reciprocal xhtml:link hreflang alternates');
}
if (!sitemap.includes('<lastmod>')) {
  fail('sitemap is missing lastmod dates');
}
const locs = [...sitemap.matchAll(/<loc>([^<]+)<\/loc>/g)].map((match) => match[1]);

if (locs.length !== new Set(locs).size) fail('sitemap contains duplicate URLs');
if (!locs.includes(`${origin}/`)) fail('sitemap is missing the home page');
if (!locs.includes(`${origin}/tools`)) fail('sitemap is missing /tools');
for (const route of ['/ro', '/help', '/ro/help', '/privacy', '/ro/privacy', '/ro/tools']) {
  if (!locs.includes(`${origin}${route}`)) fail(`sitemap is missing ${route}`);
}

for (const privatePath of ['/app', '/api/', '/login', '/register']) {
  if (locs.some((url) => url.includes(privatePath))) {
    fail(`sitemap contains private path ${privatePath}`);
  }
}

const expectedToolUrls = new Set([
  ...Object.values(tools).map((entry) => `${origin}/tools/${entry.slug}`),
  ...Object.values(toolsRo).map((entry) => `${origin}/ro/tools/${entry.slug}`),
]);
for (const url of expectedToolUrls) {
  if (!locs.includes(url)) fail(`sitemap is missing ${url}`);
}
for (const url of locs) {
  if ((url.includes('/tools/') || url.includes('/ro/tools/')) && !expectedToolUrls.has(url)) {
    fail(`sitemap contains an unknown tool URL: ${url}`);
  }
}

const fileForUrl = (url) => {
  const pathname = new URL(url).pathname;
  return pathname === '/'
    ? path.join(dist, 'index.html')
    : path.join(dist, pathname.replace(/^\//, ''), 'index.html');
};

const titles = new Map();
const descriptions = new Map();

for (const url of locs) {
  const file = fileForUrl(url);
  let html;
  try {
    html = await read(file);
  } catch {
    fail(`missing generated page for ${url} (${file})`);
    continue;
  }

  const title = html.match(/<title>([^<]+)<\/title>/)?.[1]?.trim();
  const description = html.match(
    /<meta\s+name="description"\s+content="([^"]*)"/,
  )?.[1];
  const canonical = html.match(
    /<link\s+rel="canonical"\s+href="([^"]+)"/,
  )?.[1];
  const robots = html.match(/<meta\s+name="robots"\s+content="([^"]*)"/)?.[1];
  const jsonLd = [
    ...html.matchAll(
      /<script\s+type="application\/ld\+json"[^>]*>([\s\S]*?)<\/script>/g,
    ),
  ];

  if (!title) fail(`${url} has no title`);
  if (!description || description.length < 50) {
    fail(`${url} has a missing or short meta description`);
  }
  if (description && description.length > 180) {
    fail(`${url} meta description is too long (${description.length})`);
  }
  if (canonical !== url) fail(`${url} canonical is ${canonical ?? 'missing'}`);
  const urlPath = new URL(url).pathname;
  const romanian = urlPath === '/ro' || urlPath.startsWith('/ro/');
  const enPath = romanian ? urlPath.slice(3) || '/' : urlPath;
  const roPath = enPath === '/' ? '/ro' : `/ro${enPath}`;
  for (const [language, route] of [['en', enPath], ['ro', roPath], ['x-default', enPath]]) {
    if (!html.includes(`hreflang="${language}" href="${origin}${route}"`)) {
      fail(`${url} is missing the ${language} alternate`);
    }
  }
  if (!html.includes(`<html lang="${romanian ? 'ro' : 'en'}">`)) fail(`${url} has the wrong language`);
  if (robots !== 'index, follow') {
    fail(`${url} robots value is ${robots ?? 'missing'}`);
  }
  if (jsonLd.length === 0) fail(`${url} has no JSON-LD`);
  for (const match of jsonLd) {
    try {
      JSON.parse(match[1]);
    } catch {
      fail(`${url} has invalid JSON-LD`);
    }
  }
  const ogImage = html.match(/<meta\s+property="og:image"\s+content="([^"]+)"/)?.[1];
  const expectedImage = `${origin}/${romanian ? 'og-ro.png' : 'og.png'}`;
  if (ogImage !== expectedImage) fail(`${url} og:image is ${ogImage ?? 'missing'}`);
  if (!html.includes(`name="twitter:image" content="${expectedImage}"`)) {
    fail(`${url} is missing twitter:image`);
  }
  if (!html.includes('rel="manifest"') || !html.includes('rel="apple-touch-icon"')) {
    fail(`${url} is missing the manifest or touch icon link`);
  }
  if (!/id="seo-fallback"/.test(html)) {
    fail(`${url} has no static fallback content`);
  }
  if (url.startsWith(`${origin}/tools/`) || url.startsWith(`${origin}/ro/tools/`)) {
    if (!html.includes('/app/tools/')) {
      fail(`${url} does not link to the application tool`);
    }
    const isRo = url.startsWith(`${origin}/ro/tools/`);
    if (isRo) {
      if (!html.includes('<html lang="ro"')) fail(`${url} is missing lang="ro"`);
      if (!html.includes(`hreflang="en" href="${origin}/tools/`)) {
        fail(`${url} is missing the English hreflang`);
      }
      if (!html.includes(`"${origin}/ro/tools"`)) {
        fail(`${url} BreadcrumbList is missing localized /ro/tools`);
      }
    } else if (!html.includes('<html lang="en"')) {
      fail(`${url} is missing lang="en"`);
    }
  }

  if (title) {
    if (titles.has(title)) fail(`duplicate title: ${title}`);
    titles.set(title, url);
  }
  if (description) {
    if (descriptions.has(description)) {
      fail(`duplicate meta description on ${url}`);
    }
    descriptions.set(description, url);
  }
}

const robots = await read(path.join(root, 'public/robots.txt'));
for (const rule of ['Allow: /ro$', 'Allow: /ro/help', 'Allow: /ro/privacy', 'Disallow: /app/', 'Disallow: /api/', 'Disallow: /s', 'Allow: /sitemap.xml', 'Sitemap:']) {
  if (!robots.includes(rule)) fail(`robots.txt is missing ${rule}`);
}
if (robots.includes('Disallow: /s$')) fail('robots.txt should disallow /s prefix, not /s$');
if (!robots.includes('Allow: /tools')) fail('robots.txt does not allow /tools');

// Installability and social preview assets referenced by every page.
const manifest = JSON.parse(await read(path.join(dist, 'manifest.webmanifest')));
for (const icon of manifest.icons ?? []) {
  try {
    await readFile(path.join(dist, icon.src));
  } catch {
    fail(`manifest icon ${icon.src} is missing`);
  }
}
if (!manifest.icons?.some((icon) => icon.purpose === 'maskable')) fail('manifest has no maskable icon');
for (const file of ['og.png', 'og-ro.png', 'apple-touch-icon.png']) {
  const bytes = await readFile(path.join(dist, file)).catch(() => null);
  if (!bytes || bytes.subarray(1, 4).toString() !== 'PNG') fail(`${file} is missing or not a PNG`);
}

const toolCount = Object.keys(tools).length;
console.log(
  `Checked ${locs.length} sitemap URLs: ${expectedToolUrls.size} localized tool pages, ${toolCount} catalog entries.`,
);

if (failures.length > 0) {
  console.error(`SEO check failed with ${failures.length} problem(s):`);
  for (const failure of failures) console.error(`- ${failure}`);
  process.exit(1);
}

console.log('SEO check passed.');
