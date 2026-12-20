import { useCallback, useEffect, useRef, useState } from 'react';
import { api } from '@/lib/api';
import type { Job } from '@/lib/types';
import { localizedPublicPath, publicRoute } from './publicRoutes';

export function useAsync<T>(
  loader: () => Promise<T>,
  deps: unknown[],
): {
  data: T | undefined;
  loading: boolean;
  error: unknown;
  reload: () => void;
  setData: (value: T) => void;
} {
  const [data, setData] = useState<T>();
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<unknown>(null);
  const [nonce, setNonce] = useState(0);
  const mounted = useRef(true);

  useEffect(() => {
    mounted.current = true;
    return () => {
      mounted.current = false;
    };
  }, []);

  useEffect(() => {
    let active = true;
    setLoading(true);
    setError(null);
    loader()
      .then((value) => {
        if (active && mounted.current) setData(value);
      })
      .catch((reason) => {
        if (active && mounted.current) setError(reason);
      })
      .finally(() => {
        if (active && mounted.current) setLoading(false);
      });
    return () => {
      active = false;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [...deps, nonce]);

  const reload = useCallback(() => setNonce((value) => value + 1), []);
  return { data, loading, error, reload, setData };
}

function ensureMeta(selector: string, create: () => HTMLMetaElement) {
  let tag = document.querySelector<HTMLMetaElement>(selector);
  if (!tag) {
    tag = create();
    document.head.appendChild(tag);
  }
  return tag;
}

function metaTag(attribute: 'name' | 'property', key: string) {
  return ensureMeta(`meta[${attribute}="${key}"]`, () => {
    const tag = document.createElement('meta');
    tag.setAttribute(attribute, key);
    return tag;
  });
}

export function usePageMeta(options: {
  title: string;
  description?: string;
  noindex?: boolean;
  canonical?: string;
  image?: string;
  type?: 'website' | 'article';
  jsonLd?: unknown;
}) {
  const { title, description, noindex, canonical, image, type, jsonLd } =
    options;
  useEffect(() => {
    const previousTitle = document.title;
    document.title = title;

    const descriptionTag = metaTag('name', 'description');
    const previousDescription = descriptionTag.content;
    if (description) descriptionTag.content = description;

    const robots = metaTag('name', 'robots');
    const previousRobots = robots.content;
    robots.content = noindex ? 'noindex, nofollow' : 'index, follow';

    const ogTitle = metaTag('property', 'og:title');
    const ogDescription = metaTag('property', 'og:description');
    const ogUrl = metaTag('property', 'og:url');
    const ogType = metaTag('property', 'og:type');
    const ogImage = metaTag('property', 'og:image');
    const twitterTitle = metaTag('name', 'twitter:title');
    const twitterDescription = metaTag('name', 'twitter:description');
    const previousOpenGraph = new Map([
      [ogTitle, ogTitle.content],
      [ogDescription, ogDescription.content],
      [ogUrl, ogUrl.content],
      [ogType, ogType.content],
      [ogImage, ogImage.content],
      [twitterTitle, twitterTitle.content],
      [twitterDescription, twitterDescription.content],
    ]);

    ogTitle.content = title;
    if (description) ogDescription.content = description;
    if (canonical) ogUrl.content = canonical;
    ogType.content = type ?? 'website';
    if (image) ogImage.content = image;
    twitterTitle.content = title;
    if (description) twitterDescription.content = description;

    let canonicalTag = document.querySelector<HTMLLinkElement>(
      'link[rel="canonical"]',
    );
    const previousCanonical = canonicalTag?.href;
    if (canonical) {
      if (!canonicalTag) {
        canonicalTag = document.createElement('link');
        canonicalTag.rel = 'canonical';
        document.head.appendChild(canonicalTag);
      }
      canonicalTag.href = canonical;
    } else {
      canonicalTag?.remove();
    }

    const previousHreflangs = Array.from(
      document.querySelectorAll<HTMLLinkElement>('link[rel="alternate"][hreflang]'),
    ).map((el) => ({ hreflang: el.hreflang, href: el.href }));
    document.querySelectorAll('link[rel="alternate"][hreflang]').forEach((tag) => tag.remove());
    if (canonical && !noindex) {
      try {
        const { origin, pathname } = new URL(canonical);
        const route = publicRoute(pathname);
        if (route) {
          for (const language of ['en', 'ro', 'x-default'] as const) {
            const link = document.createElement('link');
            link.rel = 'alternate';
            link.hreflang = language;
            link.href = origin + localizedPublicPath(route.englishPath, language === 'ro' ? 'ro' : 'en');
            document.head.appendChild(link);
          }
          metaTag('property', 'og:locale').content = route.language === 'ro' ? 'ro_RO' : 'en_US';
        }
      } catch {
        // Ignore malformed canonical URLs.
      }
    }

    const existingJsonLd = document.querySelector<HTMLScriptElement>(
      'script[data-docforge="static"], script[data-docforge="page"]',
    );
    const previousJsonLd = existingJsonLd ? {
      type: existingJsonLd.dataset.docforge,
      text: existingJsonLd.textContent ?? '',
    } : null;
    let jsonLdTag = existingJsonLd;
    if (jsonLd) {
      if (!jsonLdTag) {
        jsonLdTag = document.createElement('script');
        jsonLdTag.type = 'application/ld+json';
        document.head.appendChild(jsonLdTag);
      }
      jsonLdTag.dataset.docforge = 'page';
      jsonLdTag.textContent = JSON.stringify(jsonLd);
    }

    return () => {
      document.title = previousTitle;
      if (previousDescription !== undefined)
        descriptionTag.content = previousDescription;
      if (previousRobots !== undefined) robots.content = previousRobots;
      previousOpenGraph.forEach((value, tag) => {
        tag.content = value;
      });
      if (canonicalTag && previousCanonical !== undefined)
        canonicalTag.href = previousCanonical;
      document.querySelectorAll('link[rel="alternate"][hreflang]').forEach((tag) => tag.remove());
      for (const item of previousHreflangs) {
        const link = document.createElement('link');
        link.rel = 'alternate';
        link.hreflang = item.hreflang;
        link.href = item.href;
        document.head.appendChild(link);
      }
      if (jsonLd) {
        if (previousJsonLd && jsonLdTag) {
          jsonLdTag.dataset.docforge = previousJsonLd.type ?? 'static';
          jsonLdTag.textContent = previousJsonLd.text;
        } else {
          jsonLdTag?.remove();
        }
      }
    };
  }, [title, description, noindex, canonical, image, type, jsonLd]);
}

export function useJobPolling(jobId: string | null) {
  const [job, setJob] = useState<Job | null>(null);
  const [error, setError] = useState<unknown>(null);
  const [nonce, setNonce] = useState(0);

  useEffect(() => {
    if (!jobId) return;
    let active = true;
    let timer = 0;
    const load = async () => {
      try {
        const response = await api<{ job: Job }>(`/jobs/${jobId}`);
        if (!active) return;
        setJob(response.job);
        setError(null);
        if (['queued', 'running'].includes(response.job.status)) {
          timer = window.setTimeout(load, 1200);
        }
      } catch (reason) {
        if (!active) return;
        setError(reason);
      }
    };
    void load();
    return () => {
      active = false;
      window.clearTimeout(timer);
    };
  }, [jobId, nonce]);

  return { job, error, reload: () => setNonce((value) => value + 1) };
}

export function useMediaQuery(query: string): boolean {
  const [matches, setMatches] = useState(() => window.matchMedia(query).matches);
  useEffect(() => {
    const media = window.matchMedia(query);
    const listener = () => setMatches(media.matches);
    media.addEventListener('change', listener);
    listener();
    return () => media.removeEventListener('change', listener);
  }, [query]);
  return matches;
}
