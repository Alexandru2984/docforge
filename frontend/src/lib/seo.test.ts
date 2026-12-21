import { beforeAll, describe, expect, it } from 'vitest';
import { tools } from './tools';
import {
  loadToolSeoRo,
  publicTools,
  sitemapRoutes,
  toolPath,
  toolSeo,
  toolSeoByKind,
  toolSeoRoBySlug,
  toolSeoBySlug,
  type ToolSeoEntry,
} from './seo';

let toolSeoRo: ToolSeoEntry[] = [];

beforeAll(async () => {
  toolSeoRo = await loadToolSeoRo();
});

describe('public SEO catalog', () => {
  it('covers every public tool exactly once', () => {
    const expected = tools
      .filter((tool) => tool.kind !== 'editor_export')
      .map((tool) => tool.kind)
      .sort();
    expect(toolSeo.map((entry) => entry.kind).sort()).toEqual(expected);
    expect(publicTools()).toHaveLength(expected.length);
  });

  it('has unique slugs, titles and descriptions', () => {
    expect(new Set(toolSeo.map((entry) => entry.slug)).size).toBe(toolSeo.length);
    expect(new Set(toolSeo.map((entry) => entry.title)).size).toBe(toolSeo.length);
    expect(new Set(toolSeo.map((entry) => entry.description)).size).toBe(
      toolSeo.length,
    );
    for (const entry of toolSeo) {
      expect(entry.description.length).toBeGreaterThanOrEqual(50);
      expect(entry.description.length).toBeLessThanOrEqual(180);
      expect(entry.benefits.length).toBeGreaterThanOrEqual(3);
      expect(entry.faq.length).toBeGreaterThanOrEqual(2);
    }
  });

  it('has complete Romanian coverage with unique localized metadata', () => {
    expect(toolSeoRo).toHaveLength(toolSeo.length);
    expect(new Set(toolSeoRo.map((entry) => entry.slug)).size).toBe(toolSeoRo.length);
    expect(new Set(toolSeoRo.map((entry) => entry.title)).size).toBe(toolSeoRo.length);
    for (const entry of toolSeoRo) {
      expect(toolSeoBySlug.has(entry.slug)).toBe(true);
      expect(toolSeoRoBySlug.get(entry.slug)).toBe(entry);
      expect(entry.benefits.length).toBeGreaterThanOrEqual(2);
      expect(entry.faq.length).toBeGreaterThanOrEqual(2);
      expect(toolPath(entry.slug, 'ro')).toBe(`/ro/tools/${entry.slug}`);
    }
  });

  it('resolves entries by slug and kind', () => {
    for (const entry of toolSeo) {
      expect(toolSeoBySlug.get(entry.slug)).toBe(entry);
      expect(toolSeoByKind.get(entry.kind)).toBe(entry);
      expect(toolPath(entry.slug)).toBe(`/tools/${entry.slug}`);
    }
  });

  it('includes every public tool in the sitemap routes', () => {
    const routes = new Set(sitemapRoutes().map((route) => route.path));
    expect(routes.has('/')).toBe(true);
    expect(routes.has('/tools')).toBe(true);
    expect(routes.has('/help')).toBe(true);
    expect(routes.has('/privacy')).toBe(true);
    expect(routes.has('/ro/tools')).toBe(true);
    for (const entry of toolSeo) {
      expect(routes.has(toolPath(entry.slug))).toBe(true);
      expect(routes.has(toolPath(entry.slug, 'ro'))).toBe(true);
    }
    expect(routes.size).toBe(sitemapRoutes().length);
  });
});
