import { describe, expect, it } from 'vitest';
import { clamp, formatBytes, normalizePageSpec, safeNext } from './utils';

describe('formatBytes', () => {
  it('formats common sizes', () => {
    expect(formatBytes(0)).toBe('0 B');
    expect(formatBytes(1024)).toBe('1 KB');
    expect(formatBytes(1536)).toBe('1.5 KB');
  });
});

describe('clamp', () => {
  it('bounds values', () => {
    expect(clamp(5, 0, 10)).toBe(5);
    expect(clamp(-1, 0, 10)).toBe(0);
    expect(clamp(11, 0, 10)).toBe(10);
  });
});

describe('normalizePageSpec', () => {
  it('keeps valid page selections', () => {
    expect(normalizePageSpec(' 1-3, 5 ,, 8-z ')).toBe('1-3,5,8-z');
  });
});

describe('safeNext', () => {
  it('keeps same-origin application paths', () => {
    expect(safeNext('/app/library?folder=root#top')).toBe('/app/library?folder=root#top');
    expect(safeNext('/app')).toBe('/app');
  });
  it('rejects external, protocol-relative and ambiguous targets', () => {
    for (const value of [
      null,
      '',
      'https://evil.example',
      '//evil.example',
      '/\\evil.example',
      '/\\/evil.example',
      'javascript:alert(1)',
      '/app\u0000',
      '/app\n//evil.example',
    ]) {
      expect(safeNext(value)).toBe('/app');
    }
  });
});
