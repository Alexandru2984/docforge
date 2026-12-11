import raw from './tool-seo.json';
import rawRo from './tool-seo-ro.json';
import { tools, type ToolDefinition } from './tools';
import publicSeo from './public-seo.json';
import { localizedPublicPath } from './publicRoutes';

export const SITE_ORIGIN = 'https://docforge.micutu.com';
export const SITE_NAME = 'DocForge';

export interface ToolFaq {
  question: string;
  answer: string;
}

export interface ToolSeoEntry {
  kind: string;
  slug: string;
  title: string;
  description: string;
  intro: string;
  benefits: string[];
  faq: ToolFaq[];
}

const entries = Object.values(raw) as ToolSeoEntry[];
const entriesRo = Object.values(rawRo) as ToolSeoEntry[];

export const toolSeo = entries;
export const toolSeoRo = entriesRo;

export const toolSeoBySlug = new Map(entries.map((entry) => [entry.slug, entry]));
export const toolSeoRoBySlug = new Map(entriesRo.map((entry) => [entry.slug, entry]));
export const toolSeoByKind = new Map(entries.map((entry) => [entry.kind, entry]));

export function toolSeoForLanguage(language: 'en' | 'ro'): ToolSeoEntry[] {
  return language === 'ro' ? entriesRo : entries;
}

export function toolSeoEntry(slug: string, language: 'en' | 'ro') {
  return language === 'ro' ? toolSeoRoBySlug.get(slug) : toolSeoBySlug.get(slug);
}

/** Tools with a public landing page. Internal operations are excluded. */
export function publicTools(language: 'en' | 'ro' = 'en'): Array<{ tool: ToolDefinition; seo: ToolSeoEntry }> {
  const byKind = new Map(toolSeoForLanguage(language).map((entry) => [entry.kind, entry]));
  return tools
    .map((tool) => ({ tool, seo: byKind.get(tool.kind) }))
    .filter(
      (item): item is { tool: ToolDefinition; seo: ToolSeoEntry } =>
        Boolean(item.seo),
    );
}

export function toolPath(slug: string, language: 'en' | 'ro' = 'en'): string {
  return language === 'ro' ? `/ro/tools/${slug}` : `/tools/${slug}`;
}

export function absoluteUrl(path = '/'): string {
  return `${SITE_ORIGIN}${path.startsWith('/') ? path : `/${path}`}`;
}

export function publicMetadata(route: keyof typeof publicSeo, language: 'en' | 'ro') {
  const { h1, description } = publicSeo[route][language];
  return {
    title: `${h1} — DocForge`,
    description,
    canonical: absoluteUrl(localizedPublicPath(route, language)),
  };
}

export const staticPublicRoutes = Object.entries(publicSeo).flatMap(([path, { priority }]) =>
  [{ path, priority }, { path: localizedPublicPath(path, 'ro'), priority }],
);

export function sitemapRoutes(): Array<{ path: string; priority: string }> {
  return [
    ...staticPublicRoutes,
    ...entries.map((entry) => ({
      path: toolPath(entry.slug),
      priority: '0.8',
    })),
    ...entriesRo.map((entry) => ({
      path: toolPath(entry.slug, 'ro'),
      priority: '0.8',
    })),
  ];
}
