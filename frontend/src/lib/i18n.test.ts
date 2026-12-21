import { describe, expect, it } from 'vitest';
import { en } from './i18n';
import { ro } from './i18n-ro';

describe('translations', () => {
  it('defines the same keys in English and Romanian', () => {
    const enKeys = Object.keys(en);
    const roKeys = new Set(Object.keys(ro));
    expect(enKeys.filter((key) => !roKeys.has(key))).toEqual([]);
    expect([...roKeys].filter((key) => !(key in en))).toEqual([]);
  });

  it('keeps the same placeholders in both languages', () => {
    const placeholders = (text: string) => [...text.matchAll(/\{(\w+)\}/g)].map((match) => match[1]).sort();
    const mismatched = Object.keys(en).filter(
      (key) => JSON.stringify(placeholders(en[key])) !== JSON.stringify(placeholders(ro[key] ?? '')),
    );
    expect(mismatched).toEqual([]);
  });
});
