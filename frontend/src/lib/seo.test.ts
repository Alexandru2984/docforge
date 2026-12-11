import { describe, expect, it } from 'vitest';
import { tools } from './tools';
import {
  publicTools,
  sitemapRoutes,
  toolPath,
  toolSeo,
  toolSeoByKind,
  toolSeoBySlug,
} from './seo';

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
    for (const entry of toolSeo) {
      expect(routes.has(toolPath(entry.slug))).toBe(true);
    }
    expect(routes.size).toBe(sitemapRoutes().length);
  });
});
