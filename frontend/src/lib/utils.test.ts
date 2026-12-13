import { describe, expect, it } from 'vitest';
import { clamp, describeUserAgent, formatBytes, normalizePageSpec, safeNext } from './utils';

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

describe('describeUserAgent', () => {
  it('summarizes common browsers and platforms', () => {
    expect(describeUserAgent('Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/159.0 Safari/537.36')).toBe('Chrome · Linux');
    expect(describeUserAgent('Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1')).toBe('Safari · iOS');
    expect(describeUserAgent('Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:140.0) Gecko/20100101 Firefox/140.0')).toBe('Firefox · Windows');
    expect(describeUserAgent('Mozilla/5.0 (Windows NT 10.0) AppleWebKit/537.36 Chrome/150.0 Safari/537.36 Edg/150.0')).toBe('Edge · Windows');
    expect(describeUserAgent('')).toBe('Unknown device');
  });
});
