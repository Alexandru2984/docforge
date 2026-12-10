import { describe, expect, it } from 'vitest';
import { clamp, formatBytes, normalizePageSpec } from './utils';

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
