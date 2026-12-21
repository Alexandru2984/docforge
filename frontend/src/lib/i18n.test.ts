import { readFileSync } from 'node:fs';
import path from 'node:path';
import { describe, expect, it } from 'vitest';
import { enPublic } from './i18n';
import { enApp } from './i18n-en-app';
import { roPublic } from './i18n-ro-public';
import { roApp } from './i18n-ro-app';

describe('translations', () => {
  it('keeps public and workspace namespaces disjoint with identical EN/RO keys', () => {
    const enPubKeys = Object.keys(enPublic);
    const enAppKeys = Object.keys(enApp);
    const roPubKeys = new Set(Object.keys(roPublic));
    const roAppKeys = new Set(Object.keys(roApp));

    expect(enPubKeys.filter((key) => !roPubKeys.has(key))).toEqual([]);
    expect([...roPubKeys].filter((key) => !(key in enPublic))).toEqual([]);
    expect(enAppKeys.filter((key) => !roAppKeys.has(key))).toEqual([]);
    expect([...roAppKeys].filter((key) => !(key in enApp))).toEqual([]);
    expect(enPubKeys.filter((key) => key in enApp)).toEqual([]);
  });

  it('keeps the same placeholders in both languages across public and app dicts', () => {
    const enAll = { ...enPublic, ...enApp };
    const roAll = { ...roPublic, ...roApp };
    const placeholders = (text: string) =>
      [...text.matchAll(/\{(\w+)\}/g)].map((match) => match[1]).sort();
    const mismatched = Object.keys(enAll).filter(
      (key) => JSON.stringify(placeholders(enAll[key])) !== JSON.stringify(placeholders(roAll[key] ?? '')),
    );
    expect(mismatched).toEqual([]);
  });

  it('includes every static translation key used on public and auth pages in enPublic', () => {
    const srcDir = path.resolve(import.meta.dirname, '..');
    const publicFiles = [
      'pages/LandingPage.tsx',
      'pages/ToolsPage.tsx',
      'pages/ToolLandingPage.tsx',
      'pages/HelpPage.tsx',
      'pages/PrivacyPage.tsx',
      'pages/SharePage.tsx',
      'pages/NotFoundPage.tsx',
      'pages/AuthPages.tsx',
      'components/local-tool.tsx',
    ];
    const missing: string[] = [];
    for (const rel of publicFiles) {
      const content = readFileSync(path.join(srcDir, rel), 'utf8');
      for (const match of content.matchAll(/\bt\(\s*'([a-zA-Z0-9_]+\.[a-zA-Z0-9_.-]+)'/g)) {
        const key = match[1];
        if (!(key in enPublic)) missing.push(`${rel}: ${key}`);
      }
    }
    expect(missing).toEqual([]);
  });
});
