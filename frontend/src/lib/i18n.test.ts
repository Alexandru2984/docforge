import { describe, expect, it } from 'vitest';
import { dictionaries } from './i18n';

describe('translations', () => {
  it('has a Romanian string for every English key and no orphans', () => {
    const en = Object.keys(dictionaries.en);
    const ro = new Set(Object.keys(dictionaries.ro));
    expect(en.filter((key) => !ro.has(key))).toEqual([]);
    expect([...ro].filter((key) => !(key in dictionaries.en))).toEqual([]);
  });

  it('keeps interpolation placeholders identical across languages', () => {
    const placeholders = (text: string) => [...text.matchAll(/\{(\w+)\}/g)].map((match) => match[1]).sort();
    const mismatched = Object.keys(dictionaries.en).filter(
      (key) => JSON.stringify(placeholders(dictionaries.en[key])) !== JSON.stringify(placeholders(dictionaries.ro[key] ?? '')),
    );
    expect(mismatched).toEqual([]);
  });
});
