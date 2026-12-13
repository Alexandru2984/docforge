#!/usr/bin/env node
/** Enforces coarse gzip budgets for the public initial JavaScript/CSS. */
import { readdir, readFile, stat } from 'node:fs/promises';
import path from 'node:path';
import { gzipSync } from 'node:zlib';

const root = path.resolve(import.meta.dirname, '..');
const dist = path.join(root, 'dist');
const assets = path.join(dist, 'assets');
const index = await readFile(path.join(dist, 'index.html'), 'utf8');
const files = await readdir(assets);
const initial = [...index.matchAll(/\/assets\/([^"']+\.(?:js|css))/g)].map(
  (match) => match[1],
);
const budgets = { '.js': 210 * 1024, '.css': 30 * 1024 };
const failures = [];
const measured = [];
for (const name of new Set(initial)) {
  const file = path.join(assets, name);
  const gzip = gzipSync(await readFile(file)).length;
  const ext = path.extname(name);
  measured.push({ name, gzip, budget: budgets[ext] });
  if (gzip > budgets[ext]) {
    failures.push(`${name}: ${Math.round(gzip / 1024)} KiB gzip exceeds ${Math.round(budgets[ext] / 1024)} KiB`);
  }
}
// Lazy chunks are reported, and must never be referenced by index.html.
for (const prefix of ['pdfjs-', 'pdf-lib-']) {
  const lazy = files.find((name) => name.startsWith(prefix) && name.endsWith('.js'));
  if (!lazy) continue;
  if (initial.includes(lazy)) failures.push(`${lazy} must be lazy-loaded`);
  const gzip = gzipSync(await readFile(path.join(assets, lazy))).length;
  measured.push({ name: lazy, gzip, lazy: true });
}
console.log(measured.map((item) => `${item.name}: ${(item.gzip / 1024).toFixed(1)} KiB gzip${item.lazy ? ' (lazy)' : ''}`).join('\n'));
if (failures.length) {
  console.error('Public bundle budget failures:\n' + failures.join('\n'));
  process.exit(1);
}
console.log('Public bundle budgets passed.');
