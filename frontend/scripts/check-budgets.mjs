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
const pdf = files.find((name) => name.startsWith('pdfjs-') && name.endsWith('.js'));
if (pdf) {
  const gzip = gzipSync(await readFile(path.join(assets, pdf))).length;
  measured.push({ name: pdf, gzip, lazy: true });
}
console.log(measured.map((item) => `${item.name}: ${(item.gzip / 1024).toFixed(1)} KiB gzip${item.lazy ? ' (lazy)' : ''}`).join('\n'));
if (failures.length) {
  console.error('Public bundle budget failures:\n' + failures.join('\n'));
  process.exit(1);
}
console.log('Public bundle budgets passed.');
