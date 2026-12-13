#!/usr/bin/env node
/**
 * Renders the PNG social preview and app icons from the SVG sources in
 * public/ with the Playwright Chromium build. Run after editing an SVG:
 *   npm run render:images
 * The PNGs are committed because social networks and iOS do not accept SVG.
 */
import { chromium } from '@playwright/test';
import { readFile, mkdir } from 'node:fs/promises';
import path from 'node:path';

const pub = path.resolve(import.meta.dirname, '..', 'public');
const favicon = await readFile(path.join(pub, 'favicon.svg'), 'utf8');
// Icon artwork without its rounded background, for full-bleed variants.
const artwork = favicon
  .replace(/^[\s\S]*?<svg[^>]*>/, '')
  .replace(/<\/svg>\s*$/, '')
  .replace(/<rect width="64" height="64" rx="14" fill="#0f766e"\/>/, '');
const fullBleed = (scale) =>
  `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" fill="#0f766e"/>` +
  `<g transform="translate(${32 - 32 * scale} ${32 - 32 * scale}) scale(${scale})">${artwork}</g></svg>`;

await mkdir(path.join(pub, 'icons'), { recursive: true });
const browser = await chromium.launch();
const page = await browser.newPage();
async function render(svg, width, height, file, transparent = false) {
  await page.setViewportSize({ width, height });
  const sized = svg.replace(/<svg ([^>]*?)(?: width="\d+" height="\d+")?([^>]*)>/, `<svg width="${width}" height="${height}" $1$2>`);
  await page.setContent(`<html><body style="margin:0;background:transparent">${sized}</body></html>`);
  await page.screenshot({ path: path.join(pub, file), omitBackground: transparent, clip: { x: 0, y: 0, width, height } });
}
await render(await readFile(path.join(pub, 'og.svg'), 'utf8'), 1200, 630, 'og.png');
await render(await readFile(path.join(pub, 'og-ro.svg'), 'utf8'), 1200, 630, 'og-ro.png');
await render(favicon, 192, 192, 'icons/icon-192.png', true);
await render(favicon, 512, 512, 'icons/icon-512.png', true);
// Maskable icons keep the artwork inside the 80% safe zone.
await render(fullBleed(0.72), 512, 512, 'icons/icon-maskable-512.png');
await render(fullBleed(0.8), 180, 180, 'apple-touch-icon.png');
await browser.close();
console.log('Rendered og.png, og-ro.png and app icons.');
