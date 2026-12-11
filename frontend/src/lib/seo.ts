import raw from './tool-seo.json';
import { tools, type ToolDefinition } from './tools';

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

export const toolSeo = entries;

export const toolSeoBySlug = new Map(entries.map((entry) => [entry.slug, entry]));
export const toolSeoByKind = new Map(entries.map((entry) => [entry.kind, entry]));

/** Tools with a public landing page. Internal operations are excluded. */
export function publicTools(): Array<{ tool: ToolDefinition; seo: ToolSeoEntry }> {
  return tools
    .map((tool) => ({ tool, seo: toolSeoByKind.get(tool.kind) }))
    .filter(
      (item): item is { tool: ToolDefinition; seo: ToolSeoEntry } =>
        Boolean(item.seo),
    );
}

export function toolPath(slug: string): string {
  return `/tools/${slug}`;
}

export function absoluteUrl(path = '/'): string {
  return `${SITE_ORIGIN}${path.startsWith('/') ? path : `/${path}`}`;
}

export const staticPublicRoutes = [
  { path: '/', priority: '1.0' },
  { path: '/tools', priority: '0.9' },
  { path: '/help', priority: '0.6' },
  { path: '/privacy', priority: '0.5' },
];

export function sitemapRoutes(): Array<{ path: string; priority: string }> {
  return [
    ...staticPublicRoutes,
    ...entries.map((entry) => ({
      path: toolPath(entry.slug),
      priority: '0.8',
    })),
  ];
}
